#include "TestCommon.h"

#include <Ext/CMapData/Body.h>
#include <MapGen/CMapGenPatch.h>

#include <array>
#include <memory>
#include <stdexcept>

namespace
{
    using MapGenConnections::Cell;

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

TEST(MapGenSelectionDatum, AlignsConsistentFlatEdgesWithinEditorRange)
{
    MapGenConnections::Snapshot scene;
    scene.cells[{0, 0}] = {0, 0, 4};
    scene.cells[{1, 0}] = {0, 0, 12};
    scene.cells[{-1, 0}] = {0, 0, 0, 0, true};
    scene.cells[{0, -1}] = {0, 0, 0, 0, true};
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), -4);

    scene.cells.at({1, 0}).level = 2;
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 0);

    scene.cells.at({-1, 0}).level = 8;
    scene.cells.at({0, -1}).level = 8;
    scene.cells.at({1, 0}).level = 12;
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 0);
    scene.cells.at({1, 0}).level = 8;
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 4);
}

TEST(MapGenSelectionDatum, LeavesMixedOrStructuralSeamsForPreflight)
{
    MapGenConnections::Snapshot scene;
    scene.cells[{0, 0}] = {0, 0, 4};
    scene.cells[{-1, 0}] = {0, 0, 0, 0, true};
    scene.cells[{0, -1}] = {0, 0, 1, 0, true};
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 0);

    auto& edge = scene.cells.at({0, -1});
    edge.level = 0;
    edge.ramp = 1;
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 0);
    edge.ramp = 0;
    edge.tile = 72;
    scene.shapes[edge.tile].kind = MapGenConnections::Kind::Cliff;
    EXPECT_EQ(MapGenSelectionLevelOffset(scene), 0);
}

TEST_F(MapGenPatchTest, OrdinarySelectionCanBeReappliedAndUndone)
{
    const MapGenTarget target{105, 95, 144, 134, 0, 0};
    CINIExt ini;
    ini.WriteString("Terrain", "105095", "TREE01");
    ini.WriteString("Terrain", "104095", "TREE05");
    ini.WriteString("Waypoints", "0", "105095");
    for (int y = target.top; y <= target.bottom; ++y)
        for (int x = target.left; x <= target.right; ++x)
        {
            ASSERT_TRUE(map->IsCoordInMap(x, y));
            Ground(x, y, 0, 0, 0);
            SetOverlay(x, y, 0xFFFF, 0);
        }
    Ground(target.left - 1, target.top, 82, 2, 4);
    SetOverlay(target.left - 1, target.top, 44, 6);

    TerrainRecord terrain;
    terrain.record(view, target.left, target.top, target.right + 1, target.bottom + 1, true);
    INISectionSnapshot objects;
    objects.Record(ini, "Terrain");
    const auto undo = [&] {
        terrain.recover(view);
        objects.RestoreSection(ini, "Terrain");
        objects.RestoreOrder(ini);
    };
    for (const auto* tree : {"TREE02", "TREE03"})
    {
        std::string reason;
        const bool applied = WriteMapGenTransaction([&] {
            RemoveMapGenTerrain(ini, FindMapGenTerrainKeys(ini, target.left, target.top,
                target.right, target.bottom), false);
            for (int y = target.top; y <= target.bottom; ++y)
                for (int x = target.left; x <= target.right; ++x)
                    Ground(x, y, 0, 0, 1);
            SetOverlay(target.right, target.bottom, 0, 9);
            WriteMapGenTerrain(ini, target.right, target.bottom, tree);
        }, undo, reason);
        ASSERT_TRUE(applied);
        EXPECT_FALSE(ini.KeyExists("Terrain", "105095"));
        EXPECT_TRUE(MatchesMapGenTerrain(ini, target.right, target.bottom, tree));
        EXPECT_FALSE(MatchesMapGenTerrain(ini, target.bottom, target.right, tree));
        EXPECT_EQ(map->GetCellAt(target.right, target.bottom)->Height, 1);
        EXPECT_EQ(map->GetCellAt(target.right, target.bottom)->Overlay, 0);
        EXPECT_EQ(map->GetCellAt(target.left - 1, target.top)->TileIndex, 82);
        EXPECT_EQ(map->GetCellAt(target.left - 1, target.top)->OverlayData, 6);
        EXPECT_STREQ(ini.GetString("Terrain", "104095"), "TREE05");
    }
    undo();
    EXPECT_EQ(map->GetCellAt(target.right, target.bottom)->Height, 0);
    EXPECT_EQ(map->GetCellAt(target.right, target.bottom)->Overlay, 0xFF);
    EXPECT_STREQ(ini.GetString("Terrain", "105095"), "TREE01");
    EXPECT_FALSE(ini.KeyExists("Terrain", "144134"));
    EXPECT_STREQ(ini.GetString("Waypoints", "0"), "105095");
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
            RemoveMapGenTerrain(ini, FindMapGenTerrainKeys(ini, x, y, x + 1, y), false);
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
