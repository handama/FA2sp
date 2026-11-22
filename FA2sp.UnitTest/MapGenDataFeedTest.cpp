#include "TestCommon.h"
#include <MapGen/CMapGenDataFeed.h>
#include <MapGen/CMapGenPatch.h>

TEST(MapGenControlsTest, DensityMappingAndDefaults)
{
    for(const auto pair:{std::pair<int,double>{0,0}, {25,15}, {50,30}, {75,65}, {100,100}})
        EXPECT_DOUBLE_EQ(MapGenControls::Vegetation(pair.first),pair.second);
    EXPECT_DOUBLE_EQ(MapGenControls::Vegetation(26),15.6);
    for(int i=0;i<100;++i)EXPECT_LT(MapGenControls::Vegetation(i),MapGenControls::Vegetation(i+1));
    EXPECT_EQ(MapGenRequest{}.slopeDensity,50);
    EXPECT_EQ(MapGenConfig{}.slopeDensity,50);
    EXPECT_EQ(MapGenRequest{}.roadDensity,70);
    EXPECT_EQ(MapGenConfig{}.roadDensity,70);
    EXPECT_DOUBLE_EQ(MapGenControls::RoadGain(0),0.0);
    EXPECT_DOUBLE_EQ(MapGenControls::RoadGain(70),1.0);
    EXPECT_EQ(MapGenControls::RoadQuota(18,70),18);
    EXPECT_EQ(MapGenControls::RoadQuota(18,0),0);
    EXPECT_DOUBLE_EQ(MapGenControls::SteepFraction(50),0.05);
    EXPECT_DOUBLE_EQ(MapGenControls::SteepFraction(100),0.125);
}

TEST(MapGenControlsTest, BridgeHutsExportWithoutTechnologyBuildings)
{
    const MapStructure hut({80,81},"CABHUT","Neutral",0,MapStructurePurpose::BridgeRepair);
    const MapStructure tech({83,84},"CAOILD","Neutral",0);
    EXPECT_TRUE(hut.ShouldExport(false));
    EXPECT_TRUE(hut.ShouldExport(true));
    EXPECT_FALSE(tech.ShouldExport(false));
    EXPECT_TRUE(tech.ShouldExport(true));
}

TEST(MapGenSeedTest, StableUnsignedSeedVectors)
{
    struct Vector { uint32_t seed, global, map; };
    for (const auto v : {Vector{0u, 327721211u, 2968492035u},
                         Vector{1u, 4153841264u, 192991645u},
                         Vector{0x80000000u, 433047320u, 456459365u},
                         Vector{0xFFFFFFFFu, 3523281722u, 3145470008u}})
    {
        const auto result = DeriveMapGenSeeds(v.seed);
        EXPECT_EQ(result.globalSeed, v.global);
        EXPECT_EQ(result.mapSeed, v.map);
        EXPECT_NE(result.globalSeed, result.mapSeed);
        EXPECT_EQ(DeriveMapGenSeeds(v.seed).mapSeed, result.mapSeed);
    }
}

TEST(MapGenDataFeedTest, EmptyImageIsNotAFrameEvenWhenFlagIsSet)
{
    CTileBlockClass block{};
    block.HasValidImage = TRUE;
    block.ImageData = nullptr;
    const auto attr = CMapGenDataFeed::ConvertTileBlock(block, 3, 4);
    EXPECT_FALSE(attr.hasFrame);
    EXPECT_EQ(attr.cellsInX, 3);
    EXPECT_EQ(attr.cellsInY, 4);
}

TEST(MapGenDataFeedTest, ImagePointerAndGeometryMatchEditorPlacement)
{
    unsigned char image = 1;
    CTileBlockClass block{};
    block.HasValidImage = FALSE;
    block.ImageData = &image;
    block.Height = 3;
    block.RampType = 11;
    const auto attr = CMapGenDataFeed::ConvertTileBlock(block, 3, 4);
    EXPECT_TRUE(attr.hasFrame);
    EXPECT_EQ(attr.heightOffset, 3);
    EXPECT_EQ(attr.rampType, 11);
}

TEST(MapGenTerrainClearTest, AsymmetricSelectionAndRepeatedGeneration)
{
    CINIExt ini;
    ini.WriteString("Terrain", "104086", "TREE01,TIBTRE01");
    ini.WriteString("Terrain", "105087", "TIBTRE02");
    ini.WriteString("Terrain", "86104", "TREE02");
    ini.WriteString("Terrain", "103086", "TREE03");
    const auto remove = FindMapGenTerrainKeys(ini, 104, 85, 106, 88);
    EXPECT_EQ(remove.size(), 2u);
    EXPECT_TRUE(ini.KeyExists("Terrain", "104086"));
    EXPECT_TRUE(ini.KeyExists("Terrain", "105087"));
    RemoveMapGenTerrain(ini, remove, false);
    EXPECT_FALSE(ini.KeyExists("Terrain", "104086"));
    EXPECT_FALSE(ini.KeyExists("Terrain", "105087"));
    EXPECT_TRUE(ini.KeyExists("Terrain", "86104"));
    EXPECT_TRUE(ini.KeyExists("Terrain", "103086"));
    ini.WriteString("Terrain", "104086", "TIBTRE03");
    RemoveMapGenTerrain(ini, FindMapGenTerrainKeys(ini, 104, 85, 106, 88), false);
    EXPECT_FALSE(ini.KeyExists("Terrain", "104086"));
    EXPECT_TRUE(ini.KeyExists("Terrain", "86104"));
    RemoveMapGenTerrain(ini, {}, true);
    EXPECT_EQ(ini.GetSection("Terrain"), nullptr);
}
