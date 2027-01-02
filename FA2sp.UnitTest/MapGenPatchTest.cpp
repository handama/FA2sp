#include "TestCommon.h"

#include <Ext/CMapData/Body.h>
#include <Ext/CMapData/WaterSmoothing.h>
#include <Ext/CIsoView/ConnectedGround.h>
#include <MapGen/CMapGenPatch.h>

#include <array>
#include <memory>
#include <sstream>
#include <stdexcept>

template<class T> concept CanApplyMapGenJob = requires { &T::Apply; };
static_assert(!CanApplyMapGenJob<MapGenPublication>);

namespace
{
    using Cell = MapGenCell;

    std::vector<std::string> Keys(const SequencedKeyList* sequence)
    {
        std::vector<std::string> keys;
        if (sequence)
            for (const auto& key : *sequence)
                keys.emplace_back(key.GetString());
        return keys;
    }

    class MapGenPatchTest : public testing::Test
    {
    protected:
        static constexpr int FieldStride = 201;
        static constexpr int OverlayStride = 224;
        static constexpr int Cliff24 = 72;
        static constexpr int CliffX = 77;
        static constexpr int CliffY = 21;

        CMapData* map = &CMapData::Instance();
        MapRect savedSize = map->Size;
        int savedStride = map->MapWidthPlusHeight;
        CellData* savedCells = map->CellDatas;
        int savedCount = map->CellDataCount;
        bool savedMapNotLoaded = CMapData::MapNotLoaded();
        std::unique_ptr<CellData[]> cells = std::make_unique<CellData[]>(FieldStride * FieldStride);
        std::vector<CellDataExt> extensions = std::vector<CellDataExt>(FieldStride * FieldStride);
        std::vector<WORD> overlays = std::vector<WORD>(OverlayStride * OverlayStride, 0xFFFF);
        std::vector<BYTE> frames = std::vector<BYTE>(OverlayStride * OverlayStride, 0);
        TerrainRecordView view{*map, extensions, overlays, frames, OverlayStride};
        std::array<CTileBlockClass, 2> cliffFrames{};
        CTileTypeClass cliff{};
        unsigned char image = 1;

        void SetUp() override
        {
            CMapData::MapNotLoaded() = true;
            map->Size = {0, 0, 80, 120};
            map->MapWidthPlusHeight = FieldStride;
            map->CellDatas = cells.get();
            map->CellDataCount = FieldStride * FieldStride;
            // Native temperate C24 crosses the frozen selection at file (21,77)-(22,77).
            cliff.Width = 2;
            cliff.Height = 1;
            cliff.TileBlockCount = static_cast<unsigned short>(cliffFrames.size());
            cliff.TileBlockDatas = cliffFrames.data();
            for (auto& frame : cliffFrames)
            {
                frame.ImageData = &image;
                frame.Height = 4;
            }
            Ground(CliffX, CliffY, Cliff24, 0, 4);
            Ground(CliffX, CliffY + 1, Cliff24, 1, 4);
        }

        void TearDown() override
        {
            map->CellDatas = savedCells;
            map->CellDataCount = savedCount;
            map->MapWidthPlusHeight = savedStride;
            map->Size = savedSize;
            CMapData::MapNotLoaded() = savedMapNotLoaded;
        }

        void Ground(int x, int y, WORD tile, BYTE sub, BYTE height)
        {
            auto& cell = *map->GetCellAt(x, y);
            cell.TileIndex = tile;
            cell.TileIndexHiPart = 0;
            cell.TileSubIndex = sub;
            cell.Height = height;
            cell.IceGrowth = 0;
            cell.Flag.AltIndex = 0;
        }

        void SetOverlay(int x, int y, WORD id, BYTE frame)
        {
            const int fieldIndex = map->GetCoordIndex(x, y);
            const int overlayIndex = y + x * OverlayStride;
            extensions[fieldIndex].NewOverlay = id;
            cells[fieldIndex].Overlay = static_cast<BYTE>((std::min)(id, static_cast<WORD>(0xFF)));
            cells[fieldIndex].OverlayData = frame;
            overlays[overlayIndex] = id;
            frames[overlayIndex] = frame;
        }
    };
}

TEST(MapGenSelection, UsesExactMaskAndIgnoresStaleRange)
{
    MapGenRequest req;
    req.selected = {{105, 96}, {105, 98}, {106, 96}};
    const auto target = GetMapGenTarget(req, 80, 120, -1, -1, -1, -1);
    EXPECT_TRUE(target.Contains(105, 98));
    EXPECT_FALSE(target.Contains(105, 97));
    EXPECT_FALSE(target.Contains(106, 98));
    req.wholeMap = true;
    const auto whole = GetMapGenTarget(req, 80, 120, -1, -1, -1, -1);
    EXPECT_TRUE(whole.Contains(105, 97));
    EXPECT_TRUE(whole.Contains(1, 80));
    EXPECT_TRUE(whole.Contains(199, 121));
}

TEST(MapGenCurveTest, UndoAndRedoRetainRangeWithoutResurrectingCancelledSelections)
{
    MapGenCurve from;
    from.historySession = 4;
    from.cells = {{3, 5}, {3, 6}, {4, 6}};
    from.rangePoints = {{3, 5}, {3, 6}, {4, 6}};
    from.reference = "RANGE1 3 5 3 6 3 6 4";
    from.snapshot = std::make_shared<MapGenSelection>(8, 8);
    MapGenCurve to = from;
    to.cells = {{3, 5}, {4, 5}, {4, 6}};
    to.rangePoints.clear();
    to.reference = "updated guide";
    MapGenCurveHistory history(from, to);
    const auto* undo = history.Selection(4, false);
    const auto* redo = history.Selection(4, true);
    ASSERT_TRUE(undo && redo);
    EXPECT_EQ(undo->cells, from.cells);
    EXPECT_EQ(undo->rangePoints, from.rangePoints);
    EXPECT_EQ(undo->reference, from.reference);
    EXPECT_EQ(redo->cells, to.cells);
    EXPECT_EQ(redo->reference, to.reference);
    EXPECT_FALSE(undo->snapshot || redo->snapshot);
    EXPECT_TRUE(from.snapshot && to.snapshot);
    EXPECT_EQ(history.Selection(0, false), nullptr);
    EXPECT_EQ(history.Selection(5, true), nullptr);
}

TEST(MapGenCurveTest, EncodesStartSeparatelyFromProtectedObjects)
{
    MapGenSelection input(8, 8);
    input.At(5, 6).playerStart = true;
    input.Occupy(5, 6);
    input.Occupy(6, 5);
    std::ostringstream stream;
    input.Write(stream);
    const auto data = stream.str();
    EXPECT_TRUE(data.starts_with("FA2SP_SELECTION\t3\t"));
    EXPECT_NE(data.find("6\t5\t0\t0\t0\t-1\t0\t0\t3\n"), std::string::npos);
    EXPECT_NE(data.find("5\t6\t0\t0\t0\t-1\t0\t0\t1\n"), std::string::npos);
}

TEST(MapGenCurveTest, ReadsFileCoordinatesAndRetainsTheOriginalGuide)
{
    const MapGenSelection map(80, 120);
    const std::string guide = "watercliff\t1\t21\t2\r\n21 77\r\n22 77\r\nopaque guide\r\n";
    const auto curve = ReadMapGenCurve(guide, map);
    EXPECT_EQ(curve.reference, guide);
    EXPECT_EQ(curve.family, "watercliff");
    EXPECT_TRUE(curve.closed);
    EXPECT_EQ(curve.length, 21);
    EXPECT_TRUE(curve.cells.contains({77, 21}));
    EXPECT_TRUE(curve.cells.contains({77, 22}));
    for (const auto* invalid : {"other 0 1 1 21 77", "shore 2 1 1 21 77", "trail 0 0 1 21 77",
                                "cliff 1 5 0", "shore 0 5 2 21 77", "highway 0 5 2 21 77 21 77",
                                "cliff 1 5 1 1 1", "cliff 1 5 1 21 200"})
        EXPECT_THROW(ReadMapGenCurve(invalid, map), std::runtime_error);
}

namespace
{
    constexpr auto CurvePieces = "META1 5 2 2 1 8 2 8 10 1 3 8 1 1 4 8 1 1 5 8 1 1 6 8 ";
    constexpr auto OpenGuide = "shore 0 15 6 1 8 2 8 3 8 4 8 5 8 6 8 CURVE1 guide";
    constexpr auto ClosedGuide = "shore 1 15 6 1 8 2 8 3 8 4 8 5 8 6 8 CURVE1 guide";
    using Pick = MapGenCurvePick;
}

TEST(MapGenCurveTest, KeepsWholeGuideAndSelectsCompletePiecesInEitherDirection)
{
    MapGenCurveIndex index;
    index.Add(std::string(CurvePieces) + OpenGuide, std::make_shared<MapGenSelection>(8, 8));
    MapGenCurve curve;
    ASSERT_EQ(index.Pick({8, 2}, Pick::Whole, curve), MapGenError::None);
    EXPECT_EQ(curve.reference, OpenGuide);
    ASSERT_EQ(index.Pick({8, 2}, Pick::Begin, curve), MapGenError::None);
    EXPECT_EQ(curve.reference, "RANGE1 2 1 8 2 8");
    EXPECT_EQ(curve.rangePoints.size(), 1u);
    ASSERT_EQ(index.Pick({8, 1}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(curve.cells.size(), 2u);
    EXPECT_EQ(curve.rangePoints.size(), 2u);
    ASSERT_EQ(index.Pick({8, 4}, Pick::Begin, curve), MapGenError::None);
    ASSERT_EQ(index.Pick({8, 1}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(curve.reference, "RANGE1 4 1 8 2 8 3 8 4 8");
    EXPECT_EQ(curve.length, 13);
    ASSERT_EQ(index.Pick({8, 5}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(curve.cells.size(), 5u);
    EXPECT_EQ(curve.length, 14);
}

TEST(MapGenCurveTest, UsesGuideLengthForLoopsAndHonorsIntermediateClicks)
{
    MapGenCurveIndex index;
    index.Add(std::string(CurvePieces) + ClosedGuide, std::make_shared<MapGenSelection>(8, 8));
    MapGenCurve curve;
    ASSERT_EQ(index.Pick({8, 1}, Pick::Begin, curve), MapGenError::None);
    ASSERT_EQ(index.Pick({8, 4}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(curve.reference, "RANGE1 5 1 8 2 8 4 8 5 8 6 8");
    EXPECT_EQ(curve.length, 5);
    EXPECT_FALSE(curve.closed);
    ASSERT_EQ(index.Pick({8, 1}, Pick::Begin, curve), MapGenError::None);
    ASSERT_EQ(index.Pick({8, 3}, Pick::Extend, curve), MapGenError::None);
    ASSERT_EQ(index.Pick({8, 4}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(curve.reference, "RANGE1 4 1 8 2 8 3 8 4 8");
    EXPECT_EQ(curve.length, 13);
    ASSERT_EQ(index.Pick({8, 2}, Pick::Extend, curve), MapGenError::None);
    EXPECT_TRUE(curve.closed);
    EXPECT_EQ(curve.length, 15);
}

TEST(MapGenCurveTest, ChecksStartsOnlyInRangeAndPreservesSelectionOnFailure)
{
    auto map = std::make_shared<MapGenSelection>(8, 8);
    map->At(8, 5).playerStart = true;
    map->Occupy(8, 3);
    MapGenCurveIndex index;
    index.Add(std::string(CurvePieces) + OpenGuide, map);
    index.Add("META1 1 1 1 7 8 cliff 0 1 1 7 8 CURVE1 other", map);
    MapGenCurve curve;
    EXPECT_EQ(index.Pick({8, 2}, Pick::Whole, curve), MapGenError::PlayerStartBlocked);
    ASSERT_EQ(index.Pick({8, 2}, Pick::Begin, curve), MapGenError::None);
    ASSERT_EQ(index.Pick({8, 4}, Pick::Extend, curve), MapGenError::None);
    EXPECT_EQ(index.Pick({8, 6}, Pick::Extend, curve), MapGenError::PlayerStartBlocked);
    EXPECT_EQ(index.Pick({8, 7}, Pick::Extend, curve), MapGenError::DifferentCurve);
    EXPECT_EQ(index.Pick({8, 8}, Pick::Extend, curve), MapGenError::DifferentCurve);
    EXPECT_EQ(curve.reference, "RANGE1 4 1 8 2 8 3 8 4 8");
    EXPECT_EQ(curve.rangePoints.size(), 2u);
}

TEST(MapGenCurveTest, RejectsMissingOrOverlappingPieceCoverage)
{
    auto map = std::make_shared<MapGenSelection>(8, 8);
    EXPECT_THROW(MapGenCurveIndex{}.Add("META1 1 1 1 1 8 shore 0 2 2 1 8 2 8", map), std::runtime_error);
    EXPECT_THROW(MapGenCurveIndex{}.Add("META1 2 1 1 1 8 1 1 1 8 shore 0 2 2 1 8 2 8", map), std::runtime_error);
}

TEST(MapGenCurveTest, BindsSurveyToPriorCurveAndVerifiedRedraw)
{
    MapGenSelection map(8, 8);
    map.ForEach([&](int x, int y) { map.At(x, y).selected = true; });
    const std::string guide = " CURVE1 0 2 8 1 1 1 8 2 3 1 8 1 8 2";
    const auto prior = ReadMapGenCurve("shore 0 1 1 1 8" + guide, map);
    const std::string scope = "NG_SCOPE1 1 1 8 1 1 8 2 1 8 2 8 1 3 8\n";
    const std::string seal = "NG_SEAL1 2 1 8 0 0 0 2 8 72 1 0 shore 0 1 1 2 8" + guide + "\n";
    const MapGenRedrawReceipt receipt(scope + seal, map, prior);
    MapGenRequest request;
    request.selected = receipt.Mask();
    EXPECT_EQ(request.selected.size(), 2u);
    EXPECT_TRUE(receipt.Trace().cells.contains({8, 2}));
    const auto target = GetMapGenTarget(request, 8, 8, 0, 0, 0, 0);
    GeneratedMap result;
    result.stride = 16;
    result.cells.resize(256);
    result.cells[8 * 16 + 1] = {0};
    result.cells[8 * 16 + 2] = {72, 1};
    EXPECT_NO_THROW(receipt.Check(result, target));
    ++result.cells[8 * 16 + 2].sub;
    EXPECT_THROW(receipt.Check(result, target), std::runtime_error);
    const auto reject = [&](const std::string& text) {
        EXPECT_THROW((void)MapGenRedrawReceipt(text, map, prior), std::runtime_error);
    };
    reject(seal);
    reject(scope);
    reject(scope + scope + seal);
    reject(scope + seal + seal);
    reject("NG_SCOPE1 1 2 8 1 2 8 2 1 8 2 8 0\n" + seal);
    reject("NG_SCOPE1 1 1 8 1 1 8 1 1 8 1 2 8\n" + seal); // Only grading at the new frame.
    reject(scope + "NG_SEAL1 2 1 8 0 0 0 4 8 72 1 0 shore 0 1 1 4 8" + guide);
    reject(scope + seal.substr(0, seal.find("CURVE1")) + "CURVE1 0 2 8 1 1 1 8 2 3 1 8 1 8 3");
    map.At(8, 2).heightOnly = true;
    reject(scope + seal);
}

TEST(MapGenCurveTest, LimitsArtworkReplacementToUnoccupiedAuthorizedGround)
{
    MapGenSelection map(3, 4);
    GeneratedMap result;
    result.stride = 7;
    result.cells.resize(49);
    map.ForEach([&](int x, int y) {
        map.At(x, y).selected = true;
        result.cells[y + 7 * x].tile = 0;
    });
    auto& original = map.At(2, 3);
    original.tile = 72;
    original.sub = 1;
    auto& replacement = result.cells[3 + 7 * 2];
    replacement = {72, 1};
    MapGenRequest request;
    request.selected = {{2, 3}, {3, 4}};
    const auto target = GetMapGenTarget(request, 3, 4, 0, 0, 0, 0);
    const auto validate = [&] { ValidateMapGenRedraw(result, map, target); };
    EXPECT_THROW(validate(), std::runtime_error);
    replacement = {0};
    EXPECT_FALSE(original.Accepts(replacement));
    EXPECT_NO_THROW(validate());
    original.heightOnly = true;
    EXPECT_FALSE(original.Accepts({72, 0, 1}));
    EXPECT_THROW(validate(), std::runtime_error);
    original.heightOnly = false;
    result.cells[4 + 7 * 2].level = 1; // Hole inside the bounding rectangle.
    EXPECT_THROW(validate(), std::runtime_error);
    result.cells[4 + 7 * 2].level = 0;
    const auto snapshot = map;
    original.occupied = true;
    EXPECT_FALSE(map == snapshot);
    EXPECT_THROW(validate(), std::runtime_error);
    original.occupied = false;
    EXPECT_TRUE(map == snapshot);
    original.overlay = replacement.overlay = 24;
    EXPECT_THROW(validate(), std::runtime_error);
    original.overlay = 400;
    replacement.overlay = -1;
    EXPECT_THROW(validate(), std::runtime_error);
    original.overlay = -1;
    replacement.overlay = 25;
    EXPECT_THROW(validate(), std::runtime_error);
    replacement.overlay = -1;
    result.trees.push_back({{3, 2}, "TREE01"});
    EXPECT_THROW(validate(), std::runtime_error);
}

TEST_F(MapGenPatchTest, FinalTileUsesEditorVariantsAfterSmoothing)
{
    auto& cell = *map->GetCellAt(CliffX, CliffY);
    cell.Flag.AltIndex = 2;
    const MapGenAppearance before(cell);
    int rolls = 0;
    const auto choose = [&](int first, int past) {
        ++rolls;
        EXPECT_EQ(first, 0);
        EXPECT_EQ(past, 4);
        return past - 1;
    };

    // A height-only change or smoothing back to the original image
    // must not reroll it. Bridge heads always use the base image.
    cell.Height = 5;
    cell.Flag.AltIndex = 0;
    EXPECT_EQ(before.FinalAlt(cell, true, false, 3, choose), 2);
    EXPECT_EQ(before.FinalAlt(cell, true, true, 3, choose), 0);
    cell.TileSubIndex = 1;
    EXPECT_EQ(before.FinalAlt(cell, true, true, 3, choose), 0);
    EXPECT_EQ(before.FinalAlt(cell, true, false, 0, choose), 0);
    EXPECT_EQ(rolls, 0);

    EXPECT_EQ(before.FinalAlt(cell, true, false, 3, choose), 3);
    cell.TileSubIndex = 0;
    EXPECT_EQ(before.FinalAlt(cell, false, false, 3, choose), 3);
    cell.TileIndex = Cliff24 + 1;
    EXPECT_EQ(before.FinalAlt(cell, true, false, 3, choose), 3);
    EXPECT_EQ(rolls, 3);
}

TEST(MapGenSelection, KeepsSingleCellsAndReversedRectanglesAtTheirOriginalCoordinates)
{
    for (int width : {1, 2, 9, 39, 40, 64, 67, 120})
        for (int height : {1, 2, 23, 31, 64, 65, 100})
        {
            const auto target = GetMapGenTarget({}, 150, 150, 50 + width, 60 + height, 51, 61);
            EXPECT_FALSE(target.Contains(50, 61));
            EXPECT_FALSE(target.Contains(51, 60 + height + 1));
            for (int x : {51, 50 + width})
                for (int y : {61, 60 + height})
                    EXPECT_TRUE(target.Contains(x, y));
        }
}

TEST_F(MapGenPatchTest, SnapshotExportsEveryNativeCellAndOnlyTheExactMaskInFileOrder)
{
    MapGenRequest req;
    req.selected = {{CliffX, CliffY}, {CliffX, CliffY + 2}, {CliffX + 1, CliffY}};
    const auto target = GetMapGenTarget(req, 80, 120, -1, -1, -1, -1);
    MapGenSelection selection(80, 120);
    Ground(CliffX, CliffY + 2, 0xFFFF, 0, 6);
    SetOverlay(CliffX, CliffY + 2, 0x124, 7);
    for (int x = 1; x < 200; ++x)
        for (int y = 1; y < 200; ++y)
            if (map->IsCoordInMap(x, y))
            {
                const int index = map->GetCoordIndex(x, y);
                selection.At(x, y) = MapGenSelection::Entry::Read(cells[index],
                    extensions[index].NewOverlay, target.Contains(x, y), false);
            }
    selection.Occupy(CliffX + 1, CliffY);

    std::stringstream file;
    selection.Write(file);
    std::string magic;
    int version, width, height, count;
    ASSERT_TRUE(file >> magic >> version >> width >> height >> count);
    EXPECT_EQ(magic, "FA2SP_SELECTION");
    EXPECT_EQ(version, 1);
    EXPECT_EQ(width, 80);
    EXPECT_EQ(height, 120);
    EXPECT_EQ(count, 159 * 120);
    std::set<MapCoord> seen, selected;
    for (int i = 0; i < count; ++i)
    {
        int x, y, tile, sub, level, overlay, frame, inMask, occupied;
        ASSERT_TRUE(file >> x >> y >> tile >> sub >> level >> overlay >> frame >> inMask >> occupied);
        ASSERT_TRUE(map->IsCoordInMap(y, x));
        ASSERT_TRUE(seen.insert({y, x}).second);
        if (inMask) selected.insert({y, x});
        if (x == CliffY && y == CliffX)
        {
            EXPECT_EQ(tile, Cliff24);
            EXPECT_EQ(sub, 0);
            EXPECT_EQ(level, 4);
            EXPECT_EQ(overlay, -1);
        }
        if (x == CliffY + 1 && y == CliffX)
        {
            EXPECT_EQ(tile, Cliff24);
            EXPECT_EQ(sub, 1);
            EXPECT_EQ(inMask, 0);
        }
        if (x == CliffY + 2 && y == CliffX)
        {
            EXPECT_EQ(tile, 0);
            EXPECT_EQ(level, 6);
            EXPECT_EQ(overlay, 0x124);
            EXPECT_EQ(frame, 7);
        }
        if (x == CliffY && y == CliffX + 1)
            EXPECT_EQ(occupied, 1);
    }
    EXPECT_EQ(selected, req.selected);
    EXPECT_FALSE(file >> magic);
}

TEST_F(MapGenPatchTest, ProtectsObjectsAndExtendedOverlaysEvenWhenResultOmitsThem)
{
    Ground(CliffX, CliffY, 0xFFFF, 0, 4);
    auto& cell = *map->GetCellAt(CliffX, CliffY);
    const auto read = [&] { return MapGenSelection::Entry::Read(cell, 0xFFFF, true, false); };
    const Cell changed{Cliff24, 0, 4};
    ASSERT_TRUE(read().Editable());
    for (auto* slot : {&cell.Structure, &cell.Terrain, &cell.Smudge, &cell.Aircraft, &cell.Unit,
                       &cell.Infantry[0], &cell.Infantry[1], &cell.Infantry[2], &cell.Tube,
                       &cell.CellTag, &cell.Waypoint})
    {
        *slot = 0;
        EXPECT_TRUE(read().occupied);
        EXPECT_FALSE(read().Changes(changed).Any());
        *slot = -1;
    }
    cell.Flag.IsHiddenCell = TRUE;
    EXPECT_FALSE(read().Editable());
    cell.Flag.IsHiddenCell = FALSE;
    for (int overlay : {0, 40, 255, 0x124})
    {
        const auto existing = MapGenSelection::Entry::Read(cell, static_cast<WORD>(overlay), true, false);
        EXPECT_FALSE(existing.Editable());
        EXPECT_FALSE(existing.Changes(changed).Any());
    }
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, false, false).Changes(changed).Any());
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, true, true).Changes(changed).Any());
}

TEST_F(MapGenPatchTest, FillAndUndoLeaveTheSameCellsAvailableForCompletion)
{
    const std::set<MapCoord> mask{{80, 80}, {81, 80}, {81, 81}, {81, 82}, {82, 81}, {80, 82}, {83, 80}};
    for (const auto p : mask)
        Ground(p.X, p.Y, 0xFFFF, 0, 0);
    Ground(81, 82, Cliff24, 0, 4);
    map->GetCellAt(82, 81)->Flag.IsHiddenCell = TRUE;
    map->GetCellAt(79, 80)->Flag.NotAValidCell = TRUE;
    const auto collect = [&] {
        return FindConnectedGround(*map, {80, 80}, &mask,
            [](const CellData* c) { return c->Flag.IsHiddenCell != 0; },
            [](const CellData& a, const CellData& b) { return a.TileIndex == b.TileIndex; });
    };
    const std::set<MapCoord> expected{{80, 80}, {81, 80}, {81, 81}};
    const auto read = [&](MapCoord p) {
        auto& c = *map->GetCellAt(p.X, p.Y);
        return MapGenSelection::Entry::Read(c, 0xFFFF, true, false, true, c.TileIndex == 493);
    };
    const Cell wall{Cliff24, 1, 4};
    TerrainRecord fill;
    fill.record(view, 80, 80, 84, 83, false);
    ASSERT_EQ(collect(), expected);
    for (const auto p : expected)
    {
        ASSERT_TRUE(read(p).Changes(wall).ground);
        Ground(p.X, p.Y, 493, 0, 0);
    }
    ASSERT_EQ(collect(), expected);
    TerrainRecord generate;
    generate.record(view, 80, 80, 84, 83, true);
    for (const auto p : expected)
    {
        ASSERT_TRUE(read(p).Changes(wall).ground);
        Ground(p.X, p.Y, Cliff24, 1, 4);
    }
    generate.recover(view);
    for (const auto p : expected)
        EXPECT_EQ(read(p).tile, 493);
    fill.recover(view);
    EXPECT_EQ(collect(), expected);
    for (const auto p : expected)
    {
        EXPECT_EQ(read(p).tile, 0);
        EXPECT_TRUE(read(p).Changes(wall).ground);
    }
    EXPECT_FALSE(map->GetCellAt(82, 81)->Flag.NotAValidCell);
    EXPECT_FALSE(map->GetCellAt(80, 79)->Flag.NotAValidCell);
    EXPECT_TRUE(map->GetCellAt(79, 80)->Flag.NotAValidCell);
    EXPECT_FALSE(read({82, 81}).Editable());
    EXPECT_FALSE(read({81, 82}).Accepts(wall));
}

TEST_F(MapGenPatchTest, OnlyUnoccupiedFlatPaintCanYieldToStructures)
{
    CTileBlockClass frame{};
    frame.ImageData = &image;
    CTileTypeClass floor{};
    floor.Width = floor.Height = floor.TileBlockCount = 1;
    floor.TileBlockDatas = &frame;
    floor.TileSet = 41;
    const std::set<int> floorSets{41, 42};
    EXPECT_TRUE(IsMapGenPaint(floor, floorSets));
    EXPECT_FALSE(IsMapGenPaint(cliff, floorSets));
    floor.TileSet = 12;
    EXPECT_FALSE(IsMapGenPaint(floor, floorSets));
    floor.TileSet = 42;
    frame.Height = 1;
    EXPECT_FALSE(IsMapGenPaint(floor, floorSets));
    frame.Height = 0;
    frame.RampType = 1;
    EXPECT_FALSE(IsMapGenPaint(floor, floorSets));
    frame.RampType = 0;
    ASSERT_TRUE(IsMapGenPaint(floor, floorSets));

    Ground(80, 80, 497, 0, 0);
    auto& c = *map->GetCellAt(80, 80);
    const auto read = [&](bool selected = true, bool occupied = false, WORD overlay = 0xFFFF) {
        return MapGenSelection::Entry::Read(c, overlay, selected, occupied, true, IsMapGenPaint(floor, floorSets));
    };
    const Cell cliffFace{Cliff24, 0, 4};
    EXPECT_TRUE(read().Changes(cliffFace).ground);
    EXPECT_FALSE(read().Changes({497, 0, 0}).Any());
    EXPECT_FALSE(read().Accepts({0, 0, 0}));
    EXPECT_FALSE(read(false).Accepts(cliffFace));
    EXPECT_FALSE(read(true, true).Accepts(cliffFace));
    EXPECT_FALSE(read(true, false, 0x124).Accepts(cliffFace));
    c.Waypoint = 0;
    ASSERT_TRUE(read().heightOnly);
    EXPECT_TRUE(read().Changes({497, 0, 4}).ground);
    EXPECT_FALSE(read().Accepts(cliffFace));
    EXPECT_FALSE(read().Accepts({0, 0, 4}));
    EXPECT_FALSE(read().Accepts({497, 0, 4, 24}));
    c.Unit = 0;
    EXPECT_FALSE(read().Editable());
}

TEST_F(MapGenPatchTest, WaypointOnSelectedClearGroundCanOnlyFollowThePlateau)
{
    Ground(CliffX, CliffY, 0xFFFF, 0, 0);
    auto& cell = *map->GetCellAt(CliffX, CliffY);
    cell.Waypoint = 0;
    const auto read = [&] { return MapGenSelection::Entry::Read(cell, 0xFFFF, true, false); };
    MapGenSelection selection(80, 120);
    auto& entry = selection.At(CliffX, CliffY);
    entry = read();
    ASSERT_TRUE(entry.heightOnly);
    EXPECT_TRUE(entry.occupied);
    EXPECT_FALSE(entry.CanPlaceObjects());
    const Cell raised{0, 0, 4};
    EXPECT_TRUE(entry.Changes(raised).ground);
    EXPECT_FALSE(entry.Changes(raised).overlay);
    EXPECT_FALSE(entry.Changes(Cell{0, 0, 0}).Any());
    EXPECT_FALSE(entry.Accepts(Cell{Cliff24, 0, 4}));
    EXPECT_FALSE(entry.Accepts(Cell{0, 0, 15}));
    Cell deck = raised;
    deck.overlay = 238;
    EXPECT_FALSE(entry.Accepts(deck));

    std::stringstream file;
    selection.Write(file);
    std::string magic;
    int version, w, h, count;
    ASSERT_TRUE(file >> magic >> version >> w >> h >> count);
    EXPECT_EQ(version, 2);
    int permitted = 0;
    for (int i = 0; i < count; ++i)
    {
        int x, y, tile, sub, level, overlay, frame, inMask, occupied;
        ASSERT_TRUE(file >> x >> y >> tile >> sub >> level >> overlay >> frame >> inMask >> occupied);
        if (occupied != 2) continue;
        ++permitted;
        EXPECT_EQ(x, CliffY);
        EXPECT_EQ(y, CliffX);
        EXPECT_EQ(tile, 0);
        EXPECT_EQ(inMask, 1);
    }
    EXPECT_EQ(permitted, 1);

    selection.Occupy(CliffX, CliffY);
    EXPECT_FALSE(entry.heightOnly);
    EXPECT_FALSE(entry.Editable());
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, false, false).Accepts(raised));
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, true, true).Accepts(raised));
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 18, true, false).Accepts(raised));
    cell.CellTag = 2;
    EXPECT_FALSE(read().Accepts(raised));
    cell.CellTag = -1;
    Ground(CliffX, CliffY, Cliff24, 0, 4);
    EXPECT_FALSE(read().Editable());
}

TEST_F(MapGenPatchTest, CampaignWaypointsDoNotReserveGroundOrChangeTheCoordinates)
{
    Ground(CliffX, CliffY, 0xFFFF, 0, 0);
    auto& cell = *map->GetCellAt(CliffX, CliffY);
    cell.Waypoint = 37;
    const auto read = [&](bool multiplayer) {
        return MapGenSelection::Entry::Read(cell, 0xFFFF, true, false, multiplayer);
    };
    const Cell water{322, 0, 0};
    const auto campaign = read(false);
    EXPECT_FALSE(campaign.heightOnly);
    EXPECT_FALSE(campaign.occupied);
    EXPECT_TRUE(campaign.Changes(water).ground);
    EXPECT_TRUE(campaign.Accepts(Cell{Cliff24, 0, 4}));
    EXPECT_TRUE(read(true).heightOnly);
    EXPECT_FALSE(read(true).Accepts(water));
    EXPECT_EQ(cell.Waypoint, 37);

    // A tag, an overlay or a foundation still owns that cell in a mission.
    cell.CellTag = 3;
    EXPECT_FALSE(read(false).Editable());
    cell.CellTag = -1;
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 18, true, false, false).Editable());
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, true, true, false).Editable());
    EXPECT_FALSE(MapGenSelection::Entry::Read(cell, 0xFFFF, false, false, false).Editable());
    Ground(CliffX, CliffY, Cliff24, 0, 4);
    cell.Waypoint = 37;
    EXPECT_FALSE(read(false).Accepts(water));
}

TEST(MapGenSelection, ExportsHeightPermissionOnlyForUnoccupiedMultiplayerWaypoints)
{
    CellData cell{};
    cell.Waypoint = 37;
    cell.TileIndex = 0xFFFF;
    cell.TileSubIndex = 0;
    cell.Height = 4;
    cell.OverlayData = 0;
    auto snapshot = [&](bool multiplayer, bool occupied) {
        MapGenSelection selection(1, 1);
        selection.At(1, 1) = MapGenSelection::Entry::Read(cell, 0xFFFF, true, occupied, multiplayer);
        std::ostringstream output;
        selection.Write(output);
        return output.str();
    };

    EXPECT_EQ(snapshot(false, false), "FA2SP_SELECTION\t1\t1\t1\t1\n1\t1\t0\t0\t4\t-1\t0\t1\t0\n");
    EXPECT_EQ(snapshot(true, false),  "FA2SP_SELECTION\t2\t1\t1\t1\n1\t1\t0\t0\t4\t-1\t0\t1\t2\n");
    EXPECT_EQ(snapshot(true, true),   "FA2SP_SELECTION\t1\t1\t1\t1\n1\t1\t0\t0\t4\t-1\t0\t1\t1\n");
    EXPECT_EQ(cell.Waypoint, 37);
}

TEST_F(MapGenPatchTest, ReservesWholeFoundationsWhenOnlyOnePartIsSelected)
{
    MapGenSelection selection(80, 120);
    auto& selected = selection.At(CliffX, CliffY + 1);
    selected.selected = true;
    ASSERT_TRUE(selection.HasEditableCells());
    BuildingDataExt building;
    building.Width = 2;
    building.Height = 1;
    const auto reserve = [&](int dx, int dy) { selection.Occupy(CliffX + dx, CliffY + dy); };
    building.VisitFoundation(reserve);
    EXPECT_FALSE(selection.HasEditableCells());
    EXPECT_FALSE(selection.At(CliffX + 1, CliffY).occupied);
    building.Foundations = new std::vector<MapCoord>{{0, 1}, {2, 1}};
    building.VisitFoundation(reserve);
    EXPECT_TRUE(selection.At(CliffX + 1, CliffY).occupied);
    EXPECT_TRUE(selection.At(CliffX + 1, CliffY + 2).occupied);
    EXPECT_FALSE(selection.At(CliffX + 1, CliffY + 1).occupied);
}

TEST_F(MapGenPatchTest, SelectionRejectsOldSplitAndIncompleteReplacement)
{
    Cell replacement{0, 0, 0};
    const auto selected = [&](int x, int y) -> const Cell* {
        return x == CliffX && y == CliffY + 1 ? &replacement : nullptr;
    };
    std::string reason;
    const Cell inside{Cliff24, 1, 4};
    EXPECT_FALSE(CheckMapGenFootprint(*map, &cliff, CliffX, CliffY + 1,
                                     inside, true, selected, reason));
    EXPECT_EQ(reason, "selection_splits_existing_tmp at (77,21)");
    EXPECT_EQ(map->GetCellAt(CliffX, CliffY + 1)->TileIndex, Cliff24);
    EXPECT_EQ(map->GetCellAt(CliffX, CliffY)->Height, 4);

    Ground(CliffX, CliffY, 0, 0, 0);
    replacement = inside;
    reason.clear();
    EXPECT_FALSE(CheckMapGenFootprint(*map, &cliff, CliffX, CliffY + 1,
                                     replacement, false, selected, reason));
    EXPECT_EQ(reason, "tmp_footprint_mismatch at (77,21)");
}

TEST_F(MapGenPatchTest, ReplacementCanUseMatchingOutsideFrameOrTrueMapEdge)
{
    Ground(CliffX, CliffY + 1, 0, 0, 0);
    const Cell replacement{Cliff24, 1, 4};
    const auto selected = [&](int x, int y) -> const Cell* {
        return (x == CliffX && y == CliffY + 1) || (x == 2 && y == 79) ? &replacement : nullptr;
    };
    std::string reason;
    EXPECT_TRUE(CheckMapGenFootprint(*map, &cliff, CliffX, CliffY + 1,
                                    replacement, false, selected, reason));
    ASSERT_TRUE(map->IsCoordInMap(2, 79));
    ASSERT_FALSE(map->IsCoordInMap(2, 78));
    EXPECT_TRUE(CheckMapGenFootprint(*map, &cliff, 2, 79, replacement, false, selected, reason));
    EXPECT_TRUE(reason.empty());
}

TEST(MapGenSelection, PreservesAnExistingBankWhenAddingABridgeDeck)
{
    const MapGenSelection::Entry bank{92, 1, 4, -1, 0, true, false};
    Cell result{92, 1, 4};
    EXPECT_FALSE(bank.CanPlaceObjects());
    ASSERT_TRUE(bank.Accepts(result));
    EXPECT_FALSE(bank.Changes(result).Any());
    for (int overlay : {24, 25, 237, 238, 74, 75, 101, 205, 232})
    {
        result.overlay = overlay;
        ASSERT_TRUE(bank.Accepts(result));
        EXPECT_TRUE(bank.Changes(result).overlay);
        EXPECT_FALSE(bank.Changes(result).ground);
    }
    for (int overlay : {0, 23, 26, 73, 102, 204, 233, 236, 239})
    {
        result.overlay = overlay;
        EXPECT_FALSE(bank.Accepts(result));
    }
    result.overlay = 237;
    result.level++;
    EXPECT_FALSE(bank.Accepts(result));
    result.level--;
    result.sub = 0;
    EXPECT_FALSE(bank.Accepts(result));
    result.tile = 0;
    EXPECT_FALSE(bank.Changes(result).Any());
}

TEST(MapGenCompletionTest, AppliedTerrainIsRetainedOnNextCompletion)
{
    MapGenSelection selection(8, 8);
    auto& cell = selection.At(8, 8);
    cell.selected = true;
    for (const int tile : {58, 105, 224, 302})
    {
        cell.tile = tile;
        cell.level = 4;
        EXPECT_FALSE(cell.Accepts({0, 0, 4}));
        EXPECT_FALSE(cell.Accepts({tile, 0, 0}));
        EXPECT_FALSE(cell.Accepts({tile, 1, 4}));
        EXPECT_FALSE(cell.Changes({tile, 0, 4}).Any());
    }
}

TEST_F(MapGenPatchTest, CompletionChangesOnlyNewLayersAndIsIdempotentAfterReapplying)
{
    const int x = 105, y = 95;
    Ground(x, y, 0xFFFF, 0, 6);
    SetOverlay(x, y, 0xFFFF, 0);
    Ground(x, y + 1, 82, 2, 4);
    SetOverlay(x, y + 1, 0x124, 7);
    const auto current = [&] {
        const int index = map->GetCoordIndex(x, y);
        return MapGenSelection::Entry::Read(cells[index], extensions[index].NewOverlay, true, false);
    };
    Cell result{0, 0, 6};
    EXPECT_FALSE(current().Changes(result).Any());
    result.level = 4;
    EXPECT_TRUE(current().Changes(result).ground);
    EXPECT_FALSE(current().Changes(result).overlay);
    result.level = 6;
    result.overlay = 0;
    result.overlayData = 9;
    const auto changes = current().Changes(result);
    ASSERT_FALSE(changes.ground);
    ASSERT_TRUE(changes.overlay);

    CINIExt ini;
    ini.WriteString("Terrain", "105096", "TREE01");
    ini.WriteString("Waypoints", "0", "105096");
    TerrainRecord terrain;
    terrain.record(view, x, y, x + 1, y + 2, true);
    INISectionSnapshot objects;
    objects.Record(ini, "Terrain");
    const auto undo = [&] {
        terrain.recover(view);
        objects.RestoreSection(ini, "Terrain");
        objects.RestoreOrder(ini);
    };
    std::string reason;
    ASSERT_TRUE(WriteMapGenTransaction([&] {
        if (changes.overlay) SetOverlay(x, y, 0, 9);
        WriteMapGenTerrain(ini, x, y, "TREE03");
    }, undo, reason));
    EXPECT_FALSE(current().Changes(result).Any());
    EXPECT_EQ(map->GetCellAt(x, y)->TileIndex, 0xFFFF);
    EXPECT_TRUE(MatchesMapGenTerrain(ini, x, y, "TREE03"));
    EXPECT_TRUE(MatchesMapGenTerrain(ini, x, y + 1, "TREE01"));
    EXPECT_EQ(extensions[map->GetCoordIndex(x, y + 1)].NewOverlay, 0x124);
    undo();
    EXPECT_EQ(map->GetCellAt(x, y)->TileIndex, 0xFFFF);
    EXPECT_EQ(map->GetCellAt(x, y)->Height, 6);
    EXPECT_EQ(map->GetCellAt(x, y)->Overlay, 0xFF);
    EXPECT_EQ(map->GetCellAt(x, y + 1)->OverlayData, 7);
    EXPECT_STREQ(ini.GetString("Terrain", "105096"), "TREE01");
    EXPECT_FALSE(ini.KeyExists("Terrain", "105095"));
    EXPECT_STREQ(ini.GetString("Waypoints", "0"), "105096");
    CINIOrderTracker::Clear(&ini);
}

TEST_F(MapGenPatchTest, RollbackRestoresGroundOverlayAndObjectRowsAfterPartialWrite)
{
    constexpr int x = 91, y = 42;
    Ground(x, y, 0, 0, 0);
    SetOverlay(x, y, 0xFFFF, 0);
    Ground(x + 1, y, 88, 3, 4);
    SetOverlay(x + 1, y, 0x124, 7);
    Ground(x, y + 1, 23, 1, 4);
    SetOverlay(x, y + 1, 0, 5);
    const int insideOverlay = y + (x + 1) * OverlayStride;
    const int neighborOverlay = y + 1 + x * OverlayStride;

    CINIExt ini;
    ini.WriteString("Map", "Theater", "TEMPERATE");
    ini.WriteString("Terrain", "93041", "TREE03");
    ini.WriteString("Terrain", "91042", "TREE01,TIBTRE01");
    ini.WriteString("Terrain", "91043", "TREE02");
    ini.AddSection("Smudge");
    ini.WriteString("Waypoints", "7", "91043");
    const auto sections = Keys(CINIOrderTracker::GetSectionOrder(&ini));
    const auto terrainKeys = Keys(CINIOrderTracker::GetKeyOrder(&ini, "Terrain"));
    ASSERT_EQ(terrainKeys, (std::vector<std::string>{"93041", "91042", "91043"}));
    HistoryList history;
    history.add(std::make_unique<TerrainRecord>());
    auto* originalHistory = history.get(0);

    for (const bool throwDuringWrite : {true, false})
    {
        SCOPED_TRACE(throwDuringWrite);
        TerrainRecord terrain;
        terrain.record(view, x, y, x + 2, y + 1, true);
        INISectionSnapshot objects;
        for (const auto* section : {"Terrain", "Smudge", "Structures"})
            objects.Record(ini, section);

        std::string reason;
        const bool applied = WriteMapGenTransaction([&] {
            // These edits have reached the native field and document when the write stops.
            Ground(x, y, 35, 1, 8);
            SetOverlay(x + 1, y, 80, 2);
            WriteMapGenTerrain(ini, x, y, "TREE06");
            ini.DeleteSection("Smudge");
            ini.WriteString("Structures", "3", "Neutral,CAOILD,256,42,91");
            if (throwDuringWrite)
                throw std::runtime_error("injected_partial_write");
            if (!MatchesMapGenTerrain(ini, x, y, "TREE05"))
                reason = MapGenPatchLocation("terrain_object_write_mismatch", x, y);
        }, [&] {
            terrain.recover(view);
            for (const auto* section : {"Terrain", "Smudge", "Structures"})
                EXPECT_TRUE(objects.RestoreSection(ini, section));
            objects.RestoreOrder(ini);
        }, reason);

        EXPECT_FALSE(applied);
        EXPECT_EQ(reason, throwDuringWrite ? "injected_partial_write" : "terrain_object_write_mismatch at (91,42)");
        EXPECT_EQ(map->GetCellAt(x, y)->TileIndex, 0);
        EXPECT_EQ(map->GetCellAt(x, y)->Height, 0);
        EXPECT_EQ(map->GetCellAt(x + 1, y)->TileSubIndex, 3);
        EXPECT_EQ(extensions[map->GetCoordIndex(x + 1, y)].NewOverlay, 0x124);
        EXPECT_EQ(overlays[insideOverlay], 0x124);
        EXPECT_EQ(frames[insideOverlay], 7);
        EXPECT_EQ(overlays[neighborOverlay], 0);
        EXPECT_EQ(frames[neighborOverlay], 5);
        EXPECT_EQ(map->GetCellAt(x, y + 1)->TileIndex, 23);
        EXPECT_STREQ(ini.GetString("Terrain", "91042"), "TREE01,TIBTRE01");
        EXPECT_STREQ(ini.GetString("Terrain", "91043"), "TREE02");
        EXPECT_STREQ(ini.GetString("Waypoints", "7"), "91043");
        EXPECT_NE(ini.GetSection("Smudge"), nullptr);
        EXPECT_EQ(ini.GetSection("Structures"), nullptr);
        EXPECT_EQ(Keys(CINIOrderTracker::GetSectionOrder(&ini)), sections);
        EXPECT_EQ(Keys(CINIOrderTracker::GetKeyOrder(&ini, "Terrain")), terrainKeys);
        EXPECT_EQ(history.size(), 1u);
        EXPECT_EQ(history.get(0), originalHistory);
    }
    CINIOrderTracker::Clear(&ini);
}

TEST_F(MapGenPatchTest, SmoothWaterRespectsHolesDisconnectedCellsAndExistingImages)
{
    std::set<int> bigTiles{314}, smallTiles{322, 323};
    std::vector<BYTE> mask(map->CellDataCount);
    auto smooth = [&] { SmoothWaterTiles(*map, mask, bigTiles, smallTiles, [](auto& ids) { return *ids.begin(); }); };
    for (int x = 90; x <= 91; ++x)
        for (int y = 90; y <= 91; ++y)
        {
            Ground(x, y, 323, 0, 0);
            mask[map->GetCoordIndex(x, y)] = 1;
        }
    Ground(96, 95, 323, 0, 0);
    mask[map->GetCoordIndex(96, 95)] = 1;
    mask[map->GetCoordIndex(90, 91)] = 0;
    smooth();
    EXPECT_EQ(map->GetCellAt(96, 95)->TileIndex, 322);
    EXPECT_EQ(map->GetCellAt(90, 91)->TileIndex, 323);
    EXPECT_EQ(map->GetCellAt(91, 90)->TileIndex, 322);
    mask[map->GetCoordIndex(90, 91)] = 1;
    smooth();
    mask[map->GetCoordIndex(91, 91)] = 0;
    smooth();
    for (int x = 90; x <= 91; ++x)
        for (int y = 90; y <= 91; ++y)
        {
            EXPECT_EQ(map->GetCellAt(x, y)->TileIndex, 314);
            EXPECT_EQ(map->GetCellAt(x, y)->TileSubIndex, (x - 90) * 2 + y - 90);
        }
}

TEST_F(MapGenPatchTest, WholeMapWaterDoesNotSpanLevels)
{
    std::set<int> bigTiles{314}, smallTiles{322, 323};
    for (int x = 90; x <= 91; ++x)
        for (int y = 90; y <= 91; ++y)
            Ground(x, y, 323, 0, x == y ? 0 : 4);
    SmoothWaterTiles(*map, {}, bigTiles, smallTiles, [](auto& ids) { return *ids.begin(); });
    EXPECT_EQ(map->GetCellAt(90, 90)->TileIndex, 322);
    EXPECT_EQ(map->GetCellAt(91, 90)->TileIndex, 322);
}

TEST_F(MapGenPatchTest, OnlySelectedUnprotectedOrdinarySlopesCanBeRegraded)
{
    CTileBlockClass frame{};
    frame.ImageData = &image;
    frame.RampType = 2;
    CTileTypeClass slope{};
    slope.Width = slope.Height = slope.TileBlockCount = 1;
    slope.TileBlockDatas = &frame;
    slope.TileSet = 9;
    ASSERT_TRUE(IsMapGenOrdinarySlope(slope, 9));
    EXPECT_FALSE(IsMapGenOrdinarySlope(slope, 25));
    EXPECT_FALSE(IsMapGenOrdinarySlope(cliff, cliff.TileSet));
    Ground(80, 80, 31, 0, 3);
    auto& c = *map->GetCellAt(80, 80);
    auto read = [&](bool selected, WORD overlay = 0xFFFF) {
        return MapGenSelection::Entry::Read(c, overlay, selected, false, true, false, true);
    };
    EXPECT_TRUE(read(true).Changes({0, 0, 4}).ground);
    EXPECT_TRUE(read(true).Changes({32, 0, 2}).ground);
    EXPECT_FALSE(read(false).Accepts({0, 0, 4}));
    EXPECT_FALSE(read(true, 24).Accepts({0, 0, 4}));
    c.Waypoint = 1;
    EXPECT_FALSE(read(true).Editable());
}
