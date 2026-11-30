#include "Body.h"
#include "../../Miscs/Hooks.INI.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Miscs/TheaterInfo.h"
#include "../../FA2sp.h"
#include <CINI.h>
#include <CMapData.h>
#include <CIsoView.h>
#include <CTileTypeClass.h>
#include <CLoading.h>
#include "../CTileSetBrowserFrame/Body.h"
#include "../CMapData/Body.h"
#include "../../Miscs/MultiSelection.h"

#include <cmath>
#include <limits>
#include <optional>
#include <queue>
#include <tuple>
#include <utility>

std::unordered_map<int, ConnectedTileInfo> CViewObjectsExt::TreeView_ConnectedTileMap;
std::vector<ConnectedTileSet> CViewObjectsExt::ConnectedTileSets;
int CViewObjectsExt::CurrentConnectedTileType;

MapCoord CViewObjectsExt::CliffConnectionCoord = { -1, -1 };
int CViewObjectsExt::CliffConnectionTile;
// -1 marks "no connection point yet". It must NOT be confused with the connection
// point coordinate: on the map border a placement legitimately leaves the
// connection point just outside the map (e.g. x == -1) while all of its blocks
// are still on the map. CliffConnectionHeight is the only field that is reserved
// for that: it is otherwise always kept in [0, 14].
int CViewObjectsExt::CliffConnectionHeight = -1;
int CViewObjectsExt::CliffConnectionHeightAdjust;
ConnectedTiles CViewObjectsExt::LastPlacedCT;
int CViewObjectsExt::LastTempPlacedCTIndex;
int CViewObjectsExt::LastTempFacing;
ConnectedTiles CViewObjectsExt::ThisPlacedCT;
int CViewObjectsExt::LastCTTile;
int CViewObjectsExt::LastSuccessfulIndex;
int CViewObjectsExt::NextCTHeightOffset;
int CViewObjectsExt::LastSuccessfulHeightOffset;
bool CViewObjectsExt::LastSuccessfulOpposite;
bool CViewObjectsExt::IsUsingTXCliff = false;
bool CViewObjectsExt::PlaceConnectedTile_Start = false;
bool CViewObjectsExt::PlaceConnectedTile_AutoConnect = false;
bool CViewObjectsExt::HeightChanged;
bool CViewObjectsExt::IsInPlaceCliff_OnMouseMove;

// ===================== AutoConnect virtual placement =====================
// While planning a path, tile writes are redirected into an in-memory segment
// buffer instead of touching the real map. The planned path is applied to the
// map only as a preview (fully revertible) and committed on the second click.

namespace AutoConnect
{
    // snapshot of the mutable placement state, used to roll back a rejected
    // trial segment or to restart planning from the session start point
    struct SegmentState
    {
        MapCoord Anchor;
        int Height;
        ConnectedTiles LastCT;
        ConnectedTiles ThisCT;          // used by long-distance continuation; must survive rejected trials
        int LastCTTile;
        int CliffTile;                  // current preview tile; must survive rejected trials
        bool PlaceStart;                // first-tile start compensation must survive rejected trials
        int LastSuccessfulIndex;
        bool LastSuccessfulOpposite;
        int LastSuccessfulHeightOffset;
        int NextCTHeightOffset;
        bool HeightChanged;
        int HeightAdjust;
        int LastTempPlacedCTIndex;
        int LastTempFacing;
    };

    struct TileWrites
    {
        std::map<int, CellData> Cells;
        std::map<int, CellData> FixCells;
        std::map<int, std::pair<int, int>> Overlays;

        bool Empty() const { return Cells.empty() && FixCells.empty() && Overlays.empty(); }
    };

    enum TerrainFamily : unsigned char { Other = 0, Cliff = 1, Shore = 2 };

    static constexpr int FirstLongShoreOffset = 40; // shore41 and shore42 use zero-based tile offsets.
    static constexpr int LongShoreSpacing = 10;

    struct TileTraits
    {
        unsigned char Families = Other;
        signed char LongShore = -1;
    };

    static std::vector<TileTraits> g_TileTraits;

    static TileTraits TraitsOf(int tile)
    {
        return tile >= 0 && tile < g_TileTraits.size() ? g_TileTraits[tile] : TileTraits{};
    }

    struct PieceHistory
    {
        std::array<int, 4> Shapes{ -1, -1, -1, -1 };
        std::array<int, 4> Variants{ -1, -1, -1, -1 };
        struct ShorePositions
        {
            int First = -1;
            int Last = -1;
        };
        std::array<ShorePositions, 2> LongShores{};
        int ShoreCount = 0;

        bool AllowsShore(int tile) const
        {
            const auto kind = TraitsOf(tile).LongShore;
            return kind < 0 || LongShores[kind].Last < 0 || ShoreCount - LongShores[kind].Last > LongShoreSpacing;
        }

        bool AllowsShoreClosure() const
        {
            return std::none_of(LongShores.begin(), LongShores.end(), [&](const auto& positions) {
                // The first and last occurrences are adjacent around the seam.
                return positions.First != positions.Last
                    && ShoreCount - 1 - positions.Last + positions.First < LongShoreSpacing;
            });
        }

        void Push(const SegmentState& state, bool writesTerrain)
        {
            std::shift_right(Shapes.begin(), Shapes.end(), 1);
            std::shift_right(Variants.begin(), Variants.end(), 1);
            Shapes.front() = state.LastCT.Index;
            Variants.front() = state.LastCTTile;

            // Overlay IDs can have the same number as a terrain tile.
            const auto traits = writesTerrain ? TraitsOf(state.LastCTTile) : TileTraits{};
            if (traits.Families & Shore)
            {
                if (traits.LongShore >= 0)
                {
                    auto& positions = LongShores[traits.LongShore];
                    if (positions.First < 0)
                        positions.First = ShoreCount;
                    positions.Last = ShoreCount;
                }
                ++ShoreCount;
            }
        }

        static int RepeatCost(const std::array<int, 4>& recent, int piece)
        {
            int cost = 0;
            for (size_t i = 0; i < recent.size(); ++i)
                if (recent[i] == piece)
                    cost += static_cast<int>(recent.size() - i);
            return cost;
        }
    };

    struct Segment : TileWrites
    {
        SegmentState After;
        PieceHistory Recent;
    };

    struct CommittedBatch
    {
        TileWrites Writes;
        SegmentState Before;
        PieceHistory Recent;
    };

    enum class PreviewMode { None, Path, Single, Closure };

    struct Session
    {
        bool Active = false;
        bool Previewing = false;
        bool Closed = false;
        MapCoord Start;
        MapCoord Target;
        MapCoord FlowStart;
        PreviewMode LastMode = PreviewMode::None;
        int LastPreviewPos = -1;
        SegmentState SessionBefore;
        std::optional<Segment> First;
        std::vector<Segment> Segments;
        TileWrites Merged;
        TileWrites Original;

        std::vector<CommittedBatch> CommittedBatches;
        TileWrites Committed;
    };

    static Session g_Session;

    static unsigned CoordSeed(MapCoord point)
    {
        unsigned value = static_cast<unsigned>(point.X) * 2654435761u
            ^ static_cast<unsigned>(point.Y) * 2246822519u;
        value ^= value >> 16;
        return value * 3266489917u;
    }

    static unsigned RouteSeed(MapCoord start, MapCoord target)
    {
        return CoordSeed(start) ^ (CoordSeed(target) * 2654435761u);
    }
    static TileWrites* g_ManualWrites = nullptr;

    struct PlacementTrial
    {
        TileWrites& Writes;
        const PieceHistory& Recent;
        int ForcedShape;
        int SeamVariant;
        std::vector<int> Shapes;
        bool OutsideMap = false;
    };

    static PlacementTrial* g_Trial = nullptr;

    struct ScopedTrial
    {
        explicit ScopedTrial(PlacementTrial& trial) : Previous(std::exchange(g_Trial, &trial)) {}
        ~ScopedTrial() { g_Trial = Previous; }
        PlacementTrial* Previous;
    };

    static int PickIndex(std::vector<int>& choices)
    {
        if (!g_Trial)
            return STDHelpers::RandomSelectInt(choices);

        for (int choice : choices)
            if (std::find(g_Trial->Shapes.begin(), g_Trial->Shapes.end(), choice) == g_Trial->Shapes.end())
                g_Trial->Shapes.push_back(choice);
        auto forced = std::find(choices.begin(), choices.end(), g_Trial->ForcedShape);
        return forced != choices.end() ? *forced : choices.front();
    }

    static bool PickVariant(std::vector<int>& tiles, int index, int facing, bool place)
    {
        std::erase_if(tiles, [](int tile) {
            return tile < 0 || tile >= CMapDataExt::TileDataCount
                || !CMapDataExt::TileData[tile].TileBlockDatas || CMapDataExt::TileData[tile].TileBlockCount == 0;
        });
        if (tiles.empty())
            return false;
        auto& variant = CViewObjectsExt::CliffConnectionTile;
        auto& previewIndex = CViewObjectsExt::LastTempPlacedCTIndex;
        auto& previewFacing = CViewObjectsExt::LastTempFacing;
        if (g_Trial)
        {
            const auto seam = std::find(tiles.begin(), tiles.end(), g_Trial->SeamVariant);
            if (seam != tiles.end())
                variant = *seam;
            else
            {
                const auto anchor = CViewObjectsExt::CliffConnectionCoord;
                unsigned order = static_cast<unsigned>(anchor.X) * 31u + static_cast<unsigned>(anchor.Y) * 17u;
                if (g_Session.LastMode == PreviewMode::Path)
                    order ^= CoordSeed(g_Session.Target);
                const auto first = order % tiles.size();
                variant = tiles[first];
                const auto& recent = g_Trial->Recent;
                const auto costOf = [&](int tile) {
                    return std::pair{ !recent.AllowsShore(tile), PieceHistory::RepeatCost(recent.Variants, tile) };
                };
                auto cost = costOf(variant);
                for (size_t i = 1; i < tiles.size() && (cost.first || cost.second != 0); ++i)
                {
                    const int candidate = tiles[(first + i) % tiles.size()];
                    const auto nextCost = costOf(candidate);
                    if (nextCost < cost)
                    {
                        variant = candidate;
                        cost = nextCost;
                    }
                }
            }
        }
        else if (!place || index != previewIndex || facing != previewFacing
            || std::find(tiles.begin(), tiles.end(), variant) == tiles.end())
        {
            variant = STDHelpers::RandomSelectInt(tiles, true, index);
        }

        previewIndex = place ? -1 : index;
        previewFacing = place ? -1 : facing;
        return true;
    }

    static void CaptureState(SegmentState& s)
    {
        s.Anchor = CViewObjectsExt::CliffConnectionCoord;
        s.Height = CViewObjectsExt::CliffConnectionHeight;
        s.LastCT = CViewObjectsExt::LastPlacedCT;
        s.ThisCT = CViewObjectsExt::ThisPlacedCT;
        s.LastCTTile = CViewObjectsExt::LastCTTile;
        s.CliffTile = CViewObjectsExt::CliffConnectionTile;
        s.PlaceStart = CViewObjectsExt::PlaceConnectedTile_Start;
        s.LastSuccessfulIndex = CViewObjectsExt::LastSuccessfulIndex;
        s.LastSuccessfulOpposite = CViewObjectsExt::LastSuccessfulOpposite;
        s.LastSuccessfulHeightOffset = CViewObjectsExt::LastSuccessfulHeightOffset;
        s.NextCTHeightOffset = CViewObjectsExt::NextCTHeightOffset;
        s.HeightChanged = CViewObjectsExt::HeightChanged;
        s.HeightAdjust = CViewObjectsExt::CliffConnectionHeightAdjust;
        s.LastTempPlacedCTIndex = CViewObjectsExt::LastTempPlacedCTIndex;
        s.LastTempFacing = CViewObjectsExt::LastTempFacing;
    }

    static void RestoreState(const SegmentState& s)
    {
        CViewObjectsExt::CliffConnectionCoord = s.Anchor;
        CViewObjectsExt::CliffConnectionHeight = s.Height;
        CViewObjectsExt::LastPlacedCT = s.LastCT;
        CViewObjectsExt::ThisPlacedCT = s.ThisCT;
        CViewObjectsExt::LastCTTile = s.LastCTTile;
        CViewObjectsExt::CliffConnectionTile = s.CliffTile;
        CViewObjectsExt::PlaceConnectedTile_Start = s.PlaceStart;
        CViewObjectsExt::LastSuccessfulIndex = s.LastSuccessfulIndex;
        CViewObjectsExt::LastSuccessfulOpposite = s.LastSuccessfulOpposite;
        CViewObjectsExt::LastSuccessfulHeightOffset = s.LastSuccessfulHeightOffset;
        CViewObjectsExt::NextCTHeightOffset = s.NextCTHeightOffset;
        CViewObjectsExt::HeightChanged = s.HeightChanged;
        CViewObjectsExt::CliffConnectionHeightAdjust = s.HeightAdjust;
        CViewObjectsExt::LastTempPlacedCTIndex = s.LastTempPlacedCTIndex;
        CViewObjectsExt::LastTempFacing = s.LastTempFacing;
    }

    static void MergeWrites(TileWrites& destination, const TileWrites& writes)
    {
        destination.Cells.insert(writes.Cells.begin(), writes.Cells.end());
        destination.FixCells.insert(writes.FixCells.begin(), writes.FixCells.end());
        destination.Overlays.insert(writes.Overlays.begin(), writes.Overlays.end());
    }

    static void ClearCommitted()
    {
        auto& session = g_Session;
        session.CommittedBatches.clear();
        session.Committed = {};
        session.First.reset();
    }

    static PieceHistory RecentPieces(const Session& session)
    {
        return session.CommittedBatches.empty() ? PieceHistory{} : session.CommittedBatches.back().Recent;
    }

    static void RecordBatch(CommittedBatch batch)
    {
        MergeWrites(g_Session.Committed, batch.Writes);
        g_Session.CommittedBatches.push_back(std::move(batch));
    }

    static TerrainFamily FamilyOf(int type)
    {
        switch (type)
        {
        case CViewObjectsExt::Cliff:
        case CViewObjectsExt::CityCliff:
        case CViewObjectsExt::IceCliff:
            return Cliff;
        case CViewObjectsExt::Shore:
        case CViewObjectsExt::PaveShore:
        case CViewObjectsExt::SpecialPaveShore:
            return Shore;
        default:
            return Other;
        }
    }

    static void IndexTerrainFamilies()
    {
        const int tileCount = CMapDataExt::TileDataCount;
        g_TileTraits.clear();
        if (tileCount <= 0 || !CMapDataExt::TileData)
            return;
        g_TileTraits.resize(tileCount);

        std::map<int, unsigned char> familyBySet;
        if (CMapData::CliffSet > 0)
            familyBySet[CMapData::CliffSet] |= Cliff;
        if (TheaterInfo::CurrentInfoHasCliff2)
        {
            familyBySet[CMapData::Cliff2] |= Cliff;
            familyBySet[CMapData::CliffWaters2] |= Cliff;
        }
        if (CMapDataExt::ShorePieces > 0)
            familyBySet[CMapDataExt::ShorePieces] |= Shore;
        if (CMapDataExt::AutoShore_ShoreTileSet > 0)
            familyBySet[CMapDataExt::AutoShore_ShoreTileSet] |= Shore;
        for (int set : CMapDataExt::ShoreTileSets)
            familyBySet[set] |= Shore;
        if (auto theater = CINI::CurrentTheater())
        {
            for (size_t set = 0; set + 1 < CMapDataExt::TileSet_starts.size(); ++set)
            {
                FString section;
                section.Format("TileSet%04d", static_cast<int>(set));
                auto name = theater->GetString(section, "SetName");
                name.MakeLower();
                if (name.Find("cliff") != -1)
                    familyBySet[static_cast<int>(set)] |= Cliff;
            }
        }

        for (int tile = 0; tile < tileCount; ++tile)
        {
            const auto& data = CMapDataExt::TileData[tile];
            if (const auto family = familyBySet.find(data.TileSet); family != familyBySet.end())
                g_TileTraits[tile].Families = family->second;
        }
        for (const auto& set : CViewObjectsExt::ConnectedTileSets)
        {
            const auto family = FamilyOf(set.Type);
            if (!set.Allowed || family == Other)
                continue;
            for (const auto& shape : set.ConnectedTile)
            {
                for (int index : shape.TileIndices)
                {
                    const int tile = set.StartTile + index;
                    if (index >= 0 && tile >= 0 && tile < tileCount)
                    {
                        auto& traits = g_TileTraits[tile];
                        traits.Families |= family;
                        if (set.Type == CViewObjectsExt::Shore && index >= FirstLongShoreOffset && index <= FirstLongShoreOffset + 1)
                            traits.LongShore = static_cast<signed char>(index - FirstLongShoreOffset);
                    }
                }
            }
        }
    }

    static int CellPosition(int x, int y)
    {
        if (g_Trial && !CMapDataExt::IsCoordInFullMap(x, y))
            return -1;
        return CMapData::Instance->GetCoordIndex(x, y);
    }
}

// A trial records terrain writes without touching the map.
static void AutoConnect_WriteCell(std::map<int, CellData>& tmpCellDatas, CellData* cellDatas,
    int dwpos, int tileIndex, int tileSubIndex, int newHeight, bool isFix = false)
{
    if (dwpos < 0 || dwpos >= CMapData::Instance->CellDataCount)
    {
        if (AutoConnect::g_Trial)
            AutoConnect::g_Trial->OutsideMap = true;
        return;
    }

    const int altCount = CMapDataExt::IsBridgeTerrainTile(tileIndex) ? 0
        : CMapDataExt::TileData[tileIndex].AltTypeCount;
    auto writeTerrain = [&](CellData& cell, int alt) {
        cell.TileIndex = tileIndex;
        cell.TileSubIndex = tileSubIndex;
        cell.Flag.AltIndex = alt;
        cell.Height = std::clamp(newHeight, 0, 14);
    };

    if (auto trial = AutoConnect::g_Trial)
    {
        auto value = cellDatas[dwpos];
        // Keep the decorative alternate stable across different probes of the same tile.
        const auto hash = static_cast<unsigned>(dwpos) * 2654435761u + static_cast<unsigned>(tileIndex);
        writeTerrain(value, (hash >> 12) % (altCount + 1));
        (isFix ? trial->Writes.FixCells : trial->Writes.Cells)[dwpos] = value;
        return;
    }

    tmpCellDatas[dwpos] = cellDatas[dwpos];
    writeTerrain(cellDatas[dwpos], altCount > 0 ? STDHelpers::RandomSelectInt(0, altCount + 1) : 0);
    if (auto writes = AutoConnect::g_ManualWrites)
        (isFix ? writes->FixCells : writes->Cells)[dwpos] = cellDatas[dwpos];
}

void CViewObjectsExt::ConnectedTile_Initialize()
{
    TreeView_ConnectedTileMap.clear();
    CurrentConnectedTileType = -1;
    ConnectedTileSets.clear();
    AutoConnect::g_Session = {};
    auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
    if (CMapDataExt::TileData)
    {
        std::string path = CFinalSunApp::Instance->ExePath();
        path += "\\ConnectedTileDrawer.ini";

        CINI ini;
        ini.ClearAndLoad(path.c_str());


        if (auto pSection = ini.GetSection("ConnectedTiles"))
        {
            for (auto& pair : pSection->GetEntities())
            {
                ConnectedTileSet cts{};
                cts.Type = -1;
                if (auto pSection2 = ini.GetSection(pair.second))
                {
                    cts.StartTile = ini.GetInteger(pair.second, "StartTile");
                    cts.Allowed = false;
                    auto allowedTheaters = STDHelpers::SplitString(ini.GetString(pair.second, "AllowedTheaters"));
                    auto transed = FinalAlertConfig::Language + "-" + "Name";
                    if (auto pName = ini.TryGetString(pair.second, transed))
                        cts.Name = *pName;
                    else
                        cts.Name = ini.GetString(pair.second, "Name");
                    cts.SetName = pair.second;
                    auto type = ini.GetString(pair.second, "Type");
                    auto sptype = ini.GetString(pair.second, "SpecialType");
                    cts.WaterCliff = ini.GetBool(pair.second, "WaterCliff");
                    if (type == "Cliff")
                        cts.Type = ConnectedTileSetTypes::Cliff;
                    else if (type == "CityCliff")
                        cts.Type = ConnectedTileSetTypes::CityCliff;
                    else if (type == "IceCliff")
                        cts.Type = ConnectedTileSetTypes::IceCliff;
                    else if (type == "DirtRoad")
                        cts.Type = ConnectedTileSetTypes::DirtRoad;
                    else if (type == "Highway")
                        cts.Type = ConnectedTileSetTypes::Highway;
                    else if (type == "Shore")
                        cts.Type = ConnectedTileSetTypes::Shore;
                    else if (type == "PaveShore")
                        cts.Type = ConnectedTileSetTypes::PaveShore;
                    else if (type == "SpecialPaveShore")
                        cts.Type = ConnectedTileSetTypes::SpecialPaveShore;
                    else if (type == "CityDirtRoad")
                        cts.Type = ConnectedTileSetTypes::CityDirtRoad;
                    else if (type == "RailRoad")
                        cts.Type = ConnectedTileSetTypes::RailRoad;

                    if (sptype == "SnowSnow")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::SnowSnow;
                    else if (sptype == "SnowStone")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::SnowStone;
                    else if (sptype == "StoneStone")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::StoneStone;
                    else if (sptype == "StoneSnow")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::StoneSnow;
                    else if (sptype == "SnowWater")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::SnowWater;
                    else if (sptype == "StoneWater")
                        cts.SpecialType = ConnectedTileSetSpecialTypes::StoneWater;
                    else
                        cts.SpecialType = -1;

                    cts.IsTXCityCliff = false;

                    switch (cts.Type)
                    {
                    case ConnectedTileSetTypes::Highway:
                        cts.AutoWeaveAmplitude = 2.5;
                        cts.AutoSingleVariantPenalty = false;
                        cts.AutoBacktrackSteps = 5;
                        break;
                    case ConnectedTileSetTypes::PaveShore:
                    case ConnectedTileSetTypes::SpecialPaveShore:
                    case ConnectedTileSetTypes::RailRoad:
                        cts.AutoWeaveAmplitude = 1.5;
                        cts.AutoSingleVariantPenalty = false;
                        cts.AutoBacktrackSteps = 5;
                        break;
                    default:
                        cts.AutoWeaveAmplitude = 3.0;
                        cts.AutoSingleVariantPenalty = true;
                        cts.AutoBacktrackSteps = 7;
                        break;
                    }
                    if (auto pValue = ini.TryGetString(pair.second, "AutoWeaveAmplitude"))
                        cts.AutoWeaveAmplitude = std::max(0.0, atof(*pValue));
                    if (auto pValue = ini.TryGetString(pair.second, "AutoSingleVariantPenalty"))
                        cts.AutoSingleVariantPenalty = *pValue == "yes"
                            || *pValue == "true" || *pValue == "1";
                    if (auto pValue = ini.TryGetString(pair.second, "AutoBacktrackSteps"))
                        cts.AutoBacktrackSteps = std::clamp(atoi(*pValue), 0, 10);

                    for (auto& t : allowedTheaters)
                    {
                        std::string t1 = (std::string)t;
                        std::transform(t1.begin(), t1.end(), t1.begin(), [](unsigned char c) {return std::tolower(c); });
                        std::string t2 = (std::string)thisTheater;
                        std::transform(t2.begin(), t2.end(), t2.begin(), [](unsigned char c) {return std::tolower(c); });
                        if (t1 == t2)
                            cts.Allowed = true;
                    }

                    for (int i = 0; i < 100; i++)
                    {
                        FString buffer;
                        buffer.Format("%s.%d", pair.second, i);
                        if (ini.SectionExists(buffer))
                        {
                            ConnectedTiles ct;

                            auto cp0 = STDHelpers::SplitString(ini.GetString(buffer, "ConnectionPoint0"), 1);
                            ct.ConnectionPoint0.X = atoi(cp0[1]);
                            ct.ConnectionPoint0.Y = atoi(cp0[0]);
                            auto cp1 = STDHelpers::SplitString(ini.GetString(buffer, "ConnectionPoint1"), 1);
                            ct.ConnectionPoint1.X = atoi(cp1[1]);
                            ct.ConnectionPoint1.Y = atoi(cp1[0]);

                            ct.Direction0 = ini.GetInteger(buffer, "ConnectionPoint0.Direction");
                            ct.Direction1 = ini.GetInteger(buffer, "ConnectionPoint1.Direction");

                            ct.Side0 = ini.GetString(buffer, "ConnectionPoint0.Side") == "Back";
                            ct.Side1 = ini.GetString(buffer, "ConnectionPoint1.Side") == "Back";

                            ct.Index = i;

                            ct.AdditionalOffset = ini.GetInteger(buffer, "AdditionalOffset");
                            ct.HeightAdjust = ini.GetInteger(buffer, "HeightAdjust");

                            auto tileIndices = STDHelpers::SplitString(ini.GetString(buffer, "TileIndices"));
                            for (auto& ti : tileIndices)
                            {
                                ct.TileIndices.push_back(atoi(ti) + ct.AdditionalOffset);
                            }

                            cts.ConnectedTile.push_back(ct);
                        }
                        else
                            break;
                    }

                }
                CViewObjectsExt::ConnectedTileSets.push_back(cts);
            }

            for (auto& cts : CViewObjectsExt::ConnectedTileSets)
            {
                FString key;
                for (int i = 0; i < 10; ++i)
                {
                    cts.ToSetPress[i] = -1;
                    key.Format("ToSet.Press%d", i);
                    if (auto pVaule = ini.TryGetString(cts.SetName, key))
                    {
                        int j = 0;
                        for (auto& cts2 : CViewObjectsExt::ConnectedTileSets)
                        {
                            if (cts2.SetName == *pVaule)
                            {
                                cts.ToSetPress[i] = j;
                                break;
                            }
                            j++;
                        }
                    }
                }
            }
        }
    }
    AutoConnect::IndexTerrainFamilies();
}

void CViewObjectsExt::Redraw_ConnectedTile(CViewObjectsExt* pThis)
{
    int index = 0;
    HTREEITEM& hCT = ExtNodes[Root_Cliff];
    if (hCT == NULL)    return;

    HTREEITEM hCliff = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_Cliff", -1, hCT);
    HTREEITEM hCliffLand = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffLand", -1, hCliff);
    HTREEITEM hCliffWater = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffWater", -1, hCliff);

    HTREEITEM hCliffLandSnowSnow = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXSnowSnow", -1, hCliffLand);
    HTREEITEM hCliffLandSnowStone = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXSnowStone", -1, hCliffLand);
    HTREEITEM hCliffLandStoneSnow = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXStoneSnow", -1, hCliffLand);
    HTREEITEM hCliffLandStoneStone = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXStoneStone", -1, hCliffLand);
    HTREEITEM hCliffSnowWater = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXSnowWater", -1, hCliffWater);
    HTREEITEM hCliffStoneWater = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_CliffTXStoneWater", -1, hCliffWater);

    HTREEITEM hDirtRoad = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_Road", -1, hCT);
    HTREEITEM hShore = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_Shore", -1, hCT);
    HTREEITEM hHighway = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_PavedRoad", -1, hCT);
    HTREEITEM hSpecial = pThis == nullptr ? NULL : pThis->InsertTranslatedString("CT_Special", -1, hCT);

    HTREEITEM hRailroad = pThis == nullptr ? NULL : pThis->InsertTranslatedString("Tracks", -1, hCT);

    std::vector<HTREEITEM> subNodes;
    subNodes.push_back(hCliffLandSnowSnow);
    subNodes.push_back(hCliffLandSnowStone);
    subNodes.push_back(hCliffLandStoneSnow);
    subNodes.push_back(hCliffLandStoneStone);
    subNodes.push_back(hCliffSnowWater);
    subNodes.push_back(hCliffStoneWater);
    subNodes.push_back(hCliffLand);
    subNodes.push_back(hCliffWater);
    subNodes.push_back(hDirtRoad);
    subNodes.push_back(hShore);
    subNodes.push_back(hHighway);
    subNodes.push_back(hSpecial);
    subNodes.push_back(hCliff);
    subNodes.push_back(hRailroad);

    auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");

    int i = -1;
    for (auto& ct : ConnectedTileSets)
    {
        i++;
        if (ct.Allowed)
        {
            if (ct.ConnectedTile.empty()) continue;
            int firstTileIndex = ct.ConnectedTile.front().TileIndices[0] + ct.StartTile;
            int lastTileIndex = ct.ConnectedTile.back().TileIndices[0] + ct.StartTile;

            if (ct.Type == ConnectedTileSetTypes::CityCliff)
            {
                // 29 & 30 are special diagonals in TX
                if (ct.ConnectedTile.size() > 30)
                {
                    int lastTileIndexTX = ct.ConnectedTile[30].TileIndices[0] + ct.StartTile;
                    if (lastTileIndexTX < CMapDataExt::TileDataCount)
                    {
                        int lastTilesetTX = CMapDataExt::TileData[lastTileIndexTX].TileSet;
                        FString buffer;
                        buffer.Format("TileSet%04d", lastTilesetTX);

                        auto exist = CINI::CurrentTheater->GetBool(buffer, "AllowToPlace", true);
                        auto exist2 = CINI::CurrentTheater->GetString(buffer, "FileName", "");
                        if (exist && strcmp(exist2, "") != 0)
                        {
                            ct.IsTXCityCliff = true;
                        }
                    }
                }
                if (!ct.IsTXCityCliff && ct.ConnectedTile.size() > 28)
                    lastTileIndex = ct.ConnectedTile[28].TileIndices[0] + ct.StartTile;
            }

            if (ct.Type != ConnectedTileSetTypes::RailRoad)
            {
                if (firstTileIndex > CMapDataExt::TileDataCount || lastTileIndex > CMapDataExt::TileDataCount)
                    continue;

                int firstTileset = CMapDataExt::TileData[firstTileIndex].TileSet;
                int lastTileset = CMapDataExt::TileData[lastTileIndex].TileSet;
                if (!CMapDataExt::IsValidTileSet(firstTileset) || !CMapDataExt::IsValidTileSet(lastTileset))
                    continue;
            }

            ConnectedTileInfo info{};
            info.Index = i;
            info.Front = true;
            ConnectedTileInfo info2{};
            info2.Index = i;
            info2.Front = false;

            switch (ct.Type)
            {
            case ConnectedTileSetTypes::Cliff:
            case ConnectedTileSetTypes::CityCliff:
            case ConnectedTileSetTypes::IceCliff:
                if (ct.WaterCliff)
                {
                    if (ct.SpecialType < 0)
                    {
                        TreeView_ConnectedTileMap[index] = info;
                        if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffWater);
                        index++;
                        TreeView_ConnectedTileMap[index] = info2;
                        if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffWater);
                        index++;
                    }
                    else
                    {

                        if (ct.SpecialType == SnowWater)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffSnowWater);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffSnowWater);
                            index++;
                        }
                        else if (ct.SpecialType == StoneWater)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffStoneWater);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffStoneWater);
                            index++;
                        }

                    }
                }
                else
                {
                    if (ct.SpecialType < 0)
                    {
                        TreeView_ConnectedTileMap[index] = info;
                        if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffLand);
                        index++;
                        TreeView_ConnectedTileMap[index] = info2;
                        if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffLand);
                        index++;
                    }
                    else
                    {
                        if (ct.SpecialType == SnowSnow)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffLandSnowSnow);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffLandSnowSnow);
                            index++;
                        }
                        else if (ct.SpecialType == SnowStone)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffLandSnowStone);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffLandSnowStone);
                            index++;
                        }
                        else if (ct.SpecialType == StoneSnow)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffLandStoneSnow);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffLandStoneSnow);
                            index++;
                        }
                        else if (ct.SpecialType == StoneStone)
                        {
                            TreeView_ConnectedTileMap[index] = info;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hCliffLandStoneStone);
                            index++;
                            TreeView_ConnectedTileMap[index] = info2;
                            if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hCliffLandStoneStone);
                            index++;
                        }

                    }

                }
                break;
            case ConnectedTileSetTypes::DirtRoad:
            case ConnectedTileSetTypes::CityDirtRoad:
                TreeView_ConnectedTileMap[index] = info;
                if (pThis) pThis->InsertString(ct.Name, Const_ConnectedTile + index, hDirtRoad);
                index++;
                break;
            case ConnectedTileSetTypes::Highway:
                TreeView_ConnectedTileMap[index] = info;
                if (pThis) pThis->InsertString(ct.Name, Const_ConnectedTile + index, hHighway);
                index++;
                break;
            case ConnectedTileSetTypes::RailRoad:
                TreeView_ConnectedTileMap[index] = info;
                if (pThis) pThis->InsertString(ct.Name, Const_ConnectedTile + index, hRailroad);
                index++;
                break;
            case ConnectedTileSetTypes::Shore:
            case ConnectedTileSetTypes::PaveShore:
                TreeView_ConnectedTileMap[index] = info;
                if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hShore);
                index++;
                TreeView_ConnectedTileMap[index] = info2;
                if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hShore);
                index++;
                break;
            case ConnectedTileSetTypes::SpecialPaveShore:
                TreeView_ConnectedTileMap[index] = info;
                if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Front", " (Front)"), Const_ConnectedTile + index, hSpecial);
                index++;
                TreeView_ConnectedTileMap[index] = info2;
                if (pThis) pThis->InsertString(ct.Name + Translations::TranslateOrDefault("ConnectedTile.Back", " (Back)"), Const_ConnectedTile + index, hSpecial);
                index++;
                break;
            default:
                break;
            }
        }
    }

    if (pThis)
    {
        for (auto& subnode : subNodes)
        {
            if (!pThis->GetTreeCtrl().ItemHasChildren(subnode))
                pThis->GetTreeCtrl().DeleteItem(subnode);
        }
    }
}

void CViewObjectsExt::PlaceConnectedTile_OnMouseMove(int X, int Y, bool place)
{
    if (!CMapDataExt::IsCoordInFullMap(X, Y))
        return;
    CViewObjectsExt::IsInPlaceCliff_OnMouseMove = true;

    auto handleExit = []()
    {
        CViewObjectsExt::NextCTHeightOffset = 0;
        CViewObjectsExt::IsInPlaceCliff_OnMouseMove = false;
    };

    // Height -1 is the "no connection point" marker (see the field comment): the
    // coordinate itself may legitimately be -1 near the border.
    if (CViewObjectsExt::CliffConnectionHeight == -1)
    {
        handleExit();
        return;
    }

    if (CViewObjectsExt::CliffConnectionHeight < 0)
        CViewObjectsExt::CliffConnectionHeight = 0;
    if (CViewObjectsExt::CliffConnectionHeight > 14)
        CViewObjectsExt::CliffConnectionHeight = 14;

    auto& mapData = CMapData::Instance();
    auto cellDatas = mapData.CellDatas;
    std::vector<int> cliffConnectionTiles;
    bool forceFront = false;
    bool forceBack = false;

    bool UrbanCliff = false;
    bool IceCliff = false;
    bool cityRoad = false;
    bool railRoad = false;

    int subPos = 0;

    int dwposFix = -1;
    int dwposFix2 = -1;
    std::map <int, CellData> tmpCellDatas;
    if (!CMapDataExt::TileData)
    {
        handleExit();
        return;
    }
    auto thisTile = CMapDataExt::TileData[0];

    MapCoord cursor;
    cursor.X = X; cursor.Y = Y;
    int facing = CMapDataExt::GetFacing(CViewObjectsExt::CliffConnectionCoord, cursor);

    int xx = CViewObjectsExt::CliffConnectionCoord.X - cursor.X;
    int yy = CViewObjectsExt::CliffConnectionCoord.Y - cursor.Y;
    double distance = sqrt(xx * xx + yy * yy);

    int distanceX = abs(xx);
    int distanceY = abs(yy);

    int SmallDistance = 5;
    int LargeDistance = 9;

    int offsetConnectX = 0;
    int offsetConnectY = 0;
    int offsetPlaceX = 0;
    int offsetPlaceY = 0;

    int MultiPlaceDirection = -1;
    bool thisTileHeightOffest = false;
    bool opposite = false;

    auto getOppositeDirection = [](int dir)
    {
        if (dir > 7 || dir < 0)
            return 0;
        if (dir == 0)
            return 4;
        if (dir == 1)
            return 5;
        if (dir == 2)
            return 6;
        if (dir == 3)
            return 7;
        if (dir == 4)
            return 0;
        if (dir == 5)
            return 1;
        if (dir == 6)
            return 2;
        if (dir == 7)
            return 3;
        return 0;
    };

    if (CIsoView::CurrentCommand->Type >= 9000)
    {
        handleExit();
        return;
    }

    const int ctIndex = CIsoView::CurrentCommand->Type;
    const auto selection = TreeView_ConnectedTileMap.find(ctIndex);
    if (selection == TreeView_ConnectedTileMap.end()
        || selection->second.Index < 0 || selection->second.Index >= ConnectedTileSets.size())
    {
        handleExit();
        return;
    }
    CurrentConnectedTileType = selection->second.Index;
    const auto& tileSet = ConnectedTileSets[CurrentConnectedTileType];

    switch (tileSet.Type)
    {
    case ConnectedTileSetTypes::Cliff:
        if (selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceFront = true;
        }
        else if (!selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceBack = true;
        }
        break;
    case ConnectedTileSetTypes::CityCliff:
        if (selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceFront = true;
        }
        else if (!selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceBack = true;
        }
        UrbanCliff = true;
        break;
    case ConnectedTileSetTypes::IceCliff:
        if (selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceFront = true;
        }
        else if (!selection->second.Front && CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            forceBack = true;
        }
        IceCliff = true;
        break;
    case ConnectedTileSetTypes::DirtRoad:
        break;
    case ConnectedTileSetTypes::CityDirtRoad:
        cityRoad = true;
        break;
    case ConnectedTileSetTypes::Highway:
        break;
    case ConnectedTileSetTypes::RailRoad:
        railRoad = true;
        break;
    case ConnectedTileSetTypes::Shore:
        if (selection->second.Front)
        {
            forceFront = true;
        }
        else
        {
            forceBack = true;
        }
        break;
    case ConnectedTileSetTypes::PaveShore:
    case ConnectedTileSetTypes::SpecialPaveShore:
        if (selection->second.Front)
        {
            forceFront = true;
        }
        else
        {
            forceBack = true;
        }
        break;
    default:
        break;
    }

    //very stupid code
    if (tileSet.Type == ConnectedTileSetTypes::Cliff || tileSet.Type == ConnectedTileSetTypes::CityCliff || tileSet.Type == ConnectedTileSetTypes::IceCliff)
    {
        if (!tileSet.Name)
        {
            handleExit();
            return;
        }

        int index = -1;

        if (NULL == CMapDataExt::TileData)
        {
            handleExit();
            return;
        }

        if (place && !AutoConnect::g_Trial)
        {
            mapData.SaveUndoRedoData(true, CViewObjectsExt::CliffConnectionCoord.X - 4, CViewObjectsExt::CliffConnectionCoord.Y - 4,
                CViewObjectsExt::CliffConnectionCoord.X + 4, CViewObjectsExt::CliffConnectionCoord.Y + 4);
        }

        //        7 
        //     6     0
        //  5           1
        //     4     2
        //        3

        int loop = 0;
        while (cliffConnectionTiles.empty())
        {
            loop++;
            if (facing == 1)
            {
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 3;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 3;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 0;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17)
                {
                    facing = 7;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30)
                {
                    facing = 2;
                    continue;
                }
                if (!forceFront && (forceBack
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Index == 16
                    || CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Index == 18
                    || CViewObjectsExt::LastPlacedCT.Index == 21
                    || CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Index == 22
                    || CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY -= 1;
                    }

                    std::vector<int> backCornet1;
                    std::vector<int> backCornet2;
                    backCornet1.push_back(14);
                    backCornet1.push_back(15);
                    backCornet2.push_back(17);
                    backCornet2.push_back(18);

                    offsetPlaceY += 1;
                    offsetConnectX -= 1;

                    index = AutoConnect::PickIndex(backCornet1);
                    if (distance < SmallDistance)
                        index = 16;

                    if (!UrbanCliff)
                    {
                        if (CViewObjectsExt::LastPlacedCT.Index == 12
                            || CViewObjectsExt::LastPlacedCT.Index == 13
                            || CViewObjectsExt::LastPlacedCT.Index == 27
                            || CViewObjectsExt::LastPlacedCT.Index == 14
                            || CViewObjectsExt::LastPlacedCT.Index == 25
                            || CViewObjectsExt::LastPlacedCT.Index == 15
                            || CViewObjectsExt::LastPlacedCT.Index == 16)
                        {
                            if (distance > LargeDistance)
                            {
                                if (place && !AutoConnect::g_Trial
                                    && std::find(backCornet2.begin(), backCornet2.end(), ThisPlacedCT.Index) != backCornet2.end())
                                    index = CViewObjectsExt::ThisPlacedCT.Index;
                                else
                                    index = AutoConnect::PickIndex(backCornet2);
                            }
                        }

                    }
                    else if (UrbanCliff && index != 16)
                    {
                        index = 25;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = AutoConnect::PickIndex(backCornet1);
                        }
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Index == 9
                        || CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 30
                        || CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        index = 18;
                        offsetPlaceX -= 1;
                    }


                    if (index == 17 || index == 18)
                    {
                        offsetPlaceX += 1;
                        offsetConnectY -= 1;
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {

                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 7;
                        continue;
                    }

                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                    {
                        facing = 2;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6)
                    {
                        facing = 2;
                        continue;
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Index == 9
                        || CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 11)
                        offsetPlaceY += 1;
                    if (CViewObjectsExt::LastPlacedCT.Index == 12
                        || CViewObjectsExt::LastPlacedCT.Index == 27
                        || CViewObjectsExt::LastPlacedCT.Index == 13)
                        offsetPlaceX -= 1;

                    offsetConnectY += 1;
                    offsetConnectX -= 1;
                    index = 5;
                    if (distance < SmallDistance)
                        index = 6;
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else if (facing == 2)
            {
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 1;
                    continue;
                }
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 0;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 3;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 3;
                    continue;
                }
                if ((CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18) && !tileSet.IsTXCityCliff)
                {
                    facing = 1;
                    continue;
                }
                if (!forceFront && (forceBack || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }

                    offsetPlaceX += 1;
                    offsetPlaceY += 1;
                    offsetConnectX -= 1;

                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6
                        || CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Index == 9
                        || CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 30
                        || CViewObjectsExt::LastPlacedCT.Index == 11)
                        offsetPlaceX -= 1;

                    index = 12;
                    if (distance < SmallDistance)
                        index = 13;

                    if (distance > LargeDistance && UrbanCliff)
                    {
                        index = 27;
                        offsetConnectY += 1;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = 12;
                            offsetConnectY -= 1;
                        }
                    }
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    bool txcliff = false;
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27)
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 1;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                    {
                        facing = 0;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1)
                    {
                        facing = 1;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 7;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 1;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }
                    }

                    offsetConnectY += 1;
                    index = 3;
                    if (distance < SmallDistance)
                        index = 4;

                    if ((CViewObjectsExt::LastPlacedCT.Index == 5 || CViewObjectsExt::LastPlacedCT.Index == 6) && distance > LargeDistance && tileSet.IsTXCityCliff)
                    {
                        offsetPlaceY -= 1;
                        index = 30;
                    }

                    if (txcliff)
                    {
                        index = 30;
                    }

                    if (index == 30 && (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18))
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else if (facing == 3)
            {
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 1;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 1;
                    continue;
                }
                if (!forceFront && (forceBack || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY -= 1;
                    }
                    offsetPlaceY += 1;
                    offsetConnectX += 1;
                    index = 10;
                    if (distance < SmallDistance)
                        index = 11;
                    if (distance > LargeDistance)
                        index = 9;

                    if (index == 9)
                    {
                        offsetPlaceY -= 1;
                        if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                        {
                            offsetPlaceY += 1;
                        }
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    offsetPlaceY += 1;
                    offsetPlaceX += 1;
                    offsetConnectX += 1;

                    index = 10;
                    if (distance < SmallDistance)
                        index = 11;

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY -= 1;
                    }
                    offsetConnectY += 1;
                    index = 0;
                    if (distance < SmallDistance)
                        index = 1;

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1)
                    {
                        facing = 1;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 5;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        facing = 1;
                        continue;
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6
                        || CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 30
                        || CViewObjectsExt::LastPlacedCT.Index == 4
                        || CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Index == 1
                        || CViewObjectsExt::LastPlacedCT.Index == 2)
                        offsetPlaceX += 1;
                    offsetConnectY += 1;
                    index = 0;
                    if (distance < SmallDistance)
                        index = 1;
                    if (distance > LargeDistance)
                        index = 2;

                    if (index == 2)
                    {
                        offsetPlaceX -= 1;
                        if (forceFront && CViewObjectsExt::PlaceConnectedTile_Start)
                        {
                            offsetPlaceX += 1;
                        }
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }

            }
            else if (facing == 4)
            {
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 6;
                    continue;
                }
                if ((CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22) && !tileSet.IsTXCityCliff)
                {
                    facing = 5;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 5;
                    continue;
                }

                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 3;
                    continue;
                }

                if (!forceFront && (forceBack || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Index == 16))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceX -= 1;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Index != 21
                        && CViewObjectsExt::LastPlacedCT.Index != 22
                        && CViewObjectsExt::LastPlacedCT.Index != 28
                        && CViewObjectsExt::LastPlacedCT.Index != 14
                        && CViewObjectsExt::LastPlacedCT.Index != 15
                        && CViewObjectsExt::LastPlacedCT.Index != 25
                        && CViewObjectsExt::LastPlacedCT.Index != 16)
                        offsetPlaceX += 1;
                    offsetConnectX += 1;

                    index = 21;
                    if (distance < SmallDistance)
                        index = 22;

                    if (distance > LargeDistance && UrbanCliff)
                    {
                        index = 28;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = 21;
                        }
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    bool txcliff = false;
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                    {
                        facing = 3;
                        continue;
                    }
                    if ((CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22))
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 1;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 5;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                    {
                        facing = 1;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        facing = 5;
                        continue;
                    }
                    offsetConnectX += 1;
                    index = 7;
                    if (distance < SmallDistance)
                        index = 8;

                    if ((CViewObjectsExt::LastPlacedCT.Index == 5 || CViewObjectsExt::LastPlacedCT.Index == 6) && distance > LargeDistance && tileSet.IsTXCityCliff)
                    {
                        offsetPlaceX -= 1;
                        opposite = true;
                        index = 30;
                    }

                    if (txcliff)
                    {
                        opposite = true;
                        index = 30;
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else if (facing == 5)
            {
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18)
                {
                    facing = 6;
                    continue;
                }
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 3;
                    continue;
                }

                if (!forceFront && (forceBack || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4
                    || CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Index == 16
                    || CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Index == 18
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                    || CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY += 1;
                    }
                    opposite = true;

                    std::vector<int> backCornet1;
                    std::vector<int> backCornet2;
                    backCornet1.push_back(14);
                    backCornet1.push_back(15);
                    backCornet2.push_back(17);
                    backCornet2.push_back(18);

                    offsetPlaceY -= 1;
                    offsetConnectX += 1;

                    index = AutoConnect::PickIndex(backCornet1);
                    if (distance < SmallDistance)
                        index = 16;
                    if (!UrbanCliff)
                    {
                        if (CViewObjectsExt::LastPlacedCT.Index == 14
                            || CViewObjectsExt::LastPlacedCT.Index == 15
                            || CViewObjectsExt::LastPlacedCT.Index == 25
                            || CViewObjectsExt::LastPlacedCT.Index == 16
                            || CViewObjectsExt::LastPlacedCT.Index == 21
                            || CViewObjectsExt::LastPlacedCT.Index == 28
                            || CViewObjectsExt::LastPlacedCT.Index == 22)
                        {
                            if (distance > LargeDistance)
                            {
                                if (place && !AutoConnect::g_Trial
                                    && std::find(backCornet2.begin(), backCornet2.end(), ThisPlacedCT.Index) != backCornet2.end())
                                    index = CViewObjectsExt::ThisPlacedCT.Index;
                                else
                                    index = AutoConnect::PickIndex(backCornet2);
                            }

                        }

                    }
                    else if (UrbanCliff && index != 16)
                    {
                        index = 25;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = AutoConnect::PickIndex(backCornet1);
                        }
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Index == 1
                        || CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        index = 18;
                        offsetPlaceX += 1;
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        offsetPlaceX += 1;
                        offsetPlaceY += 1;
                    }

                    if (index == 17 || index == 18)
                    {
                        offsetPlaceY += 1;
                        offsetConnectX -= 1;
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 4;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                    {
                        facing = 7;
                        continue;
                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6)
                    {
                        facing = 7;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Index == 0
                        || CViewObjectsExt::LastPlacedCT.Index == 1
                        || CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Index == 4
                        || CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Index == 21
                        || CViewObjectsExt::LastPlacedCT.Index == 28
                        || CViewObjectsExt::LastPlacedCT.Index == 22)
                        offsetPlaceX += 1;
                    opposite = true;
                    offsetConnectY -= 1;
                    offsetConnectX += 1;
                    index = 5;
                    if (distance < SmallDistance)
                        index = 6;
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else if (facing == 6)
            {
                bool txcliff = false;
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17)
                {
                    facing = 0;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                {
                    facing = 7;
                    continue;
                }

                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                {
                    if (!tileSet.IsTXCityCliff)
                    {
                        facing = 5;
                        continue;
                    }
                    else
                    {
                        txcliff = true;
                    }

                }

                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 3;
                    continue;
                }

                if (!forceFront && (forceBack || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                    || CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Index == 16
                    || CViewObjectsExt::LastPlacedCT.Index == 17
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22))
                {
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY += 1;
                    }
                    opposite = true;

                    if (CViewObjectsExt::LastPlacedCT.Index == 10
                        || CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        offsetPlaceX += 1;
                    }
                    else
                        offsetPlaceY -= 1;

                    index = 12;
                    if (distance < SmallDistance)
                        index = 13;
                    if (distance > LargeDistance && UrbanCliff && CViewObjectsExt::LastPlacedCT.Index != 28)
                    {
                        index = 27;
                        offsetPlaceY -= 1;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = 12;
                            offsetPlaceY += 1;
                        }
                    }
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 5;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }
                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 4;
                        continue;
                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6)
                    {
                        facing = 7;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6)
                        offsetPlaceX -= 1;
                    opposite = true;
                    offsetConnectY -= 1;
                    index = 3;
                    if (distance < SmallDistance)
                        index = 4;
                    if ((CViewObjectsExt::LastPlacedCT.Index == 5 || CViewObjectsExt::LastPlacedCT.Index == 6) && distance > LargeDistance && tileSet.IsTXCityCliff)
                    {
                        offsetPlaceX += 1;
                        index = 29;
                    }

                    if (txcliff)
                    {
                        index = 29;
                    }
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else if (facing == 7)
            {
                if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17)
                {
                    facing = 0;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 6;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 6;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17)
                {
                    facing = 6;
                    continue;
                }
                if (!forceFront && (forceBack || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18))
                {
                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6)
                        offsetPlaceY -= 1;
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27)
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Index == 18)
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }

                    opposite = true;
                    offsetConnectX -= 1;
                    offsetConnectY -= 1;
                    index = 10;
                    if (distance < SmallDistance)
                        index = 11;
                    if (distance > LargeDistance)
                        index = 9;

                    if (index == 9)
                        offsetConnectY += 1;

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                    {
                        facing = 0;
                        continue;
                    }

                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        facing = 5;
                        continue;
                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 1;
                        continue;
                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                    {
                        facing = 5;
                        continue;
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6)
                        offsetPlaceX -= 1;
                    opposite = true;
                    offsetConnectX -= 1;
                    offsetConnectY -= 1;
                    index = 0;
                    if (distance < SmallDistance)
                        index = 1;
                    if (distance > LargeDistance)
                        index = 2;

                    if (index == 2)
                        offsetConnectX += 1;

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }

            }
            else if (facing == 0)
            {
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22)
                {
                    facing = 6;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16)
                {
                    facing = 6;
                    continue;
                }
                if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17)
                {
                    facing = 6;
                    continue;
                }

                if (!forceFront && (forceBack || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                    || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                    || CViewObjectsExt::LastPlacedCT.Index == 21
                    || CViewObjectsExt::LastPlacedCT.Index == 28
                    || CViewObjectsExt::LastPlacedCT.Index == 22
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 17
                    || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 18
                    ))
                {
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1)
                    {
                        facing = 1;
                        continue;
                    }
                    if (forceBack && CViewObjectsExt::PlaceConnectedTile_Start)
                    {
                        offsetPlaceY -= 1;
                    }
                    opposite = true;
                    offsetConnectX -= 1;
                    offsetConnectY -= 1;
                    offsetPlaceY += 1;
                    index = 21;
                    if (distance < SmallDistance)
                        index = 22;

                    if (distance > LargeDistance && UrbanCliff && CViewObjectsExt::LastPlacedCT.Index != 27)
                    {
                        index = 28;
                        if (tileSet.ConnectedTile[index].TileIndices[0] < 0)
                        {
                            index = 21;
                        }
                    }

                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
                else
                {
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11)
                    {
                        facing = 5;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 29
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        facing = 7;
                        continue;
                    }

                    bool txcliff = false;
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4)
                    {
                        if (!tileSet.IsTXCityCliff)
                        {
                            facing = 1;
                            continue;
                        }
                        else
                        {
                            txcliff = true;
                        }

                    }
                    if (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                        || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9)
                    {
                        facing = 2;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6)
                    {
                        facing = 2;
                        continue;
                    }
                    if (CViewObjectsExt::LastPlacedCT.Index == 18)
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }

                    if (CViewObjectsExt::LastPlacedCT.Index == 5
                        || CViewObjectsExt::LastPlacedCT.Index == 6)
                        offsetPlaceY -= 1;
                    if (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                        || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13)
                    {
                        offsetPlaceX -= 1;
                        offsetPlaceY -= 1;
                    }
                    opposite = true;
                    offsetConnectX -= 1;
                    index = 7;
                    if (distance < SmallDistance)
                        index = 8;

                    if ((CViewObjectsExt::LastPlacedCT.Index == 5 || CViewObjectsExt::LastPlacedCT.Index == 6) && distance > LargeDistance && tileSet.IsTXCityCliff)
                    {
                        opposite = false;
                        offsetPlaceY += 1;
                        index = 29;
                    }

                    if (txcliff)
                    {
                        opposite = false;
                        index = 29;
                    }
                    for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                    {
                        cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                    }
                }
            }
            else
            {
                handleExit();
                return;
            }

            if (index < 0)
            {
                handleExit();
                return;
            }

            if (loop > 3)
            {
                handleExit();
                return;
            }
        }

        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];
        if (!AutoConnect::PickVariant(cliffConnectionTiles, index, facing, place))
        {
            handleExit();
            return;
        }

        if (opposite)
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y;
        }
        else
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y;
        }

        thisTile = CMapDataExt::TileData[CViewObjectsExt::CliffConnectionTile];

        if (IceCliff
            && (index == 5 || index == 6)
            && (CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Index == 6
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[25].TileIndices[0] + tileSet.StartTile;
            if (index == 6)
                offsetY -= 1;

            offsetX += 1;
            offsetY += 1;
            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);
            if (opposite)
            {
                if (index == 6)
                {
                    offsetX -= 1;
                    offsetY += 1;
                }

                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }

            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if (IceCliff
            && (opposite && (index == 0
                || index == 1
                || index == 2
                || index == 3
                || index == 4
                || index == 7
                || index == 8
                || index == 9
                || index == 10
                || index == 11))
            &&
            (CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Index == 6)
            )
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[25].TileIndices[0] + tileSet.StartTile;
            if (index == 6)
                offsetY -= 1;

            offsetX += 1;
            offsetY += 1;
            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);
            if (opposite)
            {
                if (index == 6)
                {
                    offsetX -= 1;
                    offsetY += 1;
                }

                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }

        if ((index == 5 || index == 6)
            && (CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Index == 6
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                || CViewObjectsExt::LastPlacedCT.Index == 29
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[20].TileIndices[0] + tileSet.StartTile;
            if (index == 6)
                offsetY -= 1;
            dwposFix = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);
            if (opposite)
            {
                if (index == 6)
                {
                    offsetX -= 1;
                    offsetY += 1;
                }

                dwposFix = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix < 0 || dwposFix >= mapData.CellDataCount)
                dwposFix = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if ((index == 29)
            && (CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Index == 6))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[20].TileIndices[0] + tileSet.StartTile;
            offsetY -= 1;
            dwposFix = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);
            if (opposite)
            {
                offsetX -= 1;
                offsetY += 1;
                dwposFix = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix < 0 || dwposFix >= mapData.CellDataCount)
                dwposFix = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if ((index == 0 && !opposite || index == 1 && !opposite || index == 2 && !opposite || index == 3 && !opposite || index == 4 && !opposite || index == 21 && !opposite || index == 22 && !opposite || index == 28 && !opposite)
            && (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[20].TileIndices[0] + tileSet.StartTile;
            if (index == 4)
            {
                offsetY -= 1;
            }
            if (index == 2)
            {
                offsetX += 1;
            }
            if (index == 1)
            {
                offsetX -= 1;
                offsetY -= 1;
            }
            if (index == 22)
            {
                offsetX -= 1;
                offsetY -= 1;
            }
            if (index == 21)
            {
                offsetY -= 1;
            }

            dwposFix = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix < 0 || dwposFix >= mapData.CellDataCount)
                dwposFix = AutoConnect::g_Trial ? -1 : 0;
            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if ((index == 7 || index == 8 || index == 9 || index == 10 || index == 11 || index == 12 || index == 13 || index == 27)
            && (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[20].TileIndices[0] + tileSet.StartTile;

            if (index == 8)
            {
                offsetX -= 1;
            }
            if (index == 9)
            {
                offsetY += 1;
            }
            if (index == 11)
            {
                offsetX -= 1;
                offsetY -= 1;
            }
            if (index == 12)
            {
                offsetX -= 1;
            }
            if (index == 13)
            {
                offsetX -= 1;
                offsetY -= 1;
            }
            if (index == 27)
            {
                offsetY -= 1;
            }

            dwposFix = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix < 0 || dwposFix >= mapData.CellDataCount)
                dwposFix = AutoConnect::g_Trial ? -1 : 0;
            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }

        if (((index == 5 || index == 6 || index == 7 && opposite || index == 8 && opposite || index == 9 && opposite || index == 10 && opposite || index == 11 && opposite || index == 30 && !opposite)
            && (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13))
            || (index == 18
                && !CViewObjectsExt::LastPlacedCT.Opposite && (CViewObjectsExt::LastPlacedCT.Index == 7
                    || CViewObjectsExt::LastPlacedCT.Index == 8
                    || CViewObjectsExt::LastPlacedCT.Index == 9
                    || CViewObjectsExt::LastPlacedCT.Index == 10
                    || CViewObjectsExt::LastPlacedCT.Index == 11))
            || CViewObjectsExt::LastPlacedCT.Index == 18
            && opposite && (index == 7
                || index == 8
                || index == 9
                || index == 10
                || index == 11))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[24].TileIndices[0] + tileSet.StartTile;
            if (index == 5)
            {
                offsetX += 1;
            }
            if (index == 6)
            {
                offsetX += 1;
                offsetY -= 1;
            }
            if (index == 30)
            {
                offsetX += 1;
                offsetY += 1;
            }
            if (index == 9)
            {
                offsetX += 1;
            }
            if (index == 10)
            {
                offsetX += 1;
            }
            if (index == 11)
            {
                offsetX += 1;
            }
            if (index == 7 || index == 8)
            {
                offsetX += 1;
            }


            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);

            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if ((index == 27 && !opposite || index == 10 && !opposite || index == 11 && !opposite || index == 12 && !opposite || index == 13 && !opposite)
            && (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 7
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 8
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 9
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 10
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 11))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[24].TileIndices[0] + tileSet.StartTile;

            if (index == 11)
            {
                offsetY -= 1;
            }
            if (index == 10)
            {
                offsetX += 1;
            }
            if (index == 13)
            {
                offsetY -= 1;
            }
            if (index == 27)
            {
                offsetY -= 1;
                offsetX += 1;
            }

            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);

            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }

        if (((index == 0 || index == 1 || index == 21 && !opposite || index == 22 && !opposite || index == 28 && !opposite
            || index == 2 && opposite || index == 3 && opposite || index == 4 && opposite || index == 5 && opposite || index == 6 && opposite)
            && (CViewObjectsExt::LastPlacedCT.Index == 0
                || CViewObjectsExt::LastPlacedCT.Index == 1
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 2
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 3
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 4
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 30
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 5
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 6
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22))
            || index == 18
            && !CViewObjectsExt::LastPlacedCT.Opposite && (CViewObjectsExt::LastPlacedCT.Index == 0
                || CViewObjectsExt::LastPlacedCT.Index == 1
                || CViewObjectsExt::LastPlacedCT.Index == 2
                || CViewObjectsExt::LastPlacedCT.Index == 3
                || CViewObjectsExt::LastPlacedCT.Index == 4)
            || CViewObjectsExt::LastPlacedCT.Index == 18
            && opposite && (index == 0
                || index == 1
                || index == 2
                || index == 3
                || index == 4)
            || index == 30 && opposite &&
            (CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 0
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 1
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[23].TileIndices[0] + tileSet.StartTile;
            if (index == 1 || index == 22)
            {
                offsetX -= 1;
            }
            if (index == 28)
            {
                offsetY += 1;
            }
            if (index == 30)
            {
                offsetX += 1;
                offsetY += 1;
            }
            if (index == 0)
            {
                offsetY += 1;
            }

            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);
            if (opposite)
            {
                if (index == 1)
                {
                    offsetX += 1;
                    offsetY += 1;
                }
                if (index == 2 || index == 3 || index == 4 || index == 5 || index == 6)
                {
                    offsetY += 1;
                }
                if (index == 6)
                {
                    offsetX -= 1;
                }
                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;
            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        if ((index == 14 && !opposite || index == 15 && !opposite || index == 25 && !opposite || index == 16 && !opposite || index == 21 && opposite || index == 22 && opposite || index == 28 && opposite)
            && (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 12
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 13
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 27
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[19].TileIndices[0] + tileSet.StartTile;
            if (index == 25 || CViewObjectsExt::LastPlacedCT.Index == 25)
                idxFix = tileSet.ConnectedTile[26].TileIndices[0] + tileSet.StartTile;

            if (index == 14 || index == 15 || index == 25)
            {
                offsetX += 1;
                offsetY += 1;
            }
            if (index == 16)
            {
                offsetX += 1;
            }
            if (index == 21 || index == 22 || index == 28)
            {
                offsetX += 1;
            }
            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }
        else if ((index == 14 && opposite || index == 15 && opposite || index == 25 && opposite || index == 16 && opposite || index == 12 && opposite || index == 13 && opposite || index == 27 && opposite)
            && (!CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 21
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 22
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 28
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 14
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 15
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 25
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Index == 16))
        {
            int offsetX = 0;
            int offsetY = 0;
            int idxFix = tileSet.ConnectedTile[19].TileIndices[0] + tileSet.StartTile;
            if (index == 25 || CViewObjectsExt::LastPlacedCT.Index == 25)
                idxFix = tileSet.ConnectedTile[26].TileIndices[0] + tileSet.StartTile;

            if (index == 14 || index == 15 || index == 25)
            {
                offsetX += 1;
                offsetY += 1;
            }
            if (index == 16)
            {
                offsetY += 1;
            }
            if (index == 12 || index == 13)
            {
                offsetY += 1;
            }
            if (index == 27)
            {
                offsetY += 2;
            }

            dwposFix2 = AutoConnect::CellPosition(
                CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX + offsetX,
                CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY + offsetY);

            if (opposite)
            {
                dwposFix2 = AutoConnect::CellPosition(
                    CliffConnectionCoord.X - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX + offsetX,
                    CliffConnectionCoord.Y - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY + offsetY);
            }
            if (dwposFix2 < 0 || dwposFix2 >= mapData.CellDataCount)
                dwposFix2 = AutoConnect::g_Trial ? -1 : 0;

            auto thisTileFix = CMapDataExt::TileData[idxFix];
            AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwposFix2, idxFix, 0,
                CViewObjectsExt::CliffConnectionHeight + (thisTileFix.TileBlockCount == 0 ? 0 : thisTileFix.TileBlockDatas[0].Height), true);
        }

    }
    else if (tileSet.Type == ConnectedTileSetTypes::DirtRoad || tileSet.Type == ConnectedTileSetTypes::CityDirtRoad) //much smarter
    {
        SmallDistance = 3;
        int MiddleDistance = 5;
        int MiddleDistanceHorizontal = 6;
        LargeDistance = 7;

        if (!tileSet.Name)
        {
            handleExit();
            return;
        }

        int index = -1;

        if (NULL == CMapDataExt::TileData)
        {
            handleExit();
            return;
        }

        auto getSuitableBendy = [&tileSet, &getOppositeDirection, &opposite, &cityRoad](int lastDirection, int direction)
        {
            for (int i = 0; i < 24; i++)
            {
                if (cityRoad && i == 6)
                    continue; //buggy tile
                if (tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction1 == direction)
                {
                    opposite = false;
                    return i;
                }

                if (tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction0 == direction)
                {
                    opposite = true;
                    return i;
                }
            }
            return -1;
        };

        //        7 
        //     6     0
        //  5           1
        //     4     2
        //        3

        int loop = 0;
        while (cliffConnectionTiles.empty())
        {
            loop++;
            if (CViewObjectsExt::LastPlacedCT.Index == -1
                || !CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Direction1 == facing
                || CViewObjectsExt::LastPlacedCT.Opposite && CViewObjectsExt::LastPlacedCT.Direction0 == facing)
            {
                if (facing == 1)
                {
                    //offsetPlaceY += 1;
                    //offsetConnectX -= 1;

                    index = 26;
                    if (distance < SmallDistance)
                        index = 27;
                    if (distance > MiddleDistanceHorizontal)
                        index = 24;
                    if ((distance > MiddleDistanceHorizontal) && cityRoad)
                        index = 25;
                }
                else if (facing == 2)
                {
                    if (distance < SmallDistance)
                        index = 33;
                    else if (distance < MiddleDistance)
                        index = 32;
                    else if (distance < LargeDistance)
                        index = 31;
                    else
                        index = 30;
                }
                else if (facing == 3)
                {
                    index = 37;
                    if (distance < SmallDistance)
                        index = 38;
                    if (distance > MiddleDistanceHorizontal)
                        index = 36;
                }
                else if (facing == 4)
                {
                    if (distance < SmallDistance)
                        index = 44;
                    else if (distance < MiddleDistance)
                        index = 43;
                    else if (distance < LargeDistance)
                        index = 42;
                    else
                        index = 41;
                }
                else if (facing == 5)
                {
                    opposite = true;
                    index = 26;
                    if (distance < SmallDistance)
                        index = 27;
                    if (distance > MiddleDistanceHorizontal)
                        index = 24;
                    if ((distance > MiddleDistanceHorizontal) && cityRoad)
                        index = 25;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    if (distance < SmallDistance)
                        index = 33;
                    else if (distance < MiddleDistance)
                        index = 32;
                    else if (distance < LargeDistance)
                        index = 31;
                    else
                        index = 30;
                }
                else if (facing == 7)
                {
                    opposite = true;
                    index = 37;
                    if (distance < SmallDistance)
                        index = 38;
                    if (distance > MiddleDistanceHorizontal)
                        index = 36;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    if (distance < SmallDistance)
                        index = 44;
                    else if (distance < MiddleDistance)
                        index = 43;
                    else if (distance < LargeDistance)
                        index = 42;
                    else
                        index = 41;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 1 && facing == 0 && distance > LargeDistance && !cityRoad)
            {
                index = 29;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 1 && facing == 2 && distance > LargeDistance && !cityRoad)
            {
                index = 28;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 2 && facing == 1 && distance > LargeDistance && !cityRoad)
            {
                index = 35;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 2 && facing == 3 && distance > LargeDistance && !cityRoad)
            {
                index = 34;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 3 && facing == 2 && distance > LargeDistance && !cityRoad)
            {
                index = 39;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 3 && facing == 4 && distance > LargeDistance && !cityRoad)
            {
                index = 40;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 4 && facing == 3 && distance > LargeDistance && !cityRoad)
            {
                index = 46;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 4 && facing == 5 && distance > LargeDistance && !cityRoad)
            {
                index = 45;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 5 && facing == 4 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 29;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 5 && facing == 6 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 28;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 6 && facing == 5 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 35;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 6 && facing == 7 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 34;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 7 && facing == 6 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 39;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 7 && facing == 0 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 40;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 0 && facing == 7 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 46;
            }
            else if (CViewObjectsExt::LastPlacedCT.GetNextDirection() == 0 && facing == 1 && distance > LargeDistance && !cityRoad)
            {
                opposite = true;
                index = 45;
            }
            else
            {
                index = getSuitableBendy(CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
            }

            if (CViewObjectsExt::NextCTHeightOffset > 0)
            {
                if (index == 30 || index == 31 || index == 32 || index == 33)
                {
                    if (opposite)
                        index = 49;
                    else
                        index = 47;
                }
                else if (index == 41 || index == 42 || index == 43 || index == 44)
                {
                    if (opposite)
                        index = 50;
                    else
                        index = 48;
                }
            }
            else if (CViewObjectsExt::NextCTHeightOffset < 0)
            {
                if (index == 30 || index == 31 || index == 32 || index == 33)
                {
                    if (opposite)
                        index = 47;
                    else
                        index = 49;
                }
                else if (index == 41 || index == 42 || index == 43 || index == 44)
                {
                    if (opposite)
                        index = 48;
                    else
                        index = 50;
                }
            }
            if (index >= 47)
                thisTileHeightOffest = true;


            if (CViewObjectsExt::LastSuccessfulIndex == -1 && index == -1)
            {
                handleExit();
                return;
            }

            if (index < 0)
            {
                if (LastSuccessfulIndex < 0 || LastSuccessfulIndex >= tileSet.ConnectedTile.size()
                    || getOppositeDirection(LastPlacedCT.GetNextDirection())
                        != tileSet.ConnectedTile[LastSuccessfulIndex].GetThisDirection(LastSuccessfulOpposite))
                {
                    handleExit();
                    return;
                }

                opposite = CViewObjectsExt::LastSuccessfulOpposite;
                index = CViewObjectsExt::LastSuccessfulIndex;
                if (CViewObjectsExt::LastSuccessfulHeightOffset != 0 || tileSet.ConnectedTile[index].HeightAdjust != 0)
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                CViewObjectsExt::LastSuccessfulOpposite = opposite;
                CViewObjectsExt::LastSuccessfulIndex = index;
            }

            if (!tileSet.ConnectedTile[index].TileIndices.empty())
                for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                {
                    cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                }

            if (loop > 3)
            {
                handleExit();
                return;
            }
        }

        if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 1)
        {
            offsetConnectX -= 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 2)
        {
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 3)
        {
            offsetConnectX += 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 4)
        {
            offsetConnectX += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 5)
        {
            offsetConnectX += 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 6)
        {
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 7)
        {
            offsetConnectX -= 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 0)
        {
            offsetConnectX -= 1;
        }

        if (CViewObjectsExt::PlaceConnectedTile_Start)
        {
            if (facing == 1)
            {
                offsetPlaceY += 1;
                offsetPlaceX -= 1;
            }
            else if (facing == 2)
            {
                offsetPlaceX += 1;
            }
            else if (facing == 3)
            {
                offsetPlaceY += 1;
                offsetPlaceX += 1;
            }
            else if (facing == 6)
            {
                offsetPlaceX += 1;
            }
        }


        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];
        if (!AutoConnect::PickVariant(cliffConnectionTiles, index, facing, place))
        {
            handleExit();
            return;
        }


        if (opposite)
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y;
        }
        else
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y;
        }

        thisTile = CMapDataExt::TileData[CViewObjectsExt::CliffConnectionTile];


    }
    else if (tileSet.Type == ConnectedTileSetTypes::Shore)
    {
        SmallDistance = 4;
        LargeDistance = 7;

        if (!tileSet.Name)
        {
            handleExit();
            return;
        }

        int index = -1;

        if (NULL == CMapDataExt::TileData)
        {
            handleExit();
            return;
        }

        auto getSuitableBendy = [&tileSet, &getOppositeDirection, &opposite, &distance, &SmallDistance, &LargeDistance](bool lastSide, int lastDirection, int direction)
        {
            bool met = false;
            for (int i = 0; i < 24; i++)
            {
                if (tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction1 == direction && tileSet.ConnectedTile[i].Side0 == lastSide)
                {
                    met = true;
                    opposite = false;
                }
                else if (tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction0 == direction && tileSet.ConnectedTile[i].Side1 == lastSide)
                {
                    met = true;
                    opposite = true;
                }
                if (met)
                {
                    if (i == 0 && distance < SmallDistance)
                        i = 1;
                    else if (i == 5 && distance < SmallDistance)
                        i = 6;
                    else if (i == 10 && distance < SmallDistance)
                        i = 11;
                    else if (i == 15 && distance < SmallDistance)
                        i = 16;
                    return i;
                }
            }
            return -1;
        };

        auto pickShoreBend = [&](int shortBend, bool shortOpposite)
        {
            constexpr int shore41 = 24;
            constexpr int shore42 = 25;
            opposite = shortOpposite;
            if (tileSet.ConnectedTile.size() <= shore41)
                return -1;
            if (shortBend != 7 || distance < SmallDistance)
                return shortBend;

            const bool hasLonger = distance > LargeDistance && tileSet.ConnectedTile.size() > shore42;
            int bend = hasLonger ? shore42 : shore41;
            if (AutoConnect::g_Trial)
            {
                std::vector<int> choices{ shortBend, shore41 };
                if (hasLonger)
                    choices.push_back(shore42);
                bend = AutoConnect::PickIndex(choices);
            }
            opposite = shortOpposite != (bend != shortBend);
            return bend;
        };

        auto getSuitableBendy1357 = [&](bool lastSide, int lastDirection, int direction)
        {
            if (direction == 1 || direction == 5)
                for (int i = 0; i < 24; i++)
                {
                    if (i != 3 && i != 7 && i != 12 && i != 18)
                        continue;

                    if (((direction == 1 && i == 3)
                        || (direction == 5 && i == 7)
                        || (direction == 1 && i == 12)
                        || (direction == 5 && i == 18))
                        && tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Side0 == lastSide)
                        return pickShoreBend(i, false);
                    else if (((direction == 5 && i == 3)
                        || (direction == 1 && i == 7)
                        || (direction == 5 && i == 12)
                        || (direction == 1 && i == 18))
                        && tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Side1 == lastSide)
                        return pickShoreBend(i, true);

                }
            if (direction == 3 || direction == 7)
                for (int i = 0; i < 24; i++)
                {
                    if (i != 2 && i != 8 && i != 13 && i != 17)
                        continue;

                    if (direction == 3 && tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Side0 == lastSide)
                    {
                        opposite = false;
                        return i;
                    }
                    else if (direction == 7 && tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Side1 == lastSide)
                    {
                        opposite = true;
                        return i;
                    }

                }
            return -1;
        };

        //        7 
        //     6     0
        //  5           1
        //     4     2
        //        3

        int loop = 0;
        while (cliffConnectionTiles.empty())
        {
            loop++;
            if (CViewObjectsExt::LastPlacedCT.Index == -1 && forceFront)
            {
                if (facing == 1)
                {
                    index = 3;
                }
                else if (facing == 2)
                {
                    index = 0;
                    if (distance < SmallDistance)
                        index = 1;
                }
                else if (facing == 3)
                {
                    index = 2;
                }
                else if (facing == 4)
                {
                    index = 5;
                    if (distance < SmallDistance)
                        index = 6;
                }
                else if (facing == 5)
                {
                    opposite = true;
                    index = 3;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    index = 0;
                    if (distance < SmallDistance)
                        index = 1;
                }
                else if (facing == 7)
                {
                    opposite = true;
                    index = 2;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    index = 5;
                    if (distance < SmallDistance)
                        index = 6;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else if (CViewObjectsExt::LastPlacedCT.Index == -1 && forceBack)
            {
                if (facing == 1)
                {
                    index = 12;
                }
                else if (facing == 2)
                {
                    index = 10;
                    if (distance < SmallDistance)
                        index = 11;
                }
                else if (facing == 3)
                {
                    index = 13;
                }
                else if (facing == 4)
                {
                    index = 15;
                    if (distance < SmallDistance)
                        index = 16;
                }
                else if (facing == 5)
                {
                    opposite = true;
                    index = 12;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    index = 10;
                    if (distance < SmallDistance)
                        index = 11;
                }
                else if (facing == 7)
                {
                    opposite = true;
                    index = 13;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    index = 15;
                    if (distance < SmallDistance)
                        index = 16;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else if (facing == 1 || facing == 3 || facing == 5 || facing == 7)
            {
                index = getSuitableBendy1357(CViewObjectsExt::LastPlacedCT.GetNextSide(), CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
            }
            else
            {
                index = getSuitableBendy(CViewObjectsExt::LastPlacedCT.GetNextSide(), CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
            }

            if (CViewObjectsExt::LastSuccessfulIndex == -1 && index == -1)
            {
                handleExit();
                return;
            }


            if (index < 0)
            {
                if (LastSuccessfulIndex < 0 || LastSuccessfulIndex >= tileSet.ConnectedTile.size()
                    || getOppositeDirection(LastPlacedCT.GetNextDirection())
                        != tileSet.ConnectedTile[LastSuccessfulIndex].GetThisDirection(LastSuccessfulOpposite))
                {
                    handleExit();
                    return;
                }

                opposite = CViewObjectsExt::LastSuccessfulOpposite;
                index = CViewObjectsExt::LastSuccessfulIndex;
                if (CViewObjectsExt::LastSuccessfulHeightOffset != 0 || tileSet.ConnectedTile[index].HeightAdjust != 0)
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                CViewObjectsExt::LastSuccessfulOpposite = opposite;
                CViewObjectsExt::LastSuccessfulIndex = index;
            }


            if (!tileSet.ConnectedTile[index].TileIndices.empty())
                for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                {
                    cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                }

            if (loop > 3)
            {
                handleExit();
                return;
            }
        }

        if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 1)
        {
            offsetConnectX -= 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 2)
        {
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 3)
        {
            offsetConnectX += 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 4)
        {
            offsetConnectX += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 5)
        {
            offsetConnectX += 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 6)
        {
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 7)
        {
            offsetConnectX -= 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 0)
        {
            offsetConnectX -= 1;
        }

        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];
        if (!AutoConnect::PickVariant(cliffConnectionTiles, index, facing, place))
        {
            handleExit();
            return;
        }


        if (opposite)
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y;
        }
        else
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y;
        }

        thisTile = CMapDataExt::TileData[CViewObjectsExt::CliffConnectionTile];
    }
    else if (tileSet.Type == ConnectedTileSetTypes::PaveShore || tileSet.Type == ConnectedTileSetTypes::SpecialPaveShore)
    {
        facing = CMapDataExt::GetFacing4(CViewObjectsExt::CliffConnectionCoord, cursor);
        SmallDistance = 3;
        LargeDistance = 5;


        if (!tileSet.Name)
        {
            handleExit();
            return;
        }

        int index = -1;

        if (NULL == CMapDataExt::TileData)
        {
            handleExit();
            return;
        }

        auto getSuitableBendy = [&tileSet, &getOppositeDirection, &opposite, &distance, &SmallDistance, &LargeDistance](bool lastSide, int lastDirection, int direction)
        {
            bool met = false;
            for (int i = 0; i < 12; i++)
            {
                if (tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction1 == direction && tileSet.ConnectedTile[i].Side0 == lastSide)
                {
                    met = true;
                    opposite = false;
                }
                else if (tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction0 == direction && tileSet.ConnectedTile[i].Side1 == lastSide)
                {
                    met = true;
                    opposite = true;
                }
                if (met)
                {
                    return i;
                }
            }
            return -1;
        };

        //        7 
        //     6     0
        //  5           1
        //     4     2
        //        3

        int loop = 0;
        while (cliffConnectionTiles.empty())
        {
            loop++;
            if (CViewObjectsExt::LastPlacedCT.Index == -1 && forceFront)
            {
                if (facing == 2)
                {
                    index = 4;
                }
                else if (facing == 4)
                {
                    index = 2;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    index = 4;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    index = 2;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else if (CViewObjectsExt::LastPlacedCT.Index == -1 && forceBack)
            {
                if (facing == 2)
                {
                    index = 0;
                }
                else if (facing == 4)
                {
                    index = 6;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    index = 0;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    index = 6;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                index = getSuitableBendy(CViewObjectsExt::LastPlacedCT.GetNextSide(), CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
            }

            if (CViewObjectsExt::LastSuccessfulIndex == -1 && index == -1)
            {
                handleExit();
                return;
            }

            if (index < 0)
            {
                if (LastSuccessfulIndex < 0 || LastSuccessfulIndex >= tileSet.ConnectedTile.size()
                    || getOppositeDirection(LastPlacedCT.GetNextDirection())
                        != tileSet.ConnectedTile[LastSuccessfulIndex].GetThisDirection(LastSuccessfulOpposite))
                {
                    handleExit();
                    return;
                }

                opposite = CViewObjectsExt::LastSuccessfulOpposite;
                index = CViewObjectsExt::LastSuccessfulIndex;
                if (CViewObjectsExt::LastSuccessfulHeightOffset != 0 || tileSet.ConnectedTile[index].HeightAdjust != 0)
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                CViewObjectsExt::LastSuccessfulOpposite = opposite;
                CViewObjectsExt::LastSuccessfulIndex = index;
            }


            if (!tileSet.ConnectedTile[index].TileIndices.empty())
                for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                {
                    cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                }

            if (loop > 3)
            {
                handleExit();
                return;
            }
        }

        if (index == 0 || index == 2 || index == 4 || index == 6)
            MultiPlaceDirection = facing;

        if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 1)
        {
            offsetConnectX -= 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 2)
        {
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 3)
        {
            offsetConnectX += 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 4)
        {
            offsetConnectX += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 5)
        {
            offsetConnectX += 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 6)
        {
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 7)
        {
            offsetConnectX -= 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 0)
        {
            offsetConnectX -= 1;
        }

        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];
        if (!AutoConnect::PickVariant(cliffConnectionTiles, index, facing, place))
        {
            handleExit();
            return;
        }


        if (opposite)
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y;
        }
        else
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y;
        }

        thisTile = CMapDataExt::TileData[CViewObjectsExt::CliffConnectionTile];
    }
    else if (tileSet.Type == ConnectedTileSetTypes::Highway)
    {
        facing = CMapDataExt::GetFacing4(CViewObjectsExt::CliffConnectionCoord, cursor);
        SmallDistance = 3;
        LargeDistance = 5;

        if (!tileSet.Name)
        {
            handleExit();
            return;
        }

        int index = -1;

        if (NULL == CMapDataExt::TileData)
        {
            handleExit();
            return;
        }

        auto getSuitableBendy = [&tileSet, &getOppositeDirection, &opposite, &distance, &SmallDistance, &LargeDistance](bool lastSide, int lastDirection, int direction)
        {
            bool met = false;
            for (int i = 0; i < 6; i++)
            {
                if (tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction1 == direction && tileSet.ConnectedTile[i].Side0 == lastSide)
                {
                    met = true;
                    opposite = false;
                }
                else if (tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction0 == direction && tileSet.ConnectedTile[i].Side1 == lastSide)
                {
                    met = true;
                    opposite = true;
                }
                if (met)
                {
                    return i;
                }
            }
            return -1;
        };

        //        7 
        //     6     0
        //  5           1
        //     4     2
        //        3

        int loop = 0;
        while (cliffConnectionTiles.empty())
        {
            loop++;
            if (CViewObjectsExt::LastPlacedCT.Index == -1)
            {
                if (facing == 2)
                {
                    index = 0;
                }
                else if (facing == 4)
                {
                    index = 1;
                }
                else if (facing == 6)
                {
                    opposite = true;
                    index = 0;
                }
                else if (facing == 0)
                {
                    opposite = true;
                    index = 1;
                }
                else
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                index = getSuitableBendy(CViewObjectsExt::LastPlacedCT.GetNextSide(), CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
            }

            if (CViewObjectsExt::NextCTHeightOffset > 0)
            {
                if (index == 0)
                {
                    if (opposite)
                        index = 8;
                    else
                        index = 6;
                }
                else if (index == 1)
                {
                    if (opposite)
                        index = 9;
                    else
                        index = 7;
                }
            }
            else if (CViewObjectsExt::NextCTHeightOffset < 0)
            {
                if (index == 0)
                {
                    if (opposite)
                        index = 6;
                    else
                        index = 8;
                }
                else if (index == 1)
                {
                    if (opposite)
                        index = 7;
                    else
                        index = 9;
                }
            }
            if (index >= 6)
                thisTileHeightOffest = true;

            if (CViewObjectsExt::LastSuccessfulIndex == -1 && index == -1)
            {
                handleExit();
                return;
            }

            if (index < 0)
            {
                if (LastSuccessfulIndex < 0 || LastSuccessfulIndex >= tileSet.ConnectedTile.size()
                    || getOppositeDirection(LastPlacedCT.GetNextDirection())
                        != tileSet.ConnectedTile[LastSuccessfulIndex].GetThisDirection(LastSuccessfulOpposite))
                {
                    handleExit();
                    return;
                }

                opposite = CViewObjectsExt::LastSuccessfulOpposite;
                index = CViewObjectsExt::LastSuccessfulIndex;
                if (CViewObjectsExt::LastSuccessfulHeightOffset != 0 || tileSet.ConnectedTile[index].HeightAdjust != 0)
                {
                    handleExit();
                    return;
                }
            }
            else
            {
                CViewObjectsExt::LastSuccessfulOpposite = opposite;
                CViewObjectsExt::LastSuccessfulIndex = index;
            }


            if (!tileSet.ConnectedTile[index].TileIndices.empty())
                for (auto ti : tileSet.ConnectedTile[index].TileIndices)
                {
                    cliffConnectionTiles.push_back(ti + tileSet.StartTile);
                }

            if (loop > 3)
            {
                handleExit();
                return;
            }
        }

        if (index == 0 || index == 1)
            MultiPlaceDirection = facing;

        if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 1)
        {
            offsetConnectX -= 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 2)
        {
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 3)
        {
            offsetConnectX += 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 4)
        {
            offsetConnectX += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 5)
        {
            offsetConnectX += 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 6)
        {
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 7)
        {
            offsetConnectX -= 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 0)
        {
            offsetConnectX -= 1;
        }

        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];
        if (!AutoConnect::PickVariant(cliffConnectionTiles, index, facing, place))
        {
            handleExit();
            return;
        }


        if (opposite)
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y;
        }
        else
        {
            offsetConnectX -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X;
            offsetConnectY -= CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y;
        }

        thisTile = CMapDataExt::TileData[CViewObjectsExt::CliffConnectionTile];
    }
    else if (tileSet.Type == ConnectedTileSetTypes::RailRoad)
    {
        int index = -1;
        auto getSuitableBendy = [&tileSet, &getOppositeDirection, &opposite, &distance, &SmallDistance, &LargeDistance](int lastDirection, int direction)
        {
            bool met = false;
            for (int i = 0; i < tileSet.ConnectedTile.size(); i++)
            {
                if (tileSet.ConnectedTile[i].Direction0 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction1 == direction)
                {
                    met = true;
                    opposite = false;
                }
                else if (tileSet.ConnectedTile[i].Direction1 == getOppositeDirection(lastDirection) && tileSet.ConnectedTile[i].Direction0 == direction)
                {
                    met = true;
                    opposite = true;
                }
                if (met)
                {
                    return i;
                }
            }
            return -1;
        };
        if (CViewObjectsExt::LastPlacedCT.Index == -1)
        {
            if (facing == 0)
            {
                index = 2;
            }
            else if (facing == 1)
            {
                index = 1;
            }
            else if (facing == 2)
            {
                index = 3;
            }
            else if (facing == 3)
            {
                opposite = true;
                index = 0;
            }
            else if (facing == 4)
            {
                opposite = true;
                index = 2;
            }
            else if (facing == 5)
            {
                opposite = true;
                index = 1;
            }
            else if (facing == 6)
            {
                opposite = true;
                index = 3;
            }
            else if (facing == 7)
            {
                index = 0;
            }
        }
        else
        {
            index = getSuitableBendy(CViewObjectsExt::LastPlacedCT.GetNextDirection(), facing);
        }

        if (index < 0)
        {
            if (LastSuccessfulIndex < 0 || LastSuccessfulIndex >= tileSet.ConnectedTile.size()
                || getOppositeDirection(LastPlacedCT.GetNextDirection())
                    != tileSet.ConnectedTile[LastSuccessfulIndex].GetThisDirection(LastSuccessfulOpposite))
            {
                handleExit();
                return;
            }

            opposite = CViewObjectsExt::LastSuccessfulOpposite;
            index = CViewObjectsExt::LastSuccessfulIndex;
            if (CViewObjectsExt::LastSuccessfulHeightOffset != 0 || tileSet.ConnectedTile[index].HeightAdjust != 0)
            {
                handleExit();
                return;
            }
        }
        else
        {
            CViewObjectsExt::LastSuccessfulOpposite = opposite;
            CViewObjectsExt::LastSuccessfulIndex = index;
        }

        if (!tileSet.ConnectedTile[index].TileIndices.empty())
        {
            CViewObjectsExt::CliffConnectionTile = tileSet.ConnectedTile[index].TileIndices[0] + tileSet.StartTile;
        }
        else
        {
            handleExit();
            return;
        }
        CViewObjectsExt::ThisPlacedCT = tileSet.ConnectedTile[index];

        if (getOppositeDirection(CViewObjectsExt::LastPlacedCT.GetNextDirection(false))
            == CViewObjectsExt::LastPlacedCT.GetNextDirection(true)) // straight track
        {
            if (CViewObjectsExt::LastPlacedCT.Index == CViewObjectsExt::ThisPlacedCT.Index)
            {
                if (CViewObjectsExt::LastPlacedCT.GetNextDirection() != facing)
                {
                    handleExit();
                    return;
                }
            }
        }

        if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 1)
        {
            offsetConnectX -= 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 2)
        {
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 3)
        {
            offsetConnectX += 1;
            offsetConnectY += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 4)
        {
            offsetConnectX += 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 5)
        {
            offsetConnectX += 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 6)
        {
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 7)
        {
            offsetConnectX -= 1;
            offsetConnectY -= 1;
        }
        else if (tileSet.ConnectedTile[index].GetNextDirection(opposite) == 0)
        {
            offsetConnectX -= 1;
        }

        std::map<int, byte> tmpOverlayDatas;
        std::map<int, word> tmpOverlays;
        if (0 <= CViewObjectsExt::CliffConnectionTile &&
            (!ExtConfigs::ExtOverlays && CViewObjectsExt::CliffConnectionTile < 256)
            || (ExtConfigs::ExtOverlays && CViewObjectsExt::CliffConnectionTile < 65536))
        {
            const int originX = CliffConnectionCoord.X - ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX;
            const int originY = CliffConnectionCoord.Y - ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY;
            auto addOverlay = [&](int x, int y)
            {
                const int pos = AutoConnect::CellPosition(originX + x, originY + y);
                if (pos >= 0 && pos < mapData.CellDataCount)
                {
                    tmpOverlayDatas[pos] = mapData.GetCellAt(pos)->OverlayData;
                    tmpOverlays[pos] = CMapDataExt::CellDataExts[pos].NewOverlay;
                }
                else if (AutoConnect::g_Trial)
                    AutoConnect::g_Trial->OutsideMap = true;
            };
            int repeat = 1;
            if (facing == 0 && index == 2)
            {
                repeat = std::max(abs(CViewObjectsExt::CliffConnectionCoord.X - cursor.X), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(-i, 0);
                }
            }
            else if (facing == 4 && index == 2)
            {
                repeat = std::max(abs(CViewObjectsExt::CliffConnectionCoord.X - cursor.X), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(i, 0);
                }
            }
            else if (facing == 2 && index == 3)
            {
                repeat = std::max(abs(CViewObjectsExt::CliffConnectionCoord.Y - cursor.Y), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(0, i);
                }
            }
            else if (facing == 6 && index == 3)
            {
                repeat = std::max(abs(CViewObjectsExt::CliffConnectionCoord.Y - cursor.Y), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(0, -i);
                }
            }
            else if (facing == 1 && index == 1)
            {
                repeat = std::max(abs(((CViewObjectsExt::CliffConnectionCoord.X - CViewObjectsExt::CliffConnectionCoord.Y)
                    - (cursor.X - cursor.Y)) / 2), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(-i, i);
                }
            }
            else if (facing == 5 && index == 1)
            {
                repeat = std::max(abs(((CViewObjectsExt::CliffConnectionCoord.X - CViewObjectsExt::CliffConnectionCoord.Y)
                    - (cursor.X - cursor.Y)) / 2), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(i, -i);
                }
            }
            else if (facing == 7 && index == 0)
            {
                repeat = std::max(abs(((CViewObjectsExt::CliffConnectionCoord.X + CViewObjectsExt::CliffConnectionCoord.Y)
                    - (cursor.X + cursor.Y)) / 2), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(-i, -i);
                }
            }
            else if (facing == 3 && index == 0)
            {
                repeat = std::max(abs(((CViewObjectsExt::CliffConnectionCoord.X + CViewObjectsExt::CliffConnectionCoord.Y)
                    - (cursor.X + cursor.Y)) / 2), 1);
                for (int i = 0; i < repeat; ++i)
                {
                    addOverlay(i, i);
                }
            }
            else
            {
                addOverlay(0, 0);
            }

            if (place && !AutoConnect::g_Trial)
            {
                int l = CMapData::Instance->MapWidthPlusHeight; int t = CMapData::Instance->MapWidthPlusHeight; int r = 0; int b = 0;
                for (const auto& [pos, _] : tmpOverlays)
                {
                    int x = CMapData::Instance->GetXFromCoordIndex(pos);
                    int y = CMapData::Instance->GetYFromCoordIndex(pos);
                    if (x < l) l = x;
                    if (y < t) t = y;
                    if (x > r) r = x;
                    if (y > b) b = y;
                }
                // expand 1 size for ore
                mapData.SaveUndoRedoData(true,
                    l - 1,
                    t - 1,
                    r + 2,
                    b + 2
                );
            }

            if (auto trial = AutoConnect::g_Trial)
            {
                // virtual placement: collect overlay writes into the trial segment
                for (const auto& [pos, _] : tmpOverlays)
                {
                    trial->Writes.Overlays[pos] = { CViewObjectsExt::CliffConnectionTile, 0 };
                }
            }
            else
            {
                for (const auto& [pos, _] : tmpOverlays)
                {
                    CMapDataExt::GetExtension()->SetNewOverlayAt(pos, CViewObjectsExt::CliffConnectionTile);
                    CMapData::Instance->SetOverlayDataAt(pos, 0);
                    if (AutoConnect::g_ManualWrites)
                        AutoConnect::g_ManualWrites->Overlays[pos] = { CViewObjectsExt::CliffConnectionTile, 0 };
                }
            }

            offsetConnectX *= repeat;
            offsetConnectY *= repeat;
            if (!AutoConnect::g_Trial)
                ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);

            if (place)
            {
                if (CViewObjectsExt::PlaceConnectedTile_Start)
                    CViewObjectsExt::PlaceConnectedTile_Start = false;
                CViewObjectsExt::LastCTTile = CViewObjectsExt::CliffConnectionTile;

                CViewObjectsExt::LastPlacedCT = CViewObjectsExt::ThisPlacedCT;
                CViewObjectsExt::LastPlacedCT.Opposite = opposite;
                CViewObjectsExt::NextCTHeightOffset = 0;

                if (opposite)
                {
                    CViewObjectsExt::CliffConnectionCoord.X += offsetConnectX + offsetPlaceX + CViewObjectsExt::LastPlacedCT.ConnectionPoint0.X;
                    CViewObjectsExt::CliffConnectionCoord.Y += offsetConnectY + offsetPlaceY + CViewObjectsExt::LastPlacedCT.ConnectionPoint0.Y;
                }
                else
                {
                    CViewObjectsExt::CliffConnectionCoord.X += offsetConnectX + offsetPlaceX + CViewObjectsExt::LastPlacedCT.ConnectionPoint1.X;
                    CViewObjectsExt::CliffConnectionCoord.Y += offsetConnectY + offsetPlaceY + CViewObjectsExt::LastPlacedCT.ConnectionPoint1.Y;
                }

            }
            else
            {
                for (const auto& [pos, ovr] : tmpOverlays)
                {
                    CMapDataExt::GetExtension()->SetNewOverlayAt(pos, ovr);
                }
                for (const auto& [pos, overd] : tmpOverlayDatas)
                {
                    CMapData::Instance->SetOverlayDataAt(pos, overd);
                }
            }
        }

        handleExit();
        return;
    }

    if (CViewObjectsExt::NextCTHeightOffset <= 0 && !thisTileHeightOffest)
    {
        CViewObjectsExt::HeightChanged = false;
        CViewObjectsExt::CliffConnectionHeightAdjust = 0;
    }

    if (CViewObjectsExt::NextCTHeightOffset < 0 && thisTileHeightOffest)
    {
        CViewObjectsExt::CliffConnectionHeightAdjust = -1;
        CViewObjectsExt::HeightChanged = true;
    }

    if (CViewObjectsExt::LastPlacedCT.GetNextHeightOffset() > 0)
    {
        CViewObjectsExt::CliffConnectionHeightAdjust = 1;
        CViewObjectsExt::HeightChanged = true;
    }

    if (CViewObjectsExt::CliffConnectionHeightAdjust == 1 && thisTileHeightOffest && CViewObjectsExt::NextCTHeightOffset < 0)
    {
        CViewObjectsExt::CliffConnectionHeightAdjust = 0;
        CViewObjectsExt::HeightChanged = true;
    }

    if (CViewObjectsExt::LastPlacedCT.GetNextHeightOffset() == 0 && !thisTileHeightOffest)
        CViewObjectsExt::CliffConnectionHeightAdjust = 0;

    int thisTileHeight = thisTile.Height;
    int thisTileWidth = thisTile.Width;
    int HorizontalLoop = 1;

    if (MultiPlaceDirection == 0 || MultiPlaceDirection == 4)
    {
        if (opposite)
            offsetPlaceX -= thisTileHeight * (distanceX - 1);
        else
            offsetConnectX += thisTileHeight * (distanceX - 1);
        thisTileHeight *= distanceX;
    }
    if (MultiPlaceDirection == 2 || MultiPlaceDirection == 6)
    {
        if (opposite)
            offsetPlaceY -= thisTileWidth * (distanceY - 1);
        else
            offsetConnectY += thisTileWidth * (distanceY - 1);
        HorizontalLoop = distanceY / thisTileWidth;
    }


    if (place && !AutoConnect::g_Trial
        && tileSet.Type != ConnectedTileSetTypes::Cliff && tileSet.Type != ConnectedTileSetTypes::CityCliff && tileSet.Type != ConnectedTileSetTypes::IceCliff)
    {
        if (MultiPlaceDirection == 0)
            mapData.SaveUndoRedoData(true,
                CViewObjectsExt::CliffConnectionCoord.X - thisTileHeight - 1,
                CViewObjectsExt::CliffConnectionCoord.Y - thisTile.Width - 1,
                CViewObjectsExt::CliffConnectionCoord.X + thisTile.Height + 1,
                CViewObjectsExt::CliffConnectionCoord.Y + thisTile.Width + 1
            );
        else if (MultiPlaceDirection == 4)
            mapData.SaveUndoRedoData(true,
                CViewObjectsExt::CliffConnectionCoord.X - thisTile.Height - 1,
                CViewObjectsExt::CliffConnectionCoord.Y - thisTile.Width - 1,
                CViewObjectsExt::CliffConnectionCoord.X + thisTileHeight + 1,
                CViewObjectsExt::CliffConnectionCoord.Y + thisTile.Width + 1
            );
        else if (MultiPlaceDirection == 2)
            mapData.SaveUndoRedoData(true,
                CViewObjectsExt::CliffConnectionCoord.X - thisTile.Height - 1,
                CViewObjectsExt::CliffConnectionCoord.Y - thisTile.Width - 1,
                CViewObjectsExt::CliffConnectionCoord.X + thisTile.Height + 1,
                CViewObjectsExt::CliffConnectionCoord.Y + thisTile.Width * HorizontalLoop + 1
            );
        else if (MultiPlaceDirection == 6)
            mapData.SaveUndoRedoData(true,
                CViewObjectsExt::CliffConnectionCoord.X - thisTile.Height - 1,
                CViewObjectsExt::CliffConnectionCoord.Y - thisTile.Width * HorizontalLoop - 1,
                CViewObjectsExt::CliffConnectionCoord.X + thisTile.Height + 1,
                CViewObjectsExt::CliffConnectionCoord.Y + thisTile.Width + 1
            );
        else
            mapData.SaveUndoRedoData(true,
                CViewObjectsExt::CliffConnectionCoord.X - thisTile.Height - 1,
                CViewObjectsExt::CliffConnectionCoord.Y - thisTile.Width - 1,
                CViewObjectsExt::CliffConnectionCoord.X + thisTile.Height + 1,
                CViewObjectsExt::CliffConnectionCoord.Y + thisTile.Width + 1
            );
    }
    for (int k = 0; k < HorizontalLoop; k++)
    {
        for (int i = 0; i < thisTileHeight; i++)
        {
            for (int j = 0 + thisTileWidth * k; j < thisTileWidth * (k + 1); j++)
            {
                if (thisTile.TileBlockDatas[subPos].ImageData != NULL)
                {
                    int dwpos, x, y;
                    if (opposite)
                    {
                        x = CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX;
                        y = CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY;

                    }
                    else
                    {
                        x = CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX;
                        y = CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY;
                    }
                    if (CMapDataExt::IsCoordInFullMap(x, y))
                    {
                        dwpos = y * mapData.MapWidthPlusHeight + x;
                        AutoConnect_WriteCell(tmpCellDatas, cellDatas, dwpos, CViewObjectsExt::CliffConnectionTile, subPos,
                            CViewObjectsExt::CliffConnectionHeight + thisTile.TileBlockDatas[subPos].Height + CViewObjectsExt::CliffConnectionHeightAdjust);
                    }
                    else if (AutoConnect::g_Trial)
                        AutoConnect::g_Trial->OutsideMap = true;
                }
                subPos++;

                if (subPos >= thisTile.TileBlockCount)
                    subPos = 0;
            }
        }
    }
    if (!AutoConnect::g_Trial)
        ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);

    if (!place)
    {
        //undo
        subPos = 0;
        if (dwposFix > -1)
        {
            if (dwposFix >= 0 && dwposFix < mapData.CellDataCount && tmpCellDatas.find(dwposFix) != tmpCellDatas.end())
            {
                cellDatas[dwposFix] = tmpCellDatas[dwposFix];
            }
        }
        if (dwposFix2 > -1)
        {
            if (dwposFix2 >= 0 && dwposFix2 < mapData.CellDataCount && tmpCellDatas.find(dwposFix2) != tmpCellDatas.end())
            {
                cellDatas[dwposFix2] = tmpCellDatas[dwposFix2];
            }
        }
        for (int k = 0; k < HorizontalLoop; k++)
        {
            for (int i = 0; i < thisTileHeight; i++)
            {
                for (int j = 0 + thisTileWidth * k; j < thisTileWidth * (k + 1); j++)
                {
                    if (thisTile.TileBlockDatas[subPos].ImageData != NULL)
                    {
                        int dwpos, x, y;
                        if (opposite)
                        {
                            x = CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX;
                            y = CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY;

                        }
                        else
                        {
                            x = CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX;
                            y = CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY;
                        }
                        if (CMapDataExt::IsCoordInFullMap(x, y))
                        {
                            dwpos = y * mapData.MapWidthPlusHeight + x;
                            if (dwpos >= 0 && dwpos < mapData.CellDataCount
                                && tmpCellDatas.find(dwpos) != tmpCellDatas.end())
                            {
                                cellDatas[dwpos] = tmpCellDatas[dwpos];
                            }
                        }
                    }
                    subPos++;

                    if (subPos >= thisTile.TileBlockCount)
                        subPos = 0;
                }
            }
        }
    }

    if (place)
    {
        //update mapPreview
        if (CViewObjectsExt::PlaceConnectedTile_Start)
            CViewObjectsExt::PlaceConnectedTile_Start = false;
        subPos = 0;
        int idx = 0;
        if (!AutoConnect::g_Trial)
        {
            if (dwposFix > -1)
            {
                CMapData::Instance->UpdateMapPreviewAt(dwposFix % mapData.MapWidthPlusHeight, dwposFix / mapData.MapWidthPlusHeight);
                idx++;
            }
            if (dwposFix2 > -1)
            {
                CMapData::Instance->UpdateMapPreviewAt(dwposFix2 % mapData.MapWidthPlusHeight, dwposFix2 / mapData.MapWidthPlusHeight);
                idx++;
            }
            for (int k = 0; k < HorizontalLoop; k++)
            {
                for (int i = 0; i < thisTileHeight; i++)
                {
                    for (int j = 0 + thisTileWidth * k; j < thisTileWidth * (k + 1); j++)
                    {
                        if (thisTile.TileBlockDatas[subPos].ImageData != NULL)
                        {
                            int dwpos;
                            if (opposite)
                            {
                                dwpos = (CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.Y + offsetPlaceY) * mapData.MapWidthPlusHeight + CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint1.X + offsetPlaceX;
                            }
                            else
                            {
                                dwpos = (CliffConnectionCoord.Y + j - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.Y + offsetPlaceY) * mapData.MapWidthPlusHeight + CliffConnectionCoord.X + i - CViewObjectsExt::ThisPlacedCT.ConnectionPoint0.X + offsetPlaceX;
                            }
                            CMapData::Instance->UpdateMapPreviewAt(dwpos % mapData.MapWidthPlusHeight, dwpos / mapData.MapWidthPlusHeight);
                            idx++;
                        }
                        subPos++;

                        if (subPos >= thisTile.TileBlockCount)
                            subPos = 0;
                    }
                }
            }
        }


        CViewObjectsExt::LastCTTile = CViewObjectsExt::CliffConnectionTile;

        CViewObjectsExt::LastPlacedCT = CViewObjectsExt::ThisPlacedCT;
        CViewObjectsExt::LastPlacedCT.Opposite = opposite;
        CViewObjectsExt::LastSuccessfulHeightOffset = CViewObjectsExt::CliffConnectionHeightAdjust;
        CViewObjectsExt::NextCTHeightOffset = 0;
        CViewObjectsExt::HeightChanged = false;

        CViewObjectsExt::CliffConnectionHeight += CViewObjectsExt::CliffConnectionHeightAdjust;

        if (opposite)
        {
            CViewObjectsExt::CliffConnectionCoord.X += offsetConnectX + offsetPlaceX + CViewObjectsExt::LastPlacedCT.ConnectionPoint0.X;
            CViewObjectsExt::CliffConnectionCoord.Y += offsetConnectY + offsetPlaceY + CViewObjectsExt::LastPlacedCT.ConnectionPoint0.Y;
        }
        else
        {
            CViewObjectsExt::CliffConnectionCoord.X += offsetConnectX + offsetPlaceX + CViewObjectsExt::LastPlacedCT.ConnectionPoint1.X;
            CViewObjectsExt::CliffConnectionCoord.Y += offsetConnectY + offsetPlaceY + CViewObjectsExt::LastPlacedCT.ConnectionPoint1.Y;
        }

    }
    CViewObjectsExt::IsInPlaceCliff_OnMouseMove = false;
    return;
}

namespace AutoConnect
{
    static constexpr int DirX[] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    static constexpr int DirY[] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static constexpr double ClosureRadius = 3.0;
    static constexpr double TargetRadius = 2.0;

    static double Dist(MapCoord a, MapCoord b)
    {
        const double dx = a.X - b.X;
        const double dy = a.Y - b.Y;
        return sqrt(dx * dx + dy * dy);
    }

    static double LateralOffset(MapCoord start, MapCoord target, MapCoord point)
    {
        const double dx = target.X - start.X;
        const double dy = target.Y - start.Y;
        const double length = sqrt(dx * dx + dy * dy);
        return length > 0.0 ? (dx * (point.Y - start.Y) - dy * (point.X - start.X)) / length : 0.0;
    }

    static const ConnectedTileSet* GetCurrentTileSet()
    {
        const auto& selections = CViewObjectsExt::TreeView_ConnectedTileMap;
        const auto& sets = CViewObjectsExt::ConnectedTileSets;
        const auto info = selections.find(CIsoView::CurrentCommand->Type);
        if (info == selections.end() || info->second.Index < 0 || info->second.Index >= sets.size())
            return nullptr;
        return &sets[info->second.Index];
    }

    struct PlanOptions
    {
        TerrainFamily Family;
        bool FourDirections;
        bool Rail;
        bool Vary;
        double Weave;
        int Backtrack;
    };

    static PlanOptions OptionsFor(const ConnectedTileSet& set)
    {
        return { FamilyOf(set.Type), set.Type == CViewObjectsExt::Highway
            || set.Type == CViewObjectsExt::PaveShore || set.Type == CViewObjectsExt::SpecialPaveShore,
            set.Type == CViewObjectsExt::RailRoad, set.AutoSingleVariantPenalty, set.AutoWeaveAmplitude, set.AutoBacktrackSteps };
    }

    static bool Occupies(const TileWrites& writes, int pos)
    {
        return writes.Cells.contains(pos) || writes.FixCells.contains(pos) || writes.Overlays.contains(pos);
    }

    static const CellData* WrittenTerrain(const TileWrites& writes, int pos)
    {
        const auto body = writes.Cells.find(pos);
        if (body != writes.Cells.end())
            return &body->second;
        const auto fix = writes.FixCells.find(pos);
        return fix != writes.FixCells.end() ? &fix->second : nullptr;
    }

    static bool SameTerrain(const CellData& a, const CellData& b)
    {
        return a.TileIndex == b.TileIndex && a.TileIndexHiPart == b.TileIndexHiPart
            && a.TileSubIndex == b.TileSubIndex && a.Height == b.Height;
    }

    static bool SameEndpoint(const SegmentState& a, const SegmentState& b)
    {
        return a.Anchor == b.Anchor && a.Height == b.Height && a.LastCT.Index == b.LastCT.Index
            && a.LastCT.Opposite == b.LastCT.Opposite && a.LastCT.GetNextDirection() == b.LastCT.GetNextDirection()
            && a.LastCT.GetNextSide() == b.LastCT.GetNextSide();
    }

    static bool SameFootprint(const std::map<int, CellData>& a, const std::map<int, CellData>& b)
    {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
            [](const auto& left, const auto& right) {
                return left.first == right.first && SameTerrain(left.second, right.second);
            });
    }

    static bool PrepareSeam(Segment& seam, const Segment& first)
    {
        if (!SameEndpoint(seam.After, first.After) || seam.After.LastCTTile != first.After.LastCTTile
            || !SameFootprint(seam.Cells, first.Cells) || seam.Overlays != first.Overlays)
            return false;

        // Reuse the original first piece, including its decorative alternates.
        for (auto& [pos, cell] : seam.Cells)
            cell = first.Cells.at(pos);
        for (auto& [pos, cell] : seam.FixCells)
            if (auto original = WrittenTerrain(first, pos))
                cell = *original;
        return true;
    }

    static bool OccupiedTerrain(const Session& session, const CellData& cell, int pos, TerrainFamily family)
    {
        return Occupies(session.Committed, pos) || (TraitsOf(cell.TileIndex).Families & family);
    }

    static bool BlockedAt(const Session& session, MapCoord point, TerrainFamily family)
    {
        if (!CMapDataExt::IsCoordInFullMap(point))
            return true;
        auto& map = CMapData::Instance();
        const int pos = map.GetCoordIndex(point.X, point.Y);
        return pos < 0 || pos >= map.CellDataCount || CMapDataExt::IsHiddenCell(&map.CellDatas[pos])
            || OccupiedTerrain(session, map.CellDatas[pos], pos, family);
    }

    static bool CrossesObstacle(const Session& session, MapCoord target, TerrainFamily family, int endMargin = 0)
    {
        const int dx = target.X - session.Start.X;
        const int dy = target.Y - session.Start.Y;
        const int steps = std::max(abs(dx), abs(dy));
        for (int i = 3; i <= steps - endMargin; ++i)
        {
            const double t = static_cast<double>(i) / steps;
            const MapCoord point{ session.Start.X + static_cast<int>(std::lround(dx * t)),
                session.Start.Y + static_cast<int>(std::lround(dy * t)) };
            if (BlockedAt(session, point, family))
                return true;
        }
        return false;
    }

    static bool FitsMap(const Session& session, const Segment& segment, TerrainFamily family,
        const Segment* seam, const auto& earlierOccupies)
    {
        const auto& map = CMapData::Instance();
        auto allowed = [&](int pos, bool overlay)
        {
            if (pos < 0 || pos >= map.CellDataCount)
                return false;
            auto& cell = map.CellDatas[pos];
            if (CMapDataExt::IsHiddenCell(&cell))
                return false;

            if (seam)
            {
                if (!overlay)
                {
                    if (const auto first = WrittenTerrain(*seam, pos))
                        return SameTerrain(cell, *first);
                }
                else if (const auto first = seam->Overlays.find(pos); first != seam->Overlays.end())
                {
                    return first->second == std::pair<int, int>(CMapDataExt::CellDataExts[pos].NewOverlay, cell.OverlayData);
                }
            }

            return !earlierOccupies(pos) && !OccupiedTerrain(session, cell, pos, family);
        };
        for (const auto& [pos, _] : segment.Cells)
            if (!allowed(pos, false))
                return false;
        for (const auto& [pos, _] : segment.FixCells)
            if (!allowed(pos, false))
                return false;
        for (const auto& [pos, _] : segment.Overlays)
            if (!allowed(pos, true))
                return false;
        return true;
    }

    static bool RunTrial(const SegmentState& before, MapCoord cursor, PlacementTrial& trial, Segment& segment, int& budget)
    {
        if (budget <= 0)
            return false;
        --budget;
        RestoreState(before);
        {
            ScopedTrial scope(trial);
            CViewObjectsExt::PlaceConnectedTile_OnMouseMove(cursor.X, cursor.Y, true);
        }
        if (trial.OutsideMap || segment.Empty() || CViewObjectsExt::CliffConnectionCoord == before.Anchor)
            return false;
        CaptureState(segment.After);
        return true;
    }

    static std::vector<Segment> Probe(const SegmentState& before, const PieceHistory& recent,
        MapCoord cursor, const Segment* first, int& budget)
    {
        std::vector<Segment> candidates;
        if (cursor == before.Anchor || !CMapDataExt::IsCoordInFullMap(cursor))
            return candidates;

        auto probe = [&](int shape, std::vector<int>* alternatives)
        {
            Segment segment;
            PlacementTrial trial{ segment, recent, shape, -1 };
            const bool placed = RunTrial(before, cursor, trial, segment, budget);
            if (alternatives)
                *alternatives = std::move(trial.Shapes);
            if (!placed || (shape >= 0 && segment.After.LastCT.Index != shape))
                return;

            if (first && SameEndpoint(segment.After, first->After) && segment.After.LastCTTile != first->After.LastCTTile)
            {
                Segment seam;
                PlacementTrial seamTrial{ seam, recent, shape, first->After.LastCTTile };
                if (RunTrial(before, cursor, seamTrial, seam, budget) && seam.After.LastCTTile == first->After.LastCTTile)
                    candidates.push_back(std::move(seam));
            }
            candidates.push_back(std::move(segment));
        };

        std::vector<int> alternatives;
        probe(-1, &alternatives);
        const int shape = candidates.empty() ? -1 : candidates.back().After.LastCT.Index;
        for (int alternate : alternatives)
            if (alternate != shape && budget > 0)
                probe(alternate, nullptr);
        return candidates;
    }

    enum class DirectionSearch { Forward, ExceptReverse, Full };

    static int FacingAwayFrom(MapCoord point, MapCoord target)
    {
        return (CMapDataExt::GetFacing(point, target) + 4) % 8;
    }

    static std::vector<MapCoord> ProbeCursors(MapCoord anchor, MapCoord target, const PlanOptions& options, DirectionSearch search)
    {
        const int stride = options.FourDirections ? 2 : 1;
        const int ideal = options.FourDirections ? CMapDataExt::GetFacing4(anchor, target)
            : CMapDataExt::GetFacing(anchor, target);
        const int lengths[] = { options.Rail ? 1 : 2, options.FourDirections ? 4 : 5, options.Rail ? 6 : 10 };

        std::vector<MapCoord> cursors;
        cursors.reserve(search == DirectionSearch::Forward ? 10 : 25);
        auto add = [&](MapCoord point)
        {
            if (point != anchor && std::find(cursors.begin(), cursors.end(), point) == cursors.end())
                cursors.push_back(point);
        };
        if (Dist(anchor, target) <= lengths[2])
            add(target);

        const int offsets[] = { 0, 1, -1, 2, -2, 3, -3, 4 };
        const int directions = search == DirectionSearch::Forward ? 3
            : 8 / stride - (search == DirectionSearch::ExceptReverse ? 1 : 0);
        for (int i = 0; i < directions; ++i)
        {
            const int direction = (ideal + offsets[i] * stride + 8) % 8;
            // In four-direction mode +2 is the reverse direction and -2 is equivalent.
            for (int length : lengths)
            {
                for (int delta = length; delta > 0; --delta)
                {
                    const MapCoord probe{ anchor.X + DirX[direction] * delta, anchor.Y + DirY[direction] * delta };
                    if (CMapDataExt::IsCoordInFullMap(probe))
                    {
                        add(probe);
                        break;
                    }
                }
            }
        }
        return cursors;
    }

    static double RepeatScore(const PlanOptions& options, const PieceHistory& recent, const SegmentState& state)
    {
        if (!options.Vary)
            return 0.0;
        return 0.58 * PieceHistory::RepeatCost(recent.Shapes, state.LastCT.Index)
            + 0.28 * PieceHistory::RepeatCost(recent.Variants, state.LastCTTile);
    }

    static MapCoord FirstTileEntrance(const Session& session, const PlanOptions& options)
    {
        const auto& first = *session.First;
        if (first.Cells.empty() || options.FourDirections)
            return session.FlowStart;

        const auto& [pos, cell] = *first.Cells.begin();
        auto& map = CMapData::Instance();
        const int width = CMapDataExt::TileData[cell.TileIndex].Width;
        if (width <= 0)
            return session.FlowStart;
        const auto& piece = first.After.LastCT;
        const auto port = piece.Opposite ? piece.ConnectionPoint1 : piece.ConnectionPoint0;
        return { map.GetXFromCoordIndex(pos) - cell.TileSubIndex / width + port.X,
            map.GetYFromCoordIndex(pos) - cell.TileSubIndex % width + port.Y };
    }

    static const SegmentState& TailState(const Session& session)
    {
        return session.Segments.empty() ? session.SessionBefore : session.Segments.back().After;
    }

    static PieceHistory TailHistory(const Session& session)
    {
        return session.Segments.empty() ? RecentPieces(session) : session.Segments.back().Recent;
    }

    static void Append(Session& session, Segment segment, bool reuseFirst = false)
    {
        segment.Recent = TailHistory(session);
        if (!reuseFirst)
            segment.Recent.Push(segment.After, !segment.Cells.empty());
        MergeWrites(session.Merged, segment);
        session.Segments.push_back(std::move(segment));
    }

    static void RebuildMerged(Session& session)
    {
        session.Merged = {};
        for (const auto& segment : session.Segments)
            MergeWrites(session.Merged, segment);
    }

    static constexpr double BaseLateralWeight = 0.35;

    struct SpindleCorridor
    {
        MapCoord Start;
        double Length;
        double DirectionX;
        double DirectionY;
        double EndWidth;
        double MiddleWidth;

        SpindleCorridor(MapCoord start, MapCoord target, double amplitude)
            : Start(start), Length(Dist(start, target)),
              DirectionX((target.X - start.X) / Length), DirectionY((target.Y - start.Y) / Length),
              EndWidth(std::max(TargetRadius, amplitude * 0.8 + 0.5)),
              MiddleWidth(std::min(std::max(2.0, amplitude * 2.0) + 0.5, EndWidth + 0.13 * Length))
        {}

        double Along(MapCoord point) const
        {
            return DirectionX * (point.X - Start.X) + DirectionY * (point.Y - Start.Y);
        }

        double Offset(MapCoord point) const
        {
            return DirectionX * (point.Y - Start.Y) - DirectionY * (point.X - Start.X);
        }

        // Project each anchor onto the stroke to find its local width.
        double HalfWidthAt(MapCoord point) const
        {
            const double progress = std::clamp(Along(point) / Length, 0.0, 1.0);
            return std::lerp(EndWidth, MiddleWidth, 4.0 * progress * (1.0 - progress));
        }

        bool Contains(MapCoord point) const
        {
            return fabs(Offset(point)) <= HalfWidthAt(point);
        }
    };

    // A cell search supplies directions around obstacles. Actual tile footprints are still checked
    // by the placement trials, including the connection geometry and any junction writes.
    struct DetourGuide
    {
        static constexpr int Unreached = std::numeric_limits<int>::max();
        MapCoord Corner;
        int Width;
        int Height;
        std::vector<int> Costs;

        DetourGuide(const Session& session, MapCoord target, TerrainFamily family)
        {
            const auto start = session.Start;
            const int extent = CMapData::Instance->MapWidthPlusHeight - 1;
            const int padding = std::clamp(static_cast<int>(Dist(start, target) * 0.5), 24, 64);
            Corner = { std::max(0, std::min(start.X, target.X) - padding),
                std::max(0, std::min(start.Y, target.Y) - padding) };
            Width = std::min(extent, std::max(start.X, target.X) + padding) - Corner.X + 1;
            Height = std::min(extent, std::max(start.Y, target.Y) + padding) - Corner.Y + 1;
            Costs.assign(static_cast<size_t>(Width) * Height, Unreached);
            std::vector<signed char> passable(Costs.size(), -1);
            auto canPass = [&](MapCoord point)
            {
                const int index = Index(point);
                if (index < 0)
                    return false;
                auto& open = passable[index];
                if (open < 0)
                    open = !BlockedAt(session, point, family);
                return open != 0;
            };

            auto estimate = [&](MapCoord point)
            {
                const int dx = std::max(0, abs(point.X - start.X) - 1);
                const int dy = std::max(0, abs(point.Y - start.Y) - 1);
                return 4 * std::max(dx, dy) + 2 * std::min(dx, dy);
            };
            using Entry = std::tuple<int, int, int>;
            std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> pending;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                {
                    const MapCoord goal{ target.X + dx, target.Y + dy };
                    if (dx * dx + dy * dy <= TargetRadius * TargetRadius && canPass(goal))
                    {
                        const int index = Index(goal);
                        Costs[index] = 0;
                        pending.emplace(estimate(goal), 0, index);
                    }
                }

            int startCost = Unreached;
            int visited = 0;
            while (!pending.empty() && visited < 24000)
            {
                const auto [priority, cost, index] = pending.top();
                pending.pop();
                if (cost != Costs[index])
                    continue;
                if (startCost != Unreached && priority > startCost + 72)
                    break;
                ++visited;
                const MapCoord point{ Corner.X + index % Width, Corner.Y + index / Width };
                if (startCost == Unreached && abs(point.X - start.X) <= 1 && abs(point.Y - start.Y) <= 1)
                    startCost = cost;

                bool neighbors[8];
                for (int dir = 0; dir < 8; ++dir)
                    neighbors[dir] = canPass({ point.X + DirX[dir], point.Y + DirY[dir] });
                const int edgeCost = neighbors[0] && neighbors[2] && neighbors[4] && neighbors[6] ? 0 : 5;
                for (int dir = 0; dir < 8; ++dir)
                {
                    const bool diagonal = dir % 2 != 0;
                    if (!neighbors[dir] || (diagonal && (!neighbors[dir - 1] || !neighbors[(dir + 1) % 8])))
                        continue;
                    const MapCoord neighbor{ point.X + DirX[dir], point.Y + DirY[dir] };
                    const int next = Index(neighbor);
                    const int nextCost = cost + (diagonal ? 6 : 4) + edgeCost;
                    if (nextCost < Costs[next])
                    {
                        Costs[next] = nextCost;
                        pending.emplace(nextCost + estimate(neighbor), nextCost, next);
                    }
                }
            }
        }

        int Index(MapCoord point) const
        {
            const int x = point.X - Corner.X;
            const int y = point.Y - Corner.Y;
            return x >= 0 && x < Width && y >= 0 && y < Height ? y * Width + x : -1;
        }

        double Remaining(MapCoord point) const
        {
            const int index = Index(point);
            if (index >= 0 && Costs[index] != Unreached)
                return Costs[index] * 0.25;
            // A connection point can sit alongside its tile's footprint.
            double cost = std::numeric_limits<double>::infinity();
            for (int dir = 0; dir < 8; ++dir)
            {
                const int neighbor = Index({ point.X + DirX[dir], point.Y + DirY[dir] });
                if (neighbor >= 0 && Costs[neighbor] != Unreached)
                    cost = std::min(cost, Costs[neighbor] * 0.25 + 4.0);
            }
            return cost;
        }

        MapCoord Aim(MapCoord point, MapCoord target) const
        {
            if (Dist(point, target) <= 6.0)
                return target;
            double best = Remaining(point);
            for (int dir = 0; dir < 8; ++dir)
            {
                const MapCoord neighbor{ point.X + DirX[dir], point.Y + DirY[dir] };
                const double cost = Remaining(neighbor);
                if (cost < best)
                {
                    best = cost;
                    target = neighbor;
                }
            }
            return target;
        }
    };

    static double LateralDrift(const Session& session, const SpindleCorridor& spindle, MapCoord anchor, unsigned seed)
    {
        const auto count = session.Segments.size();
        const auto previous = count >= 2 ? session.Segments[count - 2].After.Anchor : session.Start;
        const double offset = spindle.Offset(anchor);
        const double momentum = (offset - spindle.Offset(previous)) / std::max(1.0, Dist(previous, anchor));
        const double position = offset / spindle.HalfWidthAt(anchor);

        // Let successive tiles carry a turn, with a stronger pull inward near the edge.
        // Mixing in the goal cell lets adjacent previews take different turns.
        unsigned roll = CoordSeed(anchor) ^ seed;
        roll = (roll ^ (roll >> 16)) * 2246822519u;
        const double variation = 2.0 * ((roll >> 16) / 65535.0) - 1.0;
        return 0.9 * momentum + 2.0 * variation * fabs(variation) - 1.2 * position * fabs(position);
    }

    static unsigned ExitDirectionBit(const Segment& segment)
    {
        return 1u << (segment.After.LastCT.GetNextDirection() & 7);
    }

    static bool Advance(Session& session, const PlanOptions& options, int& budget,
        DirectionSearch search = DirectionSearch::Forward, const SpindleCorridor* spindle = nullptr,
        unsigned triedStarts = 0, const DetourGuide* guide = nullptr)
    {
        const bool single = session.LastMode == PreviewMode::Single;
        const bool openPath = session.LastMode == PreviewMode::Path;
        const auto& before = TailState(session);
        const auto recent = TailHistory(session);
        const auto target = session.Target;
        const auto distance = Dist(before.Anchor, target);
        const double offset = spindle ? spindle->Offset(before.Anchor) : LateralOffset(session.Start, target, before.Anchor);
        const auto corridor = std::max(fabs(offset), std::max(2.0, options.Weave * 2.0)) + 0.5;
        const bool variesDirection = spindle && options.Family != Other && search == DirectionSearch::ExceptReverse;
        const double preferredOffset = options.Weave * 0.45 * sin(Dist(session.Start, before.Anchor) * 0.27);
        const unsigned blockedStarts = session.Segments.empty() ? triedStarts : 0;
        const auto aim = guide ? guide->Aim(before.Anchor, target) : target;
        const auto cursors = single ? std::vector<MapCoord>{ target }
            : ProbeCursors(before.Anchor, aim, options, blockedStarts ? DirectionSearch::Full : search);
        const int reverse = openPath && !guide ? FacingAwayFrom(before.Anchor, target) : -1;
        const int reverseOfStroke = openPath ? FacingAwayFrom(session.Start, target) : -1;
        const double remaining = guide ? guide->Remaining(before.Anchor) : distance;
        const unsigned previewSeed = openPath ? RouteSeed(session.Start, target) : 0;
        const double steering = variesDirection
            ? std::clamp((spindle->Length - 14.0) / 16.0, 0.0, 1.0)
                * std::clamp((distance - 8.0) / 9.0, 0.0, 1.0)
                * std::lerp(0.35, 1.0, std::clamp(spindle->Along(before.Anchor) / 7.0, 0.0, 1.0))
                * std::min(options.Weave / 3.0, 1.0)
            : 0.0;
        const double drift = steering > 0.0 ? LateralDrift(session, *spindle, before.Anchor, previewSeed) : 0.0;
        double bestScore = std::numeric_limits<double>::max();
        std::optional<Segment> best;
        for (const auto cursor : cursors)
        {
            if (budget <= 0)
                break;
            for (auto& candidate : Probe(before, recent, cursor, nullptr, budget))
            {
                if (blockedStarts & ExitDirectionBit(candidate))
                    continue;
                if (!candidate.Cells.empty() && !recent.AllowsShore(candidate.After.LastCTTile))
                    continue;
                const auto anchor = candidate.After.Anchor;
                const auto nextDistance = Dist(anchor, target);
                const auto lateral = spindle ? spindle->Offset(anchor) : LateralOffset(session.Start, target, anchor);
                const double allowed = spindle ? spindle->HalfWidthAt(anchor) : corridor;
                if (!single && !guide && fabs(lateral) > allowed)
                    continue;
                if (reverse >= 0 && CMapDataExt::GetFacing(before.Anchor, anchor) == reverse)
                    continue;
                // The open route may make progress over several placements.
                if (!single && !guide && !openPath && nextDistance >= distance)
                    continue;
                double routeCost = nextDistance + BaseLateralWeight * fabs(lateral - preferredOffset);
                if (guide)
                {
                    const double next = guide->Remaining(anchor);
                    if (nextDistance > TargetRadius && next >= remaining)
                        continue;
                    routeCost = nextDistance <= TargetRadius ? nextDistance : next + 0.12 * nextDistance;
                    if (nextDistance > TargetRadius)
                    {
                        const int exit = candidate.After.LastCT.GetNextDirection() & 7;
                        const MapCoord ahead{ anchor.X + DirX[exit], anchor.Y + DirY[exit] };
                        routeCost += 0.30 * std::clamp(guide->Remaining(ahead) - next + 1.0, 0.0, 5.0);
                    }
                }
                else if (steering > 0.0)
                {
                    // Score the motion of the tile itself. Distance still pulls the route forward,
                    // but a long forward tile does not automatically outrank a turn.
                    const double gain = distance - nextDistance;
                    const double step = Dist(before.Anchor, anchor);
                    const double direction = (1.6 * gain + 3.1 * drift * (lateral - offset)) / step;
                    const double driftCost = distance - 0.30 * gain - direction + 0.12 * fabs(lateral);
                    routeCost = std::lerp(routeCost, driftCost, steering);
                }
                double score = routeCost + RepeatScore(options, recent, candidate.After);
                if (openPath)
                {
                    const unsigned choice = (CoordSeed(anchor)
                        ^ static_cast<unsigned>(candidate.After.LastCT.Index) * 2246822519u ^ previewSeed) * 3266489917u;
                    score += (0.65 + 0.45 * steering) * ((choice >> 24) / 255.0);
                }
                if (openPath && nextDistance <= TargetRadius && CMapDataExt::IsCoordInFullMap(anchor))
                {
                    // Prefer a free exit for the next batch, including when the user wants to close the loop.
                    const int exit = CMapData::Instance->GetCoordIndex(anchor.X, anchor.Y);
                    if (Occupies(session.Merged, exit) || Occupies(session.Committed, exit) || Occupies(candidate, exit))
                        score += 5.0;
                    if (candidate.After.LastCT.GetNextDirection() == reverseOfStroke)
                        score += 3.0;
                }
                if (score < bestScore && FitsMap(session, candidate, options.Family, nullptr,
                    [&](int pos) { return Occupies(session.Merged, pos); }))
                {
                    bestScore = score;
                    best = std::move(candidate);
                }
            }
        }
        if (!best)
            return false;
        Append(session, std::move(*best));
        return true;
    }

    struct SearchNode
    {
        Segment Move;
        int Parent;
        double Score;
    };

    // A bounded search of the unfinished tail. Each branch retains its own footprint.
    static bool SearchTail(Session& session, const PlanOptions& options, int maxSteps, double detourGoal,
        const Segment* first, int& budget, const SpindleCorridor* spindle = nullptr, unsigned triedStarts = 0,
        const DetourGuide* guide = nullptr)
    {
        const auto outgoing = first ? (first->After.LastCT.GetThisDirection(first->After.LastCT.Opposite) + 4) % 8 : 0;
        const auto& startState = TailState(session);
        const auto origin = startState.Anchor;
        const auto target = first ? FirstTileEntrance(session, options) : session.Target;
        const bool openPath = session.LastMode == PreviewMode::Path;
        const auto search = openPath && !guide ? DirectionSearch::ExceptReverse : DirectionSearch::Full;
        const unsigned blockedStarts = session.Segments.empty() ? triedStarts : 0;
        std::vector<SearchNode> nodes;
        nodes.push_back({ {}, -1, 0.0 });
        nodes[0].Move.After = startState;
        nodes[0].Move.Recent = TailHistory(session);
        std::vector<int> frontier{ 0 };
        constexpr size_t beamWidth = 8;

        auto appendBranch = [&](int parent, Segment last, bool reuseFirst = false)
        {
            std::vector<int> path;
            for (; parent != 0; parent = nodes[parent].Parent)
                path.push_back(parent);
            for (auto it = path.rbegin(); it != path.rend(); ++it)
                Append(session, std::move(nodes[*it].Move));
            Append(session, std::move(last), reuseFirst);
        };

        for (int depth = 0; depth < maxSteps && budget > 0; ++depth)
        {
            std::vector<int> next;
            int reached = -1;
            for (int parent : frontier)
            {
                const auto before = nodes[parent].Move.After;
                const auto recent = nodes[parent].Move.Recent;
                auto earlierOccupies = [&](int pos)
                {
                    if (Occupies(session.Merged, pos))
                        return true;
                    for (int node = parent; node != 0; node = nodes[node].Parent)
                        if (Occupies(nodes[node].Move, pos))
                            return true;
                    return false;
                };

                const int reverse = openPath && !guide ? FacingAwayFrom(before.Anchor, session.Target) : -1;
                const unsigned blocked = parent == 0 ? blockedStarts : 0;
                const auto aim = guide ? guide->Aim(before.Anchor, target) : target;
                std::vector<int> siblings;
                for (const auto cursor : ProbeCursors(before.Anchor, aim, options, blocked ? DirectionSearch::Full : search))
                {
                    if (budget <= 0)
                        break;
                    for (auto& move : Probe(before, recent, cursor, first, budget))
                    {
                        if (blocked & ExitDirectionBit(move))
                            continue;
                        if (reverse >= 0 && CMapDataExt::GetFacing(before.Anchor, move.After.Anchor) == reverse)
                            continue;
                        if (first && PrepareSeam(move, *first))
                        {
                            if (recent.AllowsShoreClosure() && FitsMap(session, move, options.Family, first, earlierOccupies))
                            {
                                appendBranch(parent, std::move(move), true);
                                return true;
                            }
                            continue;
                        }
                        if (!move.Cells.empty() && !recent.AllowsShore(move.After.LastCTTile))
                            continue;
                        const auto anchor = move.After.Anchor;
                        const double distance = Dist(anchor, target);
                        const double remaining = guide && distance > TargetRadius ? guide->Remaining(anchor) : distance;
                        if (!std::isfinite(remaining))
                            continue;
                        if (spindle && !spindle->Contains(anchor))
                            continue;
                        if (first && depth + 1 == maxSteps)
                            continue;
                        if (!FitsMap(session, move, options.Family, nullptr, earlierOccupies))
                            continue;
                        const bool duplicate = std::any_of(siblings.begin(), siblings.end(), [&](int other)
                        {
                            const auto& old = nodes[other].Move;
                            return SameEndpoint(move.After, old.After) && move.After.LastCTTile == old.After.LastCTTile
                                && move.After.LastSuccessfulHeightOffset == old.After.LastSuccessfulHeightOffset
                                && SameFootprint(move.Cells, old.Cells) && SameFootprint(move.FixCells, old.FixCells)
                                && move.Overlays == old.Overlays;
                        });
                        if (duplicate)
                            continue;

                        move.Recent = recent;
                        move.Recent.Push(move.After, !move.Cells.empty());
                        const auto index = static_cast<int>(nodes.size());
                        const int turn = abs(move.After.LastCT.GetNextDirection() - outgoing);
                        const double alignment = first ? 0.35 * std::min(turn, 8 - turn) : 0.0;
                        const double clearance = first || guide ? 0.0
                            : std::min(8.0, fabs(LateralOffset(origin, target, anchor)));
                        const double score = remaining + alignment - 0.46 * clearance
                            + 0.18 * RepeatScore(options, recent, move.After);
                        const bool meetsGoal = !first && (remaining <= detourGoal || (guide && distance <= TargetRadius));
                        nodes.push_back({ std::move(move), parent, score });
                        siblings.push_back(index);
                        next.push_back(index);
                        if (meetsGoal && (reached < 0 || score < nodes[reached].Score))
                            reached = index;
                    }
                }
            }

            if (reached >= 0)
            {
                appendBranch(nodes[reached].Parent, std::move(nodes[reached].Move));
                return true;
            }
            if (next.empty())
                break;
            std::stable_sort(next.begin(), next.end(), [&](int a, int b) { return nodes[a].Score < nodes[b].Score; });
            frontier.clear();
            for (int node : next)
            {
                // Keep room for different approaches while allowing different footprints at the same exit.
                if (std::count_if(frontier.begin(), frontier.end(), [&](int other) {
                    return SameEndpoint(nodes[node].Move.After, nodes[other].Move.After);
                    }) == 2)
                    continue;
                frontier.push_back(node);
                if (frontier.size() == beamWidth)
                    break;
            }
        }
        return false;
    }

    static void PlanPath(Session& session, const PlanOptions& options, int& budget,
        DirectionSearch search = DirectionSearch::Forward, const SpindleCorridor* spindle = nullptr,
        unsigned triedStarts = 0, const DetourGuide* guide = nullptr)
    {
        int backtracks = 3;
        while (budget > 0)
        {
            const auto anchor = TailState(session).Anchor;
            const double distance = Dist(anchor, session.Target);
            if (distance <= TargetRadius)
                break;
            if (Advance(session, options, budget, search, spindle, triedStarts, guide))
                continue;
            if (guide && search != DirectionSearch::Full
                && Advance(session, options, budget, DirectionSearch::Full, spindle, triedStarts, guide))
                continue;

            const double goal = guide ? std::max(0.0, guide->Remaining(anchor) - 1.0)
                : std::max(TargetRadius, distance - 1.0);
            auto detour = [&](int depth, int limit)
            {
                int allowance = std::min(budget, limit);
                const int initial = allowance;
                const bool result = SearchTail(session, options, depth, goal, nullptr, allowance, spindle, triedStarts, guide);
                budget -= initial - allowance;
                return result;
            };
            if (detour(7, 700))
                continue;
            if (backtracks-- <= 0 || options.Backtrack <= 0 || session.Segments.empty())
                break;

            const auto count = session.Segments.size();
            const auto limit = std::min(count, static_cast<size_t>(options.Backtrack));
            auto dropped = size_t{ 0 };
            std::vector<Segment> tail;
            tail.reserve(limit);
            bool found = false;
            for (const auto drop : { std::min<size_t>(2, limit), std::min<size_t>(4, limit), limit })
            {
                if (drop == dropped || budget <= 0)
                    continue;
                while (dropped < drop)
                {
                    tail.push_back(std::move(session.Segments.back()));
                    session.Segments.pop_back();
                    ++dropped;
                }
                RebuildMerged(session);
                if (detour(static_cast<int>(drop) + 8, 1000))
                {
                    found = true;
                    break;
                }
            }
            if (found)
                continue;
            for (auto it = tail.rbegin(); it != tail.rend(); ++it)
                Append(session, std::move(*it));
            break;
        }
    }

    static void PlanOpenPath(Session& session, const PlanOptions& options, int budget)
    {
        const SpindleCorridor spindle(session.Start, session.Target, options.Weave);
        const bool obstructed = CrossesObstacle(session, session.Target, options.Family);
        const bool earlyDetour = obstructed && spindle.Length > 16.0;
        std::vector<Segment> bestPartial;
        double bestRemaining = std::numeric_limits<double>::max();
        unsigned triedStarts = 0;
        auto tryRoute = [&](DirectionSearch search, int& allowance, unsigned excluded, const DetourGuide* guide = nullptr)
        {
            session.Segments.clear();
            session.Merged = {};
            PlanPath(session, options, allowance, search, guide ? nullptr : &spindle, excluded, guide);
            const double remaining = Dist(TailState(session).Anchor, session.Target);
            if (remaining <= TargetRadius)
                return true;
            if (!guide && !session.Segments.empty())
                triedStarts |= ExitDirectionBit(session.Segments.front());
            if (remaining < bestRemaining)
            {
                bestRemaining = remaining;
                bestPartial = std::move(session.Segments);
            }
            return false;
        };

        int allowance = earlyDetour ? std::min(budget, 700 + 12 * static_cast<int>(spindle.Length)) : budget;
        if (tryRoute(DirectionSearch::ExceptReverse, allowance, 0))
            return;

        int retryBudget = budget + budget / 2;
        if (obstructed && !earlyDetour)
            retryBudget += 500;
        std::optional<DetourGuide> detour;
        auto findDetour = [&]()
        {
            detour.emplace(session, session.Target, options.Family);
            if (!std::isfinite(detour->Remaining(session.Start)))
            {
                // Leave a small allowance for real tiles whose ports straddle a grid obstacle.
                retryBudget = std::min(retryBudget, 450);
                detour.reset();
            }
        };
        auto tryDetour = [&]()
        {
            for (const auto search : { DirectionSearch::Forward, DirectionSearch::Full })
            {
                const int limit = std::min(budget, retryBudget);
                if (limit <= 0)
                    break;
                int trials = limit;
                if (tryRoute(search, trials, 0, &*detour))
                    return true;
                retryBudget -= limit - trials;
            }
            return false;
        };
        if (obstructed)
        {
            findDetour();
            if (earlyDetour && detour && tryDetour())
                return;
        }

        // Short blocked strokes can go straight to retries through different exits.
        if (!obstructed || (earlyDetour && detour) || triedStarts == 0)
        {
            const int forwardLimit = std::min(retryBudget, budget / 2);
            allowance = forwardLimit;
            if (tryRoute(DirectionSearch::Forward, allowance, 0))
                return;
            retryBudget -= forwardLimit - allowance;
        }
        for (int attempts = 3; attempts > 0 && triedStarts != 0 && retryBudget > 0; --attempts)
        {
            const auto excluded = triedStarts;
            const int limit = std::min(budget / 2, retryBudget);
            allowance = limit;
            if (tryRoute(DirectionSearch::Forward, allowance, excluded))
                return;
            retryBudget -= limit - allowance;
            if (triedStarts == excluded)
                break;
        }
        if (!earlyDetour && retryBudget > 0)
        {
            if (!obstructed)
                findDetour();
            if (detour && tryDetour())
                return;
        }
        session.Segments = std::move(bestPartial);
        RebuildMerged(session);
    }

    static bool PlanClosure(Session& session, const PlanOptions& options)
    {
        const auto& first = *session.First;
        if (!FitsMap(session, first, options.Family, &first, [](int) { return false; }))
            return false;

        int budget = 9600; // Shared by the approach paths and all seam searches.
        auto close = [&](int depth, int maxTrials, unsigned triedStarts = 0)
        {
            int allowance = std::min(budget, maxTrials);
            const int initial = allowance;
            const bool solved = SearchTail(session, options, depth, 0.0, &first, allowance, nullptr, triedStarts);
            budget -= initial - allowance;
            return solved;
        };
        if (Dist(session.Start, first.After.Anchor) <= 9.0 && close(3, 420))
            return true;

        const auto target = session.Target;
        const auto entrance = FirstTileEntrance(session, options);
        const int direction = first.After.LastCT.GetThisDirection(first.After.LastCT.Opposite) & 7;
        const int side = (direction + 2) % 8;
        const MapCoord entryApproach{ entrance.X + 4 * DirX[direction], entrance.Y + 4 * DirY[direction] };
        const MapCoord farApproach{ entrance.X + 7 * DirX[direction], entrance.Y + 7 * DirY[direction] };
        const bool obstructed = CrossesObstacle(session, entrance, options.Family, 3);
        const MapCoord approaches[] = {
            target,
            entryApproach,
            farApproach,
            { entrance.X + 2 * DirX[direction], entrance.Y + 2 * DirY[direction] },
            { entrance.X + 4 * DirX[direction] + 2 * DirX[side], entrance.Y + 4 * DirY[direction] + 2 * DirY[side] },
            { entrance.X + 4 * DirX[direction] - 2 * DirX[side], entrance.Y + 4 * DirY[direction] - 2 * DirY[side] },
        };

        std::vector<Segment> fallback;
        MapCoord closestApproach = target;
        unsigned approachStart = 0;
        auto tryApproach = [&](MapCoord approach, unsigned excluded, const DetourGuide* guide = nullptr)
        {
            session.Segments.clear();
            session.Merged = {};
            session.Target = approach;
            const int length = static_cast<int>(Dist(session.Start, approach));
            const int approachLimit = std::min(budget, guide ? 1600 + 38 * length : 380 + 16 * length);
            int approachBudget = approachLimit;
            PlanPath(session, options, approachBudget, DirectionSearch::Forward, nullptr, excluded, guide);
            budget -= approachLimit - approachBudget;
            session.Target = target;

            approachStart = session.Segments.empty() ? 0 : ExitDirectionBit(session.Segments.front());
            if (fallback.empty() || Dist(TailState(session).Anchor, target) < Dist(fallback.back().After.Anchor, target))
            {
                fallback = session.Segments;
                closestApproach = approach;
            }
            const auto count = session.Segments.size();
            for (size_t drop : { 0u, 1u, 3u, 6u })
            {
                if (drop > count || budget <= 0)
                    break;
                session.Segments.resize(count - drop);
                RebuildMerged(session);
                if (close(3 + static_cast<int>(drop), drop < 2 ? 420 : 800, excluded))
                    return true;
            }
            return false;
        };

        auto tryDetour = [&]()
        {
            bool reachable = false;
            for (const auto approach : { entryApproach, farApproach })
            {
                if (budget <= 0 || !CMapDataExt::IsCoordInFullMap(approach))
                    continue;
                const DetourGuide guide(session, approach, options.Family);
                if (!std::isfinite(guide.Remaining(session.Start)))
                    continue;
                reachable = true;
                if (tryApproach(approach, 0, &guide))
                    return true;
            }
            if (!reachable)
                budget = std::min(budget, 3200);
            return false;
        };
        if (obstructed && tryDetour())
            return true;

        for (const auto approach : approaches)
        {
            if (budget <= 0 || !CMapDataExt::IsCoordInFullMap(approach))
                continue;
            if (tryApproach(approach, 0))
                return true;
        }

        if (!obstructed)
            budget += 3200;
        if (!fallback.empty())
        {
            // Retry the closest approach through a different first exit.
            const auto approach = closestApproach;
            unsigned excluded = ExitDirectionBit(fallback.front());
            for (int attempts = 2; attempts > 0 && budget > 0; --attempts)
            {
                if (tryApproach(approach, excluded))
                    return true;
                if (!approachStart)
                    break;
                excluded |= approachStart;
            }
        }
        if (!obstructed && budget > 0 && tryDetour())
            return true;

        session.Segments = std::move(fallback);
        RebuildMerged(session);
        return false;
    }

    static void CopyTerrain(CellData& to, const CellData& from)
    {
        to.TileIndex = from.TileIndex;
        to.TileIndexHiPart = from.TileIndexHiPart;
        to.TileSubIndex = from.TileSubIndex;
        to.Height = from.Height;
        to.Flag.AltIndex = from.Flag.AltIndex;
    }

    static void ApplyToMap(Session& session, bool backup)
    {
        auto& map = CMapData::Instance();
        auto writeTerrain = [&](const auto& cells)
        {
            for (const auto& [pos, cell] : cells)
            {
                if (backup)
                    session.Original.Cells.emplace(pos, map.CellDatas[pos]);
                CopyTerrain(map.CellDatas[pos], cell);
            }
        };
        for (const auto& segment : session.Segments)
        {
            writeTerrain(segment.FixCells);
            writeTerrain(segment.Cells);
            for (const auto& [pos, overlay] : segment.Overlays)
            {
                if (backup)
                    session.Original.Overlays.emplace(pos,
                        std::pair<int, int>(CMapDataExt::CellDataExts[pos].NewOverlay, map.CellDatas[pos].OverlayData));
                CMapDataExt::GetExtension()->SetNewOverlayAt(pos, overlay.first);
                map.SetOverlayDataAt(pos, overlay.second);
            }
        }
    }

    static void RevertFromMap(Session& session)
    {
        if (!session.Previewing)
            return;
        auto& map = CMapData::Instance();
        for (const auto& [pos, overlay] : session.Original.Overlays)
        {
            if (pos < 0 || pos >= map.CellDataCount)
                continue;
            const auto current = std::pair<int, int>(CMapDataExt::CellDataExts[pos].NewOverlay, map.CellDatas[pos].OverlayData);
            const auto planned = session.Merged.Overlays.find(pos);
            if (planned != session.Merged.Overlays.end() && current == planned->second)
            {
                CMapDataExt::GetExtension()->SetNewOverlayAt(pos, overlay.first);
                map.SetOverlayDataAt(pos, overlay.second);
            }
        }
        for (const auto& [pos, cell] : session.Original.Cells)
        {
            if (pos < 0 || pos >= map.CellDataCount)
                continue;
            const auto planned = WrittenTerrain(session.Merged, pos);
            if (planned && SameTerrain(map.CellDatas[pos], *planned))
                CopyTerrain(map.CellDatas[pos], cell);
        }
        session.Original = {};
        session.Previewing = false;
    }

    static bool PreviewTouchesHiddenCell(const Session& session)
    {
        const auto& map = CMapData::Instance();
        for (const auto& [pos, cell] : session.Original.Cells)
        {
            if (pos < 0 || pos >= map.CellDataCount)
                return true;
            auto original = cell;
            original.Flag.IsHiddenCell = map.CellDatas[pos].Flag.IsHiddenCell;
            if (CMapDataExt::IsHiddenCell(&original))
                return true;
        }
        for (const auto& [pos, _] : session.Original.Overlays)
            if (pos < 0 || pos >= map.CellDataCount || CMapDataExt::IsHiddenCell(&map.CellDatas[pos]))
                return true;
        return false;
    }

    static void RedrawPreview()
    {
        ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, nullptr, nullptr, RDW_UPDATENOW | RDW_INVALIDATE);
    }

    static void ClearPlan(Session& session)
    {
        session.Segments.clear();
        session.Merged = {};
        session.LastMode = PreviewMode::None;
        session.LastPreviewPos = -1;
        session.Closed = false;
    }
}

bool CViewObjectsExt::AutoConnect_PreviewActive()
{
    return AutoConnect::g_Session.Previewing;
}

void CViewObjectsExt::AutoConnect_UpdatePreview(int X, int Y)
{
    using namespace AutoConnect;
    if (!CMapDataExt::IsCoordInFullMap(X, Y))
        return;
    const auto set = GetCurrentTileSet();
    if (!set || CliffConnectionHeight == -1)
        return;

    auto& session = g_Session;
    if (!session.Active)
    {
        session.Active = true;
        session.Start = CliffConnectionCoord;
        LastTempPlacedCTIndex = -1;
        LastTempFacing = -1;
        CliffConnectionTile = -1;
        CaptureState(session.SessionBefore);
    }

    const MapCoord cursor{ X, Y };
    const auto mode = session.First && Dist(cursor, session.FlowStart) <= ClosureRadius
        ? PreviewMode::Closure
        : Dist(cursor, session.Start) <= TargetRadius ? PreviewMode::Single : PreviewMode::Path;
    const MapCoord target = mode == PreviewMode::Closure ? session.FlowStart : cursor;
    const auto pos = CMapData::Instance->GetCoordIndex(target.X, target.Y);
    if (session.LastMode == mode && session.LastPreviewPos == pos && !PreviewTouchesHiddenCell(session))
        return;

    const bool previousPreview = session.Previewing;
    RevertFromMap(session);
    ClearPlan(session);
    session.LastMode = mode;
    session.LastPreviewPos = pos;
    session.Target = target;
    const auto options = OptionsFor(*set);
    int budget = 2300 + 22 * static_cast<int>(Dist(session.Start, target));

    switch (mode)
    {
    case PreviewMode::Closure:
        session.Closed = PlanClosure(session, options);
        break;
    case PreviewMode::Single:
        Advance(session, options, budget);
        break;
    case PreviewMode::Path:
        PlanOpenPath(session, options, budget);
        break;
    }

    RestoreState(TailState(session));
    if (!session.Segments.empty())
    {
        ApplyToMap(session, true);
        session.Previewing = true;
    }
    if (previousPreview || session.Previewing)
        RedrawPreview();
}

void CViewObjectsExt::AutoConnect_OnClick(int X, int Y)
{
    using namespace AutoConnect;
    auto& session = g_Session;
    if (session.LastMode == PreviewMode::Closure && !session.Closed)
        session.LastPreviewPos = -1;
    const bool blockedPreview = session.Previewing && PreviewTouchesHiddenCell(session);
    AutoConnect_UpdatePreview(X, Y);
    if (blockedPreview || !session.Previewing || (session.LastMode == PreviewMode::Closure && !session.Closed)
        || (session.LastMode == PreviewMode::Path && Dist(TailState(session).Anchor, session.Target) > TargetRadius))
        return;

    const auto set = GetCurrentTileSet();
    if (!set)
        return;
    RevertFromMap(session);

    // The map's hiding flags can change while a preview is visible.
    for (const auto& segment : session.Segments)
    {
        const auto first = session.Closed && &segment == &session.Segments.back() ? &*session.First : nullptr;
        if (!FitsMap(session, segment, FamilyOf(set->Type), first, [](int) { return false; }))
        {
            ClearPlan(session);
            RestoreState(session.SessionBefore);
            AutoConnect_UpdatePreview(X, Y);
            RedrawPreview();
            return;
        }
    }

    auto& map = CMapData::Instance();
    int left = map.MapWidthPlusHeight, top = map.MapWidthPlusHeight, right = 0, bottom = 0;
    auto expand = [&](const auto& cells)
    {
        for (const auto& [pos, _] : cells)
        {
            int x = map.GetXFromCoordIndex(pos);
            int y = map.GetYFromCoordIndex(pos);
            left = std::min(left, x);
            top = std::min(top, y);
            right = std::max(right, x);
            bottom = std::max(bottom, y);
        }
    };
    expand(session.Merged.Cells);
    expand(session.Merged.FixCells);
    expand(session.Merged.Overlays);
    map.SaveUndoRedoData(true, left - 2, top - 2, right + 2, bottom + 2);
    ApplyToMap(session, false);

    auto updateMapPreview = [&](const auto& cells)
    {
        for (const auto& [pos, _] : cells)
            map.UpdateMapPreviewAt(map.GetXFromCoordIndex(pos), map.GetYFromCoordIndex(pos));
    };
    updateMapPreview(session.Merged.Cells);
    updateMapPreview(session.Merged.FixCells);
    updateMapPreview(session.Merged.Overlays);


    if (!session.First)
        session.First = session.Segments.front();
    RecordBatch({ std::move(session.Merged), session.SessionBefore, TailHistory(session) });

    if (session.Closed)
    {
        CliffConnectionCoord = { -1, -1 };
        CliffConnectionHeight = -1;
        LastCTTile = -1;
        CliffConnectionTile = -1;
        LastPlacedCT.Index = -1;
        ThisPlacedCT.Index = -1;
        LastTempPlacedCTIndex = -1;
        LastTempFacing = -1;
        PlaceConnectedTile_Start = false;
    }
    session.Active = false;
    ClearPlan(session);
    RedrawPreview();
}

void CViewObjectsExt::AutoConnect_Cancel()
{
    using namespace AutoConnect;
    auto& session = g_Session;
    const bool previousPreview = session.Previewing;
    RevertFromMap(session);
    if (session.Active)
        RestoreState(session.SessionBefore);
    session.Active = false;
    ClearPlan(session);
    if (previousPreview)
        RedrawPreview();
}

void CViewObjectsExt::AutoConnect_UndoLastBatch()
{
    using namespace AutoConnect;
    auto& session = g_Session;
    if (session.CommittedBatches.empty())
        return;
    RestoreState(session.CommittedBatches.back().Before);
    session.CommittedBatches.pop_back();
    session.Committed = {};
    for (const auto& batch : session.CommittedBatches)
        MergeWrites(session.Committed, batch.Writes);
    if (session.CommittedBatches.empty())
        session.First.reset();
}

void CViewObjectsExt::AutoConnect_ResetHistory()
{
    AutoConnect::ClearCommitted();
}

void CViewObjectsExt::PlaceConnectedTile_OnLButtonDown(int X, int Y)
{
    using namespace AutoConnect;
    if (!CMapDataExt::IsCoordInFullMap(X, Y) || !CMapDataExt::TileData)
        return;

    auto& session = g_Session;
    if (CliffConnectionHeight == -1)
    {
        auto& map = CMapData::Instance();
        const auto pos = map.GetCoordIndex(X, Y);
        if (pos < 0 || pos >= map.CellDataCount)
            return;
        const auto& cell = map.CellDatas[pos];
        const auto tile = CMapDataExt::GetSafeTileIndex(cell.TileIndex);
        const auto subtile = CMapDataExt::GetSafeSubTileIndex(cell.TileIndex, cell.TileSubIndex);
        CliffConnectionHeight = std::clamp(cell.Height - CMapDataExt::TileData[tile].TileBlockDatas[subtile].Height, 0, 14);
        CliffConnectionCoord = { X, Y };
        PlaceConnectedTile_Start = true;
        LastTempPlacedCTIndex = -1;
        LastTempFacing = -1;
        CliffConnectionTile = -1;
        LastCTTile = -1;
        LastPlacedCT.Index = -1;
        ThisPlacedCT.Index = -1;
        LastSuccessfulIndex = -1;
        ClearCommitted();
        ClearPlan(session);
        session.FlowStart = CliffConnectionCoord;
        return;
    }

    if (PlaceConnectedTile_AutoConnect)
    {
        AutoConnect_OnClick(X, Y);
        return;
    }

    Segment piece;
    CommittedBatch batch;
    CaptureState(batch.Before);
    g_ManualWrites = &piece;
    PlaceConnectedTile_OnMouseMove(X, Y, true);
    g_ManualWrites = nullptr;

    if (piece.Empty())
        return;
    CaptureState(piece.After);
    if (!session.First)
        session.First = piece;
    batch.Recent = RecentPieces(session);
    batch.Recent.Push(piece.After, !piece.Cells.empty());
    batch.Writes = std::move(piece);
    RecordBatch(std::move(batch));
}
