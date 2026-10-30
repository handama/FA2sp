#pragma once

#include <FA2PP.h>
#include <CINI.h>
#include <cstdlib>
#include <vector>

#include "../../MapGenerator/MapGenerator/MapGen.h"

struct MapGenSeedPair
{
    uint32_t globalSeed;
    uint32_t mapSeed;
};

constexpr MapGenSeedPair DeriveMapGenSeeds(uint32_t seed)
{
    const auto mix = [](uint32_t value) constexpr {
        value ^= value >> 16;
        value *= 0x85EBCA6Bu;
        value ^= value >> 13;
        value *= 0xC2B2AE35u;
        return value ^ (value >> 16);
    };
    return {mix(seed ^ 0x243F6A88u), mix(seed ^ 0xB7E15162u)};
}

// Terrain keys encode editor coordinates, independently of CTerrainData's
// historical Y/X field order. Clear the saved source before rebuilding caches.
inline void ClearMapGenTerrain(CINI& ini, int x1, int y1, int x2, int y2, bool wholeMap)
{
    if (wholeMap) { ini.DeleteSection("Terrain"); return; }
    auto* section = ini.GetSection("Terrain");
    if (!section) return;
    std::vector<ppmfc::CString> keys;
    for (const auto& [key, value] : section->GetEntities())
    {
        char* end = nullptr;
        const long encoded = std::strtol(key.GetString(), &end, 10);
        if (end == key.GetString() || *end || encoded < 0) continue;
        const int x = encoded / 1000, y = encoded % 1000;
        if (x >= x1 && x <= x2 && y >= y1 && y <= y2) keys.push_back(key);
    }
    for (const auto& key : keys) ini.DeleteKey("Terrain", key);
}

// Parameters collected by the "Map Generator" tab of the terrain generator.
struct MapGenRequest
{
    RmLandType  landType = RmLandType::Continent;

    // Internal seeds derived from the UI seed; callers may also supply a legacy pair.
    //   globalSeed  drives RollGlobalOptions: water amount, vegetation, ore
    //               layout, region sizing and the other map-wide knobs.
    //   mapSeed     drives the map's own Randomizer, i.e. the terrain body -
    //               the island skeleton and the mountain ranges.
    // Both are used verbatim, 0 included.
    unsigned    globalSeed = 0;
    unsigned    mapSeed = 0;

    bool        wholeMap = false;     // ignore the selection, regenerate everything
    bool        withTech = true;

    int         oreAmount = 50;       // 0..100 slider
    int         vegetation = 60;      // 0..100 slider

    // [Phase1] two new 0..100 sliders on the Map Generator page.
    //   waterAmount   - water quota knob, only honoured for Inland /
    //                   Mountainous (other land types keep their vanilla
    //                   ocean shape; the dialog greys the slider out).
    //                   0 = no water at all, high = up to 4 rivers + 4 lakes.
    //   cliffDensity  - cliff density: 0 = no cliffs whatsoever (flat +
    //                   hills only), 50 = the 90x90 baseline count, and the
    //                   value also scales the massif count with map area.
    int         waterAmount = 50;     // 0..100 slider
    int         cliffDensity = 50;    // 0..100 slider
    int         connectivity = 100;   // 0 = none; >=50 preserve main-region access
    int         slopeDensity = 50;
    int         roadDensity = 70;    // previous trail density
};

// Why Run() refused or failed - the caller turns this into a translated string.
enum class MapGenError
{
    None = 0,
    NoMap,          // no document loaded
    Theater,        // theater is not Temperate / Snow
    NoTileData,     // CMapDataExt::TileData is empty
    RegionTooSmall, // selection below kMinRegionSide
    RegionTooLarge, // selection would overflow the generator's 512 stride
    GenFailed,      // GenerateMapBody refused the configuration
};

// Runs the random map generator and writes the result straight into CMapData.
//
// The generator reproduces the retail RMG, so it always produces a complete
// diamond map of its own. To paint a sub-region we size that diamond so the
// selection fits strictly inside it, then copy only the selected cells across.
// The two coordinate systems are transposed (see kGenXYTransposed below), which
// is isolated in GenCellAt / GenToFa2.
class CMapGenBridge
{
public:
    // Generate and write into the FA2 rectangle [ax1..ax2] x [ay1..ay2].
    // `wholeMap` in the request makes the rectangle irrelevant.
    static MapGenError Run(const MapGenRequest& req,
                           int ax1, int ay1, int ax2, int ay2);

    // Smallest selection the generator can work with, in cells.
    static constexpr int kMinRegionSide = 40;
};
