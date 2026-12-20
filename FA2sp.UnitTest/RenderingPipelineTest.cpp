#include "TestCommon.h"
#include <CIsoView.h>
#include "Helpers/Helper.h"
#include "Ext/CIsoView/OrderedQuadPass.h"
#include "Ext/CIsoView/RenderPreparation.h"
#include "Ext/CMapData/IndexedCellStore.h"
#include "Ext/CIsoView/SoftwareShadow.h"
#include "Miscs/SHPFrame.h"
#include "Miscs/CopyPaste.h"
#include "Ext/CLoading/BuildingAnimationData.h"
#include "Ext/CMapData/Body.h"

#include <array>
#include <limits>
#include <vector>

TEST(BuildingAnimationTest, KeepsNormalDamageAndShadowFramesSeparate)
{
    using namespace BuildingAnimation;
    // Two loops in one SHP, e.g. GAPOWR_A and GAPOWR_AD.
    const auto normal = Resolve(16, false, 0, 0, 0, 8);
    const auto damaged = Resolve(16, false, 8, 0, 8, 16);
    const auto shadowed = Resolve(32, true, 8, 0, 8, 90);
    EXPECT_EQ(normal.First, 0);
    EXPECT_EQ(damaged.First, 8);
    EXPECT_EQ(shadowed.First, 8);
    ASSERT_EQ(normal.Count, 8);
    ASSERT_EQ(damaged.Count, 8);
    ASSERT_EQ(shadowed.Count, 8);
    for (int step = 0; step < 8; ++step)
    {
        const auto phase = static_cast<uint16_t>(step * 8192);
        const auto i = FrameIndex(phase, normal.Count);
        EXPECT_EQ(i, step);
        EXPECT_EQ(i, FrameIndex(phase, damaged.Count));
        EXPECT_EQ(i, FrameIndex(phase, shadowed.Count));
        EXPECT_LT(16 + shadowed.First + i, 32);
    }
}

TEST(BuildingAnimationTest, HandlesMissingReversedAndInvalidArtRanges)
{
    using namespace BuildingAnimation;
    const auto defaults = Resolve(28, true, 3, 0, -1, 0);
    EXPECT_EQ(defaults.First, 3);
    EXPECT_EQ(defaults.Count, 11);
    EXPECT_EQ(Resolve(28, false, 3, 9, -1, 0).Count, 6);
    const auto reversed = Resolve(18, false, 0, 0, 16, 7);
    EXPECT_EQ(reversed.First, 7);
    EXPECT_EQ(reversed.Count, 9);
    for (int frames : {-1, 0, 1, 2, 3})
        EXPECT_LE(Resolve(frames, true, 0, 0, 0, 4).Count, 1);
    EXPECT_EQ(Resolve(16, true, 0, 0, 9, 18).Count, 0);
    EXPECT_EQ(Resolve(16, true, 0, 0, 3, 3).Count, 0);
    EXPECT_EQ(FrameIndex(123, 0), 0);
    EXPECT_EQ(FrameIndex(123, 1), 0);
}

TEST(BuildingAnimationTest, EveryUsableFrameGetsAnEvenShareOfInstancePhases)
{
    using namespace BuildingAnimation;
    for (const int count : { 1, 2, 3, 7, 8, 12, 255, 1024, 32767 })
    {
        std::vector<int> hits(count);
        for (unsigned phase = 0; phase <= UINT16_MAX; ++phase)
        {
            const int index = FrameIndex(static_cast<uint16_t>(phase), count);
            ASSERT_GE(index, 0);
            ASSERT_LT(index, count);
            ++hits[index];
        }
        const auto [least, most] = std::minmax_element(hits.begin(), hits.end());
        EXPECT_GT(*least, 0);
        EXPECT_LE(*most - *least, 1);
        EXPECT_EQ(FrameIndex(0, count), 0);
        EXPECT_EQ(FrameIndex(UINT16_MAX, count), count - 1);
    }
}

TEST(BuildingAnimationTest, InstancePhaseScalesEachLayerAndKeepsSpritesAndShadowsTogether)
{
    using namespace BuildingAnimation;
    State state;
    for (int count : { 1, 8, 12 })
        state.Layers.emplace_back().Frames.resize(count);
    constexpr uint16_t phase = 0xc000; // three quarters of the loop
    auto visit = [&](int component) {
        std::vector<const Frame*> frames;
        state.Visit(ComponentPhase(phase, component), 0,
            [&](const Frame& frame, int) { frames.push_back(&frame); });
        return frames;
    };

    const auto base = visit(0);
    ASSERT_EQ(base.size(), 3u);
    EXPECT_EQ(base[0], &state.Layers[0].Frames[0]);
    EXPECT_EQ(base[1], &state.Layers[1].Frames[6]);
    EXPECT_EQ(base[2], &state.Layers[2].Frames[9]);
    for (int component = 0; component <= 3; ++component)
    {
        const auto shadow = visit(component);
        for (int strip = 0; strip < 6; ++strip)
            EXPECT_EQ(visit(component), shadow);
        if (component) EXPECT_NE(shadow, base);
    }
}

TEST(BuildingAnimationTest, AppearanceFollowsTheInstanceAcrossEditsAndUndo)
{
    using namespace MapObjects;
    Pool buildings(Kind::Building);
    // Structure rows store Y before X, unlike the cell array's X + Y * stride.
    const char* first = "Russia,GAPOWR,256,20,10,0";
    const char* second = "Russia,GAPOWR,256,22,12,0";
    buildings.Import({ { "0", first }, { "1", second } });
    const auto id = buildings.Find("1")->Id;
    ASSERT_TRUE(buildings.Resolve(id));
    const auto expected = buildings.Resolve(id)->BuildingSeed;
    EXPECT_NE(expected, 0u);
    const auto placement = buildings.Resolve(id)->Placement;
    buildings.Import({ { "1", second }, { "0", first } });
    ASSERT_TRUE(buildings.Resolve(id));
    EXPECT_EQ(buildings.Resolve(id)->BuildingSeed, expected);

    const auto history = buildings.Record();
    auto moved = buildings.Editable(*buildings.Resolve(id));
    moved.X += 4;
    ASSERT_TRUE(buildings.Edit(id, moved));
    EXPECT_NE(buildings.Resolve(id)->Placement, placement);
    EXPECT_EQ(buildings.Resolve(id)->BuildingSeed, expected);

    const auto stacked = buildings.Add(moved, "2");
    ASSERT_TRUE(buildings.Resolve(stacked));
    EXPECT_NE(buildings.Resolve(stacked)->BuildingSeed, buildings.Resolve(id)->BuildingSeed);
    ASSERT_TRUE(buildings.Remove(id));
    const auto replacement = buildings.Add(moved, "1", id.Slot);
    ASSERT_TRUE(buildings.Resolve(replacement));
    EXPECT_EQ(replacement.Slot, id.Slot);
    EXPECT_NE(replacement.Generation, id.Generation);
    EXPECT_NE(buildings.Resolve(replacement)->BuildingSeed, expected);

    buildings.Restore(history);
    ASSERT_TRUE(buildings.Resolve(id));
    EXPECT_EQ(buildings.Resolve(id)->BuildingSeed, expected);
}

TEST(BuildingAnimationTest, PreviewAndCommitShareFramesAndFiresWhileCopiesRollIndependently)
{
    using namespace MapObjects;
    Pool buildings(Kind::Building);
    Data data;
    data.TypeID = "GAPOWR";
    const auto source = buildings.Add(data);
    const auto pending = NewBuildingSeed();
    ASSERT_NE(pending, buildings.Resolve(source)->BuildingSeed);
    for (int x : { 10, 12, 14 })
    {
        data.X = x;
        const auto preview = buildings.Add(data, {}, -1, {}, pending);
        ASSERT_EQ(buildings.Resolve(preview)->BuildingSeed, pending);
        ASSERT_TRUE(buildings.Remove(preview));
    }
    const auto placed = buildings.Add(data, {}, -1, {}, pending);
    const auto seed = buildings.Resolve(placed)->BuildingSeed;
    EXPECT_EQ(BuildingAnimation::Sample(seed), BuildingAnimation::Sample(pending));
    EXPECT_EQ(BuildingAnimation::FireIndex(seed, 0, 0), -1);
    for (unsigned i = 0; i < 8; ++i)
    {
        const auto fire = BuildingAnimation::FireIndex(seed, i, 5);
        EXPECT_GE(fire, 0);
        EXPECT_LT(fire, 5);
        EXPECT_EQ(fire, BuildingAnimation::FireIndex(pending, i, 5));
    }
    EXPECT_NE(buildings.Resolve(buildings.Add(data))->BuildingSeed, seed);
}

TEST(BuildingAnimationTest, PasteKeepsEachRowStableAcrossClippingUntilCommit)
{
    ClipboardBuildingPreview preview;
    const auto first = preview.Seed(7, 100);
    const auto second = preview.Seed(7, 200);
    EXPECT_NE(first, second);
    // Only the second row is in bounds, then both return in reverse draw order.
    EXPECT_EQ(preview.Seed(7, 200), second);
    EXPECT_EQ(preview.Seed(7, 200), second);
    EXPECT_EQ(preview.Seed(7, 100), first);
    preview.Finish();
    const auto next = preview.Seed(7, 100);
    EXPECT_NE(next, first);
    EXPECT_NE(preview.Seed(8, 100), next);
}

TEST(BuildingAnimationTest, SplitsOffsetFramesAlongTheExistingFoundation)
{
    using namespace BuildingAnimation;
    struct Coord { int X, Y; };
    const std::array<Coord, 3> bottom = {{{1, 0}, {1, 1}, {0, 1}}};
    for (int deltaX : {-170, -17, 0, 49, 200})
    {
        std::array<int, 121> strips{};
        Split(static_cast<int>(strips.size()), deltaX, 2, bottom, [&](int part, int left, int right) {
            ASSERT_GE(left, 0);
            ASSERT_LE(right, static_cast<int>(strips.size()));
            for (int x = left; x < right; ++x)
            {
                ASSERT_EQ(strips[x], 0);
                strips[x] = part + 1;
            }
        });
        for (int x = 0; x < static_cast<int>(strips.size()); ++x)
        {
            const int local = x + deltaX - 60;
            EXPECT_EQ(strips[x], local < -30 ? 1 : (local < 30 ? 2 : 3));
        }
    }
}

TEST(BuildingAnimationTest, CroppedLayersKeepOriginalDepthSliceIndices)
{
    using BuildingAnimation::SplitRows;
    for (int fullHeight : {1, 2, 59, 60, 61, 127, 260})
    {
        std::vector<int> full(fullHeight);
        const int center = fullHeight / 2;
        SplitRows(fullHeight, center, [&](int y, int height, int index) {
            ASSERT_GT(height, 0);
            ASSERT_LE(height, 30);
            for (int row = y; row < y + height; ++row)
            {
                const int distance = row - center;
                const int expected = distance >= 0 ? 1 + distance / 30 : (distance + 1) / 30;
                EXPECT_EQ(index, expected);
                full[row] = index;
            }
        });

        for (int top = 0; top < fullHeight; top += 3)
        {
            const int cropHeight = (std::min)(47, fullHeight - top);
            int copied = 0;
            SplitRows(cropHeight, center - top, [&](int y, int height, int index) {
                EXPECT_EQ(y, copied);
                for (int row = y; row < y + height; ++row)
                    EXPECT_EQ(index, full[top + row]);
                copied += height;
            });
            EXPECT_EQ(copied, cropHeight);
        }
    }
}

TEST(OrderedQuadPassTest, PreservesInterleavedTexturesEqualDepthAndFinalState)
{
    struct Quad
    {
        int id, texture, depth;
        float x;
        bool overlap;
    };
    const Quad quads[] = {
        {0, 7, 10, 0, true}, {1, 1, 10, 0, true}, {2, 7, 8, -3, true},
        {3, 1, 7, 0, false}, {4, 7, 10, 0, true}, {5, 3, 9, 1.5f, true},
        {6, 5, 7, 4, true}, {7, 1, 10, 0, false}
    };
    std::vector<const Quad*> commands;
    for (const auto& quad : quads)
        commands.push_back(&quad);

    std::vector<int> applied, drawn;
    OrderedQuadPass::Submit(commands, [](const Quad& q) { return q.overlap; },
        [](const Quad& q, float (&m)[16]) {
            m[0] = m[5] = 1;
            m[12] = q.x;
            m[13] = 0;
            m[14] = float(q.depth);
        },
        [&](const Quad& q, const float (&m)[16]) {
            EXPECT_EQ(m[12], q.x);
            EXPECT_EQ(m[14], float(q.depth));
            applied.push_back(q.id);
        },
        [&] { drawn.push_back(applied.back()); });

    EXPECT_EQ(drawn, (std::vector<int>{0, 1, 4, 5}));
    EXPECT_EQ(applied, (std::vector<int>{0, 1, 4, 5, 6}));
}

TEST(OrderedQuadPassTest, ReusesSlotsWithoutMovingDrawsAcrossStencilChanges)
{
    using namespace OrderedQuadPass;
    std::vector<TextureBatch> batches;
    EXPECT_EQ(AppendTexture(batches, 1, 7), 0u);
    EXPECT_EQ(AppendTexture(batches, 1, 3), 1u);
    EXPECT_EQ(AppendTexture(batches, 1, 7), 0u);
    EXPECT_EQ(AppendTexture(batches, 129, 7), 0u);
    EXPECT_EQ(AppendTexture(batches, 1, 3), 0u);
    ASSERT_EQ(batches.size(), 3u);
    EXPECT_EQ(batches[0].count, 3u);
    EXPECT_EQ(batches[0].textureCount, 2u);
    EXPECT_EQ(batches[1].ref, 129);
    EXPECT_EQ(batches[2].textures[0], 3u);
}

TEST(OrderedQuadPassTest, FullBatchAcceptsRepeatsAndSplitsBeforeFirstNewTexture)
{
    using namespace OrderedQuadPass;
    std::vector<TextureBatch> batches;
    for (unsigned slot = 0; slot < TextureBatch::Capacity; ++slot)
        ASSERT_EQ(AppendTexture(batches, 5, slot + 10), slot);
    EXPECT_EQ(AppendTexture(batches, 5, 12), 2u);
    EXPECT_EQ(AppendTexture(batches, 5, 90), 0u);
    EXPECT_EQ(AppendTexture(batches, 5, 12), 1u);
    ASSERT_EQ(batches.size(), 2u);
    EXPECT_EQ(batches[0].count, TextureBatch::Capacity + 1);
    EXPECT_EQ(batches[1].count, 2u);
    EXPECT_EQ(batches[1].textures[0], 90u);
    EXPECT_EQ(batches[1].textures[1], 12u);
}

TEST(OrderedQuadPassTest, CullsOnlyStrictlyOutsideTheViewport)
{
    using OrderedQuadPass::IsQuadOutsideClip;
    EXPECT_FALSE(IsQuadOutsideClip(-1.5f, 0, 1, 1));
    EXPECT_FALSE(IsQuadOutsideClip(0, 1.5000005f, 1, -1));
    EXPECT_TRUE(IsQuadOutsideClip(-1.51f, 0, -1, 1));
    EXPECT_TRUE(IsQuadOutsideClip(0, 1.51f, 1, 1));
    EXPECT_FALSE(IsQuadOutsideClip(std::numeric_limits<float>::infinity(), 2, 1, 1));
}

TEST(SHPFrameTest, RowCopiesMatchPerPixelClippingAndClearPadding)
{
    for (int w : {1, 4, 7})
    for (int h : {1, 3, 6})
    for (int x = -w; x <= 4; ++x)
    for (int y = -h; y <= 3; ++y)
    {
        std::vector<unsigned char> src(w * h);
        for (int i = 0; i < w * h; ++i)
            src[i] = static_cast<unsigned char>(i % 7);
        std::array<unsigned char, 12> dst;
        dst.fill(0xff);
        SHPFrame::CopyToCanvas(dst.data(), 4, 3, src.data(), x, y, w, h);
        for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 4; ++i)
        {
            const bool inside = i >= x && i < x + w && j >= y && j < y + h;
            const int expected = inside ? src[(j - y) * w + i - x] : 0;
            ASSERT_EQ(dst[j * 4 + i], expected);
        }
    }
}

TEST(SHPFrameTest, ReusesPaletteAcrossFramesAndSkipsInvalidDimensions)
{
    std::array<int, 256> table{};
    for (int i = 1; i < 256; ++i)
        table[i] = 256 - i;
    for (int frame = 0; frame < 16; ++frame)
    {
        std::array<unsigned char, 256> pixels;
        for (int i = 0; i < 256; ++i)
            pixels[i] = static_cast<unsigned char>(frame + i);
        auto original = pixels;
        SHPFrame::RemapIndices(pixels.data(), -1, 16, table);
        SHPFrame::RemapIndices(pixels.data(), 16, -1, table);
        SHPFrame::RemapIndices(pixels.data(), 16, 16, {});
        SHPFrame::RemapIndices(nullptr, 16, 16, table);
        ASSERT_EQ(pixels, original);
        SHPFrame::RemapIndices(pixels.data(), 16, 16, table);
        for (int i = 0; i < 256; ++i)
            ASSERT_EQ(pixels[i], table[original[i]]);
    }
}

TEST(SHPFrameTest, RowBoundsMatchLegacyPixelScanIncludingEmptyAndSingleColumn)
{
    struct Row { short First, Last; };
    struct Image
    {
        Row pPixelValidRanges[3];
        short ValidX, ValidY, ValidWidth, ValidHeight;
    };
    for (int w = 1; w <= 4; ++w)
    for (int mask = 0; mask < (1 << (w * 3)); ++mask)
    {
        Image image{};
        unsigned char data[12]{};
        int left = w - 1, top = 2, right = 0, bottom = 0;
        for (int y = 0; y < 3; ++y)
        {
            auto& row = image.pPixelValidRanges[y];
            row.First = static_cast<short>(w - 1);
            for (int x = 0; x < w; ++x)
            {
                if (!(mask & (1 << (y * w + x))))
                    continue;
                data[y * w + x] = 1;
                row.First = (std::min)(row.First, static_cast<short>(x));
                row.Last = static_cast<short>(x);
                left = (std::min)(left, x);
                right = (std::max)(right, x);
                top = (std::min)(top, y);
                bottom = y;
            }
        }
        ASSERT_EQ(SHPFrame::UpdateBounds(image, data, w, 3), mask != 0);
        ASSERT_EQ(image.ValidX, left);
        ASSERT_EQ(image.ValidY, top);
        ASSERT_EQ(image.ValidWidth, right - left + 1);
        ASSERT_EQ(image.ValidHeight, bottom - top + 1);
    }
}

TEST(SHPFrameTest, ZeroDimensionsNeedNoRowStorage)
{
    struct Row { short First, Last; };
    struct Image
    {
        Row* pPixelValidRanges = nullptr;
        short ValidX, ValidY, ValidWidth, ValidHeight;
    } image{};

    EXPECT_FALSE(SHPFrame::UpdateBounds(image, nullptr, 0, 3));
    EXPECT_EQ(image.ValidX, -1);
    EXPECT_EQ(image.ValidY, 2);
    EXPECT_FALSE(SHPFrame::UpdateBounds(image, nullptr, 3, 0));
    EXPECT_EQ(image.ValidX, 2);
    EXPECT_EQ(image.ValidY, -1);
}

TEST(OrderedQuadPassTest, InstanceRunsNeverCrossAStencilOrTextureChange)
{
    struct Quad
    {
        int texRes, pCustomDSState;
        struct { int stencilRef; } params;
        int depth;
    };
    const Quad quads[] = {
        {1, 2, {0}, 12}, {1, 2, {0}, 12}, {1, 2, {0}, 8}, {1, 2, {1}, 8},
        {1, 3, {1}, 8}, {2, 3, {1}, 8}, {1, 3, {1}, 8}, {1, 3, {1}, 9}
    };
    std::vector<const Quad*> sequence;
    for (const auto& q : quads)
        sequence.push_back(&q);
    const std::span<const Quad* const> commands(sequence);
    std::vector<size_t> ends;
    for (size_t i = 0; i < commands.size();)
    {
        i = OrderedQuadPass::StencilBatchEnd(commands, i);
        ends.push_back(i);
    }
    EXPECT_EQ(ends, (std::vector<size_t>{3, 4, 5, 6, 8}));
    EXPECT_EQ(OrderedQuadPass::StencilBatchEnd(commands.first(2), 0), 2u);
}

TEST(SoftwareShadowTest, RepeatedLayersShareCoverageAndLastWriterSetsHeight)
{
    using namespace SoftwareShadow;
    unsigned char mask[3]{}, heights[3]{};
    const unsigned char first[] = {1, 1, 0}, second[] = {2, 0, 0};
    MarkRow(first, 3, Layer::Terrain, mask, heights, 5);
    MarkRow(second, 3, Layer::Overlay, mask, heights, 2);
    MarkRow(first, 3, Layer::Terrain, mask, heights, 1);
    EXPECT_EQ(Attenuation[mask[0]], 63);
    EXPECT_EQ(Attenuation[mask[1]], 127);
    EXPECT_EQ(Attenuation[mask[2]], 256);
    EXPECT_EQ(heights[0], 1);
    EXPECT_EQ(heights[1], 1);
    EXPECT_EQ(heights[2], 0);
}

TEST(SoftwareShadowTest, PackedRowsMatchThreeMasksIncludingDepthCutoffAndTail)
{
    using namespace SoftwareShadow;
    for (bool precise : {false, true})
    for (int width = 1; width <= 65; ++width)
    {
        std::array<unsigned char, 65> masks{}, heights{};
        std::array<CellHeight, 65> cells{};
        std::array<unsigned char, 65 * 4> surface{};
        surface.fill(211);
        auto expected = surface;
        for (int x = 0; x < width; ++x)
        {
            masks[x] = static_cast<unsigned char>(x % 8);
            heights[x] = static_cast<unsigned char>(x % 5);
            cells[x] = 30 * heights[x] + 29 + x % 3;
            if (precise && cells[x] > 30 * heights[x] + 30)
                continue;
            int factor = 256;
            for (int bit : {1, 2, 4})
                if (masks[x] & bit)
                    factor = factor * 127 / 255;
            for (int c = 0; c < 3; ++c)
                expected[x * 4 + c] = static_cast<unsigned char>(211 * factor / 256);
        }
        DrawRow(surface.data(), masks.data(), width, precise ? heights.data() : nullptr,
            precise ? cells.data() : nullptr);
        ASSERT_EQ(surface, expected);
    }
}

TEST(RenderPreparationTest, IndexedCellsSurviveRehashAndForgetErasedRecords)
{
    struct Record
    {
        int value = 0;
        bool IsEmpty() const { return value == 0; }
    };
    IndexedCellStore<Record> cells;
    cells.Reset(128);
    auto* first = &cells.Get(0);
    first->value = 7;
    for (int i = 1; i < 3000; ++i)
        cells.Get(i).value = i;
    cells.Get(-1).value = 2;
    EXPECT_EQ(first, cells.Find(0));
    EXPECT_EQ(first->value, 7);
    cells.ClearFields([](auto& record) { if (record.value % 2 == 0) record.value = 0; });
    EXPECT_EQ(nullptr, cells.Find(-1));
    EXPECT_EQ(nullptr, cells.Find(42));
    EXPECT_EQ(nullptr, cells.Find(128));
    EXPECT_EQ(&cells.Get(129), cells.Find(129));
    cells.Get(43).value = 0;
    cells.PruneIfEmpty(43);
    EXPECT_EQ(nullptr, cells.Find(43));
    cells.Get(43).value = 3;
    EXPECT_EQ(3, cells.Find(43)->value);
    cells.Reset(1);
    EXPECT_TRUE(cells.Entries().empty());
    EXPECT_EQ(nullptr, cells.Find(0));
    EXPECT_EQ(nullptr, cells.Find(43));
}

TEST(RenderPreparationTest, PasteStripsReachNewCellsInTheFirstFrame)
{
    struct Cold { std::vector<int> parts; };
    struct Visible { int pos; Cold* pCold; };
    Cold empty;
    IndexedCellStore<Cold> cells;
    cells.Reset(16);
    Visible visible[] = {{3, &empty}, {5, &cells.Get(5)}, {8, &empty}};
    int allocations = 0;
    auto target = [&](int index) {
        return RenderPreparation::ResolvePartCell(visible, index, empty, [&](int pos) -> Cold& {
            ++allocations;
            return cells.Get(pos);
        });
    };

    // An offscreen strip must not alias the first visible cell.
    EXPECT_EQ(target(-1), nullptr);
    EXPECT_EQ(cells.Find(3), nullptr);
    ASSERT_NE(target(0), nullptr);
    target(0)->parts.push_back(1);
    target(0)->parts.push_back(2);
    target(1)->parts.push_back(3);
    EXPECT_EQ(allocations, 1);
    EXPECT_EQ(visible[0].pCold, cells.Find(3));
    EXPECT_EQ(visible[0].pCold->parts, (std::vector<int>{1, 2}));
    EXPECT_EQ(visible[1].pCold->parts, (std::vector<int>{3}));
    EXPECT_EQ(visible[2].pCold, &empty);
    EXPECT_TRUE(empty.parts.empty());
}

TEST(RenderPreparationTest, RepeatedTileBlocksKeepTheirOwnDataAcrossCollisions)
{
    std::array<int, 2049> blocks{};
    std::unordered_map<int*, int> data;
    RenderPreparation::FrameTileBlocks cache(data);
    for (int i = 0; i < static_cast<int>(blocks.size()); ++i)
        cache.Get(&blocks[i]) = i;
    for (int i = 0; i < static_cast<int>(blocks.size()); ++i)
        ASSERT_EQ(i, cache.Get(&blocks[i]));
    data[&blocks[0]] = 42;
    EXPECT_EQ(42, cache.Get(&blocks[0]));
}

TEST(RenderPreparationTest, PreservesSingleStepPropagationAndSideHeightThreshold)
{
    struct Cell { unsigned char Height = 0; struct { bool RedrawTerrain = false; } Flag; };
    struct Map
    {
        Cell cells[5][5];
        bool IsCoordInMap(int x, int y) { return x >= 0 && x < 5 && y >= 0 && y < 5; }
        Cell* GetCellAt(int x, int y) { return &cells[x][y]; }
    } map;
    using RenderPreparation::NeedsTerrainRedraw;
    map.cells[2][2].Flag.RedrawTerrain = true;
    EXPECT_TRUE(NeedsTerrainRedraw(map, 3, 3, 1, 1));
    map.cells[2][2].Height = 2;
    map.cells[2][3].Flag.RedrawTerrain = true;
    EXPECT_FALSE(NeedsTerrainRedraw(map, 3, 3, 1, 1));
    EXPECT_TRUE(NeedsTerrainRedraw(map, 3, 3, 2, 2));
    EXPECT_FALSE(NeedsTerrainRedraw(map, 3, 3, 12, 2));
    EXPECT_FALSE(NeedsTerrainRedraw(map, 0, 0, 3, 4));
}

TEST(RenderPreparationTest, ChecksRectangularAndCustomFootprintsInMapAxes)
{
    struct Cell { int Aircraft = -1, Unit = -1, Infantry[3] = {-1, -1, -1}; };
    struct Map
    {
        Cell cells[4][4];
        Cell* TryGetCellAt(int x, int y) { return &cells[x][y]; }
    } map;
    struct Offset { int X, Y; };
    struct Foundation
    {
        int Width = 3, Height = 1;
        std::vector<Offset>* Foundations = nullptr;
        bool IsCustomFoundation() const { return Foundations != nullptr; }
    } foundation;
    using RenderPreparation::HasOccupants;
    map.cells[1][3].Infantry[2] = 7;
    EXPECT_TRUE(HasOccupants(map, foundation, 1, 1));
    std::vector<Offset> offsets{{0, 2}, {1, 1}};
    foundation.Foundations = &offsets;
    EXPECT_FALSE(HasOccupants(map, foundation, 1, 1));
    map.cells[3][1].Aircraft = 0;
    EXPECT_TRUE(HasOccupants(map, foundation, 1, 1));
}

TEST(RenderPreparationTest, RockOverlayMatchesRowMajorScanOfPaddedViewport)
{
    struct Bounds { int minSum, maxSum, minDifference, maxDifference; };
    for (const Bounds bounds : {Bounds{-30, 40, -22, 18}, {6, 17, -1, 7},
        {0, 1, -3, 4}, {16, 34, -22, -3}, {44, 55, 22, 32}})
    {
        constexpr int stride = 17, count = stride * 17 - 4;
        std::vector<int> expected, actual;
        for (int i = 0; i < count; ++i)
        {
            const int x = i % stride, y = i / stride;
            if (x + y > bounds.minSum && x + y < bounds.maxSum &&
                x - y > bounds.minDifference && x - y < bounds.maxDifference)
                expected.push_back(i);
        }
        RenderPreparation::ForEachVisibleIndex(stride, count, bounds, [&](int i, int x, int y) {
            EXPECT_EQ(i, y * stride + x);
            actual.push_back(i);
        });
        EXPECT_EQ(expected, actual);
    }
}

TEST(RenderPreparationTest, VisibleCellsMatchNativeFlatAndHeightProjection)
{
    constexpr int stride = 17;
    auto& map = CMapData::Instance();
    std::array<CellData, stride * stride> cells{};
    TempValueHolder width(map.MapWidthPlusHeight, stride);
    TempValueHolder data(map.CellDatas, cells.data());
    TempValueHolder count(map.CellDataCount, stride * stride);
    for (bool flat : {false, true})
    for (bool skip : {false, true})
    {
        const RenderPreparation::CellProjection projection{stride, 215, -72, flat, skip};
        for (int y = 0; y < stride; ++y)
        for (int x = 0; x < stride; ++x)
        {
            auto& cell = *map.GetCellAt(x, y);
            cell.Height = static_cast<unsigned char>(x + stride * y);
            int px = x, py = y;
            if (!skip)
            {
                if (flat) CIsoView::MapCoord2ScreenCoord_Flat(px, py);
                else CIsoView::MapCoord2ScreenCoord_Height(px, py);
            }
            const auto actual = projection.Project(x, y, cell.Height);
            ASSERT_EQ(actual.X, px - projection.OffsetX);
            ASSERT_EQ(actual.Y, py - projection.OffsetY);
        }
    }
}

TEST(RenderPreparationTest, OverlappingFoundationsShareOneCellOnlyForThisFrame)
{
    int left = 1, right = 2, middle = 3;
    RenderPreparation::BuildingGroup<int> a, b, c, d;
    EXPECT_EQ(a.DrawCell(), nullptr);
    a.Join(b, left);
    c.Join(d, right);
    EXPECT_EQ(b.DrawCell(), &left);
    EXPECT_EQ(d.DrawCell(), &right);
    b.Join(c, middle);
    d.Join(b, middle);
    EXPECT_EQ(a.DrawCell(), b.DrawCell());
    EXPECT_EQ(b.DrawCell(), c.DrawCell());
    EXPECT_EQ(c.DrawCell(), d.DrawCell());
    a = b = c = d = {};
    EXPECT_EQ(b.DrawCell(), nullptr);
    EXPECT_EQ(d.DrawCell(), nullptr);
}
