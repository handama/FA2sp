#include "TestCommon.h"
#include <MapGen/NewGeneratorResult.h>

TEST(MapGenControlsTest, DefaultRequestUsesEditorSettings)
{
    const MapGenRequest r;
    EXPECT_EQ(NewGeneratorArguments(r, 80, 120),
        "--width 80 --height 120 --user-seed 0 --players 0 --tech 1"
        " --ore 50 --slopes 50 --vegetation 60 --roads 70 --water 50 --highways 0"
        " --cliffs 50 --connectivity 100 --surface-density 50 --wetness 50 --terrain-wave 50"
        " --complete selection.tsv");
}

TEST(MapGenControlsTest, ClampsEverySliderWithoutChangingTheSeed)
{
    MapGenRequest r;
    r.seed = 12345;
    r.oreAmount = r.vegetation = r.waterAmount = r.cliffDensity = r.surfaceDensity = r.terrainWave = -1;
    r.slopeDensity = r.roadDensity = r.highwayDensity = r.connectivity = r.wetness = 101;
    EXPECT_EQ(NewGeneratorArguments(r, 80, 120),
        "--width 80 --height 120 --user-seed 12345 --players 0 --tech 1"
        " --ore 0 --slopes 100 --vegetation 0 --roads 100 --water 0 --highways 100"
        " --cliffs 0 --connectivity 100 --surface-density 0 --wetness 100 --terrain-wave 0"
        " --complete selection.tsv");
}

TEST(MapGenControlsTest, NewGeneratorArguments)
{
    MapGenRequest r;
    r.seed = 0xFFFFFFFFu;
    r.withTech = false;
    r.oreAmount = 50;
    r.slopeDensity = 83;
    r.vegetation = 37;
    r.roadDensity = 100;
    r.waterAmount = 52;
    r.highwayDensity = 0;
    r.cliffDensity = 91;
    r.connectivity = 92;
    r.surfaceDensity = 90;
    r.wetness = 3;
    r.terrainWave = 98;
    EXPECT_EQ(NewGeneratorCommand("--width 67 --height 65"),
        L"NewGeneratorCli.exe --width 67 --height 65 --ini temperatmd.ini --tiles . --out result.yrm");
    const std::string args =
        "--width 140 --height 120 --user-seed 4294967295 --players 0 --tech 0"
        " --ore 50 --slopes 83 --vegetation 37 --roads 100 --water 52 --highways 0"
        " --cliffs 91 --connectivity 92 --surface-density 90 --wetness 3 --terrain-wave 98";
    EXPECT_EQ(NewGeneratorArguments(r, 140, 120), args + " --complete selection.tsv");
    r.wholeMap = true;
    EXPECT_EQ(NewGeneratorArguments(r, 140, 120), args);
}

TEST(MapGenImportTest, ReadsAsymmetricCoordinatesAndBridgeHut)
{
    const IsoMapPack5Entry entry{12, 31, 145, 2, 4, 0};
    std::string types(512 * 512, '\xFF'), frames(types.size(), 0);
    types[12 + 512 * 31] = 102;
    frames[12 + 512 * 31] = 9;
    std::stringstream file;
    file << "[IsoMapPack5]\n1=" << base64::encode(lzo::compress(&entry, sizeof(entry)))
         << "\n[OverlayPack]\n1=" << base64::encode(lcw::compress(types.data(), types.size()))
         << "\n[OverlayDataPack]\n1=" << base64::encode(lcw::compress(frames.data(), frames.size()))
         << "\n[Terrain]\n34013=TREE01\n[Structures]\n0=Neutral,CABHUT,256,14,35,0,None\n";
    const auto map = NewGeneratorImport::ReadResult(file, 80);
    const auto& cell = map.cells[12 + 80 * 31];
    EXPECT_EQ(cell.tile, 145);
    EXPECT_EQ(cell.sub, 2);
    EXPECT_EQ(cell.level, 4);
    EXPECT_EQ(cell.overlay, 102);
    EXPECT_EQ(cell.overlayData, 9);
    EXPECT_EQ(map.cells[31 + 80 * 12].tile, -1);
    ASSERT_EQ(map.trees.size(), 1u);
    EXPECT_EQ(map.trees[0].coords.X, 13);
    EXPECT_EQ(map.trees[0].coords.Y, 34);
    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_EQ(map.structures[0].type, "CABHUT");
    EXPECT_EQ(map.structures[0].coords.X, 14);
    EXPECT_EQ(map.structures[0].coords.Y, 35);
}

TEST(MapGenImportTest, RejectsMissingResultAndOutOfRangeObjects)
{
    std::istringstream missing;
    missing.setstate(std::ios::failbit);
    EXPECT_THROW(NewGeneratorImport::ReadResult(missing, 80), std::runtime_error);
    std::istringstream invalid("[Terrain]\n80013=TREE01\n");
    EXPECT_THROW(NewGeneratorImport::ReadResult(invalid, 80), std::runtime_error);
}

TEST(MapGenImportTest, RequiresImageDataAndAValidSubIndexForNativeFrames)
{
    unsigned char image = 1;
    CTileBlockClass block{};
    CTileTypeClass tile{};
    tile.Width = tile.Height = 1;
    tile.TileBlockDatas = &block;
    tile.TileBlockCount = 1;
    block.HasValidImage = TRUE;
    block.ImageData = nullptr;
    EXPECT_EQ(MapGenTileFrame(tile, 0), nullptr);
    block.HasValidImage = FALSE;
    block.ImageData = &image;
    EXPECT_EQ(MapGenTileFrame(tile, 0), &block);
    EXPECT_EQ(MapGenTileFrame(tile, -1), nullptr);
    EXPECT_EQ(MapGenTileFrame(tile, 1), nullptr);
}

TEST(MapGenSelection, MatchesNativeDiamondForWideTallAndSquareMaps)
{
    for (auto [width, height] : {std::pair{1, 1}, {4, 11}, {11, 4}, {65, 65}, {73, 121}})
    {
        MapGenSelection snapshot(width, height);
        int count = 0;
        snapshot.ForEach([&](int x, int y) {
            EXPECT_GT(x + y, width);
            EXPECT_LE(x + y, width + 2 * height);
            EXPECT_LT(std::abs(x - y), width);
            snapshot.Occupy(x, y);
            EXPECT_TRUE(snapshot.At(x, y).occupied);
            ++count;
        });
        EXPECT_EQ(count, (2 * width - 1) * height);
    }
}
