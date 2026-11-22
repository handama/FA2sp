#include "CMapGenBridge.h"
#include "CMapGenPatch.h"

#include <algorithm>
#include <string>

#include "../Logger.h"
#include "../Ext/CMapData/Body.h"
#include "CMapGenDataFeed.h"

MapGenError CMapGenBridge::Run(const MapGenRequest& req,
                               int ax1, int ay1, int ax2, int ay2,
                               std::string* failureDetail)
{
    if (failureDetail)
        failureDetail->clear();
    const auto runStarted = GetTickCount64();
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

    // The ore slider drives both knobs the generator has: the tiberium total
    // (AddTiberium spreads MinTiberium + 0.2*oreDensity*(Max-Min)) and the
    // 0..3 control that also decides whether gems spawn. Pinning min == max
    // turns the slider into a direct ore budget; the 55 is halved because a
    // full slider at the old scale was far too much ore to play on.
    const int orePercent = std::clamp(req.oreAmount, 0, 100);

    RMGSettings settings = rmg.GetSettings();
    settings.MinTiberium = orePercent * 55 / 2;
    settings.MaxTiberium = orePercent * 55 / 2;
    settings.VegetationMinimums.assign(5, std::clamp(req.vegetation, 0, 100));
    settings.VegetationMaximums.assign(5, std::clamp(req.vegetation, 0, 100));
    rmg.SetSettings(settings);   // must precede RollGlobalOptions()

    MapGenConfig cfg = MapGenConfig();
    cfg.landType = req.landType;
    cfg.theater = theater;
    cfg.timeOfDay = 1;
    cfg.sizeSlider = 1;          // unused: overrideMapWidth/Height replace CalcMapSize
    cfg.playerCount = 2;         // unused by the terrain pipeline
    cfg.oreDensity = std::clamp(orePercent * 3 / 100, 0, 3);
    cfg.multiplayer = true;      // only the .map writer reads this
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

    // [Phase1] slider overrides, applied after RollGlobalOptions so the global
    // RNG stream stays byte-identical to vanilla (that roll already happened).
    // Water only applies to Inland / Mountainous - the ocean land types keep
    // their vanilla shape. Cliff density feeds the port-only plateau stage.
    cfg.global.cliffDensity = std::clamp(req.cliffDensity, 0, 100);
    cfg.connectivity = std::clamp(req.connectivity, 0, 100);
    cfg.SetEditorControls(req.slopeDensity, req.vegetation, req.withTech, req.roadDensity);
    if (cfg.landType == RmLandType::Inland || cfg.landType == RmLandType::Mountainous)
    {
        cfg.waterAmount = std::clamp(req.waterAmount, 0, 100);
        cfg.global.waterAmount = cfg.waterAmount;
    }

    Logger::Debug("[MapGen] globalSeed=%08X mapSeed=%08X land=%d water=%d ext=%dx%d\n",
                  globalSeed, cfg.mapRngSeed, static_cast<int>(cfg.landType),
                  cfg.waterAmount, mapWidth, mapHeight);

    const auto initializeStarted = GetTickCount64();
    ULONGLONG generationStarted = 0;
    MapGenerationOptions options;
    options.context = &generationStarted;
    options.observe = [](void* context, MapGenerationStage stage, const RandomMapGenerator& map)
    {
        Logger::Debug("[MapGen] generation stage=%s\n", MapGenerationStageName(stage));
        if (stage == MapGenerationStage::Initialize)
        {
            auto& started = *static_cast<ULONGLONG*>(context);
            if (!started) started = GetTickCount64();
            Logger::Debug("[MapGen] theater tiles: water=%d shore=%d green=%d\n",
                          map.GetWaterTileIndexDebug(), map.GetShorePiecesDebug(),
                          map.GetGreenTileDebug());
        }
    };

    const auto generation = rmg.GenerateMap(cfg, options);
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

    const auto applicationStarted = GetTickCount64();
    if (req.wholeMap)
    {
        const int side = CMapData::Instance->Size.Width + CMapData::Instance->Size.Height;
        ax1 = ay1 = 1;
        ax2 = ay2 = side;
    }

    // The generator uses starting points internally. The editor keeps its waypoints.
    const auto applied = ApplyGeneratedMap(rmg, req, {ax1, ay1, ax2, ay2, dx, dy}, failureDetail);
    const auto finished = GetTickCount64();
    Logger::Debug("[MapGen] timing-ms resources=%.0f initialize=%.0f generate=%.0f apply=%.0f total=%.0f\n",
        static_cast<double>(initializeStarted - runStarted),
        static_cast<double>(generationStarted - initializeStarted),
        static_cast<double>(applicationStarted - generationStarted),
        static_cast<double>(finished - applicationStarted),
        static_cast<double>(finished - runStarted));
    return applied;
}
