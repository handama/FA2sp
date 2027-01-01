#pragma once

#include <FA2PP.h>
#include <CINI.h>
#include <CMapData.h>
#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Parameters collected by the "Map Generator" tab of the terrain generator.
struct MapGenRequest
{
    std::set<MapCoord> selected;
    unsigned    seed = 0;
    bool        wholeMap = false;     // ignore the selection, regenerate everything
    bool        withTech = true;
    int         terrainWave = 50;
    int         oreAmount = 50;       // 0..100 slider
    int         vegetation = 60;      // 0..100 slider

    int         waterAmount = 50;     // 0..100 slider
    int         cliffDensity = 50;    // 0..100 slider
    int         connectivity = 100;
    int         slopeDensity = 50;
    int         roadDensity = 70;
    int         highwayDensity = 0;
    int         surfaceDensity = 50;
    int         wetness = 50;
};

inline std::string NewGeneratorArguments(const MapGenRequest& r, int width, int height)
{
    std::string args = "--width " + std::to_string(width) + " --height " + std::to_string(height)
        + " --user-seed " + std::to_string(r.seed) + " --players 0 --tech " + (r.withTech ? "1" : "0");
    auto add = [&](const char* name, int value) {
        args += std::string(" --") + name + " " + std::to_string(std::clamp(value, 0, 100));
    };
    add("ore", r.oreAmount);
    add("slopes", r.slopeDensity);
    add("vegetation", r.vegetation);
    add("roads", r.roadDensity);
    add("water", r.waterAmount);
    add("highways", r.highwayDensity);
    add("cliffs", r.cliffDensity);
    add("connectivity", r.connectivity);
    add("surface-density", r.surfaceDensity);
    add("wetness", r.wetness);
    add("terrain-wave", r.terrainWave);
    if (!r.wholeMap)
        args += " --complete selection.tsv";
    return args;
}

inline std::wstring NewGeneratorCommand(const std::string& args)
{
    // CreateProcessW receives the absolute executable path separately.
    return L"NewGeneratorCli.exe " + std::wstring(args.begin(), args.end())
        + L" --ini temperatmd.ini --tiles . --out result.yrm";
}

// Why Run() refused or failed - the caller turns this into a translated string.
enum class MapGenError
{
    None = 0,
    NoMap,          // no document loaded
    Theater,        // theater is not Temperate
    NoTileData,     // CMapDataExt::TileData is empty
    RegionTooLarge, // generation extent exceeds the editor map limit
    GenFailed,      // initialization or final terrain audit rejected the request
    PatchRejected,  // the proposed write conflicts with the editor map
    PatchFailed,    // applying a validated patch failed and was rolled back
    PlayerStartBlocked, // a multiplayer start lies on the curve
    DifferentCurve, // a range must stay on one connected curve
};

struct MapGenSelection;

struct MapGenCurve
{
    std::set<MapCoord> cells;
    std::string family;
    bool closed = false;
    int length = 0;
    std::string reference;
    // Keep the last displayed map separate from the CLI's original guide.
    std::shared_ptr<const MapGenSelection> snapshot;
    std::vector<MapCoord> rangePoints;
    unsigned long long historySession = 0;
};

// Runs the random map generator and writes the result straight into CMapData.
class CMapGenBridge
{
public:
    static bool RestoreCurve(const class HistoryRecord* record, bool redo, MapGenCurve& curve);
    static void PrepareCurveIndex();
    static void ReleaseCurveIndex();
    static MapGenError TraceCurve(MapCoord click, MapGenCurve& curve, std::string* failureDetail = nullptr);
    static MapGenError BeginCurveRange(MapCoord click, MapGenCurve& curve, std::string* failureDetail = nullptr);
    static MapGenError FinishCurveRange(MapCoord click, MapGenCurve& curve, std::string* failureDetail = nullptr);
    static MapGenError RedrawCurve(MapGenCurve& curve, int wave, unsigned seed, std::string* failureDetail = nullptr);

    // Complete the selection or rectangle in place, or rebuild the whole map.
    static MapGenError Run(const MapGenRequest& req,
                           int ax1, int ay1, int ax2, int ay2,
                           std::string* failureDetail = nullptr);
};
