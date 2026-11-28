#include "CMapGenBridge.h"
#include "CMapGenPatch.h"

#include <algorithm>
#include <iterator>
#include <string>

#include "../Logger.h"
#include "../Ext/CMapData/Body.h"
#include "CMapGenDataFeed.h"

namespace
{
    // RmLandType, in declaration order; the log prints the value and this name.
    const char* LandTypeName(int land)
    {
        static const char* const names[] =
        {
            "archipelago", "continent", "team-continent", "inland", "mountain"
        };
        return land >= 0 && land < static_cast<int>(std::size(names)) ? names[land] : "?";
    }
}

MapGenError CMapGenBridge::Run(const MapGenRequest& req,
                               int ax1, int ay1, int ax2, int ay2,
                               std::string* failureDetail, std::string* shoreWarning)
{
    if (failureDetail)
        failureDetail->clear();
    if (shoreWarning)
        shoreWarning->clear();
    if (CMapData::Instance->MapNotLoaded)
        return MapGenError::NoMap;

    const int theater = CMapGenDataFeed::CurrentTheaterIndex();
    if (theater < 0)
        return MapGenError::Theater;

    if (CMapDataExt::TileData == nullptr || CMapDataExt::TileDataCount <= 0)
        return MapGenError::NoTileData;

    // ---- selection -> generator extent ------------------------------------
    int dx = 0;
    int dy = 0;
    int mapWidth = 0;    // W'
    int mapHeight = 0;   // H'

    if (req.wholeMap)
    {
        mapWidth = CMapData::Instance->Size.Width;
        mapHeight = CMapData::Instance->Size.Height;
        dx = 0;
        dy = 0;

        // The generator sizes its slot array from the map (see slotStride_),
        // so the only limit is the editor's own w+h < 2048.
        if (mapWidth <= 0 || mapHeight <= 0 || mapWidth + mapHeight > 2048)
            return MapGenError::RegionTooLarge;
    }
    else
    {
        if (ax1 > ax2) std::swap(ax1, ax2);
        if (ay1 > ay2) std::swap(ay1, ay2);

        const int w = ax2 - ax1 + 1;
        const int h = ay2 - ay1 + 1;
        if (w < kMinRegionSide || h < kMinRegionSide)
            return MapGenError::RegionTooSmall;

        // In generator space the rectangle is [ay1..ay2] x [ax1..ax2].
        const int gw = h;
        const int gh = w;

        // Pick the smallest diamond that strictly contains the rectangle:
        //   W' < a+b                 (a = b = k, k = W'/2 + 1)
        //   (a+gw-1)+(b+gh-1) <= W'+2H'
        // and W' >= max(gw, gh) so |x-y| < W' holds everywhere inside it.
        mapWidth = std::max(gw, gh);
        const int k = mapWidth / 2 + 1;
        mapHeight = (2 * k + gw + gh - 1 - mapWidth) / 2;
        if (mapHeight < 1)
            mapHeight = 1;

        // Editor limit: w + h stays below 2048, matching MapSizeExt.
        if (mapWidth + mapHeight > 2048)
            return MapGenError::RegionTooLarge;

        dx = ay1 - k;
        dy = ax1 - k;
    }

    // ---- run the generator ------------------------------------------------
    RandomMapGenerator rmg;
    if (!CMapGenDataFeed::Apply(rmg))
        return MapGenError::NoTileData;

    // Pin the legacy budget to the ore slider. AddTiberium then prices the
    // smoothed ore and gem fields using the loaded economy rules.
    const int orePercent = std::clamp(req.oreAmount, 0, 100);

    RMGSettings settings = rmg.GetSettings();
    settings.MinTiberium = orePercent * 55 / 2;
    settings.MaxTiberium = orePercent * 55 / 2;
    auto* mapData = CMapDataExt::GetExtension();
    const int oreValue = mapData->GetOreValue(102,1);
    const int gemValue = mapData->GetOreValue(27,1);
    if (oreValue > 0) settings.OreValuePerUnit = oreValue;
    if (gemValue > 0) settings.GemValuePerUnit = gemValue;
    settings.VegetationMinimums.assign(5, std::clamp(req.vegetation, 0, 100));
    settings.VegetationMaximums.assign(5, std::clamp(req.vegetation, 0, 100));
    rmg.SetSettings(settings);   // must precede RollGlobalOptions()

    MapGenConfig cfg = MapGenConfig();
    cfg.landType = req.landType;
    cfg.theater = theater;
    cfg.timeOfDay = 1;
    cfg.sizeSlider = 1;          // unused: overrideMapWidth/Height replace CalcMapSize
    cfg.playerCount = req.playerCount;
    cfg.startingArea = req.startingArea;
    cfg.oreDensity = std::clamp(orePercent * 3 / 100, 0, 3);
    cfg.multiplayer = CMapData::Instance->IsMultiOnly();
    cfg.overrideMapWidth = mapWidth;
    cfg.overrideMapHeight = mapHeight;

    // Both seeds are used verbatim - 0 is a perfectly valid seed, and it is
    // what the retail build always used for the map's own Randomizer.
    const unsigned globalSeed = req.globalSeed;

    cfg.global = rmg.RollGlobalOptions(globalSeed);
    cfg.randomSeed = static_cast<unsigned>(cfg.global.seed04C);

    // The map's own Randomizer. Vanilla pins this to the constant 0 (0x58b770),
    // which is why the island skeleton never moved; the derived terrain seed
    // makes the shape follow the seed the user picked.
    cfg.mapRngSeed = req.mapSeed;
    cfg.waterAmount = cfg.global.waterAmount;

    // Apply the user's controls after rolling the generator defaults.
    cfg.global.cliffDensity = std::clamp(req.cliffDensity, 0, 100);
    cfg.connectivity = std::clamp(req.connectivity, 0, 100);
    cfg.SetEditorControls(req.slopeDensity, req.vegetation, req.withTech, req.roadDensity);
    cfg.highwayDensity = MapGenControls::Percent(req.highwayDensity);
    cfg.surfaceDensity = MapGenControls::Percent(req.surfaceDensity);
    cfg.wetness = MapGenControls::Percent(req.wetness);
    if (!req.wholeMap)
        cfg.editorSelection = {ay1-dx, ax1-dy, ay2-dx, ax2-dy};
    cfg.waterAmount = MapGenControls::Percent(req.waterAmount);
    cfg.global.waterAmount = cfg.waterAmount;

    // Every control of the editor dialog, verbatim, so a log line is enough to
    // reproduce a map. Seeds stay decimal: they are the number the seed box
    // shows and the value the derivation starts from.
    Logger::Info("[MapGen] start land=%d(%s) theater=%d players=%d area=%d whole=%d tech=%d "
                 "water=%d cliffs=%d connectivity=%d slopes=%d roads=%d highways=%d "
                 "ore=%d vegetation=%d surface-density=%d wetness=%d ext=%dx%d seeds global=%u map=%u\n",
                 static_cast<int>(cfg.landType), LandTypeName(static_cast<int>(cfg.landType)),
                 theater, req.playerCount, req.startingArea,
                 req.wholeMap ? 1 : 0, req.withTech ? 1 : 0,
                 req.waterAmount, req.cliffDensity, req.connectivity, req.slopeDensity,
                 req.roadDensity, req.highwayDensity, req.oreAmount, req.vegetation,
                 cfg.surfaceDensity, cfg.wetness, mapWidth, mapHeight, globalSeed, cfg.mapRngSeed);

    const auto generation = rmg.GenerateMap(cfg);
    if (!generation.Succeeded())
    {
        const auto stage = MapGenerationStageName(generation.stage);
        Logger::Error("[MapGen] generation failed stage=%s reason=%s hard=%d\n",
                      stage, generation.reason.c_str(), generation.audit.HardErrors());
        if (failureDetail)
            *failureDetail = std::string(stage) + ": " + generation.reason;
        return MapGenError::GenFailed;
    }
    if (generation.terrainAttempt)
        Logger::Info("[MapGen] recovered generation attempt=%d mapSeed=%08X\n",
                     generation.terrainAttempt, generation.mapSeed);

    if (req.wholeMap)
    {
        const int side = CMapData::Instance->Size.Width + CMapData::Instance->Size.Height;
        ax1 = ay1 = 1;
        ax2 = ay2 = side;
    }

    const auto applied = ApplyGeneratedMap(rmg, req, {ax1, ay1, ax2, ay2, dx, dy}, failureDetail);
    if (applied == MapGenError::None)
    {
        const auto& fallback = generation.fallback;
        if (fallback.mode != MapFallbackMode::None)
        {
            const auto mode = MapFallbackModeName(fallback.mode);
            Logger::Info("[MapGen] fallback=%s stage=%s hard=%d reason=%s\n", mode,
                         MapGenerationStageName(fallback.rejectedStage), fallback.hardErrors, fallback.reason.c_str());
            if (failureDetail)
                *failureDetail = std::string(mode) + "\n" + fallback.reason;
        }
        int longest = 0;
        for (const auto& issue : generation.audit.issues)
        {
            if (issue.hard || issue.code.compare(0, 6, "shore_") != 0) continue;
            const int x = issue.x + dx, y = issue.y + dy;
            if (y < ax1 || y > ax2 || x < ay1 || x > ay2) continue;
            const int slot = rmg.ShoreSlot(issue.tile);
            Logger::Info("[MapGen] shore-warning code=%s x=%d y=%d slot=%d actual=%d limit=%d\n",
                         issue.code.c_str(), x, y, slot, issue.actual, issue.expected);
            if (shoreWarning && slot && issue.code == "shore_geometry_run" && issue.actual > longest)
            {
                longest = issue.actual;
                *shoreWarning = "SH" + std::to_string(slot) + " (" + std::to_string(x) + ","
                    + std::to_string(y) + ")  " + std::to_string(longest) + " > " + std::to_string(issue.expected);
            }
        }
        const TerrainAuditStats& stats = rmg.GetTerrainAuditStats();
        Logger::Info("[MapGen] done ext=%dx%d cells=%d water=%d shore=%d cliff=%d ramp=%d "
                     "hard=%d fallback=%d seam=%d\n",
                     mapWidth, mapHeight, stats.cells, stats.waterCells, stats.shoreCells,
                     stats.cliffCells, stats.rampCells, generation.audit.HardErrors(),
                     stats.fallbackPieces, stats.seamFixes);
    }
    return applied;
}
