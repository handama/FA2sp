#include "Body.h"

#include "../../Miscs/MapLighting.h"
#include "../../Miscs/SaveMap.h"

#include <CFinalSunApp.h>
#include <CFinalSunDlg.h>
#include <corecrt_math_defines.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <queue>
#include <vector>
#include <format>
#include "../../Helpers/STDHelpers.h"
#include <Miscs/Miscs.h>
#include <CIsoView.h>
#include "../CFinalSunDlg/Body.h"
#include "../../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "../../ExtraWindow/CNewTaskforce/CNewTaskforce.h"
#include "../../ExtraWindow/CNewScript/CNewScript.h"
#include "../../ExtraWindow/CNewTrigger/CNewTrigger.h"
#include "../../ExtraWindow/CNewTag/CNewTag.h"
#include "../../ExtraWindow/CNewHouse/CNewHouse.h"
#include "../../ExtraWindow/CNewINIEditor/CNewINIEditor.h"
#include "../../ExtraWindow/CMiscSettings/CMiscSettings.h"
#include "../../ExtraWindow/CSearhReference/CSearhReference.h"
#include "../../ExtraWindow/CCsfEditor/CCsfEditor.h"
#include "../../ExtraWindow/CBatchTrigger/CBatchTrigger.h"
#include "../../ExtraWindow/CNewAITrigger/CNewAITrigger.h"
#include "../../ExtraWindow/CLuaConsole/CLuaConsole.h"
#include "../../ExtraWindow/CNewLocalVariables/CNewLocalVariables.h"
#include "../CTileSetBrowserFrame/TabPages/TriggerSort.h"
#include "../CTileSetBrowserFrame/TabPages/TeamSort.h"
#include "../CTileSetBrowserFrame/TabPages/WaypointSort.h"
#include "../CTileSetBrowserFrame/TabPages/TaskForceSort.h"
#include "../CTileSetBrowserFrame/TabPages/ScriptSort.h"
#include "../CTileSetBrowserFrame/TabPages/MapObjectList.h"
#include "../../Miscs/MultiSelection.h"
#include "../../Helpers/Translations.h"
#include "../CIsoView/Body.h"
#include "../CTileSetBrowserFrame/TabPages/TagSort.h"
#include "../../Miscs/Palettes.h"
#include "../../CncVxlRenderText.h"
#include "../CLoading/Body.h"
#include "../../Miscs/Hooks.INI.h"
#include <unordered_set>
#include "../../Miscs/TheaterInfo.h"
#include "../../ExtraWindow/CTriggerAnnotation/CTriggerAnnotation.h"
#include <random>
#include "../../Helpers/Helper.h"
#include "../CTileSetBrowserFrame/TabPages/GridObjectViewer.h"
#include "../../ExtraWindow/CMeasurementToolbox/CMeasurementToolbox.h"
#include "../CIsoView/RendererTypes.h"
#include "../CIsoView/DirectXCore.h"

int CMapDataExt::OreValue[4] { -1,-1,-1,-1 };
unsigned short CMapDataExt::CurrentRenderBuildingStrength;
std::vector<BuildingRenderData> CMapDataExt::BuildingRenderDatasFix;
std::vector<OverlayTypeData> CMapDataExt::OverlayTypeDatas;
CellDataExt CMapDataExt::CellDataExt_FindCell;
std::vector<CellDataExt> CMapDataExt::CellDataExts;
std::unordered_map<int, CellDataExtColdData> CMapDataExt::CellDataExtColds;
CellDataExtColdData CMapDataExt::EmptyCold;

namespace
{
    // One bit per cell lets the render loops skip hash lookups for empty slots.
    // The sparse table still owns every record.
    std::vector<bool> ColdCellPresent;

    bool MayHaveColdEntry(int index)
    {
        const auto slot = static_cast<size_t>(index);
        return slot >= ColdCellPresent.size() || ColdCellPresent[slot];
    }
}

CellDataExtColdData& CMapDataExt::GetCold(int index)
{
    const auto [entry, inserted] = CellDataExtColds.try_emplace(index);
    const auto slot = static_cast<size_t>(index);
    if (inserted && slot < ColdCellPresent.size())
        ColdCellPresent[slot] = true;
    return entry->second;
}

CellDataExtColdData* CMapDataExt::GetColdOrNull(int index)
{
    if (!MayHaveColdEntry(index))
        return nullptr;
    auto it = CellDataExtColds.find(index);
    return it == CellDataExtColds.end() ? nullptr : &it->second;
}

CMapDataExt::ColdCellMap::iterator CMapDataExt::EraseCold(ColdCellMap::iterator entry)
{
    const auto slot = static_cast<size_t>(entry->first);
    if (slot < ColdCellPresent.size())
        ColdCellPresent[slot] = false;
    return CellDataExtColds.erase(entry);
}

void CMapDataExt::PruneColdIfEmpty(int index)
{
    if (!MayHaveColdEntry(index))
        return;
    auto it = CellDataExtColds.find(index);
    if (it != CellDataExtColds.end() && it->second.IsEmpty())
        EraseCold(it);
}

void CMapDataExt::ClearColdFields(void (*clearFields)(CellDataExtColdData&))
{
    for (auto it = CellDataExtColds.begin(); it != CellDataExtColds.end();)
    {
        clearFields(it->second);
        if (it->second.IsEmpty())
            it = EraseCold(it);
        else
            ++it;
    }
}

void CMapDataExt::ClearColds()
{
    CellDataExtColds.clear();
    ColdCellPresent.assign(CellDataExts.size(), false);
}

const std::unordered_map<int, CellDataExtColdData>& CMapDataExt::GetColdEntries()
{
    return CellDataExtColds;
}
CellData CMapDataExt::ExtTempCellData;
//MapCoord CMapDataExt::CurrentMapCoord;
MapCoord CMapDataExt::CurrentMapCoordPaste;
std::unordered_map<int, BuildingDataExt> CMapDataExt::BuildingDataExts;
FHashMap<int> CMapDataExt::BuildingTypes;
std::map<int, MapCoord> CMapDataExt::BuildingCenterCoords;
CTileTypeClass* CMapDataExt::TileData = nullptr;
int CMapDataExt::TileDataCount = 0;
int CMapDataExt::CurrentTheaterIndex;
int CMapDataExt::PaveTile;
int CMapDataExt::GreenTile;
int CMapDataExt::MiscPaveTile;
int CMapDataExt::Medians;
int CMapDataExt::PavedRoads;
int CMapDataExt::ShorePieces;
int CMapDataExt::WaterBridge;
int CMapDataExt::RampBase;
int CMapDataExt::BridgeSet;
int CMapDataExt::WoodBridgeSet;
std::vector<CMapDataExt::ExtraBridgeSet> CMapDataExt::ExtraBridgeSets;
int CMapDataExt::HeightBase;
int CMapDataExt::ClearSet;
int CMapDataExt::AutoShore_ShoreTileSet;
int CMapDataExt::AutoShore_GreenTileSet;
float CMapDataExt::ConditionYellow = 0.5f;
float CMapDataExt::ConditionRed = 0.25f;
bool CMapDataExt::DeleteBuildingByIniID = false;
std::unordered_set<int> CMapDataExt::ShoreTileSets;
std::unordered_map<int, bool> CMapDataExt::SoftTileSets;
FString CMapDataExt::BitmapImporterTheater;
int CMapDataExt::BitmapImporterWidth;
int CMapDataExt::BitmapImporterHeight;
Palette CMapDataExt::Palette_ISO;
Palette CMapDataExt::Palette_ISO_NoTint;
Palette CMapDataExt::Palette_Shadow;
Palette CMapDataExt::Palette_AlphaImage;
FHashSet CMapDataExt::LightingBuildingTypes;
std::vector<LatInfo> CMapDataExt::Tile_to_lat;
std::set<int> CMapDataExt::Lat_releated_sets;
std::map<int, std::vector<int>> CMapDataExt::Same_Smooth_tile_lats;
std::vector<int> CMapDataExt::TileSet_starts;
FHashMap<std::shared_ptr<Trigger>> CMapDataExt::Triggers;
std::vector<short> CMapDataExt::StructureIndexMap;
std::vector<TubeData> CMapDataExt::Tubes;
std::unordered_map<int, TileAnimation> CMapDataExt::TileAnimations;
FHashMap<RemapColor> CMapDataExt::Colors;
FHashMap<COLORREF> CMapDataExt::WAETriggerColors;
std::unordered_map<int, FString> CMapDataExt::TileSetOriginSetNames[6];
FHashSet CMapDataExt::TerrainPaletteBuildings;
FHashSet CMapDataExt::DamagedAsRubbleBuildings;
std::unordered_set<int> CMapDataExt::RedrawExtraTileSets;
std::unordered_set<int> CMapDataExt::TunnelTileSets;
std::unordered_set<int> CMapDataExt::NoHeightRedrawTileSets;
std::unordered_map<int, Palette*> CMapDataExt::TileSetPalettes;
int CMapDataExt::NewINIFormat = 4;
int CMapDataExt::X_PLUS_Y_LIMIT = 1024;

int CMapDataExt::GetXPlusYLimit(int mapWidthPlusHeight)
{
	// NewOverlay / NewOverlayData are indexed as [x * X_PLUS_Y_LIMIT + y], so the limit
	// must be able to hold the whole map. Each step below doubles the index space.
	if (mapWidthPlusHeight > MAX_MAP_WIDTH_PLUS_HEIGHT)
	{
		Logger::Error("The width plus height of the map is %d, which is not supported (the maximum is %d).\n",
			mapWidthPlusHeight, MAX_MAP_WIDTH_PLUS_HEIGHT);
		std::abort(); // Such a map would overflow the overlay buffers
	}

	return MapFormat::OverlayStride(mapWidthPlusHeight);
}

std::vector<WORD> CMapDataExt::NewOverlay;
std::vector<BYTE> CMapDataExt::NewOverlayData;
HistoryList CMapDataExt::UndoRedoDatas;
HistoryList CMapDataExt::PreviewHistoryData;
bool CMapDataExt::RecordingPreviewHistory = false;
int CMapDataExt::UndoRedoDataIndex;
bool CMapDataExt::IsLoadingMapFile = false;
bool CMapDataExt::IsMMXFile = false;
bool CMapDataExt::IsUTF8File = false;
bool CMapDataExt::SkipBuildingOverlappingCheck = false;
FMap<FSet> CMapDataExt::PowersUpBuildings;
FSet CMapDataExt::PowersUpBuildingSet;
std::map<int, std::vector<CustomTile>> CMapDataExt::CustomTiles;
std::map<ExtraImageInfo, std::pair<POINT, POINT>> CMapDataExt::TileBlockExtraOffsets;
bool CMapDataExt::PlaceStructure_Preview = false;
std::map<int, BuildingRenderData> CMapDataExt::PlaceStructure_OldData;
FMap<std::pair<byte, byte>> CMapDataExt::SmudgeSizes;
std::array<std::set<int>, 20> CMapDataExt::RampTileIndices;
FMap<COLORREF> CMapDataExt::CustomWaypointColors;
FMap<COLORREF> CMapDataExt::CustomCelltagColors;
ObjectRecord* ObjectRecord::ObjectRecord_HoldingPtr = nullptr;
FMap<std::vector<TechnoAttachment>> CMapDataExt::TechnoAttachments;
FMap<FMap<FString>> CMapDataExt::MapInlineComments;
FMap<FMap<FString>> CMapDataExt::MapFrontlineComments;
FMap<FString> CMapDataExt::MapInsectionComments;
FMap<FString> CMapDataExt::MapFrontsectionComments;
bool CMapDataExt::IsNewMap;
bool CMapDataExt::SkipUpdateMinimap = false;
bool CMapDataExt::IsImportingMap = false;
bool CMapDataExt::Init_OpenMinimap = false;
float CMapDataExt::ExtraUnitLight = 0.2f;
float CMapDataExt::ExtraInfantryLight = 0.2f;
float CMapDataExt::ExtraAircraftLight = 0.2f;
std::vector<CUnitDataFS> CMapDataExt::UnitDatasExt;
std::vector<CAircraftDataFS> CMapDataExt::AircraftDatasExt;
std::vector<CBuildingDataFS> CMapDataExt::BuildingDatasExt;
std::unordered_map<CTileBlockClass*, TileBlockExt> CMapDataExt::TileBlockDataExt;
bool CMapDataExt::IsInitingPropertyDialog = false;
std::set<VertexHeight> CMapDataExt::RampGeneratorAnchors;
int CMapDataExt::RampGeneratorAnchorHeight = 0;

const std::vector<FString> CMapDataExt::TechnoStates = 
{
	"Ambush",
	"Area Guard",
	"Attack",
	"Capture",
	"Construction",
	"Enter",
	"Guard",
	"Harmless",
	"Harvest",
	"Hunt",
	"Missile",
	"Move",
	"Open",
	"Patrol",
	"QMove",
	"Repair",
	"Rescue",
	"Retreat",
	"Return",
	"Sabotage",
	"Selling",
	"Sleep",
	"Sticky",
	"Stop",
	"Unload"
};
static const FHashMap<COLORREF> colorMap =
{
	{ "Teal",       RGB(0, 196, 196) },
	{ "Green",      RGB(0, 255, 0) },
	{ "Dark Green", RGB(0, 128, 0) },
	{ "Lime Green", RGB(50, 205, 50) },
	{ "Yellow",     RGB(255, 255, 0) },
	{ "Orange",     RGB(255, 165, 0) },
	{ "Red",        RGB(255, 0, 0) },
	{ "Blood Red",  RGB(139, 0, 0) },
	{ "Pink",       RGB(255, 105, 180) },
	{ "Cherry",     RGB(255, 192, 203) },
	{ "Purple",     RGB(147, 112, 219) },
	{ "Sky Blue",   RGB(135, 206, 235) },
	{ "Blue",       RGB(40, 40, 255) },
	{ "Brown",      RGB(165, 42, 42) },
	{ "Metalic",    RGB(160, 160, 200) }
};

static inline int DistSqrByIndex(int a, int b)
{
	auto& Map = CMapData::Instance;
	int dx = Map->GetXFromCoordIndex(a) - Map->GetXFromCoordIndex(b);
	int dy = Map->GetYFromCoordIndex(a) - Map->GetYFromCoordIndex(b);
	return dx * dx + dy * dy;
}

void CMapDataExt::RemapableOverlay_RefreshBuildingIndices()
{
	if (!ExtConfigs::InGameDisplay_RemapableOverlay)
		return;

	auto& Map = CMapData::Instance;
	const int MAP_W = Map->MapWidthPlusHeight;
	const int MAP_H = Map->MapWidthPlusHeight;
	const int MAP_SIZE = MAP_W * MAP_H;
	const int INF = INT_MAX;

	for (auto& cell : CellDataExts) {
		cell.CenterBuildingIndex = -1;
		cell.NearestCenterCellIndex = -1;
	}

	for (const auto& [buildingIndex, coord] : BuildingCenterCoords) {
		int centerIdx = Map->GetCoordIndex(coord.X, coord.Y);
		if (centerIdx < 0 || centerIdx >= MAP_SIZE)
			continue;

		auto& cell = CellDataExts[centerIdx];
		cell.CenterBuildingIndex = buildingIndex;
		cell.NearestCenterCellIndex = centerIdx;
	}

	for (int y = 0; y < MAP_H; ++y) {
		for (int x = 0; x < MAP_W; ++x) {
			int idx = y * MAP_W + x;
			if (idx >= MAP_SIZE)
				continue;

			auto& cur = CellDataExts[idx];
			if (cur.NearestCenterCellIndex != -1)
				continue;

			int bestCenter = -1;
			int bestDist = INF;

			if (x > 0)
				RemapableOverlay_CheckNeighbor(idx, idx - 1, bestCenter, bestDist);
			if (y > 0)
				RemapableOverlay_CheckNeighbor(idx, idx - MAP_W, bestCenter, bestDist);

			if (bestCenter != -1) {
				cur.NearestCenterCellIndex = bestCenter;
				cur.CenterBuildingIndex =
					CellDataExts[bestCenter].CenterBuildingIndex;
			}
		}
	}

	for (int y = MAP_H - 1; y >= 0; --y) {
		for (int x = MAP_W - 1; x >= 0; --x) {
			int idx = y * MAP_W + x;
			if (idx >= MAP_SIZE)
				continue;

			auto& cur = CellDataExts[idx];

			int curDist = (cur.NearestCenterCellIndex == -1)
				? INF
				: DistSqrByIndex(idx, cur.NearestCenterCellIndex);

			int bestCenter = cur.NearestCenterCellIndex;
			int bestDist = curDist;

			if (x + 1 < MAP_W)
				RemapableOverlay_CheckNeighbor(idx, idx + 1, bestCenter, bestDist);
			if (y + 1 < MAP_H)
				RemapableOverlay_CheckNeighbor(idx, idx + MAP_W, bestCenter, bestDist);

			if (bestCenter != cur.NearestCenterCellIndex) {
				cur.NearestCenterCellIndex = bestCenter;
				cur.CenterBuildingIndex =
					CellDataExts[bestCenter].CenterBuildingIndex;
			}
		}
	}

	for (auto& cell : CellDataExts) {
		if (cell.CenterBuildingIndex == -1)
			continue;

		int strINI = StructureIndexMap[cell.CenterBuildingIndex];
		if (strINI >= 0) {
			cell.RemapableColor =
				BuildingRenderDatasFix[strINI].HouseColor;
		}
	}
}

void CMapDataExt::RemapableOverlay_CheckNeighbor(
	int currentIdx,
	int neighborIdx,
	int& bestCenterCellIdx,
	int& bestDistSqr)
{
	if (neighborIdx < 0 || neighborIdx >= (int)CellDataExts.size())
		return;

	const auto& neighbor = CellDataExts[neighborIdx];
	if (neighbor.NearestCenterCellIndex == -1)
		return;

	int dist = DistSqrByIndex(currentIdx, neighbor.NearestCenterCellIndex);
	if (dist < bestDistSqr) {
		bestDistSqr = dist;
		bestCenterCellIdx = neighbor.NearestCenterCellIndex;
	}
}

void CMapDataExt::RemapableOverlay_AddBuilding(int buildingIndex, const MapCoord& center)
{
	BuildingCenterCoords[buildingIndex] = center;
	RemapableOverlay_RefreshBuildingIndices();
}

void CMapDataExt::RemapableOverlay_RemoveBuilding(int buildingIndex)
{
	auto it = BuildingCenterCoords.find(buildingIndex);
	if (it != BuildingCenterCoords.end()) {
		BuildingCenterCoords.erase(it);
		RemapableOverlay_RefreshBuildingIndices();
	}
}

void CMapDataExt::GetBuildingDataFS(const char* str, CBuildingDataFS& data)
{
	const char* start = str;
	int field = 0;

	auto assign = [&](int idx, const char* s, const char* e)
	{
		switch (idx)
		{
		case 0:  data.House.assign(s, e - s); break;
		case 1:  data.TypeID.assign(s, e - s); break;
		case 2:  data.Health.assign(s, e - s); break;
		case 3:  data.Y.assign(s, e - s); break;
		case 4:  data.X.assign(s, e - s); break;
		case 5:  data.Facing.assign(s, e - s); break;
		case 6:  data.Tag.assign(s, e - s); break;
		case 7:  data.AISellable.assign(s, e - s); break;
		case 8:  data.AIRebuildable.assign(s, e - s); break;
		case 9:  data.PoweredOn.assign(s, e - s); break;
		case 10: data.Upgrades.assign(s, e - s); break;
		case 11: data.SpotLight.assign(s, e - s); break;
		case 12: data.Upgrade1.assign(s, e - s); break;
		case 13: data.Upgrade2.assign(s, e - s); break;
		case 14: data.Upgrade3.assign(s, e - s); break;
		case 15: data.AIRepairable.assign(s, e - s); break;
		case 16: data.Nominal.assign(s, e - s); break;
		default: break;
		}
	};

	for (const char* p = str; ; ++p)
	{
		if (*p == ',' || *p == '\0')
		{
			assign(field++, start, p);
			if (*p == '\0') break;
			start = p + 1;
		}
	}
}

void CMapDataExt::GetUnitDataFS(const char* str, CUnitDataFS& data)
{
	const char* start = str;
	int field = 0;

	auto assign = [&](int idx, const char* s, const char* e)
	{
		switch (idx)
		{
		case 0:  data.House.assign(s, e - s); break;
		case 1:  data.TypeID.assign(s, e - s); break;
		case 2:  data.Health.assign(s, e - s); break;
		case 3:  data.Y.assign(s, e - s); break;
		case 4:  data.X.assign(s, e - s); break;
		case 5:  data.Facing.assign(s, e - s); break;
		case 6:  data.Status.assign(s, e - s); break;
		case 7:  data.Tag.assign(s, e - s); break;
		case 8:  data.VeterancyPercentage.assign(s, e - s); break;
		case 9:  data.Group.assign(s, e - s); break;
		case 10: data.IsAboveGround.assign(s, e - s); break;
		case 11: data.FollowsIndex.assign(s, e - s); break;
		case 12: data.AutoNORecruitType.assign(s, e - s); break;
		case 13: data.AutoYESRecruitType.assign(s, e - s); break;
		default: break;
		}
	};

	for (const char* p = str; ; ++p)
	{
		if (*p == ',' || *p == '\0')
		{
			assign(field++, start, p);
			if (*p == '\0') break;
			start = p + 1;
		}
	}
}

void CMapDataExt::GetAircraftDataFS(const char* str, CAircraftDataFS& data)
{
	const char* start = str;
	int field = 0;

	auto assign = [&](int idx, const char* s, const char* e)
	{
		switch (idx)
		{
		case 0:  data.House.assign(s, e - s); break;
		case 1:  data.TypeID.assign(s, e - s); break;
		case 2:  data.Health.assign(s, e - s); break;
		case 3:  data.Y.assign(s, e - s); break;
		case 4:  data.X.assign(s, e - s); break;
		case 5:  data.Facing.assign(s, e - s); break;
		case 6:  data.Status.assign(s, e - s); break;
		case 7:  data.Tag.assign(s, e - s); break;
		case 8:  data.VeterancyPercentage.assign(s, e - s); break;
		case 9:  data.Group.assign(s, e - s); break;
		case 10: data.AutoNORecruitType.assign(s, e - s); break;
		case 11: data.AutoYESRecruitType.assign(s, e - s); break;
		default: break;
		}
	};

	for (const char* p = str; ; ++p)
	{
		if (*p == ',' || *p == '\0')
		{
			assign(field++, start, p);
			if (*p == '\0') break;
			start = p + 1;
		}
	}
}

void CMapDataExt::GetInfantryData(const char* str, CInfantryData& data)
{
	auto splits = STDHelpers::SplitString(str, 13);

	data.House = splits[0];
	data.TypeID = splits[1];
	data.Health = splits[2];
	data.Y = splits[3];
	data.X = splits[4];
	data.SubCell = splits[5];
	data.Status = splits[6];
	data.Facing = splits[7];
	data.Tag = splits[8];
	data.VeterancyPercentage = splits[9];
	data.Group = splits[10];
	data.IsAboveGround = splits[11];
	data.AutoNORecruitType = splits[12];
	data.AutoYESRecruitType = splits[13];
}

CBuildingDataFS& CMapDataExt::GetBuildingDataFsFromMap(size_t index)
{
	static CBuildingDataFS empty = [] {
		CBuildingDataFS fs;
		fs.House = "none";
		fs.TypeID = "none";
		fs.Health = "256";
		fs.Y = "0";
		fs.X = "0";
		fs.Facing = "0";
		fs.Tag = "None";
		fs.AISellable = "0";
		fs.AIRebuildable = "0";
		fs.PoweredOn = "0";
		fs.Upgrades = "0";
		fs.SpotLight = "0";
		fs.Upgrade1 = "None";
		fs.Upgrade2 = "None";
		fs.Upgrade3 = "None";
		fs.AIRepairable = "0";
		fs.Nominal = "0";

		return fs;
	}();

	if (index < BuildingDatasExt.size())
		return BuildingDatasExt[index];
	return empty;
}

CUnitDataFS& CMapDataExt::GetUnitDadaFsFromMap(size_t index)
{
	static CUnitDataFS empty = [] {
		CUnitDataFS fs;
		fs.House = "none";
		fs.TypeID = "none";
		fs.Health = "256";
		fs.Y = "0";
		fs.X = "0";
		fs.Facing = "0";
		fs.Tag = "None";
		fs.Status = "Guard";
		fs.VeterancyPercentage = "0";
		fs.Group = "-1";
		fs.IsAboveGround = "0";
		fs.FollowsIndex = "-1";
		fs.AutoNORecruitType = "0";
		fs.AutoYESRecruitType = "0";

		return fs;
	}();

	if (index < UnitDatasExt.size())
		return UnitDatasExt[index];
	return empty;
}

CInfantryData& CMapDataExt::GetInfantryDataFromMap(size_t index)
{
	static CInfantryData empty = [] {
		CInfantryData fs;
		fs.House = "none";
		fs.TypeID = "none";
		fs.Health = "256";
		fs.Y = "0";
		fs.X = "0";
		fs.Facing = "0";
		fs.SubCell = "0";
		fs.Tag = "None";
		fs.Status = "Guard";
		fs.VeterancyPercentage = "0";
		fs.Group = "-1";
		fs.IsAboveGround = "0";
		fs.AutoNORecruitType = "0";
		fs.AutoYESRecruitType = "0";

		return fs;
	}();

	if (index < CMapData::Instance->InfantryDatas.size())
		return CMapData::Instance->InfantryDatas[index];
	return empty;
}

CAircraftDataFS& CMapDataExt::GetAircraftDataFsFromMap(size_t index)
{
	static CAircraftDataFS empty = [] {
		CAircraftDataFS fs;
		fs.House = "none";
		fs.TypeID = "none";
		fs.Health = "256";
		fs.Y = "0";
		fs.X = "0";
		fs.Facing = "0";
		fs.Tag = "None";
		fs.Status = "Guard";
		fs.VeterancyPercentage = "0";
		fs.Group = "-1";
		fs.AutoNORecruitType = "0";
		fs.AutoYESRecruitType = "0";

		return fs;
	}();

	if (index < AircraftDatasExt.size())
		return AircraftDatasExt[index];
	return empty;
}

int CMapDataExt::GetOreValue(unsigned short nOverlay, unsigned char nOverlayData)
{
    if (nOverlay >= RIPARIUS_BEGIN && nOverlay <= RIPARIUS_END)
        return nOverlayData * OreValue[OreType::Riparius];
    else if (nOverlay >= CRUENTUS_BEGIN && nOverlay <= CRUENTUS_END)
        return nOverlayData * OreValue[OreType::Cruentus];
    else if (nOverlay >= VINIFERA_BEGIN && nOverlay <= VINIFERA_END)
        return nOverlayData * OreValue[OreType::Vinifera];
    else if (nOverlay >= ABOREUS_BEGIN && nOverlay <= ABOREUS_END)
        return nOverlayData * OreValue[OreType::Aboreus];
    else
        return 0;
}

bool CMapDataExt::IsOre(unsigned short nOverlay)
{
	if (nOverlay >= RIPARIUS_BEGIN && nOverlay <= RIPARIUS_END)
		return true;
    else if (nOverlay >= CRUENTUS_BEGIN && nOverlay <= CRUENTUS_END)
        return true;
    else if (nOverlay >= VINIFERA_BEGIN && nOverlay <= VINIFERA_END)
        return true;
    else if (nOverlay >= ABOREUS_BEGIN && nOverlay <= ABOREUS_END)
        return true;

    return false;
}

int CMapDataExt::GetOreValueAt(CellData& cell)
{
    return GetOreValue(cell.Overlay, cell.OverlayData);
}

void CMapDataExt::ProcessBuildingType(const char* ID)
{
	int idx = this->GetBuildingTypeID(ID);
	auto& DataExt = this->BuildingDataExts[idx];
	this->BuildingTypes[ID] = idx;
	DataExt.BottomCoords.clear();
	DataExt.DamageFireOffsets.clear();

	ppmfc::CString ImageID = Variables::RulesMap.GetString(ID, "Image", ID);
	auto foundation = CINI::Art->GetString(ImageID, "Foundation", "1x1");

	// https://modenc.renegadeprojects.com/Foundation
	// This flag is read from art(md).ini twice: 
	// from section you specified in rules as [object]Image, 
	// and from simply [object] , 
	// and the second one overrules the first if present. 
	// however, ares's custom foundation doesn't have this bug.
	if (_strcmpi(foundation, "Custom"))
	{
		foundation = CINI::Art->GetString(ID, "Foundation", foundation);
		ImageID = ID;
	}

	if (_strcmpi(foundation, "Custom") && _strcmpi(foundation, "3x3REFINERY"))
	{
		auto sizes = STDHelpers::SplitStringMultiSplit(foundation, "x|X");
		if (sizes.size() >= 2)
		{
			DataExt.Width = atoi(sizes[0]);
			DataExt.Height = atoi(sizes[1]);
		}
		else
		{
			DataExt.Width = 1;
			DataExt.Height = 1;
		}

		DataExt.RealWidth = DataExt.Width;
		DataExt.RealHeight = DataExt.Height;

		if (DataExt.Width == 0)
			DataExt.Width = 1;
		if (DataExt.Height == 0)
			DataExt.Height = 1;
	}
	else
	{
		auto ParsePoint = [](const char* str)
		{
			int x = 0, y = 0;
			switch (sscanf_s(str, "%d,%d", &x, &y))
			{
			case 0:
				x = 0;
				y = 0;
				break;
			case 1:
				y = 0;
				break;
			case 2:
				break;
			default:
				__assume(0);
			}
			return MapCoord{ x,y };
		};

		if (_strcmpi(foundation, "3x3REFINERY"))
		{
			// Custom, code reference Ares
			DataExt.Width = CINI::Art->GetInteger(ImageID, "Foundation.X", 0);
			DataExt.Height = CINI::Art->GetInteger(ImageID, "Foundation.Y", 0);

			if (DataExt.Width == 0)
				DataExt.Width = 1;
			if (DataExt.Height == 0)
				DataExt.Height = 1;

			// ares won't accept 0 as a side
			DataExt.RealWidth = DataExt.Width;
			DataExt.RealHeight = DataExt.Height;

			DataExt.Foundations = new std::vector<MapCoord>;
			for (int i = 0; i < DataExt.Width * DataExt.Height; ++i)
			{
				ppmfc::CString key;
				key.Format("Foundation.%d", i);
				if (auto pPoint = CINI::Art->TryGetString(ImageID, key)) {
					DataExt.Foundations->push_back(ParsePoint(*pPoint));
				}
				else
					break;
			}
			if (DataExt.Foundations->empty())
			{
				delete DataExt.Foundations;
				DataExt.Foundations = nullptr;
			}
		}
		else
		{
			DataExt.Width = DataExt.RealWidth = 3;
			DataExt.Height = DataExt.RealHeight = 3;
			DataExt.Foundations = new std::vector<MapCoord>;
			DataExt.Foundations->push_back({ 0,0 });
			DataExt.Foundations->push_back({ 1,0 });
			DataExt.Foundations->push_back({ 2,0 });
			DataExt.Foundations->push_back({ 0,1 });
			DataExt.Foundations->push_back({ 1,1 });
			DataExt.Foundations->push_back({ 0,2 });
			DataExt.Foundations->push_back({ 1,2 });
			DataExt.Foundations->push_back({ 2,2 });
		}

		if (DataExt.Foundations)
		{
			// Build outline draw data
			DataExt.LinesToDraw = new std::vector<std::pair<MapCoord, MapCoord>>;
			std::vector<std::vector<BOOL>> LinesX, LinesY;
	
			LinesX.resize(DataExt.Width);
			for (auto& l : LinesX)
				l.resize(DataExt.Height + 1);
			LinesY.resize(DataExt.Width + 1);
			for (auto& l : LinesY)
				l.resize(DataExt.Height);
	
			for (const auto& block : *DataExt.Foundations)
			{
				int x = std::clamp(block.X, 0, DataExt.Width - 1);
				int y = std::clamp(block.Y, 0, DataExt.Height - 1);
	
				LinesX[x][y] = !LinesX[x][y];
				LinesX[x][y + 1] = !LinesX[x][y + 1];
	
				LinesY[x][y] = !LinesY[x][y];
				LinesY[x + 1][y] = !LinesY[x + 1][y];
			}
	
			for (size_t y = 0; y < DataExt.Height + 1; ++y)
			{
				size_t length = 0;
				for (size_t x = 0; x < DataExt.Width; ++x)
				{
					if (LinesX[x][y])
						++length;
					else
					{
						if (!length)
							continue;
						MapCoord start, end;
						start.X = ((x - length) - y) * 30;
						start.Y = ((x - length) + y) * 15;
						end.X = (x - y) * 30 + (ExtConfigs::DirectXRendering ? 0 : 2);
						end.Y = (x + y) * 15 + (ExtConfigs::DirectXRendering ? 0 : 1);
						DataExt.LinesToDraw->push_back(std::make_pair(start, end));
						length = 0;
					}
				}
				if (length)
				{
					MapCoord start, end;
					start.X = ((DataExt.Width - length) - y) * 30;
					start.Y = ((DataExt.Width - length) + y) * 15;
					end.X = (DataExt.Width - y) * 30 + (ExtConfigs::DirectXRendering ? 0 : 2);
					end.Y = (DataExt.Width + y) * 15 + (ExtConfigs::DirectXRendering ? 0 : 1);
					DataExt.LinesToDraw->push_back(std::make_pair(start, end));
				}
			}
	
			for (size_t x = 0; x < DataExt.Width + 1; ++x)
			{
				size_t length = 0;
				for (size_t y = 0; y < DataExt.Height; ++y)
				{
					if (LinesY[x][y])
						++length;
					else
					{
						if (!length)
							continue;
						MapCoord start, end;
						start.X = (x - (y - length)) * 30;
						start.Y = (x + (y - length)) * 15;
						end.X = (x - y) * 30;
						end.Y = (x + y) * 15;
						DataExt.LinesToDraw->push_back(std::make_pair(start, end));
						length = 0;
					}
				}
				if (length)
				{
					MapCoord start, end;
					start.X = (x - (DataExt.Height - length)) * 30;
					start.Y = (x + (DataExt.Height - length)) * 15;
					end.X = (x - DataExt.Height) * 30;
					end.Y = (x + DataExt.Height) * 15;
					DataExt.LinesToDraw->push_back(std::make_pair(start, end));
				}
			}
		}
	}

	// other art flags don't have save problem
	ImageID = Variables::RulesMap.GetString(ID, "Image", ID);
	for (int i = 0; i < 8; ++i)
	{
		FString key;
		key.Format("DamageFireOffset%d", i);
		if (CINI::Art->KeyExists(ImageID, key))
		{
			auto atoms = STDHelpers::SplitString(CINI::Art->GetString(ImageID, key, "0,0"), 1);
			DataExt.DamageFireOffsets.push_back({ atoi(atoms[0]),atoi(atoms[1]) });
		}
		else
		{
			break;
		}
	}

	DataExt.BottomCoords.reserve(std::max(1, DataExt.Width + DataExt.Height - 1));
	for (int x = 0; x < std::max(1, DataExt.Width + DataExt.Height - 1); ++x)
	{
		if (!DataExt.IsCustomFoundation())
		{
			if (x < DataExt.Width)
				DataExt.BottomCoords.emplace_back(DataExt.Height - 1, x);
			else
				DataExt.BottomCoords.emplace_back(DataExt.Height + DataExt.Width - 2 - x, DataExt.Width - 1);
		}
		else
		{
			auto& coords = *DataExt.Foundations;
			MapCoord coord = { 0,0 };
			if (x < DataExt.Width)
				coord = { DataExt.Height - 1, x };
			else
				coord = { DataExt.Height + DataExt.Width - 2 - x, DataExt.Width - 1 };

			int loopX = x;
			while (std::find(coords.begin(), coords.end(), MapCoord{ coord.Y, coord.X }) == coords.end())
			{
				if (coord.X <= 0 || coord.Y <= 0)
				{
					if (std::find(coords.begin(), coords.end(), MapCoord{ coord.Y, coord.X }) == coords.end())
					{
						if (loopX < DataExt.Width)
						{
							loopX++;
							coord = { DataExt.Height, loopX + 1 };
						}
						else if (loopX > DataExt.Width)
						{
							loopX--;
							coord = { DataExt.Height + DataExt.Width - 1 - loopX, DataExt.Width };
						}
						else
						{
							break;
						}
					}
					else
					{
						break;
					}
				}
				coord.X--;
				coord.Y--;
			}
			DataExt.BottomCoords.emplace_back(coord);
		}
	}
}

BuildingPowers CMapDataExt::GetStructurePower(CBuildingData object)
{
	BuildingPowers ret{};
	if (object.PoweredOn == "0")
		return ret;
	auto roundToPrecision = [](double value, int precision)
		{
			double multiplier = std::pow(10.0, precision);
			return std::round(value * multiplier) / multiplier;
		};
	int strength = (int)((double)Variables::RulesMap.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
	if (strength == 0 && atoi(object.Health) > 0)
		strength = 1;

	int power1 = 0;
	int power2 = 0;
	int power3 = 0;
	int powerMain = Variables::RulesMap.GetInteger(object.TypeID, "Power");
	auto bioItr = CLoadingExt::BioReactors.find(object.TypeID);
	if (bioItr != CLoadingExt::BioReactors.end())
		powerMain += bioItr->second;
	if (powerMain > 0)
		powerMain = ((double)powerMain) * roundToPrecision(((double)strength / (double)Variables::RulesMap.GetInteger(object.TypeID, "Strength")), 5);

	if (object.Upgrade1 != "None" && atoi(object.Upgrades) >= 1)
	{
		power1 = Variables::RulesMap.GetInteger(object.Upgrade1, "Power");
		if (power1 > 0)
			power1 = ((double)power1) * roundToPrecision(((double)strength / (double)Variables::RulesMap.GetInteger(object.TypeID, "Strength")), 5);
	}
	if (object.Upgrade2 != "None" && atoi(object.Upgrades) >= 2)
	{
		power2 = Variables::RulesMap.GetInteger(object.Upgrade2, "Power");
		if (power2 > 0)
			power2 = ((double)power2) * roundToPrecision(((double)strength / (double)Variables::RulesMap.GetInteger(object.TypeID, "Strength")), 5);
	}
	if (object.Upgrade3 != "None" && atoi(object.Upgrades) >= 3)
	{
		power3 = Variables::RulesMap.GetInteger(object.Upgrade3, "Power");
		if (power3 > 0)
			power3 = ((double)power3) * roundToPrecision(((double)strength / (double)Variables::RulesMap.GetInteger(object.TypeID, "Strength")), 5);
	}
	ret.TotalPower = powerMain + power1 + power2 + power3;
	ret.Output = (powerMain > 0 ? powerMain : 0) 
		+ (power1 > 0 ? power1 : 0)
		+ (power2 > 0 ? power2 : 0)
		+ (power3 > 0 ? power3 : 0);
	ret.Drain = (powerMain < 0 ? powerMain : 0)
		+ (power1 < 0 ? power1 : 0)
		+ (power2 < 0 ? power2 : 0)
		+ (power3 < 0 ? power3 : 0);
	return ret;
}

BuildingPowers CMapDataExt::GetStructurePower(ppmfc::CString value)
{
	auto atoms = STDHelpers::SplitString(value, 16);
	CBuildingData object;
	object.TypeID = atoms[1];
	object.Health = atoms[2];
	object.Upgrades = atoms[10];
	object.Upgrade1 = atoms[12];
	object.Upgrade2 = atoms[13];
	object.Upgrade3 = atoms[14];
	object.PoweredOn = atoms[9];
	return GetStructurePower(object);
}

void CMapDataExt::GetBuildingDataByIniID(int bldID, CBuildingData& data)
{
	auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetValueAt("Structures", bldID), 16);
	data.House = atoms[0];
	data.TypeID = atoms[1];
	data.Health = atoms[2];
	data.Y = atoms[3];
	data.X = atoms[4];
	data.Facing = atoms[5];
	data.Tag = atoms[6];
	data.AISellable = atoms[7];
	data.AIRebuildable = atoms[8];
	data.PoweredOn = atoms[9];
	data.Upgrades = atoms[10];
	data.SpotLight = atoms[11];
	data.Upgrade1 = atoms[12];
	data.Upgrade2 = atoms[13];
	data.Upgrade3 = atoms[14];
	data.AIRepairable = atoms[15];
	data.Nominal = atoms[16];
}

int CMapDataExt::GetSafeTileIndex(int idx)
{
	if (idx >= CMapDataExt::TileDataCount)
		idx = 0;
	return idx;
}

bool CMapDataExt::IsBridgeTerrainTile(int tile)
{
    return TileData && tile >= 0 && tile < TileDataCount && IsBridgeTileSet(TileData[tile].TileSet);
}

bool CMapDataExt::IsBridgeTileSet(int tileSet)
{
    return tileSet >= 0 && (tileSet == BridgeSet || tileSet == WoodBridgeSet
        || std::ranges::any_of(ExtraBridgeSets, [tileSet](const auto& bridge) { return bridge.TileSet == tileSet; }));
}

bool CMapDataExt::IsExtraBridgeOverlay(WORD overlay)
{
    return std::ranges::any_of(ExtraBridgeSets, [overlay](const auto& bridge)
        { return bridge.OverlayY == overlay || bridge.OverlayX == overlay; });
}

static void LoadExtraBridgeSets(const std::vector<ppmfc::CString>& overlays)
{
    auto& bridges = CMapDataExt::ExtraBridgeSets;
    bridges.clear();
    auto theater = CINI::CurrentTheater();
    if (!theater)
        return;

    auto findOverlay = [&](const FString& id) -> WORD
    {
        const auto it = std::ranges::find_if(overlays, [&](const auto& name)
            { return id.CompareNoCase(name) == 0; });
        const auto index = it - overlays.begin();
        return it != overlays.end() && index < 0xFFFF ? static_cast<WORD>(index) : 0xFFFF;
    };

    for (const char* key : {"ExtraBridgeSets", "ExtraWoodBridgeSets"})
    {
        const FString typesKey = FString(key) + ".Types";
        const auto sets = FString::SplitStringTrimmed(theater->GetString("General", key));
        const auto types = FString::SplitStringTrimmed(theater->GetString("General", typesKey));

        for (size_t i = 0; i < std::min(sets.size(), types.size()); ++i)
        {
            if (sets[i].empty() && types[i].empty())
                continue;

            int tileSet = -1;
            const auto end = sets[i].data() + sets[i].size();
            const auto [ptr, error] = std::from_chars(sets[i].data(), end, tileSet);
            if (error != std::errc{} || ptr != end || tileSet < 0 || !types[i].ends_with('1'))
            {
                continue;
            }

            FString section;
            section.Format("TileSet%04d", tileSet);
            auto overlayX = types[i];
            overlayX.back() = '2';
            const WORD y = findOverlay(types[i]);
            const WORD x = findOverlay(overlayX);
            if (theater->GetInteger(section, "TilesInSet", 0) <= 0 || y == 0xFFFF || x == 0xFFFF)
            {
                continue;
            }
            bridges.push_back({tileSet, y, x, theater->GetString(section, "SetName", types[i])});
        }
    }
}

int CMapDataExt::GetSafeSubTileIndex(int tile, int idx)
{
	int tileIndex = GetSafeTileIndex(tile);
	const auto& Tile = TileData[tileIndex];
	if (0 <= idx && idx < Tile.TileBlockCount)
		return idx;
	return 0;
}

void CMapDataExt::AddCellTagExt(const char* lpTag, int dwPos)
{
	auto pThis = GetExtension();
	int X = pThis->GetXFromCoordIndex(dwPos);
	int Y = pThis->GetYFromCoordIndex(dwPos);
	auto pIsoView = CIsoViewExt::GetExtension();
    for (int gx = X - pIsoView->BrushSizeX / 2; gx <= X + pIsoView->BrushSizeX / 2; gx++)
    {
        for (int gy = Y - pIsoView->BrushSizeY / 2; gy <= Y + pIsoView->BrushSizeY / 2; gy++)
        {
            if (!CMapDataExt::IsCoordInFullMap(gx, gy) || !CIsoViewExt::CheckPackedCell(gx, gy))
                continue;

			int intKey = gx * MapFormat::PackedCellBase + gy;
			CINIExt::CurrentDocument->WriteString("CellTags", std::to_string(intKey).c_str(), lpTag);
        }
    }

    CMapData::Instance->UpdateFieldCelltagData(FALSE);
}

void CMapDataExt::UpdateTriggers()
{
	CMapDataExt::Triggers.clear();
	FMap<FString> TagMap;
	if (auto pSection = CINIExt::CurrentDocument().GetSection("Tags"))
	{
		for (auto& kvp : pSection->GetEntities())
		{
			auto tagAtoms = FString::SplitString(kvp.second);
			if (tagAtoms.size() < 3) continue;
			if (TagMap.find(tagAtoms[2]) == TagMap.end())
				TagMap[tagAtoms[2]] = kvp.first;
		}
	}
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Triggers")) {
		for (const auto& pair : pSection->GetEntities()) {
			std::shared_ptr<Trigger> trigger(Trigger::create(pair.first, &TagMap));
			if (!trigger) {
				continue;
			}
			if (CMapDataExt::Triggers.find(pair.first) == CMapDataExt::Triggers.end()) {
				CMapDataExt::Triggers[pair.first] = std::move(trigger);
			}
		}
	}    
	if (TriggerSort::Instance.IsVisible())
	{
		TriggerSort::Instance.LoadAllTriggers();
	}
	for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
	{
		auto o = &CNewTrigger::Instance[i];
		if (o->CurrentTrigger)
		{
			o->CurrentTrigger = CMapDataExt::GetTrigger(o->CurrentTriggerID);
		}
	}
}

FString CMapDataExt::AddTrigger(std::shared_ptr<Trigger> trigger) {
	if (!trigger) {
		return "";
	}
	FString id = trigger->ID;
	CMapDataExt::Triggers[id] = std::move(trigger);
	return id;
}

FString CMapDataExt::AddTrigger(FString id) {
	std::shared_ptr<Trigger> trigger(Trigger::create(id));

	if (!trigger) {
		return "";
	}

	CMapDataExt::Triggers[id] = std::move(trigger);
	return id;
}

std::shared_ptr<Trigger> CMapDataExt::GetTrigger(FString id) {
	auto it = CMapDataExt::Triggers.find(id);
	if (it != Triggers.end()) {
		return it->second;
	}
	return nullptr;
}

void CMapDataExt::DeleteTrigger(FString id)
{
	auto it = CMapDataExt::Triggers.find(id);
	if (it != CMapDataExt::Triggers.end()) {
		CMapDataExt::Triggers.erase(it);
	}
}

void CMapDataExt::ReloadTrigger(const FString& id)
{
	auto it = Triggers.find(id);
	if (it != Triggers.end()) {
		auto atoms = FString::SplitString(CINIExt::CurrentDocument->GetString("Triggers", id));
		it->second->LoadFromMap(id, atoms);
	}
}

bool CMapDataExt::IsTileIntact(int x, int y, int startX, int startY, int right, int bottom)
{
	if (!this->IsCoordInMap(x, y))
		return false;
	int pos = this->GetCoordIndex(x, y);
	auto cell = this->GetCellAt(pos);
	int tileIndex = GetSafeTileIndex(cell->TileIndex);

	int oriX = x - cell->TileSubIndex / CMapDataExt::TileData[tileIndex].Width;
	int oriY = y - cell->TileSubIndex % CMapDataExt::TileData[tileIndex].Width;

	int subIdx = 0;
	for (int m = 0; m < CMapDataExt::TileData[tileIndex].Height; m++)
	{
		for (int n = 0; n < CMapDataExt::TileData[tileIndex].Width; n++)
		{
			if (!this->IsCoordInMap(m + oriX, n + oriY))
				return false;
			if (startX >= 0)
				if (m + oriX < startX || n + oriY < startY || m + oriX >= right || n + oriY >= bottom)
					return false;

			auto cell2 = this->GetCellAt(m + oriX, n + oriY);
			int tileIndex2 = GetSafeTileIndex(cell2->TileIndex);

			if (CMapDataExt::TileData[tileIndex].TileBlockDatas[subIdx].ImageData != NULL)
			{
				if (tileIndex != tileIndex2)
					return false;

				if (cell2->TileSubIndex != subIdx)
					return false;
			}

			subIdx++;
		}
	}

	return true;
}

void CMapDataExt::SetHeightAt(int x, int y, int height)
{
	auto cell = this->TryGetCellAt(x, y);
	if (ExtConfigs::PlaceTileSkipHide)
	{
		if (CMapDataExt::IsHiddenCell(cell))
			return;
	}

	if (height < 0) height = 0;
	if (height > 14) height = 14;
	if (this->IsCoordInFullMap(x, y))
	{	
		cell->Height = height;
	}
}

void CMapDataExt::ReplaceRampWithFlat(int X, int Y)
{
	auto cell = TryGetCellAt(X, Y);
	if (ExtConfigs::PlaceTileSkipHide)
	{
		if (CMapDataExt::IsHiddenCell(cell))
			return;
	}
	const auto& tileData = CMapDataExt::TileData[GetSafeTileIndex(cell->TileIndex)];
	if (tileData.TileSet == RampBase)
	{
		int flatTile = CMapDataExt::TileSet_starts[0];
		const auto& flatTileData = CMapDataExt::TileData[flatTile];
		cell->TileIndex = flatTile;
		cell->TileSubIndex = 0;
		cell->Flag.AltIndex = STDHelpers::RandomSelectInt(0, flatTileData.AltTypeCount + 1);
	}

	for (auto& info : TheaterInfo::CurrentInfo)
	{
		if (tileData.TileSet == info.Ramp)
		{
			int flatTile = info.MorphableIndex;
			const auto& tileData = CMapDataExt::TileData[flatTile];
			cell->TileIndex = flatTile;
			cell->TileSubIndex = 0;
			cell->Flag.AltIndex = STDHelpers::RandomSelectInt(0, tileData.AltTypeCount + 1);
			break;
		}
	}
}

void CMapDataExt::PlaceTileAt(int X, int Y, int index, int callType,
	int clipMinX, int clipMinY, int clipMaxX, int clipMaxY,
	const std::set<MapCoord>* clipCells)
{
	if (!this->IsCoordInMap(X, Y))
		return;

	auto InClipRect = [&](int cx, int cy) -> bool
	{
		if (cx < clipMinX || cx > clipMaxX || cy < clipMinY || cy > clipMaxY)
			return false;
		if (clipCells && clipCells->find(MapCoord{ cx, cy }) == clipCells->end())
			return false;
		return true;
	};

	if (ExtConfigs::PlaceTileSkipHide && callType != 3) // 3 = cut
	{
		const auto cell = this->TryGetCellAt(X, Y);
		if (CMapDataExt::IsHiddenCell(cell))
			return;
	}

	if (index < CUSTOM_TILE_START)
	{
		index = CMapDataExt::GetSafeTileIndex(index);
		if (index > CMapDataExt::TileDataCount) return;
		const auto& tileData = CMapDataExt::TileData[index];
		int width = CMapDataExt::TileData[index].Width;
		int height = CMapDataExt::TileData[index].Height;
		int startHeight = this->GetCellAt(X, Y)->Height;
		const bool isBridge = IsBridgeTerrainTile(index);

		int subIdx = 0;
		switch (callType)
		{
		case 1: // random terrain
		{
			for (int m = 0; m < height; m++)
			{
				for (int n = 0; n < width; n++)
				{
					int cx = m + X;
					int cy = n + Y;
					if (tileData.TileBlockDatas[subIdx].ImageData != NULL
						&& this->IsCoordInMap(cx, cy)
						&& InClipRect(cx, cy))
					{
						auto& cellExt = CMapDataExt::CellDataExts[this->GetCoordIndex(cx, cy)];
						if (cellExt.AddRandomTile) return;
					}
					subIdx++;
				}
			}
		}
		break;
		default:
			break;
		}

		subIdx = 0;
		for (int m = 0; m < height; m++)
		{
			for (int n = 0; n < width; n++)
			{
				int cx = m + X;
				int cy = n + Y;
				if (tileData.TileBlockDatas[subIdx].ImageData != NULL
					&& this->IsCoordInMap(cx, cy)
					&& InClipRect(cx, cy))
				{
					auto cell = this->GetCellAt(cx, cy);
					cell->TileIndex = index;
					cell->TileSubIndex = subIdx;
					cell->Flag.AltIndex = isBridge ? 0 : STDHelpers::RandomSelectInt(0, tileData.AltTypeCount + 1);
					SetHeightAt(cx, cy, startHeight + tileData.TileBlockDatas[subIdx].Height);
					CMapData::Instance->UpdateMapPreviewAt(cx, cy);

					auto& cellExt = CMapDataExt::CellDataExts[this->GetCoordIndex(cx, cy)];
					switch (callType)
					{
					case 1: // random terrain
					{
						cellExt.AddRandomTile = true;
						break;
					}
					case 2: // line tile
					{
						cellExt.LineToolProcessed = true;
						break;
					}
					break;
					default:
						break;
					}
				}
				subIdx++;
			}
		}
	}
	else
	{
		auto customTileData = CMapDataExt::GetCustomTile(index);
		int width = customTileData->Width;
		int height = customTileData->Height;
		int startHeight = this->GetCellAt(X, Y)->Height;

		int subIdx = 0;
		switch (callType)
		{
		case 1: // random terrain
		{
			for (int m = 0; m < height; m++)
			{
				for (int n = 0; n < width; n++)
				{
					int cx = m + X;
					int cy = n + Y;
					if (customTileData->TileBlockDatas[subIdx].HasTileBlock
						&& customTileData->TileBlockDatas[subIdx].GetTileBlock()->ImageData
						&& this->IsCoordInMap(cx, cy)
						&& InClipRect(cx, cy))
					{
						auto& cellExt = CMapDataExt::CellDataExts[this->GetCoordIndex(cx, cy)];
						if (cellExt.AddRandomTile) return;
					}
					subIdx++;
				}
			}
		}
		break;
		default:
			break;
		}

		subIdx = 0;
		for (int m = 0; m < height; m++)
		{
			for (int n = 0; n < width; n++)
			{
				int cx = m + X;
				int cy = n + Y;
				auto& tile = customTileData->TileBlockDatas[subIdx];
				if (tile.GetTileBlock() && tile.GetTileBlock()->ImageData
					&& this->IsCoordInMap(cx, cy)
					&& InClipRect(cx, cy))
				{
					auto tileData = CMapDataExt::TileData[tile.TileIndex];
					const bool isBridge = IsBridgeTerrainTile(tile.TileIndex);

					auto cell = this->GetCellAt(cx, cy);
					cell->TileIndex = tile.TileIndex;
					cell->TileSubIndex = tile.SubTileIndex;
					cell->Flag.AltIndex = isBridge ? 0 : STDHelpers::RandomSelectInt(0, tileData.AltTypeCount + 1);
					SetHeightAt(cx, cy, startHeight + tile.GetHeight());
					CMapData::Instance->UpdateMapPreviewAt(cx, cy);

					auto& cellExt = CMapDataExt::CellDataExts[this->GetCoordIndex(cx, cy)];
					switch (callType)
					{
					case 1: // random terrain
					{
						cellExt.AddRandomTile = true;
						break;
					}
					case 2: // line tile
					{
						cellExt.LineToolProcessed = true;
						break;
					}
					break;
					default:
						break;
					}
				}
				subIdx++;
			}
		}
	}
}

std::vector<MapCoord> CMapDataExt::GetIntactTileCoords(int x, int y, bool oriIntact)
{
	std::vector<MapCoord> ret;
	if (!oriIntact || IsTileIntact(x, y))
	{
		int pos = this->GetCoordIndex(x, y);
		auto cell = this->GetCellAt(pos);
		int tileIndex = GetSafeTileIndex(cell->TileIndex);

		int oriX = x - cell->TileSubIndex / CMapDataExt::TileData[tileIndex].Width;
		int oriY = y - cell->TileSubIndex % CMapDataExt::TileData[tileIndex].Width;

		int subIdx = 0;
		for (int m = 0; m < CMapDataExt::TileData[tileIndex].Height; m++)
		{
			for (int n = 0; n < CMapDataExt::TileData[tileIndex].Width; n++)
			{
				if (CMapDataExt::TileData[tileIndex].TileBlockDatas[subIdx].ImageData != NULL)
				{
					MapCoord mc;
					mc.X = m + oriX;
					mc.Y = n + oriY;
					ret.push_back(mc);
				}
				subIdx++;
			}
		}

		return ret;
	}
	return ret;
}

LandType CMapDataExt::GetAltLandType(int tileIndex, int TileSubIndex)
{
	if (tileIndex >= CMapDataExt::TileDataCount)
		tileIndex = 0;

	if (TileData[tileIndex].TileSet != ShorePieces && TileData[tileIndex].TileSet == AutoShore_ShoreTileSet)
	{
		int relativeIdx = tileIndex - TileSet_starts[TileData[tileIndex].TileSet];
		ppmfc::CString key;
		key.Format("%d_%d", relativeIdx, TileSubIndex);
		if (CINI::FAData->KeyExists("ShoreTerrainRA2", key))
		{
			if (CINI::FAData->GetInteger("ShoreTerrainRA2", key) >= 0)
			{
				return LandType::Water;
			}
			else
			{
				return LandType::Rough;
			}
		}
	}

	auto& tile = CMapDataExt::TileData[tileIndex];
	if (tile.TileBlockCount == 0)
		return LandType::Clear13;
	if (TileSubIndex >= tile.TileBlockCount)
		TileSubIndex = 0;
	return tile.TileBlockDatas[TileSubIndex].TerrainTypeAlt;
}

LandType CMapDataExt::GetLandType(int tileIndex, int TileSubIndex)
{
	if (tileIndex >= CMapDataExt::TileDataCount)
		tileIndex = 0;
	auto& tile = CMapDataExt::TileData[tileIndex];
	if (tile.TileBlockCount == 0)
		return LandType::Clear13;
	if (TileSubIndex >= tile.TileBlockCount)
		TileSubIndex = 0;
	return tile.TileBlockDatas[TileSubIndex].TerrainType;
}

void CMapDataExt::PlaceWallAt(int dwPos, int overlay, int damageStage, bool firstRun)
{
	auto Map = CMapDataExt::GetExtension();
	if (!Map->IsCoordInMap(dwPos)) return;
	if (damageStage == -1)
		damageStage = Map->GetOverlayDataAt(dwPos) / 16;
	else if (damageStage == -2)
	{
		auto&& overlays = Variables::RulesMap.ParseIndicies("OverlayTypes", true);
		int damageLevel = CINI::Art().GetInteger(overlays[overlay], "DamageLevels", 1);
		std::vector<int> rnd;
		for (int i = 0; i < damageLevel; i++)
			rnd.push_back(i);

		damageStage = STDHelpers::RandomSelectInt(rnd);
	}

	int overlayData = 16 * damageStage;
	int X = Map->GetXFromCoordIndex(dwPos);
	int Y = Map->GetYFromCoordIndex(dwPos);
	if (firstRun)
		Map->SetNewOverlayAt(dwPos, overlay);
	else
		if (Map->GetOverlayAt(dwPos) != overlay)
			return;

	if (!ExtConfigs::DisableAutoConnectWall)
	{
		//                              8      2    4      1
		//                              NW     SE   SW     NE
		const int loopCheck[4][2] = { {0,-1},{0,1},{1,0},{-1,0} };

		if (Map->IsCoordInMap(X + loopCheck[0][0], Y + loopCheck[0][1]))
		{
			int thisPos = Map->GetCoordIndex(X + loopCheck[0][0], Y + loopCheck[0][1]);
			if (Map->GetOverlayAt(thisPos) == overlay)
				overlayData += 8;
		}
		if (Map->IsCoordInMap(X + loopCheck[1][0], Y + loopCheck[1][1]))
		{
			int thisPos = Map->GetCoordIndex(X + loopCheck[1][0], Y + loopCheck[1][1]);
			if (Map->GetOverlayAt(thisPos) == overlay)
				overlayData += 2;
		}
		if (Map->IsCoordInMap(X + loopCheck[2][0], Y + loopCheck[2][1]))
		{
			int thisPos = Map->GetCoordIndex(X + loopCheck[2][0], Y + loopCheck[2][1]);
			if (Map->GetOverlayAt(thisPos) == overlay)
				overlayData += 4;
		}
		if (Map->IsCoordInMap(X + loopCheck[3][0], Y + loopCheck[3][1]))
		{
			int thisPos = Map->GetCoordIndex(X + loopCheck[3][0], Y + loopCheck[3][1]);
			if (Map->GetOverlayAt(thisPos) == overlay)
				overlayData += 1;
		}
	}

	Map->SetOverlayDataAt(dwPos, overlayData);

	if (firstRun && !ExtConfigs::DisableAutoConnectWall)
	{
		PlaceWallAt(Map->GetCoordIndex(X - 1, Y), overlay, -1, false);
		PlaceWallAt(Map->GetCoordIndex(X + 1, Y), overlay, -1, false);
		PlaceWallAt(Map->GetCoordIndex(X, Y - 1), overlay, -1, false);
		PlaceWallAt(Map->GetCoordIndex(X, Y + 1), overlay, -1, false);
	}

}

int CMapDataExt::GetInfantryAt(int dwPos, int dwSubPos)
{
	if (dwSubPos < 0)
	{
		int i;
		for (i = 0; i < 3; i++)
			if (CMapData::Instance->CellDatas[dwPos].Infantry[i] != -1)
				return CMapData::Instance->CellDatas[dwPos].Infantry[i];
		return -1;
	}
	if (dwSubPos == 4)
		dwSubPos = 0;
	else if (dwSubPos == 3)
		dwSubPos = 2;
	else if (dwSubPos == 2)
		dwSubPos = 1;
	else if (dwSubPos == 1)
		dwSubPos = 0;
	return CMapData::Instance->CellDatas[dwPos].Infantry[dwSubPos];
}

void CMapDataExt::InitOreValue()
{
    OreValue[OreType::Aboreus] = Variables::RulesMap.GetInteger("Aboreus", "Value");
    OreValue[OreType::Cruentus] = Variables::RulesMap.GetInteger("Cruentus", "Value");
    OreValue[OreType::Riparius] = Variables::RulesMap.GetInteger("Riparius", "Value");
    OreValue[OreType::Vinifera] = Variables::RulesMap.GetInteger("Vinifera", "Value");
}

void CMapDataExt::SmoothAll()
{
	if (CFinalSunApp::Instance().DisableAutoLat)
		return;

	auto pIsoView = reinterpret_cast<CFinalSunDlg*>(CFinalSunApp::Instance->m_pMainWnd)->MyViewFrame.pIsoView;
	auto tileDataBrush = CMapDataExt::TileData[CIsoView::CurrentCommand->Type];
	auto point = CIsoViewExt::GetExtension()->GetCurrentMapCoord(CIsoView::GetInstance()->MouseCurrentPosition);

	for (int x = -tileDataBrush.Height; x < (pIsoView->BrushSizeX - 1) * tileDataBrush.Height + 2; x++)
	{
		for (int y = -tileDataBrush.Width; y < (pIsoView->BrushSizeY - 1) * tileDataBrush.Width + 2; y++)
		{
			SmoothTileAt(x + point.X, y + point.Y);
		}
	}
}

void CMapDataExt::SmoothWater()
{
	int side = CMapData::Instance->MapWidthPlusHeight;
	auto CellDatas = CMapData::Instance->CellDatas;

	// first check all the water tiles
	for (int i = 0; i < CMapData::Instance->CellDataCount; i++)
	{
		auto& cellExt = CMapDataExt::CellDataExts[i];
		auto& cell = CMapData::Instance->CellDatas[i];
		cellExt.Processed = false;
		cellExt.IsWater = false;
		for (auto idx : TheaterInfo::CurrentBigWaters)
			if (cell.TileIndex == idx)
				cellExt.IsWater = true;
		for (auto idx : TheaterInfo::CurrentSmallWaters)
			if (cell.TileIndex == idx)
				cellExt.IsWater = true;
	}

	// then replace all 2x2 water
	for (int i = 0; i < CMapData::Instance->CellDataCount; i++)
	{
		int Y = i / side;
		int X = i % side;
		if (!CMapData::Instance->IsCoordInMap(X, Y))
			continue;

		auto& cell = CMapDataExt::CellDataExts[i];
		if (cell.IsWater && !cell.Processed)
		{
			bool replaceBig = true;
			for (int d = 0; d < 2; d++)
			{
				for (int e = 0; e < 2; e++)
				{
					int dwPos = X + d + (Y + e) * side;
					auto& newCell = CMapDataExt::CellDataExts[dwPos];
					if (!newCell.IsWater || newCell.Processed)
						replaceBig = false;
				}
			}
			if (replaceBig)
			{
				int random = STDHelpers::RandomSelectInt(TheaterInfo::CurrentBigWaters);
				int subIdx = 0;
				for (int d = 0; d < 2; d++)
				{
					for (int e = 0; e < 2; e++)
					{
						int dwPos = X + d + (Y + e) * side;
						CellDatas[dwPos].TileIndex = random;
						CellDatas[dwPos].TileSubIndex = subIdx++;
						CellDatas[dwPos].Flag.AltIndex = 0;
						CMapDataExt::CellDataExts[dwPos].Processed = true;
					}
				}
			}
		}
	}

	// last fill remained 1x1 water
	for (int i = 0; i < CMapData::Instance->CellDataCount; i++)
	{
		int Y = i / side;
		int X = i % side;
		if (! CMapData::Instance->IsCoordInMap(X, Y))
			continue;

		auto& cell = CMapDataExt::CellDataExts[i];
		if (cell.IsWater && !cell.Processed)
		{
			int random = STDHelpers::RandomSelectInt(TheaterInfo::CurrentSmallWaters);
			int dwPos = X + Y  * side;
			CellDatas[dwPos].TileIndex = random;
			CellDatas[dwPos].TileSubIndex = 0;
			CellDatas[dwPos].Flag.AltIndex = 0;
			CMapDataExt::CellDataExts[dwPos].Processed = true;
		}
	}
}

void CMapDataExt::SmoothTileAt(int X, int Y, bool gameLAT)
{
	if (!CMapData::Instance->IsCoordInMap(X, Y))
		return;

	auto isValidSet = [](int set)
	{
		return set >= 0 && set + 1 < CMapDataExt::TileSet_starts.size();
	};

	auto& mapData = CMapData::Instance();
	auto cellDatas = mapData.CellDatas;
	auto& ini = CINI::CurrentTheater();
	auto& fadata = CINI::FAData();

	auto cell = CMapData::Instance().TryGetCellAt(X, Y);
	if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
		return;

	int tileIndex = GetSafeTileIndex(cell->TileIndex);
	int dwPos = X + Y * mapData.MapWidthPlusHeight;
			
	int loopLimit = CMapDataExt::Tile_to_lat.size();
	if (gameLAT)
		loopLimit = 7;
	for (int latidx = 0; latidx < loopLimit; ++latidx)
	{
		const auto& latInfo = CMapDataExt::Tile_to_lat[latidx];
		int iSmoothSet = latInfo.SmoothSet;
		int iLatSet = latInfo.LatSet;
		int iClearSet = latInfo.ClearSet;

		int tileSet = CMapDataExt::TileData[tileIndex].TileSet;

		if (isValidSet(iLatSet) && isValidSet(iSmoothSet) &&
			(tileSet == iSmoothSet || tileSet == iLatSet))
		{
			const auto& otherLats = Same_Smooth_tile_lats[iSmoothSet];
			std::vector<int> SmoothLatList;
			for (int slIdx = CMapDataExt::TileSet_starts[iLatSet]; slIdx < CMapDataExt::TileSet_starts[iLatSet + 1]; slIdx++)
				SmoothLatList.push_back(slIdx);
			for (int slIdx = CMapDataExt::TileSet_starts[iSmoothSet]; slIdx < CMapDataExt::TileSet_starts[iSmoothSet + 1]; slIdx++)
				SmoothLatList.push_back(slIdx);

			//PaveTile	-	MiscPaveTile	
			//PaveTile	-	Medians	
			//PaveTile	-	PavedRoads	
			//CrystalTile	-	CrystalCliff	(Firestorm only)
			//GreenTile	-	ShorePieces	(Red Alert 2/Yuri's Revenge only)
			//GreenTile	-	WaterBridge	(Red Alert 2/Yuri's Revenge only)
			if (iSmoothSet == PaveTile)
			{
				if (isValidSet(MiscPaveTile))
					for (int slIdx = CMapDataExt::TileSet_starts[MiscPaveTile]; slIdx < CMapDataExt::TileSet_starts[MiscPaveTile + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
				if (isValidSet(Medians))
					for (int slIdx = CMapDataExt::TileSet_starts[Medians]; slIdx < CMapDataExt::TileSet_starts[Medians + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
				if (isValidSet(PavedRoads))
					for (int slIdx = CMapDataExt::TileSet_starts[PavedRoads]; slIdx < CMapDataExt::TileSet_starts[PavedRoads + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
			}
			if (iSmoothSet == GreenTile)
			{
				if (isValidSet(ShorePieces))
					for (int slIdx = CMapDataExt::TileSet_starts[ShorePieces]; slIdx < CMapDataExt::TileSet_starts[ShorePieces + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
				if (isValidSet(WaterBridge))
					for (int slIdx = CMapDataExt::TileSet_starts[WaterBridge]; slIdx < CMapDataExt::TileSet_starts[WaterBridge + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
			}
			for (const auto& info : Tile_to_lat)
			{
				if (info.ClearSet != ClearSet && tileSet == info.ClearSet)
				{
					if (isValidSet(info.SmoothSet))
					{
						for (int slIdx = CMapDataExt::TileSet_starts[info.SmoothSet]; slIdx < CMapDataExt::TileSet_starts[info.SmoothSet + 1]; slIdx++)
							SmoothLatList.push_back(slIdx);
					}
					if (isValidSet(info.LatSet))
					{
						for (int slIdx = CMapDataExt::TileSet_starts[info.LatSet]; slIdx < CMapDataExt::TileSet_starts[info.LatSet + 1]; slIdx++)
							SmoothLatList.push_back(slIdx);
					}
				}
			}
			for (auto index : otherLats)
			{
				const auto& info = Tile_to_lat[index];
				if (isValidSet(info.LatSet))
				{
					for (int slIdx = CMapDataExt::TileSet_starts[info.LatSet]; slIdx < CMapDataExt::TileSet_starts[info.LatSet + 1]; slIdx++)
						SmoothLatList.push_back(slIdx);
				}
			}
			
			if (!gameLAT)
				if (!latInfo.IgnoredSets.empty())
				{
					for (auto& ingore : latInfo.IgnoredSets)
					{
						SmoothLatList.push_back(ingore);
					}
				}

			bool ts[3][3]{ false };
			const int loop[5][2] = { {0, 0},{0, -1},{0, 1},{1, 0},{-1, 0} };
			std::set<int> neighbourSets;
			bool hasDifferentLatNeighbours = false;
			for (auto pair : loop)
			{
				int x = pair[0];
				int y = pair[1];
				if (CMapData::Instance->IsCoordInMap(X + x, Y + y))
				{
					auto cell2 = CMapData::Instance().TryGetCellAt(X + x, Y + y);
					int tileIndex2 = GetSafeTileIndex(cell2->TileIndex);
					int tileSet2 = TileData[tileIndex2].TileSet;
					auto it = std::find(SmoothLatList.begin(), SmoothLatList.end(), tileIndex2);

					if (it != SmoothLatList.end())
					{
						ts[x + 1][y + 1] = true;
					}
					else
					{
						ts[x + 1][y + 1] = false;
						for (const auto& info : Tile_to_lat)
						{
							if (tileSet2 == info.SmoothSet || tileSet2 == info.LatSet)
							{
								tileSet2 = info.SmoothSet;
								break;
							}
						}
						bool added = false;
						for (auto& index : otherLats)
						{
							const auto& info = Tile_to_lat[index];
							if (tileSet2 == info.ClearSet)
							{
								neighbourSets.insert(tileSet2);
								added = true;
								break;
							}
						}
						if (!added)
							neighbourSets.insert(ClearSet);
					}
				}
				else
					ts[x + 1][y + 1] = false;
			}

			hasDifferentLatNeighbours = neighbourSets.size() > 1;
			if (hasDifferentLatNeighbours)
			{
				for (auto index : otherLats)
				{
					const auto& info = Tile_to_lat[index];
					if (info.ClearSet == ClearSet)
					{
						iLatSet = info.LatSet;
						break;
					}
				}
			}
			else if (neighbourSets.size() == 1)
			{
				for (auto index : otherLats)
				{
					const auto& info = Tile_to_lat[index];
					if (info.ClearSet == *neighbourSets.begin())
					{
						iLatSet = info.LatSet;
						break;
					}
				}
			}

			int needed = -1;
			if (ts[1][1])
			{
				// single lat
				if (!ts[0][1] && !ts[1][0] && !ts[1][2] && !ts[2][1])
					needed = 16;
				else if (ts[0][1] && ts[1][0] && ts[1][2] && ts[2][1])
					needed = 0;
				else if (ts[0][1] && ts[2][1] && !ts[1][0] && !ts[1][2])
					needed = 11;
				else if (ts[1][0] && ts[1][2] && !ts[0][1] && !ts[2][1])
					needed = 6;
				else if (!ts[1][0] && ts[0][1] && ts[2][1])
					needed = 9;
				else if (!ts[2][1] && ts[1][0] && ts[1][2])
					needed = 5;
				else if (!ts[1][2] && ts[0][1] && ts[2][1])
					needed = 3;
				else if (!ts[0][1] && ts[1][0] && ts[1][2])
					needed = 2;
				else if (ts[0][1] && !ts[1][0] && !ts[1][2] && !ts[2][1])
					needed = 15;
				else if (ts[1][2] && !ts[1][0] && !ts[0][1] && !ts[2][1])
					needed = 14;
				else if (ts[2][1] && !ts[1][0] && !ts[0][1] && !ts[1][2])
					needed = 12;
				else if (ts[1][0] && !ts[0][1] && !ts[1][2] && !ts[2][1])
					needed = 8;
				else if (!ts[1][0] && !ts[2][1])
					needed = 13;   			    
				else if (!ts[1][0] && !ts[0][1])
					needed = 10;   			    
				else if (!ts[2][1] && !ts[1][2])
					needed = 7;	   			    
				else if (!ts[0][1] && !ts[1][2])
					needed = 4;
			}

			needed -= 1;
			int i = 0;
			if (needed == -1)
			{
				i = CMapDataExt::TileSet_starts[iSmoothSet];

				cellDatas[dwPos].TileIndex = i;
				cellDatas[dwPos].TileSubIndex = 0;
				cellDatas[dwPos].Flag.AltIndex = STDHelpers::RandomSelectInt(0, CMapDataExt::TileData[i].AltTypeCount + 1);
			}
			else if (needed >= 0)
			{
				i = CMapDataExt::TileSet_starts[iLatSet];

				// i is first lat tile
				int e;
				for (e = 0; e < needed; e++)
				{
					i += CMapDataExt::TileData[i].TileBlockCount;
				}

				cellDatas[dwPos].TileIndex = i;
				cellDatas[dwPos].TileSubIndex = 0;
				cellDatas[dwPos].Flag.AltIndex = STDHelpers::RandomSelectInt(0, CMapDataExt::TileData[i].AltTypeCount + 1);
			}

		}
	}
}

bool CMapDataExt::CreateSlopeAt(int x, int y, bool IgnoreMorphable, bool considerRamp)
{
	std::array<VertexHeight, 4> vertexHeights;
	for (int i = 0; i < 4; ++i)
	{
		vertexHeights.at(i) = VertexHeight::GetCoordVertexHeight({x, y}, VertexType(i), IgnoreMorphable, considerRamp);
	}
	VertexHeight::ApplyRampToCell({x, y}, vertexHeights, IgnoreMorphable);
	return true;
}

int CMapDataExt::GetRampIndex(int tileIndex, int rampType)
{
	tileIndex = GetSafeTileIndex(tileIndex);
	int originTileSet = TileData[tileIndex].TileSet;
	for (auto& info : TheaterInfo::CurrentInfo)
	{			
		int iSmoothSet = info.Morphable;
		int iLatSet = info.Morphable;
		for (const auto& latInfo : CMapDataExt::Tile_to_lat)
		{
			if (iSmoothSet == latInfo.SmoothSet)
			{
				iLatSet = latInfo.LatSet;
				break;
			}
			else if (iLatSet == latInfo.LatSet)
			{
				iSmoothSet = latInfo.SmoothSet;
				break;
			}
		}
		if (info.MorphableIndex == CMapDataExt::TileSet_starts[originTileSet]) // count all tiles
		{
			if (rampType < 0)
			{		
				if (originTileSet == iSmoothSet || originTileSet == iLatSet)
				{
					return tileIndex;
				}
				else if (originTileSet == info.Ramp)
				{
					return CMapDataExt::TileSet_starts[iSmoothSet];
				}
			}
			if (rampType >= 0)
			{
				if (originTileSet == iSmoothSet || originTileSet == iLatSet || originTileSet == info.Ramp)
				{
					return CMapDataExt::TileSet_starts[info.Ramp] + rampType;
				}
			}
		}
		else
		{
			if (rampType < 0)
			{		
				if (tileIndex == info.MorphableIndex || originTileSet == iLatSet || originTileSet == info.Ramp)
				{
					return info.MorphableIndex;
				}
			}
			if (rampType >= 0)
			{
				if (tileIndex == info.MorphableIndex || originTileSet == iLatSet || originTileSet == info.Ramp)
				{
					return CMapDataExt::TileSet_starts[info.Ramp] + rampType;
				}
			}
		}

	}
	if (rampType < 0 || RampBase <= 0)
	{
		return 0;
	}
	return CMapDataExt::TileSet_starts[RampBase] + rampType;
}

void CMapDataExt::UpdateFieldStructureData_Index(int iniIndex, ppmfc::CString value, bool refreshCenter)
{
	if (value == "")
		value = CINIExt::CurrentDocument->GetValueAt("Structures", iniIndex);

	int cellIndex = StructureIndexMap.size();
	if (cellIndex > SHRT_MAX && !CIsoView::IsMouseMoving)
	{
		UpdateFieldStructureData_Optimized();
	}
	else
	{
		for (int i = 0; i < cellIndex; ++i)
		{
			if (CMapDataExt::StructureIndexMap[i] >= iniIndex)
				CMapDataExt::StructureIndexMap[i]++;
		}
		StructureIndexMap.push_back(iniIndex);

		CBuildingDataFS obj;
		GetBuildingDataFS(value.GetString(), obj);

		BuildingRenderData data;
		data.HouseColor = GetHouseRemapColor(obj.House);
		data.ID = obj.TypeID;
		data.Strength = std::clamp(atoi(obj.Health), 0, 256);
		data.Y = atoi(obj.Y);
		data.X = atoi(obj.X);
		data.Facing = atoi(obj.Facing);
		data.PowerUpCount = atoi(obj.Upgrades);
		data.PowerUp1 = obj.Upgrade1;
		data.PowerUp2 = obj.Upgrade2;
		data.PowerUp3 = obj.Upgrade3;
		data.poweredOn = obj.PoweredOn != "0";
		CMapDataExt::BuildingRenderDatasFix.insert(CMapDataExt::BuildingRenderDatasFix.begin() + iniIndex, data);
		CMapDataExt::BuildingDatasExt.insert(CMapDataExt::BuildingDatasExt.begin() + iniIndex, std::move(obj));

		int X = data.X;
		int Y = data.Y;
		const int BuildingIndex = CMapDataExt::GetBuildingTypeIndex(data.ID);
		const auto& DataExt = CMapDataExt::BuildingDataExts[BuildingIndex];
		if (!DataExt.IsCustomFoundation())
		{
			for (int dy = 0; dy < DataExt.Width; ++dy)
			{
				for (int dx = 0; dx < DataExt.Height; ++dx)
				{
					const int x = X + dx;
					const int y = Y + dy;
					int coord = CMapData::Instance->GetCoordIndex(x, y);
					if (coord < CMapData::Instance->CellDataCount)
					{
						auto pCell = CMapData::Instance->GetCellAt(coord);
						CMapDataExt::GetCold(coord).Structures_insert(cellIndex, BuildingIndex);
						pCell->Structure = cellIndex;
						pCell->TypeListIndex = BuildingIndex;
						if (!CMapDataExt::SkipUpdateMinimap)
							CMapData::Instance->UpdateMapPreviewAt(x, y);
					}
				}
			}
		}
		else
		{
			for (const auto& block : *DataExt.Foundations)
			{
				const int x = X + block.Y;
				const int y = Y + block.X;
				int coord = CMapData::Instance->GetCoordIndex(x, y);
				if (coord < CMapData::Instance->CellDataCount)
				{
					auto pCell = CMapData::Instance->GetCellAt(coord);
					CMapDataExt::GetCold(coord).Structures_insert(cellIndex, BuildingIndex);
					pCell->Structure = cellIndex;
					pCell->TypeListIndex = BuildingIndex;
					if (!CMapDataExt::SkipUpdateMinimap)
						CMapData::Instance->UpdateMapPreviewAt(x, y);
				}
			}
		}

		if (ExtConfigs::InGameDisplay_RemapableOverlay)
		{
			if (refreshCenter)
			{
				// wall buildings can't affect overlays
				if (!Variables::RulesMap.GetBool(data.ID, "Wall"))
					CMapDataExt::RemapableOverlay_AddBuilding(cellIndex, { X + DataExt.Height / 2, Y + DataExt.Width / 2 });
			}
			else
			{
				if (!Variables::RulesMap.GetBool(data.ID, "Wall"))
					BuildingCenterCoords[cellIndex] = { X + DataExt.Height / 2, Y + DataExt.Width / 2 };
			}
		}
	}
}

void CMapDataExt::UpdateFieldStructureData_Optimized()
{
	auto Map = &CMapData::Instance();
	auto& fielddata_size = Map->CellDataCount;
	auto& fielddata = Map->CellDatas;
	BuildingCenterCoords.clear();
	BuildingDatasExt.clear();

	// Only cells that actually carry structures have an entry in the cold table.
	ClearColdFields([](CellDataExtColdData& cold)
	{
		cold.Structures.clear();
	});
	int i = 0;
	for (i = 0; i < fielddata_size; i++)
	{
		fielddata[i].Structure = -1;
		fielddata[i].TypeListIndex = -1;
	}
	StructureIndexMap.clear();
	BuildingRenderDatasFix.clear();
	BuildingDatasExt.clear();
	if (auto sec = CINIExt::CurrentDocument->GetSection("Structures"))
	{
		i = 0;
		BuildingRenderDatasFix.reserve(sec->GetEntities().size());
		BuildingDatasExt.reserve(sec->GetEntities().size());
		for (const auto& data : sec->GetEntities())
		{
			UpdateFieldStructureData_Index(i, data.second, false);
			i++;
		}
		if (ExtConfigs::InGameDisplay_RemapableOverlay)
		{
			RemapableOverlay_RefreshBuildingIndices();
		}
	}
	if (CFinalSunDlgExt::CurrentLighting != 31000)
		LightingSourceTint::CalculateMapLamps();
}

std::vector<int> CMapDataExt::GetStructureSize(ppmfc::CString structure)
{
	std::vector<int> result;
	MultimapHelper mmh;
	mmh.AddINI(&CINI::Rules());
	mmh.AddINI(&CINIExt::CurrentDocument());
	auto art = &CINI::Art();
	auto image = mmh.GetString(structure, "Image", structure);
	std::string foundation = std::string(art->GetString(image, "Foundation", "1X1"));
	if (foundation == "")
		foundation = "1X1";
	std::transform(foundation.begin(), foundation.end(), foundation.begin(), (int(*)(int))tolower);

	if (foundation == "custom")
	{
		std::string x = std::string(art->GetString(image, "Foundation.X", "5"));
		std::string y = std::string(art->GetString(image, "Foundation.Y", "5"));
		foundation = x + "x" + y;
	}
	auto found = STDHelpers::SplitString(foundation.c_str(), 1, "x");
	result.push_back(atoi(found[1]));
	result.push_back(atoi(found[0]));
	return result;
}

ppmfc::CString CMapDataExt::GetFacing(MapCoord oldMapCoord, MapCoord newMapCoord, ppmfc::CString currentFacing, int numFacings)
{
	if (oldMapCoord == newMapCoord)
		return currentFacing;
	return STDHelpers::IntToString(GetFacing(oldMapCoord, newMapCoord, numFacings) * 256 / numFacings);
}

int CMapDataExt::GetFacing(MapCoord oldMapCoord, MapCoord newMapCoord, int numFacings)
{
	if (oldMapCoord == newMapCoord)
		return 0;

	double dx = (double)(newMapCoord.X - oldMapCoord.X);
	double dy = (double)(oldMapCoord.Y - newMapCoord.Y); 

	double angle = atan2(dy, dx);

	angle += M_PI;

	if (angle < 0)
		angle += 2 * M_PI;
	else if (angle >= 2 * M_PI)
		angle -= 2 * M_PI;

	int facing = (int)(angle * numFacings / (2 * M_PI) + 0.5);
	if (facing >= numFacings)
		facing -= numFacings;

	return facing;
}

int CMapDataExt::GetFacing4(MapCoord oldMapCoord, MapCoord newMapCoord)
{
	if (oldMapCoord == newMapCoord)
		return 0;
	if (oldMapCoord.X == newMapCoord.X)
	{
		if (newMapCoord.Y >= oldMapCoord.Y)
			return 2;
		else
			return 6;
	}
	else
	{
		auto Tan = (double)(newMapCoord.Y - oldMapCoord.Y) / (double)(newMapCoord.X - oldMapCoord.X);
		auto radian = (atan(Tan) / M_PI) * 180.0;
		if (newMapCoord.X >= oldMapCoord.X)
		{
			if (radian >= 45)
				return 2;
			else if (radian >= -45)
				return 4;
			else
				return 6;
		}
		else
		{
			if (radian >= 45)
				return 6;
			else if (radian >= -45)
				return 0;
			else
				return 2;
		}
	}
	return 0;
}

bool CMapDataExt::IsValidTileSet(int tileset, bool allowToPlace)
{
	FString buffer;
	buffer.Format("TileSet%04d", tileset);

	auto exist = CINI::CurrentTheater->GetBool(buffer, "AllowToPlace", true);
	if (!allowToPlace)
		exist = true;
	auto exist2 = CINI::CurrentTheater->GetString(buffer, "FileName", "");
	auto exist3 = CINI::CurrentTheater->GetInteger(buffer, "TilesInSet");
	if (!exist || strcmp(exist2, "") == 0 || exist3 < 1 || tileset > TileSet_starts.size())
		return false;
	return true;
}

ppmfc::CString CMapDataExt::GetAvailableIndex(EIndexType type)
{
	if (!ExtConfigs::UseSeparateIndexing)
		type = EIndexType::Generic;

	auto v = VEHGuard(false);
	auto& ini = CINIExt::CurrentDocument;
	const int initNumber = 1000000;

	const char* suffix = "";
	switch (type) {
	case EIndexType::Trigger:   suffix = "TR"; break;
	case EIndexType::Tag:       suffix = "TG"; break;
	case EIndexType::Script:    suffix = "SC"; break;
	case EIndexType::Team:      suffix = "TM"; break;
	case EIndexType::TaskForce: suffix = "TF"; break;
	case EIndexType::AITrigger: suffix = "AT"; break;
	default: break;
	}

	struct SectionInfo { const char* name; bool idIsKey; };
	const std::vector<SectionInfo> allSections = {
		{"ScriptTypes", false}, {"TaskForces", false}, {"TeamTypes", false},
		{"Triggers", true},     {"Events", true},     {"Tags", true},
		{"Actions", true},      {"AITriggerTypes", true}
	};

	std::unordered_set<std::string> usedIDs;
	int maxID = 0;

	auto extractNumber = [suffix](const std::string& id) -> int {
		if (suffix && *suffix) {
			size_t dash = id.find('-');
			if (dash != std::string::npos) {
				if (id.substr(dash + 1) != suffix)
					return -1;
				try { return std::stoi(id.substr(0, dash)); }
				catch (...) { return -1; }
			}
		}
		else {
			if (id.find('-') == std::string::npos) {
				try { return std::stoi(id); }
				catch (...) { return -1; }
			}
		}
		return -1;
	};

	for (const auto& sec : allSections) {
		if (auto pSection = ini->GetSection(sec.name)) {
			for (const auto& [k, v] : pSection->GetEntities()) {
				std::string id = sec.idIsKey ? k.GetString() : v.GetString();
				usedIDs.insert(id);
				int val = extractNumber(id);
				if (val >= 0) maxID = std::max(maxID, val);
			}
		}
		for (const auto& [section, _] : ini->Dict) {
			usedIDs.insert(section.GetString());
		}
	}

	if (ExtConfigs::UseSequentialIndexing) {
		int nextID = (maxID >= initNumber) ? maxID + 1 : initNumber;
		char idBuffer[9];
		while (true) {
			std::sprintf(idBuffer, "%08d", nextID);
			std::string fullID = idBuffer;
			if (suffix && *suffix) {
				fullID += "-";
				fullID += suffix;
			}
			if (usedIDs.find(fullID) == usedIDs.end()) {
				return fullID.c_str();
			}
			++nextID;
		}
	}

	int candidate = initNumber;
	char idBuffer[9];
	while (true) {
		std::sprintf(idBuffer, "%08d", candidate);
		std::string fullID = idBuffer;
		if (suffix && *suffix) {
			fullID += "-";
			fullID += suffix;
		}
		if (usedIDs.find(fullID) == usedIDs.end() && !ini->SectionExists(fullID.c_str())) {
			return fullID.c_str();
		}
		++candidate;
	}

	return "";
}

void CMapDataExt::UpdateMapSectionIndicies(const ppmfc::CString& lpSection)
{
	if (auto pSection = CINIExt::CurrentDocument->GetSection(lpSection))
	{
		std::vector<std::pair<FString, FString>> buffer;
		for (auto& [key, value] : pSection->GetEntities())
		{
			buffer.push_back(std::make_pair(key, value));
		}
		CINIExt::CurrentDocument->DeleteSection(lpSection);
		pSection = CINIExt::CurrentDocument->AddSection(lpSection);
		int index = 0;
		for (auto& [key, value] : buffer)
		{
			CINIExt::CurrentDocument->WriteString(pSection, key, value);
			std::pair<ppmfc::CString, int> ins =
				std::make_pair((ppmfc::CString)key, index++);
			std::pair<INIIndiceDict::iterator, bool> ret;
			reinterpret_cast<FAINIIndicesMap*>(&pSection->GetIndices())->insert(&ret, &ins);
		}
		Variables::RulesMap.ClearMap(lpSection);
	}
}

void CMapDataExt::UpdateAnnotation()
{
	for (auto& cellExt : CMapDataExt::CellDataExts)
	{
		cellExt.HasAnnotation = false;
	}
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Annotations"))
	{
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto pos = atoi(key);
			int x = pos / 1000;
			int y = pos % 1000;

			auto& cellExt = CMapDataExt::CellDataExts[CMapData::Instance->GetCoordIndex(x, y)];
			cellExt.HasAnnotation = true;
		}
	}
}

void CMapDataExt::UpdateGeometricAnnotation()
{
	CIsoViewExt::TwoPointDistance_Annotation.clear();
	CIsoViewExt::Circles_Annotation.clear();
	CIsoViewExt::TempCircle_Annotation[0] = { 0, 0 };
	CIsoViewExt::TempCircle_Annotation[1] = { 0, 0 };
	if (auto pSection = CINIExt::CurrentDocument->GetSection("GeometricAnnotations"))
	{
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto atoms = STDHelpers::SplitString(value, 4);
			auto& type = atoms[0];
			MapCoord point1{ atoi(atoms[1]), atoi(atoms[2]) };
			MapCoord point2{ atoi(atoms[3]), atoi(atoms[4]) };

			if (type == "LineSegment")
			{
				CIsoViewExt::TwoPointDistance_Annotation.push_back(TwoPointStruct(point1, point2, false, false));
			}
			if (type == "ArrowSegment")
			{
				CIsoViewExt::TwoPointDistance_Annotation.push_back(TwoPointStruct(point1, point2, false, true));
			}
			else if (type == "Circle")
			{
				double circleRadius = sqrt((
					point1.X - point2.X)
					* (point1.X - point2.X)
					+ (point1.Y - point2.Y)
					* (point1.Y - point2.Y));

				CIsoViewExt::Circles_Annotation.push_back(std::make_pair(point1, circleRadius));
			}
		}
	}
}

void CMapDataExt::SetNewOverlayAt(int x, int y, WORD ovr, bool smoothOre)
{
	if (ovr >= 0xFF && !ExtConfigs::ExtOverlays && NewINIFormat < 5)
		ovr = 0xFFFF;

	int dwPos = GetCoordIndex(x, y);
	int olyPos = y + x * X_PLUS_Y_LIMIT;

	if (olyPos > X_PLUS_Y_LIMIT * X_PLUS_Y_LIMIT || dwPos > CellDataCount) return;

	auto& ovrl = CellDataExts[dwPos].NewOverlay;
	auto& ovrld = CellDatas[dwPos].OverlayData;

	DeleteTiberium(std::min(ovrl, (word)0xFF), ovrld);

	NewOverlay[olyPos] = ovr;
	CellDataExts[dwPos].NewOverlay = ovr;
	CellDatas[dwPos].Overlay = std::min(ovr, (WORD)0xff);

	NewOverlayData[olyPos] = 0;
	CellDatas[dwPos].OverlayData = 0;

	auto& ovrl2 = CellDataExts[dwPos].NewOverlay;
	auto& ovrld2 = CellDatas[dwPos].OverlayData;
	AddTiberium(std::min(ovrl2, (word)0xFF), ovrld2);

	if (smoothOre)
	{
		int i, e;
		for (i = -1; i < 2; i++)
			for (e = -1; e < 2; e++)
				if (IsCoordInMap(x + i, y + e))
					SmoothTiberium(GetCoordIndex(x + i, y + e));
	}

	if (!CMapDataExt::SkipUpdateMinimap)
		UpdateMapPreviewAt(x, y);
}

void CMapDataExt::SetNewOverlayAt(int pos, WORD ovr, bool smoothOre)
{
	int x = GetXFromCoordIndex(pos);
	int y = GetYFromCoordIndex(pos);
	SetNewOverlayAt(x, y, ovr, smoothOre);
}

void CMapDataExt::SetNewOverlayDataAt(int x, int y, byte ovrd, bool smoothOre)
{
	int pos = GetCoordIndex(x, y);
	if (y + x * X_PLUS_Y_LIMIT > X_PLUS_Y_LIMIT * X_PLUS_Y_LIMIT || pos >= CellDataCount) return;

	auto ovrl = GetOverlayAt(pos);
	auto ovrld = GetOverlayDataAt(pos);

	if (IsOre(ovrl))
	{
		if (smoothOre)
		{
			return;
		}
		else
		{
			DeleteTiberium(std::min(ovrl, (word)0xFF), ovrld);
			AddTiberium(std::min(ovrl, (word)0xFF), ovrd);
		}
	}

	NewOverlayData[y + x * X_PLUS_Y_LIMIT] = ovrd;
	CellDatas[pos].OverlayData = ovrd;
}

void CMapDataExt::SetNewOverlayDataAt(int pos, byte ovrd, bool smoothOre)
{
	int x = GetXFromCoordIndex(pos);
	int y = GetYFromCoordIndex(pos);
	SetNewOverlayDataAt(x, y, ovrd, smoothOre);
}

WORD CMapDataExt::GetOverlayAt(int x, int y)
{
	return GetOverlayAt(GetCoordIndex(x, y));
}

WORD CMapDataExt::GetOverlayAt(int pos)
{
	if (pos >= CellDataCount || pos < 0)
		return 0xffff;
	return CellDataExts[pos].NewOverlay;
}

OverlayTypeData CMapDataExt::GetOverlayTypeData(WORD index)
{
	if (index < CMapDataExt::OverlayTypeDatas.size())
	{
		return CMapDataExt::OverlayTypeDatas[index];
	}
	OverlayTypeData ret;
	ret.Rock = false;
	ret.Crate = false;
	ret.Wall = false;
	ret.Veins = false;
	ret.Rubble = false;
	ret.Tiberium = false;
	ret.CustomPaletteName = "";
	ret.TerrainRock = false;
	ret.RadarColor.R = 0;
	ret.RadarColor.G = 0;
	ret.RadarColor.B = 0;

	return ret;
}

void CMapDataExt::UpdateExtraLighting()
{
	ExtraUnitLight = Variables::RulesMap.GetSingle("AudioVisual", "ExtraUnitLight", 0.2f);
	ExtraInfantryLight = Variables::RulesMap.GetSingle("AudioVisual", "ExtraInfantryLight", 0.2f);
	ExtraAircraftLight = Variables::RulesMap.GetSingle("AudioVisual", "ExtraAircraftLight", 0.2f);
}

int CMapDataExt::GetBuildingTypeIndex(const FString& ID)
{
	auto itr = BuildingTypes.find(ID);
	if (itr == BuildingTypes.end())
	{
		return -1;
	}
	return itr->second;
}

MapFormat::PlayerStartCells CMapDataExt::ReadPlayerWaypointCells(CINI& ini)
{
	MapFormat::PlayerStartCells cells{};
	if (auto* section = ini.GetSection("Waypoints"))
	{
		FString key;
		for (int id = 0; id < MapFormat::Vera20kMaxPlayerStarts; ++id)
		{
			key.Format("%d", id);
			cells[id] = std::max(0, section->GetInteger(key));
		}
	}
	return cells;
}

int CMapDataExt::GetPlayerWaypointLimit()
{
	if (!ExtConfigs::Vera20kPlayerLocations
		|| CMapData::Instance->MapWidthPlusHeight > MapFormat::Vera20kMaxSpan)
		return MapFormat::OriginalPlayerStarts;
	return MapFormat::PlayerStartLimit(CINIExt::CurrentDocument->GetInteger("Basic", "MaxPlayers"));
}

int CMapDataExt::FirstOrdinaryWaypoint()
{
	return std::max(MapFormat::OriginalPlayerStarts, GetPlayerWaypointLimit());
}

void CMapDataExt::RedrawWaypointAt(int packedCell)
{
	auto& map = CMapData::Instance();
	if (packedCell <= 0 || !map.FieldDataAllocated || !map.IsMultiOnly())
		return;

	const int x = packedCell / MapFormat::PackedCellBase;
	const int y = packedCell % MapFormat::PackedCellBase;
	if (!map.IsCoordInMap(x, y))
		return;

	for (int dx = -1; dx <= 1; ++dx)
		for (int dy = -1; dy <= 1; ++dy)
			if (map.IsCoordInMap(x + dx, y + dy))
				map.UpdateMapPreviewAt(x + dx, y + dy);
}

void CMapDataExt::RedrawPlayerWaypoints(const MapFormat::PlayerStartCells* previous)
{
	if (!CMapData::Instance->FieldDataAllocated || !CMapData::Instance->IsMultiOnly() || SkipUpdateMinimap)
		return;

	if (previous)
		for (const int cell : *previous)
			RedrawWaypointAt(cell);
	for (const int cell : ReadPlayerWaypointCells(CINIExt::CurrentDocument()))
		RedrawWaypointAt(cell);

	// Update() also changes the floating minimap's window state.
	if (const auto window = CFinalSunDlg::Instance->MyViewFrame.Minimap.GetSafeHwnd())
		::InvalidateRect(window, nullptr, FALSE);
}

int CMapDataExt::GetPlayerLocationCountAtCell(int x, int y)
{
	auto pThis = GetExtension();
	if (!pThis->IsMultiOnly())
		return 0;
	const int span = pThis->MapWidthPlusHeight;
	int count = 0;
	int limit = 0;
	for (int wx = std::max(0, x - 2); wx <= std::min(span - 1, x + 1); ++wx)
	{
		for (int wy = std::max(0, y - 2); wy <= std::min(span - 1, y + 1); ++wy)
		{
			const int index = pThis->GetCellAt(wx, wy)->Waypoint;
			if (index < 0)
				continue;
			const auto key = CINIExt::CurrentDocument->GetKeyAt("Waypoints", index);
			if (key.IsEmpty())
				continue;
			if (limit == 0)
				limit = GetPlayerWaypointLimit();
			const int id = atoi(key);
			if (id >= 0 && id < limit)
				++count;
		}
	}
	return count;
}

void CMapDataExt::AssignCellData(CellData& dst, const CellData& src) 
{
	dst.Unit = src.Unit;
	dst.Infantry[0] = src.Infantry[0];
	dst.Infantry[1] = src.Infantry[1];
	dst.Infantry[2] = src.Infantry[2];
	dst.Aircraft = src.Aircraft;
	dst.Structure = src.Structure;
	dst.TypeListIndex = src.TypeListIndex;
	dst.Terrain = src.Terrain;
	dst.TerrainType = src.TerrainType;
	dst.Smudge = src.Smudge;
	dst.SmudgeType = src.SmudgeType;
	dst.Waypoint = src.Waypoint;

	dst.BaseNode.BuildingID = src.BaseNode.BuildingID;
	dst.BaseNode.BasenodeID = src.BaseNode.BasenodeID;
	dst.BaseNode.House = src.BaseNode.House;

	dst.Overlay = src.Overlay;
	dst.OverlayData = src.OverlayData;
	dst.TileIndex = src.TileIndex;
	dst.TileIndexHiPart = src.TileIndexHiPart;
	dst.TileSubIndex = src.TileSubIndex;
	dst.Height = src.Height;
	dst.IceGrowth = src.IceGrowth;
	dst.CellTag = src.CellTag;
	dst.Tube = src.Tube;
	dst.TubeDataIndex = src.TubeDataIndex;
	dst.StatusFlag = src.StatusFlag;

	dst.Flag = src.Flag;
}

std::unique_ptr<TerrainRecord> CMapDataExt::MakeTerrainRecord(int left, int top, int right, int bottom)
{
	auto data = std::make_unique<TerrainRecord>();
	data->record(left, top, right, bottom);
	return std::move(data);
}

void TerrainRecord::record(int left, int top, int right, int bottom, bool exactGround)
{
    const TerrainRecordView view{CMapData::Instance(), CMapDataExt::CellDataExts,
        CMapDataExt::NewOverlay, CMapDataExt::NewOverlayData, CMapDataExt::X_PLUS_Y_LIMIT};
    record(view, left, top, right, bottom, exactGround);
}

void TerrainRecord::recover()
{
    const TerrainRecordView view{CMapData::Instance(), CMapDataExt::CellDataExts,
        CMapDataExt::NewOverlay, CMapDataExt::NewOverlayData, CMapDataExt::X_PLUS_Y_LIMIT,
        &CMapDataExt::IsBridgeTerrainTile};
    recover(view);
}

void ObjectRecord::record(int recordType, bool exactObjects)
{
    if (!exactObjects && !ExtConfigs::UndoRedo_RecordObjects)
        return;
    exactObjectSections = exactObjects;
    objectSections = {};
    terrainSlots.clear();
    recordFlags = recordType;
    auto& ini = CMapData::Instance->INI;
    // Transactional edits preserve the actual INI rows, including empty sections and keys.
    const auto recordExact = [&](const char* name) {
        if (!exactObjectSections)
            return false;
        objectSections.Record(ini, name);
        return true;
    };
    auto recordIniValue = [&ini, &recordExact](const char* lpName, std::vector<FString>& list)
        {
            if (recordExact(lpName))
                return;
            if (auto pSection = ini.GetSection(lpName))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					list.push_back(value);
				}
			}
		};
	auto recordIniMap = [&ini](const char* lpName, FMap<FString>& list)
		{
			if (auto pSection = ini.GetSection(lpName))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					list[key] = value;
				}
			}
		};
	bool recordEditedMark = false;
	if (recordType & RecordType::Building)
	{
		recordIniValue("Structures", BuildingList);
		recordedFlages |= RecordType::Building;
		recordEditedMark = true;
	}
	if (recordType & RecordType::Unit)
	{
		recordIniValue("Units", UnitList);
		recordedFlages |= RecordType::Unit;
		recordEditedMark = true;
	}
	if (recordType & RecordType::Aircraft)
	{
		recordIniValue("Aircraft", AircraftList);
		recordedFlages |= RecordType::Aircraft;
		recordEditedMark = true;
	}
	if (recordType & RecordType::Infantry)
	{
		recordIniValue("Infantry", InfantryList);
		recordedFlages |= RecordType::Infantry;
		recordEditedMark = true;
	}
	if (recordEditedMark && CIsoViewExt::DrawPropertyBrushMark)
	{
		DrawEditedMarkList = CIsoViewExt::DrawEditedMarks;
	}
	if (recordType & RecordType::Terrain)
	{
		recordedFlages |= RecordType::Terrain;
        if (recordExact("Terrain"))
        {
            auto& map = CMapData::Instance();
            terrainSlots.reserve(map.TerrainDatas.size());
            for (const auto& terrain : map.TerrainDatas)
            {
                TerrainSlot slot{terrain};
                const int x = terrain.Y;
                const int y = terrain.X;
                if (!terrain.Flag && x >= 0 && y >= 0
                    && x < map.MapWidthPlusHeight && y < map.MapWidthPlusHeight)
                {
                    const int pos = map.GetCoordIndex(x, y);
                    if (pos < map.CellDataCount)
                    {
                        const auto& cell = *map.GetCellAt(pos);
                        slot.cellIndex = pos;
                        slot.terrainIndex = cell.Terrain;
                        slot.terrainType = cell.TerrainType;
                    }
                }
                terrainSlots.push_back(std::move(slot));
            }
        }
        else
        {
            FString key;
            for (const auto& terrain : CMapData::Instance->TerrainDatas)
            {
                if (!terrain.Flag)
                {
                    key.Format("%04d", terrain.Y * 1000 + terrain.X);
                    TerrainList[key] = terrain.TypeID;
                }
            }
        }
	}
	if (recordType & RecordType::Smudge)
	{
		recordedFlages |= RecordType::Smudge;
        if (!recordExact("Smudge"))
        {
            FString value;
            for (const auto& smudge : CMapData::Instance->SmudgeDatas)
            {
                if (!smudge.Flag)
                {
                    value.Format("%s,%d,%d,0", smudge.TypeID, smudge.X, smudge.Y);
                    SmudgeList.push_back(value);
                }
            }
        }
	}
	if (recordType & RecordType::Tunnel)
	{
		recordedFlages |= RecordType::Tunnel;
		recordIniValue("Tubes", TunnelList);
	}
	if (recordType & RecordType::Waypoint)
	{
		recordedFlages |= RecordType::Waypoint;
		recordIniMap("Waypoints", WaypointList);
	}
	if (recordType & RecordType::MaxPlayers)
	{
		recordedFlages |= RecordType::MaxPlayers;
		MaxPlayersValue.reset();
		if (ini.KeyExists("Basic", "MaxPlayers"))
			MaxPlayersValue = ini.GetString("Basic", "MaxPlayers");
	}
	if (recordType & RecordType::Celltag)
	{
		recordedFlages |= RecordType::Celltag;
		recordIniMap("CellTags", CelltagList);
	}
	if (recordType & RecordType::Annotation)
	{
		recordedFlages |= RecordType::Annotation;
		recordIniMap("Annotations", AnnotationList);
	}
	if (recordType & RecordType::GeometricAnnotation)
	{
		recordedFlages |= RecordType::GeometricAnnotation;
		recordIniMap("GeometricAnnotations", GeometricAnnotationList);
	}
	if (recordType & RecordType::LocalSize)
	{
		recordedFlages |= RecordType::LocalSize;		
		bound.left = CMapData::Instance->LocalSize.Left;
		bound.top = CMapData::Instance->LocalSize.Top;
		bound.width = CMapData::Instance->LocalSize.Width;
		bound.height = CMapData::Instance->LocalSize.Height;
	}
	if (recordType & RecordType::Measurements)
	{
		recordedFlages |= RecordType::Measurements;
		if(!MeasurementRecords)
			MeasurementRecords = std::make_unique<MeasurementRecord>();
				
		MeasurementRecords->TwoPointDistance = CIsoViewExt::TwoPointDistance;
		MeasurementRecords->AxialSymmetryLine[0] = CIsoViewExt::AxialSymmetryLine[0];
		MeasurementRecords->AxialSymmetryLine[1] = CIsoViewExt::AxialSymmetryLine[1];
		MeasurementRecords->CentralSymmetryCenter = CIsoViewExt::CentralSymmetryCenter;
		MeasurementRecords->AxialSymmetricPoints = CIsoViewExt::AxialSymmetricPoints;
		MeasurementRecords->CentralSymmetricPoints = CIsoViewExt::CentralSymmetricPoints;
		MeasurementRecords->Circles = CIsoViewExt::Circles;
		MeasurementRecords->PathDistances = CIsoViewExt::PathDistances;
	}
	if (recordType & RecordType::Basenode)
	{
		recordedFlages |= RecordType::Basenode;
		if (auto pSection = ini.GetSection("Houses"))
		{
			for (const auto& [_, house] : pSection->GetEntities())
			{
				int nodeCount = ini.GetInteger(house, "NodeCount", 0);
				if (nodeCount > 0)
				{
					FString key;
					for (int i = 0; i < nodeCount; i++)
					{
						key.Format("%03d", i);
						BasenodeList[house].push_back(ini.GetString(house, key, ""));
					}
				}
				else
					BasenodeList[house];
			}
		}
	}
}

void ObjectRecord::appendRecord(int recordType)
{
	if (!ExtConfigs::UndoRedo_RecordObjects)
		return;
	recordFlags |= recordType;
	auto& ini = CMapData::Instance->INI;
	auto recordIniValue = [&ini](const char* lpName, std::vector<FString>& list)
		{
			if (auto pSection = ini.GetSection(lpName))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					list.push_back(value);
				}
			}
		};
	auto recordIniMap = [&ini](const char* lpName, FMap<FString>& list)
		{
			if (auto pSection = ini.GetSection(lpName))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					list[key] = value;
				}
			}
		};
	if (recordType & RecordType::Building && !(recordedFlages & RecordType::Building))
	{
		recordIniValue("Structures", BuildingList);
		recordedFlages |= RecordType::Building;
	}
	if (recordType & RecordType::Unit && !(recordedFlages & RecordType::Unit))
	{
		recordIniValue("Units", UnitList);
		recordedFlages |= RecordType::Unit;
	}
	if (recordType & RecordType::Aircraft && !(recordedFlages & RecordType::Aircraft))
	{
		recordIniValue("Aircraft", AircraftList);
		recordedFlages |= RecordType::Aircraft;
	}
	if (recordType & RecordType::Infantry && !(recordedFlages & RecordType::Infantry))
	{
		recordIniValue("Infantry", InfantryList);
		recordedFlages |= RecordType::Infantry;
	}
	if (recordType & RecordType::Terrain && !(recordedFlages & RecordType::Terrain))
	{
		recordedFlages |= RecordType::Terrain;
		FString key;
		for (const auto& terrain : CMapData::Instance->TerrainDatas)
		{
			if (!terrain.Flag)
			{
				key.Format("%04d", terrain.Y * 1000 + terrain.X);
				TerrainList[key] = terrain.TypeID;
			}
		}
	}
	if (recordType & RecordType::Smudge && !(recordedFlages & RecordType::Smudge))
	{
		recordedFlages |= RecordType::Smudge;
		FString value;
		for (const auto& smudge : CMapData::Instance->SmudgeDatas)
		{
			if (!smudge.Flag)
			{
				value.Format("%s,%d,%d,0", smudge.TypeID, smudge.X, smudge.Y);
				SmudgeList.push_back(value);
			}
		}
	}
	if (recordType & RecordType::Tunnel && !(recordedFlages & RecordType::Tunnel))
	{
		recordedFlages |= RecordType::Tunnel;
		recordIniValue("Tubes", TunnelList);
	}
	if (recordType & RecordType::Waypoint && !(recordedFlages & RecordType::Waypoint))
	{
		recordedFlages |= RecordType::Waypoint;
		recordIniMap("Waypoints", WaypointList);
	}
	if (recordType & RecordType::MaxPlayers && !(recordedFlages & RecordType::MaxPlayers))
	{
		recordedFlages |= RecordType::MaxPlayers;
		if (ini.KeyExists("Basic", "MaxPlayers"))
			MaxPlayersValue = ini.GetString("Basic", "MaxPlayers");
	}
	if (recordType & RecordType::Celltag && !(recordedFlages & RecordType::Celltag))
	{
		recordedFlages |= RecordType::Celltag;
		recordIniMap("CellTags", CelltagList);
	}
	if (recordType & RecordType::Annotation && !(recordedFlages & RecordType::Annotation))
	{
		recordedFlages |= RecordType::Annotation;
		recordIniMap("Annotations", AnnotationList);
	}
	if (recordType & RecordType::GeometricAnnotation && !(recordedFlages & RecordType::GeometricAnnotation))
	{
		recordedFlages |= RecordType::GeometricAnnotation;
		recordIniMap("GeometricAnnotations", GeometricAnnotationList);
	}
	if (recordType & RecordType::LocalSize && !(recordedFlages & RecordType::LocalSize))
	{
		recordedFlages |= RecordType::LocalSize;		
		bound.left = CMapData::Instance->LocalSize.Left;
		bound.top = CMapData::Instance->LocalSize.Top;
		bound.width = CMapData::Instance->LocalSize.Width;
		bound.height = CMapData::Instance->LocalSize.Height;
	}
	if (recordType & RecordType::Measurements && !(recordedFlages & RecordType::Measurements))
	{
		recordedFlages |= RecordType::Measurements;
		if (!MeasurementRecords)
			MeasurementRecords = std::make_unique<MeasurementRecord>();

		MeasurementRecords->TwoPointDistance = CIsoViewExt::TwoPointDistance;
		MeasurementRecords->AxialSymmetryLine[0] = CIsoViewExt::AxialSymmetryLine[0];
		MeasurementRecords->AxialSymmetryLine[1] = CIsoViewExt::AxialSymmetryLine[1];
		MeasurementRecords->CentralSymmetryCenter = CIsoViewExt::CentralSymmetryCenter;
		MeasurementRecords->AxialSymmetricPoints = CIsoViewExt::AxialSymmetricPoints;
		MeasurementRecords->CentralSymmetricPoints = CIsoViewExt::CentralSymmetricPoints;
		MeasurementRecords->Circles = CIsoViewExt::Circles;
		MeasurementRecords->PathDistances = CIsoViewExt::PathDistances;
	}
	if (recordType & RecordType::Basenode && !(recordedFlages & RecordType::Basenode))
	{
		recordedFlages |= RecordType::Basenode;
		if (auto pSection = ini.GetSection("Houses"))
		{
			for (const auto& [_, house] : pSection->GetEntities())
			{
				int nodeCount = ini.GetInteger(house, "NodeCount", 0);
				if (nodeCount > 0)
				{
					FString key;
					for (int i = 0; i < nodeCount; i++)
					{
						key.Format("%03d", i);
						BasenodeList[house].push_back(ini.GetString(house, key, ""));
					}
				}
				else
					BasenodeList[house];
			}
		}
	}
}

void ObjectRecord::recover()
{
    if (!exactObjectSections && !ExtConfigs::UndoRedo_RecordObjects)
        return;

    auto& map = CMapData::Instance;
    auto& ini = map->INI;
    const auto restoreExact = [&](const char* name) {
        return objectSections.RestoreSection(ini, name);
    };
    auto recoverIniValue = [&ini, &restoreExact](const char* lpName, std::vector<FString>& list)
        {
            if (restoreExact(lpName))
                return;
            ini.DeleteSection(lpName);
			if (list.empty())
				return;
			auto pSection = ini.AddSection(lpName);
			int index = 0;
			FString key;
			for (const auto& value : list)
			{
				key.Format("%d", index++);
				ini.WriteString(pSection, key, value);
			}
		};
	auto recoverIniMap = [&ini](const char* lpName, FMap<FString>& list)
		{
			ini.DeleteSection(lpName);
			if (list.empty())
				return;
			auto pSection = ini.AddSection(lpName);
			for (const auto& [key, value] : list)
			{
				ini.WriteString(pSection, key, value);
			}
		};
	bool recoverEditedMark = false;
	if (recordFlags & RecordType::Building)
	{
		recoverIniValue("Structures", BuildingList);
		CMapDataExt::UpdateFieldStructureData_RedrawMinimap();
		recoverEditedMark = true;
	}
	if (recordFlags & RecordType::Unit)
	{
		recoverIniValue("Units", UnitList);
		CMapDataExt::UpdateFieldUnitData_RedrawMinimap();
		recoverEditedMark = true;
	}
	if (recordFlags & RecordType::Aircraft)
	{
		recoverIniValue("Aircraft", AircraftList);
		CMapDataExt::UpdateFieldAircraftData_RedrawMinimap();
		recoverEditedMark = true;
	}
	if (recordFlags & RecordType::Infantry)
	{
		recoverIniValue("Infantry", InfantryList);
		CMapDataExt::UpdateFieldInfantryData_RedrawMinimap();
		recoverEditedMark = true;
	}
	if (recoverEditedMark && CIsoViewExt::DrawPropertyBrushMark)
	{
		CIsoViewExt::DrawEditedMarks = DrawEditedMarkList;
	}
	if (recordFlags & RecordType::Terrain)
	{
        if (restoreExact("Terrain"))
        {
            // Unsaved placements can differ from the document. Preserve their
            // slots and the cell references independently of the INI rows.
            for (int index = 0; index < map->TerrainDatas.size(); ++index)
                map->DeleteTerrainData(index);
            map->TerrainDatas.clear();
            for (const auto& slot : terrainSlots)
            {
                map->TerrainDatas.push_back(slot.object);
                if (slot.cellIndex >= 0 && slot.cellIndex < map->CellDataCount)
                {
                    auto& cell = *map->GetCellAt(slot.cellIndex);
                    cell.Terrain = slot.terrainIndex;
                    cell.TerrainType = slot.terrainType;
                }
            }
        }
        else
        {
            if (TerrainList.empty())
                for (int index = 0; index < map->TerrainDatas.size(); ++index)
                    map->DeleteTerrainData(index);
            recoverIniMap("Terrain", TerrainList);
            map->UpdateFieldTerrainData(false);
        }
	}
	if (recordFlags & RecordType::Smudge)
	{
		if (!exactObjectSections && SmudgeList.empty())
		{
			for (int i = 0; i < map->SmudgeDatas.size(); ++i)
			{
				map->DeleteSmudgeData(i);
			}
		}
		recoverIniValue("Smudge", SmudgeList);
		map->UpdateFieldSmudgeData(false);
	}
	if (recordFlags & RecordType::Tunnel)
	{
		recoverIniValue("Tubes", TunnelList);
		map->UpdateFieldTubeData(false);
	}
	if (recordFlags & RecordType::MaxPlayers)
	{
		if (MaxPlayersValue)
			CINIExt::CurrentDocument->WriteString("Basic", "MaxPlayers", *MaxPlayersValue);
		else
			CINIExt::CurrentDocument->DeleteKey("Basic", "MaxPlayers");
	}
	if (recordFlags & RecordType::Waypoint)
	{
		const auto previous = CMapDataExt::ReadPlayerWaypointCells(ini);
		recoverIniMap("Waypoints", WaypointList);
		map->UpdateFieldWaypointData(false);
		CMapDataExt::RedrawPlayerWaypoints(&previous);
	}
	if (recordFlags & RecordType::Celltag)
	{
		recoverIniMap("CellTags", CelltagList);
		map->UpdateFieldCelltagData(false);
	}
	if (recordFlags & RecordType::Annotation)
	{
		recoverIniMap("Annotations", AnnotationList);
		CMapDataExt::UpdateAnnotation();
	}
	if (recordFlags & RecordType::GeometricAnnotation)
	{
		recoverIniMap("GeometricAnnotations", GeometricAnnotationList);
		CMapDataExt::UpdateGeometricAnnotation();
	}
	if (recordFlags & RecordType::LocalSize)
	{
		CMapData::Instance->LocalSize.Left = bound.left;
		CMapData::Instance->LocalSize.Top = bound.top;
		CMapData::Instance->LocalSize.Width = bound.width;
		CMapData::Instance->LocalSize.Height = bound.height;

		FString size;
		size.Format("%d,%d,%d,%d", bound.left, bound.top, bound.width, bound.height);
		CINIExt::CurrentDocument->WriteString("Map", "LocalSize", size);
		if (IsWindowVisible(CFinalSunDlg::Instance->MapD))
		{
			auto dlg = GetDlgItem(CFinalSunDlg::Instance->MapD, 1045);
			SetWindowText(dlg, size);
		}
	}
	if ((recordFlags & RecordType::Measurements) && MeasurementRecords)
	{
		CIsoViewExt::TwoPointDistance = MeasurementRecords->TwoPointDistance;
		CIsoViewExt::AxialSymmetryLine[0] = MeasurementRecords->AxialSymmetryLine[0];
		CIsoViewExt::AxialSymmetryLine[1] = MeasurementRecords->AxialSymmetryLine[1];
		CIsoViewExt::CentralSymmetryCenter = MeasurementRecords->CentralSymmetryCenter;
		CIsoViewExt::AxialSymmetricPoints = MeasurementRecords->AxialSymmetricPoints;
		CIsoViewExt::CentralSymmetricPoints = MeasurementRecords->CentralSymmetricPoints;
		CIsoViewExt::Circles = MeasurementRecords->Circles;
		CIsoViewExt::PathDistances = MeasurementRecords->PathDistances;
		CIsoViewExt::PathPreviewValid = false;

		if (CIsoViewExt::AxialSymmetryLine[1] == MapCoord{ 0,0 })
		{
			CIsoViewExt::AxialSymmetryLine[0] = { 0,0 };
		}
		if (!CIsoViewExt::TwoPointDistance.empty())
		{
			auto& last = CIsoViewExt::TwoPointDistance.back();
			if (last.Point2 == MapCoord{ 0,0 })
			{
				last.Point1 = { 0,0 };
			}
		}
		if (!CIsoViewExt::PathDistances.empty())
		{
			auto& last = CIsoViewExt::PathDistances.back();
			if (last.Point2 == MapCoord{ 0,0 })
			{
				last = {};
			}
		}
	}
	if (recordFlags & RecordType::Basenode)
	{
		if (auto pSection = ini.GetSection("Houses"))
		{
			for (const auto& [_, house] : pSection->GetEntities())
			{
				auto houseMap = BasenodeList.find(house);
				if (houseMap != BasenodeList.end())
				{
					if (auto pHouseSection = ini.GetSection(house))
					{
						auto& nodes = houseMap->second;
						int nodeCount = std::max(ini.GetInteger(pHouseSection, "NodeCount", 0), (int)nodes.size());
						ini.WriteString(pHouseSection, "NodeCount", STDHelpers::IntToString(nodes.size()));
						if (nodeCount > 0)
						{
							FString key;
							for (int i = 0; i < nodeCount; i++)
							{
								key.Format("%03d", i);
								if (i < nodes.size())
								{
									ini.WriteString(pHouseSection, key, nodes[i]);
								}
								else
								{
									ini.DeleteKey(pHouseSection, key);
								}
							}
						}
					}		
				}
			}
		}
		map->UpdateFieldBasenodeData(false);
	}

    objectSections.RestoreOrder(ini);
	CFinalSunDlg::Instance->MyViewFrame.Minimap.RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
}

void MixedRecord::record(int left, int top, int right, int bottom, int recordType, bool exactObjects)
{
    this->terrain.record(left, top, right, bottom, exactObjects);
    this->object.record(recordType, exactObjects);
}

void MixedRecord::recover()
{
	this->terrain.recover();
	this->object.recover();
}

ObjectRecord* CMapDataExt::MakeObjectRecord(int recordType, bool recordOnce)
{
	if (!ExtConfigs::UndoRedo_RecordObjects)
		return nullptr;
	if (recordOnce && !CIsoViewExt::HistoryRecord_IsHoldingLButton)
	{
		CIsoViewExt::HistoryRecord_IsHoldingLButton = true;
	}	
	else if (recordOnce && CIsoViewExt::HistoryRecord_IsHoldingLButton)
	{
		return nullptr;
	}
	if (recordType > 0)
	{
		auto pThis = GetExtension();
		// always erase following
		pThis->UndoRedoDatas.resize(pThis->UndoRedoDataIndex + 1);

		if (pThis->UndoRedoDatas.size() + 1 > ExtConfigs::UndoRedoLimit)
		{
			pThis->UndoRedoDatas.erase(0);
		}

		pThis->UndoRedoDataIndex = pThis->UndoRedoDatas.size();
		pThis->UndoRedoDatas.add(recordType);
		return dynamic_cast<ObjectRecord*>(pThis->UndoRedoDatas.get(pThis->UndoRedoDatas.size() - 1));
	}
	return nullptr;
}

void CMapDataExt::MakeMixedRecord(int left, int top, int right, int bottom, int recordType)
{
    auto record = std::make_unique<MixedRecord>();
    record->record(left, top, right, bottom, recordType);
    UndoRedoDatas.reserve(UndoRedoDatas.size() + 1);
    CommitMixedRecord(std::move(record));
}

void CMapDataExt::CommitMixedRecord(std::unique_ptr<MixedRecord> record)
{
    auto pThis = GetExtension();
	// always erase following
	pThis->UndoRedoDatas.resize(pThis->UndoRedoDataIndex + 1);

	if (pThis->UndoRedoDatas.size() + 1 > ExtConfigs::UndoRedoLimit)
	{
		pThis->UndoRedoDatas.erase(0);
	}

	pThis->UndoRedoDataIndex = pThis->UndoRedoDatas.size();
	pThis->UndoRedoDatas.add(std::move(record));
}

void CMapDataExt::MakePreviewRecord(int left, int top, int right, int bottom)
{
	auto pThis = GetExtension();
	pThis->PreviewHistoryData.clear();
	pThis->PreviewHistoryData.add(left, top, right, bottom, 0);
}

void CMapDataExt::RestorePreviewRecord()
{
	auto pThis = GetExtension();
	if (auto data = pThis->PreviewHistoryData.get(0))
		if (auto* mr = dynamic_cast<MixedRecord*>(data))
			mr->recover();
}

void CMapDataExt::UpdateFieldStructureData_RedrawMinimap()
{
	int i = 0;
	auto pThis = GetExtension();
	for (i = 0; i < pThis->CellDataCount; i++)
	{
		pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] = pThis->CellDatas[i].Structure;
	}

	pThis->UpdateFieldStructureData_Optimized();

	for (i = 0; i < pThis->CellDataCount; i++)
	{
		if (pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] != -1 && pThis->CellDatas[i].Structure == -1)
		{
			int x = pThis->GetXFromCoordIndex(i);
			int y = pThis->GetYFromCoordIndex(i);
			pThis->UpdateMapPreviewAt(x, y);
		}
	}
}

void CMapDataExt::UpdateFieldUnitData_RedrawMinimap()
{
	int i = 0;
	auto pThis = GetExtension();
	for (i = 0; i < pThis->CellDataCount; i++)
	{
		pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] = pThis->CellDatas[i].Unit;
	}

	pThis->UpdateFieldUnitData(false);

	for (i = 0; i < pThis->CellDataCount; i++)
	{
		if (pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] != -1 && pThis->CellDatas[i].Unit == -1)
		{
			int x = pThis->GetXFromCoordIndex(i);
			int y = pThis->GetYFromCoordIndex(i);
			pThis->UpdateMapPreviewAt(x, y);
		}
	}
}

void CMapDataExt::UpdateFieldInfantryData_RedrawMinimap()
{
	int i = 0;
	auto pThis = GetExtension();
	for (i = 0; i < pThis->CellDataCount; i++)
	{
		for (int j = 0; j < 3; ++j)
			pThis->CellDataExts[i].RecordMinimapUpdateIndex[j] = pThis->CellDatas[i].Infantry[j];
	}

	pThis->UpdateFieldInfantryData(false);

	for (i = 0; i < pThis->CellDataCount; i++)
	{
		bool redraw = false;
		for (int j = 0; j < 3; ++j)
			if (pThis->CellDataExts[i].RecordMinimapUpdateIndex[j] != -1 && pThis->CellDatas[i].Infantry[j] == -1)
			{
				redraw = true;
				break;
			}
		if (redraw)
		{
			int x = pThis->GetXFromCoordIndex(i);
			int y = pThis->GetYFromCoordIndex(i);
			pThis->UpdateMapPreviewAt(x, y);
		}
	}
}

void CMapDataExt::UpdateFieldAircraftData_RedrawMinimap()
{
	int i = 0;
	auto pThis = GetExtension();
	for (i = 0; i < pThis->CellDataCount; i++)
	{
		pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] = pThis->CellDatas[i].Aircraft;
	}

	pThis->UpdateFieldAircraftData(false);

	for (i = 0; i < pThis->CellDataCount; i++)
	{
		if (pThis->CellDataExts[i].RecordMinimapUpdateIndex[0] != -1 && pThis->CellDatas[i].Aircraft == -1)
		{
			int x = pThis->GetXFromCoordIndex(i);
			int y = pThis->GetYFromCoordIndex(i);
			pThis->UpdateMapPreviewAt(x, y);
		}
	}
}

void CMapDataExt::InitializeTileDataInfo()
{
	auto pLoading = CLoadingExt::GetExtension();
	FString thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
	thisTheater.MakeUpper();

	if (thisTheater == "TEMPERATE")
		pLoading->TheaterIdentifier = 'T';
	else if (thisTheater == "SNOW")
		pLoading->TheaterIdentifier = 'A';
	else if (thisTheater == "URBAN")
		pLoading->TheaterIdentifier = 'U';
	else if (thisTheater == "NEWURBAN")
		pLoading->TheaterIdentifier = 'N';
	else if (thisTheater == "LUNAR")
		pLoading->TheaterIdentifier = 'L';
	else if (thisTheater == "DESERT")
		pLoading->TheaterIdentifier = 'D';

	if (thisTheater == "NEWURBAN")
		thisTheater = "UBN";
	FString theaterSuffix = thisTheater.Mid(0, 3);

	FString isoPal;
	isoPal.Format("iso%s.pal", CLoadingExt::GetExtension()->GetTheaterSuffix());
	isoPal.MakeUpper();
	if (auto pal = PalettesManager::LoadPalette(isoPal))
	{
		CMapDataExt::Palette_ISO = *pal;
		CMapDataExt::Palette_ISO_NoTint = *pal;
	}
	else
	{
		memset(&CMapDataExt::Palette_ISO, 0, sizeof(Palette));
		memset(&CMapDataExt::Palette_ISO_NoTint, 0, sizeof(Palette));
	}

	if (Palette_Shadow.Data[0].R != 255)
	{
		Palette_Shadow.Data[0].R = 255;
		Palette_Shadow.Data[0].G = 255;
		Palette_Shadow.Data[0].B = 255;
		Palette_Shadow.Data[0].Zero = 0;
		for (int i = 1; i < 256; i++)
		{
			Palette_Shadow.Data[i].R = 0;
			Palette_Shadow.Data[i].G = 0;
			Palette_Shadow.Data[i].B = 0;
			Palette_Shadow.Data[i].Zero = 0;
		}
	}

	PaveTile = CINI::CurrentTheater->GetInteger("General", "PaveTile", -10);
	GreenTile = CINI::CurrentTheater->GetInteger("General", "GreenTile", -10);
	MiscPaveTile = CINI::CurrentTheater->GetInteger("General", "MiscPaveTile", -10);
	Medians = CINI::CurrentTheater->GetInteger("General", "Medians", -10);
	PavedRoads = CINI::CurrentTheater->GetInteger("General", "PavedRoads", -10);
	ShorePieces = CINI::CurrentTheater->GetInteger("General", "ShorePieces", -10);
	WaterBridge = CINI::CurrentTheater->GetInteger("General", "WaterBridge", -10);
	RampBase = CINI::CurrentTheater->GetInteger("General", "RampBase", -10);
	BridgeSet = CINI::CurrentTheater->GetInteger("General", "BridgeSet", -10);
	WoodBridgeSet = CINI::CurrentTheater->GetInteger("General", "WoodBridgeSet", -10);
	HeightBase = CINI::CurrentTheater->GetInteger("General", "HeightBase", -10);
	ConditionYellow = Variables::RulesMap.GetSingle("AudioVisual", "ConditionYellow", 0.5f);
	ConditionRed = Variables::RulesMap.GetSingle("AudioVisual", "ConditionRed", 0.25f);

	AutoShore_ShoreTileSet = ShorePieces;
	AutoShore_GreenTileSet = GreenTile;

	CMapDataExt::TileSet_starts.clear();
	CMapDataExt::ShoreTileSets.clear();
	CMapDataExt::SoftTileSets.clear();
	CMapDataExt::RedrawExtraTileSets.clear();
	TunnelTileSets.clear();
	CMapDataExt::NoHeightRedrawTileSets.clear();
	CMapDataExt::TileSetPalettes.clear();

	if (auto theater = CINI::CurrentTheater())
	{
		for (const char* name : MapLighting::TunnelTileSetKeys)
		{
			const int tileSet = theater->GetInteger("General", name, -1);
			if (tileSet >= 0)
				TunnelTileSets.insert(tileSet);
		}

		int totalIndex = 0;
		FString sName = "";
		CMapDataExt::TileSet_starts.push_back(0);
		for (int index = 0; index < 10000; index++)
		{
			sName.Format("TileSet%04d", index);

			if (theater->SectionExists(sName))
			{
				totalIndex += theater->GetInteger(sName, "TilesInSet");
				CMapDataExt::TileSet_starts.push_back(totalIndex);

				auto setName = theater->GetString(sName, "SetName");
				setName.MakeLower();
				if (setName.Find("shore") != -1)
					ShoreTileSets.insert(index);

				if (theater->KeyExists(sName, "CustomPalette"))
				{
					Palette* pal = &CMapDataExt::Palette_ISO;
					FString custom = CINI::CurrentTheater->GetString(sName, "CustomPalette");
					((CLoadingExt*)CLoading::Instance())->GetFullPaletteName(custom);
					if (auto pPal = PalettesManager::LoadPalette(custom))
						pal = pPal;
					CMapDataExt::TileSetPalettes[index] = pal;
				}
				else
				{
					CMapDataExt::TileSetPalettes[index] = &CMapDataExt::Palette_ISO;
				}
			}
			else break;
		}
		FString theaterSoft = "SoftTileSets";
		if (auto pSection = CINI::FAData->GetSection(theaterSoft))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				int tileSet = CINI::CurrentTheater->GetInteger("General", STDHelpers::GetTrimString(key), -1);
				if (atoi(value) > 0)
				{
					SoftTileSets[tileSet] = true;
				}
				else
				{
					SoftTileSets[tileSet] = false;
				}
			}
		}
		theaterSoft += theaterSuffix;
		if (auto pSection = CINI::FAData->GetSection(theaterSoft))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				int tileSet = atoi(STDHelpers::GetTrimString(key));
				if (atoi(value) > 0)
				{
					SoftTileSets[tileSet] = true;
				}
				else
				{
					SoftTileSets[tileSet] = false;
				}
			}
		}
	}
	FString redrawExtra = "RedrawExtraTileSets";
	redrawExtra += theaterSuffix;
	if (auto pSection = CINI::FAData->GetSection(redrawExtra))
	{
		for (const auto& [_, value] : pSection->GetEntities())
		{
			RedrawExtraTileSets.insert(atoi(value));
		}
	}
	FString noRedraw = "NoExtraHeightRedrawTileSets";
	noRedraw += theaterSuffix;
	if (auto pSection = CINI::FAData->GetSection(noRedraw))
	{
		for (const auto& [_, value] : pSection->GetEntities())
		{
			NoHeightRedrawTileSets.insert(atoi(value));
		}
	}

	if (auto pSection = CINI::FAData->GetSection("AutoShoreTypes"))
	{
		auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
		for (const auto& type : pSection->GetEntities())
		{
			auto atoms = STDHelpers::SplitString(type.second, 3);
			if (atoms[0] == thisTheater)
			{
				int shore = -1;
				int green = -1;
				if (!STDHelpers::IsNumber(atoms[2]))
				{
					shore = CINI::CurrentTheater->GetInteger("General", atoms[2], -1);
				}
				else
				{
					shore = atoi(atoms[2]);
				}
				if (!STDHelpers::IsNumber(atoms[3]))
				{
					green = CINI::CurrentTheater->GetInteger("General", atoms[3], -1);
				}
				else
				{
					green = atoi(atoms[3]);
				}
				if (shore >= 0 && CMapDataExt::IsValidTileSet(shore))
				{
					AutoShore_ShoreTileSet = shore;
					AutoShore_GreenTileSet = green;
					break;
				}
			}
		}
	}
	TileAnimations.clear();
	for (auto& [index, setName] : CMapDataExt::TileSetOriginSetNames[CLoadingExt::GetITheaterIndex()])
	{
		if (CINI::CurrentTheater->SectionExists(setName) && index + 1 < TileSet_starts.size())
		{
			for (int i = TileSet_starts[index]; i < TileSet_starts[index + 1]; ++i)
			{
				int relativeIndex = i - TileSet_starts[index] + 1;
				auto& anim = TileAnimations[i];
				anim.TileIndex = i;
				FString Anim;
				FString XOffset;
				FString YOffset;
				FString AttachesTo;
				FString ZAdjust;
				Anim.Format("Tile%02dAnim", relativeIndex);
				XOffset.Format("Tile%02dXOffset", relativeIndex);
				YOffset.Format("Tile%02dYOffset", relativeIndex);
				AttachesTo.Format("Tile%02dAttachesTo", relativeIndex);
				ZAdjust.Format("Tile%02dZAdjust", relativeIndex);
				anim.AnimName = CINI::CurrentTheater->GetString(setName, Anim);
				anim.XOffset = CINI::CurrentTheater->GetInteger(setName, XOffset);
				anim.YOffset = CINI::CurrentTheater->GetInteger(setName, YOffset);
				anim.XOffset += CINI::Art->GetInteger(anim.AnimName, "XDrawOffset");
				anim.YOffset += CINI::Art->GetInteger(anim.AnimName, "YDrawOffset");
				anim.AttachedSubTile = CINI::CurrentTheater->GetInteger(setName, AttachesTo);
				anim.ZAdjust = CINI::CurrentTheater->GetInteger(setName, ZAdjust);
				FString imageName;
				imageName.Format("TileAnim%s\233%d%d", anim.AnimName, index, CLoadingExt::GetITheaterIndex());
				FString sectionName;
				sectionName.Format("TileSet%04d", index);
				FString customPal;
				if (!CINI::Art->GetBool(anim.AnimName, "TheaterPalette", true))
				{
					customPal = CINI::Art->GetString(anim.AnimName, "CustomPalette", "anim.pal");
				}
				if (customPal.IsEmpty())
				{
					customPal = CINI::CurrentTheater->GetString(sectionName, "CustomPalette", "iso");
				}
				if (customPal == "iso")
					CLoadingExt::LoadShp(imageName, anim.AnimName + CLoadingExt::GetExtension()->GetFileExtension(), &Palette_ISO_NoTint, 0);
				else
					CLoadingExt::LoadShp(imageName, anim.AnimName + CLoadingExt::GetExtension()->GetFileExtension(), customPal, 0);
				anim.ImageName = imageName;
			}
		}
	}
}

void CMapDataExt::InitializeTileData()
{
	if (CMapDataExt::TileData)
		delete[] CMapDataExt::TileData;
	CMapDataExt::TileData = nullptr;
	CMapDataExt::TileBlockDataExt.clear();

	auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
	thisTheater.MakeUpper();
	if (thisTheater == "TEMPERATE" && CTileTypeInfo::Temperate().Datas)
	{
		CurrentTheaterIndex = 0;
		TileDataCount = CTileTypeInfo::Temperate().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::Temperate().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else if (thisTheater == "SNOW" && CTileTypeInfo::Snow().Datas)
	{
		CurrentTheaterIndex = 1;
		TileDataCount = CTileTypeInfo::Snow().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::Snow().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else if (thisTheater == "URBAN" && CTileTypeInfo::Urban().Datas)
	{
		CurrentTheaterIndex = 2;
		TileDataCount = CTileTypeInfo::Urban().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::Urban().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else if (thisTheater == "NEWURBAN" && CTileTypeInfo::NewUrban().Datas)
	{
		CurrentTheaterIndex = 3;
		TileDataCount = CTileTypeInfo::NewUrban().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::NewUrban().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else if (thisTheater == "LUNAR" && CTileTypeInfo::Lunar().Datas)
	{
		CurrentTheaterIndex = 4;
		TileDataCount = CTileTypeInfo::Lunar().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::Lunar().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else if (thisTheater == "DESERT" && CTileTypeInfo::Desert().Datas)
	{
		CurrentTheaterIndex = 5;
		TileDataCount = CTileTypeInfo::Desert().Count;
		TileData = new CTileTypeClass[CMapDataExt::TileDataCount];
		memcpy(TileData, CTileTypeInfo::Desert().Datas, TileDataCount * sizeof(CTileTypeClass));
	}
	else
	{
		Logger::Error("CMapDataExt::InitializeTileData() invalid theater!\n");
		return;
	}

	bool loadDX = CIsoViewExt::DirectXReady();
	if (loadDX)
	{
		CIsoViewExt::GetExtension()->g_pDX->ClearTileTextures();
	}

	for (int i = 0; i < TileDataCount; ++i)
	{
		auto& tileData = TileData[i];
		CTileTypeClass* currentTile = &tileData;
		for (int j = -1; j < (int)tileData.AltTypeCount; ++j)
		{
			if (j > -1)
			{
				currentTile = &tileData.AltTypes[j];
				currentTile->TileSet = tileData.TileSet; // fix!!
			}

			for (int k = 0; k < currentTile->TileBlockCount; ++k)
			{
				auto tileBlock = &currentTile->TileBlockDatas[k];
				if (tileBlock && tileBlock->ImageData)
				{
					auto& dataExt = CMapDataExt::TileBlockDataExt[tileBlock];
					auto& extra = CMapDataExt::TileBlockExtraOffsets[{i, k, j + 1}];
					dataExt.ExtraOffset = extra.first;
					dataExt.ExtraSize = extra.second;
					if (!loadDX)
					{
						BuildBaseHeightMask(tileBlock);
					}
					
					auto itr = CMapDataExt::TileSetPalettes.find(currentTile->TileSet);
					if (itr != CMapDataExt::TileSetPalettes.end())
					{
						Palette* pal = &CMapDataExt::Palette_ISO;
						if (currentTile->TileSet < CMapDataExt::TileSetPalettes.size())
						{
							pal = CMapDataExt::TileSetPalettes[currentTile->TileSet];
						}
						FString ImageID;
						ImageID.Format("EXTRAIMAGE\233%d\233%d\233%d", i, k, j + 1);
						auto pData = CLoadingExt::GetImageDataFromMap(ImageID);
						pData->pPalette = pal;
						dataExt.pExtraImage = pData;

						if (loadDX)
						{
							auto* extraTexture = pData->GetTexture();

							ImageDataClassSafe tempData;
							tempData.FullHeight = 30;
							tempData.FullWidth = 60;
							tempData.pImageBuffer = std::make_unique<uint8_t[]>(tempData.FullHeight * tempData.FullWidth);

							auto tilePixels = tileBlock->ImageData;
							
							int swidth = tileBlock->BlockWidth;
							int sheight = tileBlock->BlockHeight;
							constexpr int TILE_WIDTH = 60;
							constexpr int TILE_HEIGHT = 30;
						
							RECT srcRect = { 0, 0, swidth, sheight };
							for (LONG row = srcRect.top; row < srcRect.bottom; ++row) {
								LONG left = std::max((LONG)tileBlock->pPixelValidRanges[row].First, srcRect.left);
								LONG right = std::min((LONG)tileBlock->pPixelValidRanges[row].Last, srcRect.right - 1);
								if (left > right) continue;
								for (LONG col = left; col <= right; ++col) {
									int posInTile = col + tileBlock->XMinusExX + (row + tileBlock->YMinusExY) * TILE_WIDTH;
									if (col + tileBlock->XMinusExX < 0 ||
										col + tileBlock->XMinusExX >= TILE_WIDTH ||
										row + tileBlock->YMinusExY < 0 ||
										row + tileBlock->YMinusExY >= TILE_HEIGHT ||
										!CIsoViewExt::TilePixels[posInTile]) {
										continue;
									}
									tempData.pImageBuffer[posInTile] = tilePixels[row * swidth + col];
								}
							}

							dataExt.pTexture = CIsoViewExt::g_pDX->LoadTileTexture(tileBlock, CIsoViewExt::MakeImageDataView(&tempData, pal));
							
							if (ImageDataClassSafe::IsVisibleImage(dataExt.pExtraImage))
							{
								dataExt.pExtraTexture = extraTexture;
							}
						}
					}
				}
			}
		}
	}

	CMapDataExt::TileBlockExtraOffsets.clear();
	if (!CMapDataExt::TileData)
	{
		Logger::Error("CMapDataExt::InitializeTileData() cannot initialize tile data!\n");
	}
}

void CMapDataExt::BuildBaseHeightMask(CTileBlockClass* subTile)
{
	auto& extData = TileBlockDataExt[subTile];
	auto& mask = extData.HeightMask;

	int swidth = subTile->BlockWidth;
	int sheight = subTile->BlockHeight;

	bool shouldGetExtraDepth = subTile->YMinusExY < 0;
	bool shouldGetExtraDepth2 = subTile->YMinusExY + extData.ExtraSize.y <= 15;

	mask.resize(swidth * sheight);

	for (int row = 0; row < sheight; ++row) {
		for (int col = 0; col < swidth; ++col) {

			int yOffset = 0;
			int cellRowIdx = col + subTile->XMinusExX;

			if (cellRowIdx >= 0 && cellRowIdx <= 30)
				yOffset = (cellRowIdx + 2) / 2;
			else if (cellRowIdx > 30 && cellRowIdx <= 60)
				yOffset = (60 - cellRowIdx + 1) / 2;

			yOffset = std::min(15, yOffset);

			int offset = (-subTile->YMinusExY - 15 - row);

			int base =
				-yOffset +
				(shouldGetExtraDepth ? (offset + 30) : 0) +
				(shouldGetExtraDepth2 ? 30 : 0) +
				- 2;

			mask[row * swidth + col] = std::clamp(base, 0, 255);
		}
	}
}

int CMapDataExt::IsBlueMapBound(int x, int y)
{
	const int& mapwidth = CMapData::Instance->Size.Width;
	const int& mapheight = CMapData::Instance->Size.Height;

	const int& mpL = CMapData::Instance->LocalSize.Left;
	const int& mpT = CMapData::Instance->LocalSize.Top;
	const int& mpW = CMapData::Instance->LocalSize.Width;
	const int& mpH = CMapData::Instance->LocalSize.Height;

	int y1 = mpT + mpL - 2;
	int x1 = mapwidth + mpT - mpL - 3;

	int y4 = mpT + mpL + mpW - 2 + mpH + 4;
	int x4 = mapwidth - mpL - mpW + mpT - 3 + mpH + 4;

	if (x1 - y1 > x4 - y4 && x1 + y1 < x4 + y4)
	{
		int x2 = (x1 + y1 + x4 - y4) / 2;
		int y2 = (x1 + y1 - x4 + y4) / 2;
		int x3 = (x4 + y4 + x1 - y1) / 2;
		int y3 = (x4 + y4 - x1 + y1) / 2;

		if (x + y == x1 + y1 && x - y <= x1 - y1 && x - y > x2 - y2)
			return 2;
		else if (x + y == x3 + y3 && x - y <= x3 - y3 && x - y > x4 - y4)
			return 4;
		else if (x - y == x1 + 1 - y1 && x + y >= x1 + 1 + y1 && x + y <= x3 + y3 - 1)
			return 1;
		else if (x - y == x2 + 1 - y2 && x + y >= x2 + 1 + y2 && x + y <= x4 + y4 - 1)
			return 3;
	}
	return 0;
}

int CMapDataExt::IsBlueMapBound()
{
	const int& mapwidth = CMapData::Instance->Size.Width;
	const int& mapheight = CMapData::Instance->Size.Height;

	const int& mpL = CMapData::Instance->LocalSize.Left;
	const int& mpT = CMapData::Instance->LocalSize.Top;
	const int& mpW = CMapData::Instance->LocalSize.Width;
	const int& mpH = CMapData::Instance->LocalSize.Height;

	int y1 = mpT + mpL - 2;
	int x1 = mapwidth + mpT - mpL - 3;

	int y4 = mpT + mpL + mpW - 2 + mpH + 4;
	int x4 = mapwidth - mpL - mpW + mpT - 3 + mpH + 4;

	CIsoViewExt::MapCoord2ScreenCoord(x1, y1, 1);
	CIsoViewExt::MapCoord2ScreenCoord(x4, y4, 1);

	CRect rect;
	CIsoView::GetInstance()->GetWindowRect(&rect);

	x1 -= CIsoViewExt::drawOffsetX;
	x4 -= CIsoViewExt::drawOffsetX;
	y1 -= CIsoViewExt::drawOffsetY + 15 / CIsoViewExt::ScaledFactor;
	y4 -= CIsoViewExt::drawOffsetY + 15 / CIsoViewExt::ScaledFactor;

	if (!ExtConfigs::DirectXRendering)
	{
		x1 -= rect.left;
		x4 -= rect.left;
		y1 -= rect.top;
		y4 -= rect.top;
	}

	auto mouse = CIsoView::GetInstance()->MouseCurrentPosition;

	if (y4 > y1 && x4 > x1)
	{
		if (abs(mouse.x - x1) <= 30 / CIsoViewExt::ScaledFactor && abs(mouse.y - y1) <= 15 / CIsoViewExt::ScaledFactor)
			return 5;
		else if (abs(mouse.x - x4) <= 30 / CIsoViewExt::ScaledFactor && abs(mouse.y - y1) <= 15 / CIsoViewExt::ScaledFactor)
			return 6;
		else if (abs(mouse.x - x1) <= 30 / CIsoViewExt::ScaledFactor && abs(mouse.y - y4) <= 15 / CIsoViewExt::ScaledFactor)
			return 7;
		else if (abs(mouse.x - x4) <= 30 / CIsoViewExt::ScaledFactor && abs(mouse.y - y4) <= 15 / CIsoViewExt::ScaledFactor)
			return 8;
		else if (mouse.x >= x1 && mouse.x <= x4 && abs(mouse.y - y1) <= 15 / CIsoViewExt::ScaledFactor)
			return 2;
		else if (mouse.x >= x1 && mouse.x <= x4 && abs(mouse.y - y4) <= 15 / CIsoViewExt::ScaledFactor)
			return 4;
		else if (mouse.y >= y1 && mouse.y <= y4 && abs(mouse.x - x1) <= 30 / CIsoViewExt::ScaledFactor)
			return 1;
		else if (mouse.y >= y1 && mouse.y <= y4 && abs(mouse.x - x4) <= 30 / CIsoViewExt::ScaledFactor)
			return 3;
	}
	return 0;
}

bool CMapDataExt::CellCannotDrag(int x, int y)
{
	auto pIsoView = reinterpret_cast<CFinalSunDlg*>(CFinalSunApp::Instance->m_pMainWnd)->MyViewFrame.pIsoView;
	auto cellpos = Instance->GetCoordIndex(x, y);
	if (cellpos >= Instance->CellDataCount)
		cellpos = 0;

	auto cell = Instance->GetCellAt(cellpos);
	auto pCold = GetColdOrNull(cellpos);

	return !pIsoView->Drag && CIsoView::CurrentCommand->Command == 0 && cell->Aircraft == -1 && cell->Unit == -1 && cell->Structure == -1 && cell->Terrain == -1 && cell->Smudge == -1 && cell->Waypoint == -1 && cell->CellTag == -1 && cell->Infantry[0] == -1 && cell->Infantry[1] == -1 && cell->Infantry[2] == -1 && cell->Infantry[2] == -1 && (pCold == nullptr || pCold->BaseNodes.empty()) && (pCold == nullptr || pCold->SmudgeParts.empty()) && !CMapDataExt::HasAnnotation(cellpos);
}

bool CMapDataExt::IsHiddenCell(CellData* pCell)
{
    return pCell->Flag.IsHiddenCell || (*CTileTypeClass::Instance)[pCell->TileIndex >= TileDataCount ? 0 : pCell->TileIndex].IsHidden;
}

void CMapDataExt::RaiseVertices(int X, int Y, bool raise, bool IgnoreMorphable, bool steep)
{
	auto pIsoView = reinterpret_cast<CFinalSunDlg*>(CFinalSunApp::Instance->m_pMainWnd)->MyViewFrame.pIsoView;
	auto& mapData = CMapData::Instance();
	int posClick = X + Y * mapData.MapWidthPlusHeight;
	auto cellClick = mapData.GetCellAt(X, Y);
	int groundClick = CMapDataExt::GetSafeTileIndex(mapData.GetCellAt(X, Y)->TileIndex);
	auto tiledataClick = CMapDataExt::TileData[groundClick];

	int f, n;
	VertexHeight vhClick = {X, Y};
	vhClick.GetVertexHeight(false, true);
	int heightClick = vhClick.Height;
	int targetHeight = raise ? std::min(14, heightClick + 1) : std::max(0, heightClick - 1);

	std::set<VertexHeight> vertices;
	for (f = -pIsoView->BrushSizeX / 2; f < pIsoView->BrushSizeX / 2 + 1; f++)
	{
		for (n = -pIsoView->BrushSizeY / 2; n < pIsoView->BrushSizeY / 2 + 1; n++)
		{
			auto cells = VertexHeight::GetCellsFromVertices({{X + f, Y + n}});
			bool isAllValid = true;
			for (auto coord : cells)
			{	
				if (!CMapDataExt::IsCoordInFullMap(coord.X, coord.Y)) 
				{
					isAllValid = false;
					break;
				}
				
				//auto cell = mapData.GetCellAt(coord.X, coord.Y);
				//int ground = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
				//if (!CMapDataExt::TileData[ground].Morphable && !IgnoreMorphable)
				//{
				//	isAllValid = false;
				//	break;
				//}
			}
			if (!isAllValid) continue;

			VertexHeight vh = {X + f, Y + n};
			vh.GetVertexHeight(false, true);
			if (raise)
			{
				if (vh.Height > heightClick) continue;
			}
			else
			{
				if (vh.Height < heightClick) continue;
			}

			vertices.insert({X + f, Y + n, targetHeight});
		}
	}
	auto smoothedVertices = CMapDataExt::GetSmoothedVertexHeight(
		vertices, steep && !IgnoreMorphable, IgnoreMorphable, true);
	VertexHeight::ApplyRamps(smoothedVertices, nullptr, true, IgnoreMorphable);
	
	for (auto& vh : smoothedVertices)
	{
		int pos = vh.X + vh.Y * mapData.MapWidthPlusHeight;
		if (pos < 0 || pos >= CMapDataExt::CellDataExts.size()) continue;
		CMapData::Instance->UpdateMapPreviewAt(vh.X, vh.Y);
	}
}

void CMapDataExt::RaiseGrounds(int X, int Y, bool raise, UINT nFlags)
{
	if (raise)
	{
		auto pIsoView = reinterpret_cast<CFinalSunDlg*>(CFinalSunApp::Instance->m_pMainWnd)->MyViewFrame.pIsoView;
		auto& mapData = CMapData::Instance();
		int posClick = X + Y * mapData.MapWidthPlusHeight;
		auto cellClick = mapData.GetCellAt(X, Y);
		int groundClick = CMapDataExt::GetSafeTileIndex(mapData.GetCellAt(X, Y)->TileIndex);
		auto tiledataClick = CMapDataExt::TileData[groundClick];
		bool IgnoreMorphable = (nFlags & MK_SHIFT) && (nFlags & MK_CONTROL);

		std::vector<int> slopeList;
		std::vector<int> adjustedList;

		for (auto& cell : CMapDataExt::CellDataExts)
		{
			cell.Adjusted = false;
			cell.CreateSlope = false;
		}
	
		if (((nFlags & MK_CONTROL) || !tiledataClick.Morphable) && !IgnoreMorphable) // raise same tiles, ignore brush size
		{
			int heightClick = cellClick->Height;
			if (CMapDataExt::TileData[groundClick].Morphable)
			{
				CMapDataExt::GetExtension()->SetHeightAt(X, Y, heightClick + 1);
			}
			else
			{
				auto getNW = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x, y - 1);
					};
				auto getSE = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x, y + 1);
					};
				auto getNE = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x - 1, y);
					};
				auto getSW = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x + 1, y);
					};
				int tileSet = CMapDataExt::TileData[groundClick].TileSet;
				int heightOffset = CMapDataExt::TileData[groundClick].TileBlockDatas[cellClick->TileSubIndex].Height;
	
				std::vector<int> matchTiles;
				matchTiles.push_back(tileSet);
				for (const auto& latInfo : CMapDataExt::Tile_to_lat)
				{
					int iSmoothSet = latInfo.SmoothSet;
					int iLatSet = latInfo.LatSet;
	
					if (tileSet == iSmoothSet) matchTiles.push_back(iLatSet);
					if (tileSet == iLatSet) matchTiles.push_back(iSmoothSet);
				}
				if (nFlags & MK_CONTROL)
				{
					CMapDataExt::SetHeightForSameTileSet(X, Y, heightClick + 1 - heightOffset, matchTiles);
					CMapDataExt::CheckCellRise(false, 0, false);
				}
				else
					CMapDataExt::SetHeightForSameTileIndex(X, Y, heightClick + 1 - heightOffset, groundClick);
				for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++) // skip 0
				{
					if (CMapDataExt::CellDataExts[i].Adjusted)
					{
						adjustedList.push_back(i);
						int thisX = mapData.GetXFromCoordIndex(i);
						int thisY = mapData.GetYFromCoordIndex(i);
						int loops[3] = { 0, -1, 1 };
						for (int i : loops)
							for (int e : loops)
							{
								int newX = thisX + i;
								int newY = thisY + e;
								int pos = CMapData::Instance->GetCoordIndex(newX, newY);
								if (!CMapDataExt::IsCoordInFullMap(pos)) continue;
								if (!CMapDataExt::CellDataExts[pos].CreateSlope)
								{
									CMapDataExt::CellDataExts[pos].CreateSlope = true;
									slopeList.push_back(pos);
								}
							}
					}
				}
				for (int pos : slopeList)
				{
					int thisX = mapData.GetXFromCoordIndex(pos);
					int thisY = mapData.GetYFromCoordIndex(pos);
					CMapDataExt::CreateSlopeAt(thisX, thisY, IgnoreMorphable);
				}
			}
	
		}
		else if (tiledataClick.Morphable || IgnoreMorphable)
		{
			int f, n;
			int heightClick = cellClick->Height;
			for (f = -pIsoView->BrushSizeX / 2; f < pIsoView->BrushSizeX / 2 + 1; f++)
			{
				for (n = -pIsoView->BrushSizeY / 2; n < pIsoView->BrushSizeY / 2 + 1; n++)
				{
					if (!CMapDataExt::IsCoordInFullMap(X + f, Y + n)) continue;
	
					int pos = X + f + (Y + n) * mapData.MapWidthPlusHeight;
					auto cell = mapData.GetCellAt(X + f, Y + n);
					int ground = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
	
					if ((CMapDataExt::TileData[ground].Morphable || IgnoreMorphable) && cell->Height == heightClick)
					{
						CMapDataExt::GetExtension()->SetHeightAt(X + f, Y + n, heightClick + 1);
						CMapDataExt::CellDataExts[pos].Adjusted = true;
					}
				}
			}
			CMapDataExt::CheckCellRise((nFlags & MK_SHIFT) && !IgnoreMorphable, 0, IgnoreMorphable);
			for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++) // skip 0
			{
				if (CMapDataExt::CellDataExts[i].Adjusted)
				{
					adjustedList.push_back(i);
					int thisX = mapData.GetXFromCoordIndex(i);
					int thisY = mapData.GetYFromCoordIndex(i);
					int loops[3] = { 0, -1, 1 };
					for (int i : loops)
						for (int e : loops)
						{
							int newX = thisX + i;
							int newY = thisY + e;
							int pos = CMapData::Instance->GetCoordIndex(newX, newY);
							if (!CMapDataExt::IsCoordInFullMap(pos)) continue;
							if (!CMapDataExt::CellDataExts[pos].CreateSlope)
							{
								CMapDataExt::CellDataExts[pos].CreateSlope = true;
								slopeList.push_back(pos);
							}
						}
				}
			}
			for (int pos : slopeList)
			{
				int thisX = mapData.GetXFromCoordIndex(pos);
				int thisY = mapData.GetYFromCoordIndex(pos);
				CMapDataExt::CreateSlopeAt(thisX, thisY, IgnoreMorphable);
			}
		}
		else
		{
			CMapDataExt::GetExtension()->SetHeightAt(X, Y, cellClick->Height + 1);
		}
		for (int pos : slopeList)
		{
			int thisX = mapData.GetXFromCoordIndex(pos);
			int thisY = mapData.GetYFromCoordIndex(pos);
			CMapData::Instance->UpdateMapPreviewAt(thisX, thisY);
		}
		for (int pos : adjustedList)
		{
			int thisX = mapData.GetXFromCoordIndex(pos);
			int thisY = mapData.GetYFromCoordIndex(pos);
			CMapData::Instance->UpdateMapPreviewAt(thisX, thisY);
		}
	}
	else
	{
		auto pIsoView = reinterpret_cast<CFinalSunDlg*>(CFinalSunApp::Instance->m_pMainWnd)->MyViewFrame.pIsoView;
		auto& mapData = CMapData::Instance();
		int posClick = X + Y * mapData.MapWidthPlusHeight;
		auto cellClick = mapData.GetCellAt(X, Y);
		int groundClick = CMapDataExt::GetSafeTileIndex(mapData.GetCellAt(X, Y)->TileIndex);
		auto tiledataClick = CMapDataExt::TileData[groundClick];
	
		bool IgnoreMorphable = (nFlags & MK_SHIFT) && (nFlags & MK_CONTROL);

		std::vector<int> slopeList;
		std::vector<int> adjustedList;

		for (auto& cell : CMapDataExt::CellDataExts)
		{
			cell.Adjusted = false;
			cell.CreateSlope = false;
		}
	
		int brushx = pIsoView->BrushSizeX;
		int brushy = pIsoView->BrushSizeY;
		int loopStartX = -pIsoView->BrushSizeX / 2;
		int loopStartY = -pIsoView->BrushSizeY / 2;
		int loopEndX = pIsoView->BrushSizeX / 2 + 1;
		int loopEndY = pIsoView->BrushSizeY / 2 + 1;
	
		if (((nFlags & MK_CONTROL) || !tiledataClick.Morphable) && !IgnoreMorphable) // raise same tiles, ignore brush size
		{
			int heightClick = cellClick->Height;
			if (CMapDataExt::TileData[groundClick].Morphable)
			{
				CMapDataExt::GetExtension()->SetHeightAt(X, Y, heightClick - 1);
			}
			else
			{
				auto getNW = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x, y - 1);
					};
				auto getSE = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x, y + 1);
					};
				auto getNE = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x - 1, y);
					};
				auto getSW = [](int x, int y)
					{
						return CMapDataExt::TryGetCellAt(x + 1, y);
					};
				int tileSet = CMapDataExt::TileData[groundClick].TileSet;
				int heightOffset = CMapDataExt::TileData[groundClick].TileBlockDatas[cellClick->TileSubIndex].Height;
	
				std::vector<int> matchTiles;
				matchTiles.push_back(tileSet);
				for (const auto& latInfo : CMapDataExt::Tile_to_lat)
				{
					int iSmoothSet = latInfo.SmoothSet;
					int iLatSet = latInfo.LatSet;
	
					if (tileSet == iSmoothSet) matchTiles.push_back(iLatSet);
					if (tileSet == iLatSet) matchTiles.push_back(iSmoothSet);
				}
				if (nFlags & MK_CONTROL)
				{
					CMapDataExt::SetHeightForSameTileSet(X, Y, heightClick - 1 - heightOffset, matchTiles);
	
					// for lower, we need one more square
					// but ignore non-norphable tiles
					std::vector<int> extraSlopeList;
					for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++)
					{
						if (CMapDataExt::CellDataExts[i].Adjusted)
						{
							int thisX = mapData.GetXFromCoordIndex(i);
							int thisY = mapData.GetYFromCoordIndex(i);
							int loops[3] = { 0, -1, 1 };
							for (int i : loops)
								for (int e : loops)
								{
									int newX = thisX + i;
									int newY = thisY + e;
									int pos = CMapData::Instance->GetCoordIndex(newX, newY);
									if (!CMapDataExt::IsCoordInFullMap(pos)) continue;
	
									auto cellCheckNonMorphable = mapData.GetCellAt(pos);
									int groundCheckNonMorphable = CMapDataExt::GetSafeTileIndex(cellCheckNonMorphable->TileIndex);
									auto tiledataCheckNonMorphable = CMapDataExt::TileData[groundCheckNonMorphable];
									if (!tiledataCheckNonMorphable.Morphable) continue;
									if (cellCheckNonMorphable->Height <= heightClick - 1) continue;

									if (!CMapDataExt::CellDataExts[pos].CreateSlope)
									{
										CMapDataExt::CellDataExts[pos].CreateSlope = true;
										extraSlopeList.push_back(pos);
									}
								}
						}
					}
					for (int pos : extraSlopeList)
					{
						CMapDataExt::CellDataExts[pos].CreateSlope = false;
						if (CMapDataExt::CellDataExts[pos].Adjusted) continue;

						CMapDataExt::CellDataExts[pos].Adjusted = true;
						int thisX = mapData.GetXFromCoordIndex(pos);
						int thisY = mapData.GetYFromCoordIndex(pos);
						CMapDataExt::GetExtension()->SetHeightAt(thisX, thisY, heightClick - 1);
					}
					CMapDataExt::CheckCellLow(false, 0, false);
				}
				else
					CMapDataExt::SetHeightForSameTileIndex(X, Y, heightClick - 1 - heightOffset, groundClick);

				for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++) // skip 0
				{
					if (CMapDataExt::CellDataExts[i].Adjusted)
					{
						adjustedList.push_back(i);
						int thisX = mapData.GetXFromCoordIndex(i);
						int thisY = mapData.GetYFromCoordIndex(i);
						int loops[3] = { 0, -1, 1 };
						for (int i : loops)
							for (int e : loops)
							{
								int newX = thisX + i;
								int newY = thisY + e;
								int pos = CMapData::Instance->GetCoordIndex(newX, newY);
								if (!CMapDataExt::IsCoordInFullMap(pos)) continue;
								if (!CMapDataExt::CellDataExts[pos].CreateSlope)
								{
									CMapDataExt::CellDataExts[pos].CreateSlope = true;
									slopeList.push_back(pos);
								}
							}
					}
				}
				for (int pos : slopeList)
				{
					int thisX = mapData.GetXFromCoordIndex(pos);
					int thisY = mapData.GetYFromCoordIndex(pos);
					CMapDataExt::CreateSlopeAt(thisX, thisY, IgnoreMorphable);
				}		
			}
		}
		else if (tiledataClick.Morphable || IgnoreMorphable)
		{
			int f, n;
			int heightClick = cellClick->Height;
			for (f = loopStartX; f < loopEndX; f++)
			{
				for (n = loopStartY; n < loopEndY; n++)
				{
					if (!CMapDataExt::IsCoordInFullMap(X + f, Y + n)) continue;
	
					int pos = X + f + (Y + n) * mapData.MapWidthPlusHeight;
					auto cell = mapData.GetCellAt(X + f, Y + n);
					int ground = CMapDataExt::GetSafeTileIndex(mapData.GetCellAt(X + f, Y + n)->TileIndex);
	
					if ((CMapDataExt::TileData[ground].Morphable || IgnoreMorphable) && cell->Height == heightClick)
					{
						CMapDataExt::GetExtension()->SetHeightAt(X + f, Y + n, heightClick - 1);
						CMapDataExt::CellDataExts[pos].Adjusted = true;
					}
				}
			}
			CMapDataExt::CheckCellLow((nFlags & MK_SHIFT) && !IgnoreMorphable, 0, IgnoreMorphable);
			for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++) // skip 0
			{
				if (CMapDataExt::CellDataExts[i].Adjusted)
				{
					adjustedList.push_back(i);
					int thisX = mapData.GetXFromCoordIndex(i);
					int thisY = mapData.GetYFromCoordIndex(i);
					int loops[3] = { 0, -1, 1 };
					for (int i : loops)
						for (int e : loops)
						{
							int newX = thisX + i;
							int newY = thisY + e;
							int pos = CMapData::Instance->GetCoordIndex(newX, newY);
							if (!CMapDataExt::IsCoordInFullMap(pos)) continue;
							if (!CMapDataExt::CellDataExts[pos].CreateSlope)
							{
								CMapDataExt::CellDataExts[pos].CreateSlope = true;
								slopeList.push_back(pos);
							}
						}
				}
			}
			for (int pos : slopeList)
			{
				int thisX = mapData.GetXFromCoordIndex(pos);
				int thisY = mapData.GetYFromCoordIndex(pos);
				CMapDataExt::CreateSlopeAt(thisX, thisY, IgnoreMorphable);
			}
		}
		else
		{
			CMapDataExt::GetExtension()->SetHeightAt(X, Y, cellClick->Height - 1);
		}
		for (int pos : slopeList)
		{
			int thisX = mapData.GetXFromCoordIndex(pos);
			int thisY = mapData.GetYFromCoordIndex(pos);
			CMapData::Instance->UpdateMapPreviewAt(thisX, thisY);
		}
		for (int pos : adjustedList)
		{
			int thisX = mapData.GetXFromCoordIndex(pos);
			int thisY = mapData.GetYFromCoordIndex(pos);
			CMapData::Instance->UpdateMapPreviewAt(thisX, thisY);
		}
	}
}

void CMapDataExt::AdjustHeightAt(int x, int y, int offset)
{
	if (CMapDataExt::IsCoordInFullMap(x, y))
	{
		auto& cell = CMapData::Instance->CellDatas[x + y * CMapData::Instance->MapWidthPlusHeight];
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(&cell))
			return;
		int height = cell.Height + offset;
		if (height < 0) height = 0;
		if (height > 14) height = 14;
		cell.Height = height;
	}
}

void CMapDataExt::SetHeightForSameTileSet(int x, int y, int height, std::vector<int> tilesets)
{
	if (CMapDataExt::IsCoordInFullMap(x, y))
	{
		int pos = x + y * CMapData::Instance->MapWidthPlusHeight;
		int loops[3] = { 0, -1, 1 };
		for (int i : loops)
			for (int e : loops)
			{
				if (!CMapDataExt::IsCoordInFullMap(x + i, y + e))
					continue;
				int thisPos = x + i + (y + e) * CMapData::Instance->MapWidthPlusHeight;
				if (CMapDataExt::CellDataExts[thisPos].Adjusted)
					continue;

				auto cell = CMapData::Instance->GetCellAt(thisPos);
				if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
					continue;

				int ground = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
				int tileSet = CMapDataExt::TileData[ground].TileSet;
				int heightOffset = CMapDataExt::TileData[ground].TileBlockDatas[cell->TileSubIndex].Height;
				for (auto set: tilesets)
					if (tileSet == set)
					{
						int newHeight = height + heightOffset;
						if (newHeight < 0) newHeight = 0;
						if (newHeight > 14) newHeight = 14;
						CMapData::Instance->CellDatas[thisPos].Height = newHeight;
						CMapDataExt::CellDataExts[thisPos].Adjusted = true;
						SetHeightForSameTileSet(x + i, y + e, height, tilesets);
						break;
					}
			}

	}
}

void CMapDataExt::SetHeightForSameTileIndex(int x, int y, int height, int tileindex)
{
	if (CMapDataExt::IsCoordInFullMap(x, y))
	{
		auto oriCell = CMapData::Instance->GetCellAt(x, y);
		int oriGround = CMapDataExt::GetSafeTileIndex(oriCell->TileIndex);
		const int loops[3] = { 0, -1, 1 };
		for (int i : loops)
			for (int e : loops)
			{
				if (!CMapDataExt::IsCoordInFullMap(x + i, y + e))
					continue;
				int thisPos = x + i + (y + e) * CMapData::Instance->MapWidthPlusHeight;
				if (CMapDataExt::CellDataExts[thisPos].Adjusted)
					continue;

				auto cell = CMapData::Instance->GetCellAt(thisPos);
				if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
					continue;
				int ground = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
				int heightOffset = CMapDataExt::TileData[ground].TileBlockDatas[cell->TileSubIndex].Height;
				if (ground == tileindex)
				{
					int of = oriCell->TileSubIndex;
					int f = cell->TileSubIndex;
					int width = CMapDataExt::TileData[oriGround].Width;
					int ox = of / width;
					int oy = of % width;
					int nx = f / width;
					int ny = f % width;

					if (nx - ox != i || ny - oy != e)
						continue;

					int newheight = height + heightOffset;
					if (newheight < 0) newheight = 0;
					if (newheight > 14) newheight = 14;
					CMapData::Instance->CellDatas[thisPos].Height = newheight;
					CMapDataExt::CellDataExts[thisPos].Adjusted = true;
					SetHeightForSameTileIndex(x + i, y + e, height, tileindex);
					break;
				}
			}

	}
}

void CMapDataExt::FindConnectedTiles(std::unordered_map<int, bool>& process, int startX, int startY)
{
	const int loop[5][2] = { {0, 0},{0, -1},{0, 1},{1, 0},{-1, 0} }; // do not calculate 4 corners
	for (auto pair : loop)
	{
		int newX = pair[0] + startX;
		int newY = pair[1] + startY;
		if (!CMapData::Instance->IsCoordInMap(newX, newY)) continue;
		int pos = newX + newY * CMapData::Instance->MapWidthPlusHeight;
		if (process.find(pos) == process.end())
			continue;
		if (process[pos])
			continue;
		auto cell = CMapData::Instance->GetCellAt(pos);
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			continue;
		int ground = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
		if (CMapDataExt::TileData[ground].Morphable)
		{
			process[pos] = true;
			FindConnectedTiles(process, newX, newY);
		}
	}
}

void CustomTileBlock::SetTileBlock(int tile, int subtile, int height)
{
	Height = height;
	TileIndex = tile;
	SubTileIndex = subtile;

	HasTileBlock = CMapDataExt::TileDataCount > TileIndex
	&& CMapDataExt::TileData[TileIndex].TileBlockCount > SubTileIndex
	&& CMapDataExt::TileData[TileIndex].TileBlockDatas[SubTileIndex].ImageData;


	FrameTileIndex = TileIndex;
	if (CMapDataExt::TileData[TileIndex].FrameModeIndex != 0xFFFF)
		FrameTileIndex = CMapDataExt::TileData[TileIndex].FrameModeIndex;

	HasFrameTileBlock = CMapDataExt::TileDataCount > FrameTileIndex
		&& CMapDataExt::TileData[FrameTileIndex].TileBlockCount > SubTileIndex
		&& CMapDataExt::TileData[FrameTileIndex].TileBlockDatas[SubTileIndex].ImageData;
}

int CustomTileBlock::GetHeight() const
{
	int height = 0;
	if (HasTileBlock)
		height = Height;// +TileBlock->Height;
	if (height > 14) height = 14;
	return height;
}

CTileBlockClass* CustomTileBlock::GetDisplayTileBlock()
{
	if (CFinalSunApp::Instance->FrameMode && HasFrameTileBlock)
	{
		return &CMapDataExt::TileData[FrameTileIndex].TileBlockDatas[SubTileIndex];
	}
	return HasTileBlock ? &CMapDataExt::TileData[TileIndex].TileBlockDatas[SubTileIndex] : nullptr;
}

CTileBlockClass* CustomTileBlock::GetTileBlock()
{
	return HasTileBlock ? &CMapDataExt::TileData[TileIndex].TileBlockDatas[SubTileIndex] : nullptr;
}

int CustomTileBlock::GetDisplayTileIndex() const
{
	if (CFinalSunApp::Instance->FrameMode && HasFrameTileBlock)
	{
		return FrameTileIndex;
	}
	return TileIndex;
}

void CustomTile::Initialize(int witdh, int height)
{
	Width = witdh;
	Height = height;
	TileBlockDatas = std::make_unique<CustomTileBlock[]>(Width * Height);
}

CustomTile* CMapDataExt::GetCustomTile(int tileIndex)
{
	tileIndex -= CUSTOM_TILE_START;
	for (auto& [tileset, ct] : CMapDataExt::CustomTiles)
	{
		if (tileIndex < 0)
			return nullptr;
		if (tileIndex < ct.size())
		{
			return &ct[tileIndex];
		}
		else
		{
			tileIndex -= ct.size();
			continue;
		}
	}
	return nullptr;
}

int CMapDataExt::GetCustomTileSet(int tileIndex)
{
	tileIndex -= CUSTOM_TILE_START;
	for (auto& [tileset, ct] : CMapDataExt::CustomTiles)
	{
		if (tileIndex < 0)
			return 0;
		if (tileIndex < ct.size())
		{
			return tileset;
		}
		else
		{
			tileIndex -= ct.size();
			continue;
		}
	}
	return 0;
}

int CMapDataExt::GetCustomTileIndex(int tileSet, int tileIndex)
{
	int ret = CUSTOM_TILE_START;
	for (auto& [tileset, ct] : CMapDataExt::CustomTiles)
	{
		if (tileset < tileSet)
		{
			ret += ct.size();
		}
		else if (tileset == tileSet)
		{
			ret += tileIndex;
			return ret;
		}
	}
	return 0;
}

std::vector<TechnoAttachment>* CMapDataExt::GetTechnoAttachmentInfo(const FString& ID)
{
	auto itr = TechnoAttachments.find(ID);
	if (itr != TechnoAttachments.end())
		return &itr->second;
	return nullptr;
}

void CMapDataExt::CheckCellLow(bool steep, int loopCount, bool IgnoreMorphable, std::vector<int>* ignoreList)
{
	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return false;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return false;
		if (IgnoreMorphable) return true;
		int groundClick = GetSafeTileIndex(cell->TileIndex);
		return CMapDataExt::TileData[groundClick].Morphable != 0;
	};

	auto getIndex = [](int x, int y)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return -1;
		return x + y * CMapData::Instance->MapWidthPlusHeight;
	};
	// additional check: lower tile must has 2x2 square
	if (loopCount == 0)
	{
		int adjustedCount = 0;
		int index = -1;
		for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++)
		{
			if (CMapDataExt::CellDataExts[i].Adjusted)
			{
				adjustedCount++;
				index = i;
			}
		}
		if (adjustedCount == 1)
		{
			int x = CMapData::Instance->GetXFromCoordIndex(index);
			int y = CMapData::Instance->GetYFromCoordIndex(index);
			auto cellOri = CMapData::Instance->GetCellAt(index);
			MapCoord loops[3] = { {0,-1},{-1,0},{-1,-1} };
			for (auto& coord : loops)
			{
				if (CMapDataExt::IsCoordInFullMap(x + coord.X, y + coord.Y))
				{
					int pos = CMapData::Instance->GetCoordIndex(x + coord.X, y + coord.Y);
					auto cell = CMapData::Instance->GetCellAt(pos);
					// make sure adjust for lower
					if (cell->Height > cellOri->Height && isMorphable(cell))
					{
						cell->Height = cellOri->Height;
						CMapDataExt::CellDataExts[pos].Adjusted = true;
					}
				}
			}
		}
	}

	loopCount++;
	if (loopCount > 15)
		return;

	auto getNW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x, y - 1); };
	auto getSE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x, y + 1); };
	auto getNE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y); };
	auto getSW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y); };
	auto getN = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y - 1); };
	auto getE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y + 1); };
	auto getS = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y + 1); };
	auto getW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y - 1); };

	bool loop = false;

	for (int i = 1; i < CMapDataExt::CellDataExts.size(); i++)
	{
		if (!CMapDataExt::CellDataExts[i].Adjusted)
			continue;

		int height = std::clamp((int)CMapData::Instance->CellDatas[i].Height, 0, 14);
		int thisX = CMapData::Instance->GetXFromCoordIndex(i);
		int thisY = CMapData::Instance->GetYFromCoordIndex(i);

		auto checkAndLower = [&](CellData* neighbor, int nx, int ny, int limitDiff)
		{
			if (!neighbor) return false;
			if (!isMorphable(neighbor)) return false;
			int index = getIndex(nx, ny);
			if (index < 0) return false;
			if (ignoreList && std::find(ignoreList->begin(), ignoreList->end(), index) != ignoreList->end())
				return false;

			int diff = neighbor->Height - height;
			if (diff > limitDiff)
			{
				neighbor->Height = height + limitDiff;
				CMapDataExt::CellDataExts[index].Adjusted = true;
				return true;
			}
			return false;
		};

		auto nw = getNW(thisX, thisY);
		auto ne = getNE(thisX, thisY);
		auto sw = getSW(thisX, thisY);
		auto se = getSE(thisX, thisY);
		auto n = getN(thisX, thisY);
		auto s = getS(thisX, thisY);
		auto e = getE(thisX, thisY);
		auto w = getW(thisX, thisY);

		loop |= checkAndLower(nw, thisX, thisY - 1, 1);
		loop |= checkAndLower(se, thisX, thisY + 1, 1);
		loop |= checkAndLower(sw, thisX + 1, thisY, 1);
		loop |= checkAndLower(ne, thisX - 1, thisY, 1);

		if (!steep)
		{
			loop |= checkAndLower(n, thisX - 1, thisY - 1, 1);
			loop |= checkAndLower(s, thisX + 1, thisY + 1, 1);
			loop |= checkAndLower(w, thisX + 1, thisY - 1, 1);
			loop |= checkAndLower(e, thisX - 1, thisY + 1, 1);

		}
	}

	if (loop)
		CheckCellLow(steep, loopCount, IgnoreMorphable, ignoreList);
}

void CMapDataExt::CheckCellRise(bool steep, int loopCount, bool IgnoreMorphable, std::vector<int>* ignoreList)
{
	loopCount++;
	if (loopCount > 15)
		return;

	bool loop = false;

	auto getIndex = [](int x, int y)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return 0;
		return x + y * CMapData::Instance->MapWidthPlusHeight;
	};

	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return 0;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return 0;
		if (IgnoreMorphable) return 1;
		int groundClick = GetSafeTileIndex(cell->TileIndex);
		return CMapDataExt::TileData[groundClick].Morphable;
	};

	auto getNW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x, y - 1); };
	auto getSE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x, y + 1); };
	auto getNE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y); };
	auto getSW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y); };
	auto getN = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y - 1); };
	auto getE = [](int x, int y) { return CMapDataExt::TryGetCellAt(x - 1, y + 1); };
	auto getS = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y + 1); };
	auto getW = [](int x, int y) { return CMapDataExt::TryGetCellAt(x + 1, y - 1); };

	for (int i = 1; i < (int)CMapDataExt::CellDataExts.size(); i++) // skip 0
	{
		if (CMapDataExt::CellDataExts[i].Adjusted)
		{
			int height = CMapData::Instance->CellDatas[i].Height;
			if (height < 0)  height = 0;
			if (height > 14) height = 14;

			int thisX = CMapData::Instance->GetXFromCoordIndex(i);
			int thisY = CMapData::Instance->GetYFromCoordIndex(i);

			auto onw = getNW(thisX, thisY);
			auto one = getNE(thisX, thisY);
			auto osw = getSW(thisX, thisY);
			auto ose = getSE(thisX, thisY);
			auto on = getN(thisX, thisY);
			auto os = getS(thisX, thisY);
			auto oe = getE(thisX, thisY);
			auto ow = getW(thisX, thisY);

			if (isMorphable(onw) && height - onw->Height > 1)
			{
				int idx2 = getIndex(thisX, thisY - 1);
				if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
				{
					onw->Height = height - 1;
					CMapDataExt::CellDataExts[idx2].Adjusted = true;
					loop = true;
				}
			}
			if (isMorphable(ose) && height - ose->Height > 1)
			{
				int idx2 = getIndex(thisX, thisY + 1);
				if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
				{
					ose->Height = height - 1;
					CMapDataExt::CellDataExts[idx2].Adjusted = true;
					loop = true;
				}
			}
			if (isMorphable(osw) && height - osw->Height > 1)
			{
				int idx2 = getIndex(thisX + 1, thisY);
				if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
				{
					osw->Height = height - 1;
					CMapDataExt::CellDataExts[idx2].Adjusted = true;
					loop = true;
				}
			}
			if (isMorphable(one) && height - one->Height > 1)
			{
				int idx2 = getIndex(thisX - 1, thisY);
				if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
				{
					one->Height = height - 1;
					CMapDataExt::CellDataExts[idx2].Adjusted = true;
					loop = true;
				}
			}
			if (!steep)
			{
				if (isMorphable(on) && height - on->Height > 1)
				{
					int idx2 = getIndex(thisX - 1, thisY - 1);
					if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
					{
						on->Height = height - 1;
						CMapDataExt::CellDataExts[idx2].Adjusted = true;
						loop = true;
					}
				}
				if (isMorphable(os) && height - os->Height > 1)
				{
					int idx2 = getIndex(thisX + 1, thisY + 1);
					if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
					{
						os->Height = height - 1;
						CMapDataExt::CellDataExts[idx2].Adjusted = true;
						loop = true;
					}
				}
				if (isMorphable(ow) && height - ow->Height > 1)
				{
					int idx2 = getIndex(thisX + 1, thisY - 1);
					if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
					{
						ow->Height = height - 1;
						CMapDataExt::CellDataExts[idx2].Adjusted = true;
						loop = true;
					}
				}
				if (isMorphable(oe) && height - oe->Height > 1)
				{
					int idx2 = getIndex(thisX - 1, thisY + 1);
					if (!ignoreList || std::find(ignoreList->begin(), ignoreList->end(), idx2) == ignoreList->end())
					{
						oe->Height = height - 1;
						CMapDataExt::CellDataExts[idx2].Adjusted = true;
						loop = true;
					}
				}
			}

			int loops[3] = { 0, -1, 1 };
			for (int dx : loops)
				for (int dy : loops)
				{
					int newX = thisX + dx;
					int newY = thisY + dy;
					if (!CMapData::Instance->IsCoordInMap(newX, newY)) continue;

					auto cell = CMapDataExt::TryGetCellAt(newX, newY);
					if (!cell) continue;

					int ground = GetSafeTileIndex(cell->TileIndex);
					if (!CMapDataExt::TileData[ground].Morphable) continue;

					if (height - cell->Height <= 0) continue;

					auto nw = getNW(newX, newY);
					auto ne = getNE(newX, newY);
					auto sw = getSW(newX, newY);
					auto se = getSE(newX, newY);
					auto n = getN(newX, newY);
					auto s = getS(newX, newY);
					auto e = getE(newX, newY);
					auto w = getW(newX, newY);

					bool trigger =
						(nw && se && nw->Height - cell->Height > 0 && se->Height - cell->Height > 0)
						|| (sw && ne && sw->Height - cell->Height > 0 && ne->Height - cell->Height > 0)
						|| (s && ne && se && s->Height - cell->Height > 0 && se->Height - cell->Height <= 0 && ne->Height - cell->Height > 0)
						|| (s && nw && sw && s->Height - cell->Height > 0 && sw->Height - cell->Height <= 0 && nw->Height - cell->Height > 0)
						|| (n && se && ne && n->Height - cell->Height > 0 && ne->Height - cell->Height <= 0 && se->Height - cell->Height > 0)
						|| (n && sw && nw && n->Height - cell->Height > 0 && nw->Height - cell->Height <= 0 && sw->Height - cell->Height > 0)
						|| (e && nw && ne && e->Height - cell->Height > 0 && ne->Height - cell->Height <= 0 && nw->Height - cell->Height > 0)
						|| (e && sw && se && e->Height - cell->Height > 0 && se->Height - cell->Height <= 0 && sw->Height - cell->Height > 0)
						|| (w && ne && nw && w->Height - cell->Height > 0 && nw->Height - cell->Height <= 0 && ne->Height - cell->Height > 0)
						|| (w && se && sw && w->Height - cell->Height > 0 && sw->Height - cell->Height <= 0 && se->Height - cell->Height > 0);

					int tallerCount = 0;
					if (n && (n->Height - cell->Height > 0)) tallerCount++;
					if (s && (s->Height - cell->Height > 0)) tallerCount++;
					if (w && (w->Height - cell->Height > 0)) tallerCount++;
					if (e && (e->Height - cell->Height > 0)) tallerCount++;
					if (nw && (nw->Height - cell->Height > 0)) tallerCount++;
					if (ne && (ne->Height - cell->Height > 0)) tallerCount++;
					if (sw && (sw->Height - cell->Height > 0)) tallerCount++;
					if (se && (se->Height - cell->Height > 0)) tallerCount++;

					if (!trigger && tallerCount < 6) continue;

					int idx2 = getIndex(newX, newY);
					if (ignoreList && std::find(ignoreList->begin(), ignoreList->end(), idx2) != ignoreList->end())
						continue;

					if (!isMorphable(cell)) continue;

					const int diagLimit = 1;
					const int cardLimit = steep ? 2 : 1;

					int cap = 14;
					auto relax = [&](CellData* nb, int limit) {
						if (nb) cap = std::min(cap, (isMorphable(nb) ? nb->Height : height) + limit);
					};

					relax(nw, diagLimit);
					relax(ne, diagLimit);
					relax(sw, diagLimit);
					relax(se, diagLimit);

					relax(n, cardLimit);
					relax(s, cardLimit);
					relax(e, cardLimit);
					relax(w, cardLimit);

					int target = std::min(height, cap);
					target = std::max(target, (int)cell->Height);
					if (target > cell->Height)
					{
						cell->Height = target;
						CMapDataExt::CellDataExts[idx2].Adjusted = true;
						loop = true;
					}
				}
		}
	}

	if (loop)
		CheckCellRise(steep, loopCount, IgnoreMorphable, ignoreList);
}

std::set<VertexHeight> CMapDataExt::GetSmoothedVertexHeight(const std::set<VertexHeight>& initVertices, 
	bool steep, bool IgnoreMorphable, bool usePathfinding)
{
    static const int Dirs4[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static const int Dirs8[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
    const int (*neighborDirs)[2] = steep ? Dirs4 : Dirs8;
    const int neighborCount = steep ? 4 : 8;
    const int limit = 1;

	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return 0;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return 0;
		if (IgnoreMorphable) return 1;
		int groundClick = GetSafeTileIndex(cell->TileIndex);
		return TileData[groundClick].Morphable ? 1 : 0;
	};

	auto isSurroundedByNonmorphable = [isMorphable](VertexHeight vh)
	{
		auto cells = vh.GetVertexCells();
		for (auto cell : cells)
			if (isMorphable(cell)) return false;
		return true;
	};

	// Two non-morphable cells that only touch at a corner still form a wall, and the vertex
	// between them is a closed corner that nothing may pass through. This is what a 1 cell
	// wide wall drawn straight on screen looks like: its cells only touch at corners, so the
	// face based test below never sees two non-morphable cells on the same edge.
	auto isClosedCorner = [isMorphable](int x, int y) -> bool
	{
		return (!isMorphable(CMapDataExt::TryGetCellAt(x - 1, y - 1)) && !isMorphable(CMapDataExt::TryGetCellAt(x, y)))
			|| (!isMorphable(CMapDataExt::TryGetCellAt(x - 1, y)) && !isMorphable(CMapDataExt::TryGetCellAt(x, y - 1)));
	};

	auto getMorphableCellCount = [isMorphable](int x, int y) -> int
	{
		return (isMorphable(CMapDataExt::TryGetCellAt(x - 1, y - 1)) ? 1 : 0)
			+ (isMorphable(CMapDataExt::TryGetCellAt(x - 1, y)) ? 1 : 0)
			+ (isMorphable(CMapDataExt::TryGetCellAt(x, y - 1)) ? 1 : 0)
			+ (isMorphable(CMapDataExt::TryGetCellAt(x, y)) ? 1 : 0);
	};

	auto canCrossEdge = [&](int fromX, int fromY, int toX, int toY) -> bool
	{
		if (!usePathfinding || IgnoreMorphable) return true;
		if (isClosedCorner(toX, toY)) return false;
		// A closed corner may still be the source of a spread when only one of its cells is
		// morphable (the vertex the user clicked at the edge of a wall): leaving it can only
		// go along that single cell, and every vertex on the other side of the wall is a
		// closed corner as well, so the spread cannot cross. With two or more morphable
		// cells the vertex is a passage and has to stay blocked in both directions.
		if (isClosedCorner(fromX, fromY) && getMorphableCellCount(fromX, fromY) != 1) return false;
		int dx = toX - fromX;
		int dy = toY - fromY;
		if (dx != 0 && dy != 0)
		{
			int cx = (dx > 0) ? fromX : fromX - 1;
			int cy = (dy > 0) ? fromY : fromY - 1;
			return isMorphable(CMapDataExt::TryGetCellAt(cx, cy));
		}
		else
		{
			int cx1, cy1, cx2, cy2;
			if (dx != 0) 
			{
				cx1 = (dx > 0) ? fromX : fromX - 1;
				cy1 = fromY - 1;
				cx2 = cx1;
				cy2 = fromY;
			}
			else 
			{
				cx1 = fromX - 1;
				cy1 = (dy > 0) ? fromY : fromY - 1;
				cx2 = fromX;
				cy2 = cy1;
			}
			return isMorphable(CMapDataExt::TryGetCellAt(cx1, cy1)) 
				|| isMorphable(CMapDataExt::TryGetCellAt(cx2, cy2));
		}
	};

    std::set<std::pair<int, int>> processed;
    std::set<VertexHeight> result = initVertices;

    for (const auto& v : initVertices)
        processed.insert({v.X, v.Y});

    std::vector<VertexHeight> curLayer;
    {
        std::set<std::pair<int, int>> layerSet;
        for (const auto& v : initVertices)
        {
            for (int i = 0; i < 4; ++i)
            {
                int nx = v.X + Dirs4[i][0];
                int ny = v.Y + Dirs4[i][1];
		
                VertexHeight vh;
                vh.X = nx;
                vh.Y = ny;
				if (!vh.IsVertexInMap()) continue;
                vh.GetVertexHeight(false, true);
				if (vh.Height == 0 && isSurroundedByNonmorphable(vh)) continue;
				if (!canCrossEdge(v.X, v.Y, nx, ny)) continue;
				
                auto key = std::make_pair(nx, ny);
                if (processed.count(key) || layerSet.count(key))
                    continue;
                layerSet.insert(key);

                curLayer.push_back(vh);
            }
        }
        for (const auto& k : layerSet)
            processed.insert(k);
    }

    while (!curLayer.empty())
    {
        bool allSatisfied = true;
        std::set<std::pair<int, int>> nextLayerSet;

        for (auto& v : curLayer)
        {
            int upperBound = std::numeric_limits<int>::max();
            int lowerBound = std::numeric_limits<int>::min();

            for (int i = 0; i < neighborCount; ++i)
            {
                VertexHeight searchKey;
                searchKey.X = v.X + neighborDirs[i][0];
                searchKey.Y = v.Y + neighborDirs[i][1];
                auto it = result.find(searchKey);
                if (it != result.end())
                {
                    upperBound = std::min(upperBound, it->Height + limit);
                    lowerBound = std::max(lowerBound, it->Height - limit);
                }
            }

            if (upperBound != std::numeric_limits<int>::max())
            {
                int newH = std::clamp(v.Height, lowerBound, upperBound);
                if (newH != v.Height)
                {
                    v.Height = newH;
                    allSatisfied = false;

                    for (int i = 0; i < 4; ++i)
                    {
                        int nx = v.X + Dirs4[i][0];
                        int ny = v.Y + Dirs4[i][1];
                        VertexHeight checkVH;
                        checkVH.X = nx;
                        checkVH.Y = ny;
                        if (!checkVH.IsVertexInMap()) continue;
                        checkVH.GetVertexHeight(false, true);
						if (checkVH.Height == 0 && isSurroundedByNonmorphable(checkVH)) continue;
						if (!canCrossEdge(v.X, v.Y, nx, ny)) continue;
                        auto key = std::make_pair(nx, ny);
                        if (processed.count(key) || nextLayerSet.count(key))
                            continue;
                        nextLayerSet.insert(key);
                    }
                }
            }

            result.insert(v);
        }

        if (allSatisfied)
            break;

        curLayer.clear();
        for (const auto& key : nextLayerSet)
        {
            processed.insert(key);
            VertexHeight vh;
            vh.X = key.first;
            vh.Y = key.second;
            if (!vh.IsVertexInMap()) continue;
            vh.GetVertexHeight(false, true);
			if (vh.Height == 0 && isSurroundedByNonmorphable(vh)) continue;
            curLayer.push_back(vh);
        }
    }

	std::set<VertexHeight> expandedVertices = result;
	for (auto& v : result)
	{
		bool hasUp    = result.find({v.X, v.Y + 1}) != result.end();
		bool hasDown  = result.find({v.X, v.Y - 1}) != result.end();
		bool hasLeft  = result.find({v.X - 1, v.Y}) != result.end();
		bool hasRight = result.find({v.X + 1, v.Y}) != result.end();
		// The ring exists to complete the neighbourhood of the result vertices for
		// ApplyRamps, but it must not reach beyond the vertex map bound: anchors further
		// outside do not describe the terrain inside the map.
		if (!hasUp)
		{
			VertexHeight vh;
			vh.X = v.X;
			vh.Y = v.Y + 1;
			if (vh.IsVertexInMap())
			{
				vh.GetVertexHeight(false, true);
				expandedVertices.insert(vh);
			}
		}
		if (!hasDown)
		{
			VertexHeight vh;
			vh.X = v.X;
			vh.Y = v.Y - 1;
			if (vh.IsVertexInMap())
			{
				vh.GetVertexHeight(false, true);
				expandedVertices.insert(vh);
			}
		}
		if (!hasLeft)
		{
			VertexHeight vh;
			vh.X = v.X - 1;
			vh.Y = v.Y;
			if (vh.IsVertexInMap())
			{
				vh.GetVertexHeight(false, true);
				expandedVertices.insert(vh);
			}
		}
		if (!hasRight)
		{
			VertexHeight vh;
			vh.X = v.X + 1;
			vh.Y = v.Y;
			if (vh.IsVertexInMap())
			{
				vh.GetVertexHeight(false, true);
				expandedVertices.insert(vh);
			}
		}
	}

    // Vertices whose four touching cells are all non-morphable are dropped while the
    // smoothing front is built, but ApplyRamps only hands a vertex's cells over once its
    // radius 2 neighbourhood is complete. Those missing vertices made every vertex along a
    // wall fail that test, which is why the raise tool did nothing at the edge of
    // non-morphable terrain. Treat them as present and add one ring around them.
    std::set<VertexHeight> wallVertices;
    for (const auto& v : result)
    {
        for (int i = 0; i < 4; ++i)
        {
            VertexHeight vh;
            vh.X = v.X + Dirs4[i][0];
            vh.Y = v.Y + Dirs4[i][1];
            if (!vh.IsVertexInMap()) continue;
            vh.GetVertexHeight(false, true);
            if ((vh.Height == 0 && isSurroundedByNonmorphable(vh))
                || !canCrossEdge(v.X, v.Y, vh.X, vh.Y))
            {
                wallVertices.insert(vh);
            }
        }
    }

    for (const auto& v : wallVertices)
    {
        expandedVertices.insert(v);
        for (int i = 0; i < 4; ++i)
        {
            VertexHeight vh;
            vh.X = v.X + Dirs4[i][0];
            vh.Y = v.Y + Dirs4[i][1];
            if (!vh.IsVertexInMap()) continue;
            vh.GetVertexHeight(false, true);
            expandedVertices.insert(vh);
        }
    }

    return expandedVertices;
}

void CMapDataExt::RefreshAllWindows()
{
	CMeasurementToolbox::ClearStatus();
	if (CFinalSunDlg::Instance->MyViewFrame.pTileSetBrowserFrame
		&& !::IsWindowVisible(CFinalSunDlg::Instance->MyViewFrame.pTileSetBrowserFrame->GetSafeHwnd()))
	{
		CTileSetBrowserFrameExt::RefreshPending = true;
	}
	if (TagSort::Instance.IsVisible())
	{
		TagSort::Instance.LoadAllTriggers();
	}
	if (TeamSort::Instance.IsVisible())
	{
		TeamSort::Instance.LoadAllTriggers();
	}
	if (TaskforceSort::Instance.IsVisible())
	{
		TaskforceSort::Instance.LoadAllTriggers();
	}
	if (ScriptSort::Instance.IsVisible())
	{
		ScriptSort::Instance.LoadAllTriggers();
	}
	if (WaypointSort::Instance.IsVisible())
	{
		WaypointSort::Instance.LoadAllTriggers();
	}
	if (CNewINIEditor::GetHandle())
	{
		::SendMessage(CNewINIEditor::GetHandle(), 114514, 0, 0);
	}
	if (CNewHouse::GetHandle())
	{
		::SendMessage(CNewHouse::GetHandle(), 114514, 0, 0);
	}
	if (CNewTeamTypes::GetHandle())
	{
		::SendMessage(CNewTeamTypes::GetHandle(), 114514, 0, 0);
	}

	if (CNewTaskforce::GetHandle())
	{
		::SendMessage(CNewTaskforce::GetHandle(), 114514, 0, 0);
	}

	if (CNewScript::GetHandle())
	{
		::SendMessage(CNewScript::GetHandle(), 114514, 0, 0);
	}
	if (CMiscSettings::NewSpecialFlags.m_hWnd) {
		CMiscSettings::InitNewSpecialFlags();
	}
	if (CMiscSettings::NewBasic.m_hWnd) {
		CMiscSettings::InitNewBasic();
	}
	if (CMiscSettings::NewSinglePlayer.m_hWnd) {
		CMiscSettings::InitNewSinglePlayer();
	}

	bool noEditor = true;
	for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
	{
		if (CNewTrigger::Instance[i].GetHandle())
		{
			noEditor = false;
			::SendMessage(CNewTrigger::Instance[i].GetHandle(), 114514, 0, 0);
		}
	}
	if (CNewTag::GetHandle())
	{
		noEditor = false;
		::SendMessage(CNewTag::GetHandle(), 114514, 0, 0);
	}

	if (noEditor)
		CMapDataExt::UpdateTriggers();

	CBatchTrigger::NeedClear = true;
	if (CBatchTrigger::GetHandle())
	{
		::SendMessage(CBatchTrigger::GetHandle(), 114514, 0, 0);
	}

	if (CNewAITrigger::GetHandle())
		::SendMessage(CNewAITrigger::GetHandle(), 114514, 0, 0);

	if (CLuaConsole::GetHandle())
		::SendMessage(CLuaConsole::GetHandle(), 114514, 0, 0);

	if (CNewLocalVariables::GetHandle())
		::SendMessage(CNewLocalVariables::GetHandle(), 114514, 0, 0);

	if (IsWindowVisible(CCsfEditor::GetHandle()))
	{
		::SendMessage(CCsfEditor::GetHandle(), 114514, 0, 0);
	}
	if (CSearhReference::GetHandle())
	{
		CSearhReference::SetSearchID("");
		::SendMessage(CSearhReference::GetHandle(), WM_CLOSE, 0, 0);
	}
	if (CTriggerAnnotation::GetHandle())
	{
		CTriggerAnnotation::ID = "";
		::SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
	}
	if (MapObjectList::Instance.IsVisible())
	{	
		MapObjectList::Instance.Refresh();
	}
}


CellDataExt::CellDataExt()
{
	if (CLoadingExt::DamageFires.empty()) return;
	std::random_device rd;
	std::mt19937 gen(rd()); 
	std::uniform_int_distribution<int> dis(0, CLoadingExt::DamageFires.size() - 1); 
	for (int i = 0; i < 8; ++i)
	{
		DamagedFires[i] = dis(gen); 
	}
}

RemapColor CMapDataExt::GetHouseRemapColor(const char* house, const char* colorName)
{
	if (Colors.empty())
		LoadHouseColors();

	FString name;
	if (colorName)
	{
		name = colorName;
	}
	else if (house)
	{
		if (ExtConfigs::ForceNeutralSpecialColor && CMapData::Instance->IsMultiOnly()
			&& (strcmp(house, "Neutral") == 0 || strcmp(house, "Special") == 0))
		{
			name = "LightGrey";
		}
		else if (auto value = Variables::RulesMap.TryGetString(house, "Color"))
		{
			name = *value;
		}
	}

	auto found = Colors.find(name);
	return found != Colors.end() ? found->second : RemapColor{};
}

void CMapDataExt::LoadHouseColors()
{
	Colors.clear();
	const auto loadColors = [](const auto& ini)
	{
		if (auto section = ini->GetSection("Colors"))
		{
			for (auto& [key, value] : section->GetEntities())
			{
				HSVClass channels{};
				sscanf_s(value, "%hhu,%hhu,%hhu", &channels.H, &channels.S, &channels.V);
				Colors[key] = ExtConfigs::UseRGBHouseColor
					? RemapColor(RGB(channels.H, channels.S, channels.V))
					: RemapColor(channels);
			}
		}
	};
	loadColors(CINI::Rules);
	loadColors(CINI::FAData);
}

void CMapDataExt::InitializeAllHdmEdition(bool updateMinimap, bool reloadCellDataExt, bool reloadImages)
{
	Logger::Debug("CMapDataExt::InitializeAllHdmEdition() Called with parameter %d %d %d.\n", updateMinimap, reloadCellDataExt, reloadImages);
	
	if (updateMinimap && reloadCellDataExt && reloadImages)
		CTileSetBrowserFrameExt::TerrainDlgLoaded = false;

	CViewObjectsExt::Redraw_Initialize();
	CLoadingExt::g_cache[0].clear();
	CLoadingExt::g_cache[1].clear();
	CLoadingExt::g_cacheTime[0].clear();
	CLoadingExt::g_cacheTime[1].clear();
	CLoadingExt::g_lastCleanup = 0;
	
	CIsoView::CurrentCommand->Type = 0;
	CIsoView::CurrentCommand->Command = 0;
	FA2sp::g_VEH_Enabled = true;

	CIsoView::GetInstance()->CurrentCellObjectIndex = -1;
	CIsoView::GetInstance()->CurrentCellObjectType = -1;
	CIsoView::GetInstance()->Drag = FALSE;
	CIsoViewExt::InitAlphaTable();

	Variables::RulesMap.ClearMap();
	Variables::Rules.ClearMap();
	Variables::Rules_FAData.ClearMap();

	if (reloadImages)
	{
		// The map loader has already cleared object images before this initialization.
		const bool fixedVoxelLighting = Variables::RulesMap.GetBool("AudioVisual", "UseFixedVoxelLighting", false);
		const auto voxelLightSource = Variables::RulesMap.GetString("AudioVisual", "VoxelLightSource");
		float light[3];
		char trailing;
		const bool hasVoxelLightSource = sscanf_s(voxelLightSource, " %f , %f , %f %c",
			&light[0], &light[1], &light[2], &trailing, 1u) == 3
			&& std::isfinite(light[0]) && std::isfinite(light[1]) && std::isfinite(light[2]);
		CncImgSetPhobosVoxelLighting(fixedVoxelLighting, hasVoxelLightSource ? light : nullptr);
	}

	int ovrIdx = 0;
	CMapDataExt::OverlayTypeDatas.clear();
	const auto& overlays = Variables::RulesMap.ParseIndicies("OverlayTypes", true);
	LoadExtraBridgeSets(overlays);
	for (const auto& ol : overlays)
	{
		auto& item = CMapDataExt::OverlayTypeDatas.emplace_back();
		item.Rock = Variables::RulesMap.GetBool(ol, "IsARock");
		item.Wall = Variables::RulesMap.GetBool(ol, "Wall");
		item.Crate = Variables::RulesMap.GetBool(ol, "Crate");
		item.Veins = Variables::RulesMap.GetBool(ol, "IsVeins");
		item.Rubble = Variables::RulesMap.GetBool(ol, "IsRubble");
		item.Tiberium = Variables::RulesMap.GetBool(ol, "Tiberium");
		item.Crushable = Variables::RulesMap.GetBool(ol, "Crushable");
		item.Overrides = Variables::RulesMap.GetBool(ol, "Overrides");
		item.Road = Variables::RulesMap.GetString(ol, "Land", "") == "Road";
		item.CustomPaletteName = CINI::Art->GetString(ol, "Palette");
		item.TerrainRock = Variables::RulesMap.GetString(ol, "Land", "") == "Rock";
		auto name = Variables::RulesMap.GetString(ol, "Name", "");
		name.MakeLower();
		item.RailRoad = Variables::RulesMap.GetString(ol, "Land", "") == "Railroad" 
			|| name.Find("track") > -1 || name.Find("rail") > -1;
		std::vector<FString> colors;

		if (RIPARIUS_BEGIN <= ovrIdx && ovrIdx <= RIPARIUS_END && Variables::RulesMap.KeyExists("Riparius", "MinimapColor"))
		{
			colors = FString::SplitString(Variables::RulesMap.GetString("Riparius", "MinimapColor", "0,0,0"), 2);
		}
		else if (CRUENTUS_BEGIN <= ovrIdx && ovrIdx <= CRUENTUS_END && Variables::RulesMap.KeyExists("Cruentus", "MinimapColor"))
		{
			colors = FString::SplitString(Variables::RulesMap.GetString("Cruentus", "MinimapColor", "0,0,0"), 2);
		}
		else if (VINIFERA_BEGIN <= ovrIdx && ovrIdx <= VINIFERA_END && Variables::RulesMap.KeyExists("Vinifera", "MinimapColor"))
		{
			colors = FString::SplitString(Variables::RulesMap.GetString("Vinifera", "MinimapColor", "0,0,0"), 2);
		}
		else if (ABOREUS_BEGIN <= ovrIdx && ovrIdx <= ABOREUS_END && Variables::RulesMap.KeyExists("Aboreus", "MinimapColor"))
		{
			colors = FString::SplitString(Variables::RulesMap.GetString("Aboreus", "MinimapColor", "0,0,0"), 2);
		}
		else
		{
			colors = FString::SplitString(Variables::RulesMap.GetString(ol, "RadarColor", "0,0,0"), 2);
		}
		item.RadarColor.R = atoi(colors[0]);
		item.RadarColor.G = atoi(colors[1]);
		item.RadarColor.B = atoi(colors[2]);
		ovrIdx++;
	}

	CFinalSunDlgExt::CurrentLighting = 31000;
	CheckMenuRadioItem(*CFinalSunDlg::Instance->GetMenu(), 31000, 31003, 31000, MF_UNCHECKED);

	CViewObjectsExt::ConnectedTile_Initialize();

	CMapDataExt::Tile_to_lat.clear();
	CMapDataExt::Lat_releated_sets.clear();
	CMapDataExt::Same_Smooth_tile_lats.clear();

	std::vector<std::vector<FString>> lats = {
	{"SandTile", "ClearToSandLat"},
	{"GreenTile", "ClearToGreenLat"},
	{"RoughTile", "ClearToRoughLat"},
	{"PaveTile", "ClearToPaveLat"},
	{"BlueMoldTile", "ClearToBlueMoldLat"},
	{"CrystalTile", "ClearToCrystalLat"},
	{"SwampTile", "WaterToSwampLat"}
	};

	if (auto pLAT = CINI::FAData().GetSection("LATGroups"))
	{
		for (auto& pair : pLAT->GetEntities())
		{
			auto atoms = FString::SplitString(pair.second);
			if (atoms.size() >= 3)
			{
				std::vector<FString> group;
				if (CINIExt::CurrentDocument().GetString("Map", "Theater") != atoms[0])
					continue;
				group.push_back(atoms[1]);
				group.push_back(atoms[2]);
				if (atoms.size() >= 4)
					group.push_back(atoms[3]);
				if (atoms.size() >= 5)
					group.push_back(atoms[4]);
				lats.push_back(group);
			}
		}
	}

	for (int latidx = 0; latidx < lats.size(); ++latidx)
	{
		int iSmoothSet = CINI::FAData->GetInteger("LATSettings", lats[latidx][0], -1);
		int iLatSet = CINI::FAData->GetInteger("LATSettings", lats[latidx][1], -1);
		iSmoothSet = CINI::CurrentTheater->GetInteger("General", lats[latidx][0], iSmoothSet);
		iLatSet = CINI::CurrentTheater->GetInteger("General", lats[latidx][1], iLatSet);
		auto& lat = CMapDataExt::Tile_to_lat.emplace_back();
		lat.SmoothSet = iSmoothSet;
		lat.LatSet = iLatSet;
		lat.ClearSet = 0;

		if (lats[latidx].size() == 3)
		{
			auto noLatTiles = CINI::FAData->GetString("LATSettings", lats[latidx][2]);
			if (noLatTiles != "")
			{
				for (auto& noLatTile : STDHelpers::SplitString(noLatTiles))
				{
					int noLatTileIdx = atoi(noLatTile);
					if (noLatTileIdx < CMapDataExt::TileSet_starts.size() - 1)
						for (int slIdx = CMapDataExt::TileSet_starts[noLatTileIdx]; slIdx < CMapDataExt::TileSet_starts[noLatTileIdx + 1]; slIdx++)
							lat.IgnoredSets.push_back(slIdx);
				}
			}
		}
		if (lats[latidx].size() == 4)
		{
			int iClearSet = CINI::FAData->GetInteger("LATSettings", lats[latidx][3], -1);
			iClearSet = CINI::CurrentTheater->GetInteger("General", lats[latidx][3], iClearSet);
			lat.ClearSet = iClearSet;
		}
		CMapDataExt::Lat_releated_sets.insert(lat.ClearSet);
		CMapDataExt::Lat_releated_sets.insert(lat.LatSet);
		CMapDataExt::Lat_releated_sets.insert(lat.SmoothSet);
	}

	for (int i = 0; i < CMapDataExt::Tile_to_lat.size(); ++i)
	{
		const auto& info = CMapDataExt::Tile_to_lat[i];
		CMapDataExt::Same_Smooth_tile_lats[info.SmoothSet].push_back(i);
	}

	ppmfc::CString pInfoSection = TheaterInfo::GetInfoSection();
	TheaterInfo::CurrentBigWaters.clear();
	TheaterInfo::CurrentSmallWaters.clear();
	if (CINI::FAData->KeyExists(pInfoSection, "BigWaterIndices"))
	{
		auto buffer = CINI::FAData->GetString(pInfoSection, "BigWaterIndices");
		auto buffers = STDHelpers::SplitString(buffer);
		for (auto& str : buffers)
		{
			TheaterInfo::CurrentBigWaters.insert(atoi(str));
		}
	}
	if (CINI::FAData->KeyExists(pInfoSection, "SmallWaterIndices"))
	{
		auto buffer = CINI::FAData->GetString(pInfoSection, "SmallWaterIndices");
		auto buffers = STDHelpers::SplitString(buffer);
		for (auto& str : buffers)
		{
			TheaterInfo::CurrentSmallWaters.insert(atoi(str));
		}
	}
	if (TheaterInfo::CurrentBigWaters.empty())
	{
		int waterSet = CINI::CurrentTheater->GetInteger("General", "WaterSet", 21);
		for (int i = 0; i < 6; ++i)
		{
			TheaterInfo::CurrentBigWaters.insert(CMapDataExt::TileSet_starts[waterSet] + i);
		}
	}
	if (TheaterInfo::CurrentSmallWaters.empty())
	{
		int waterSet = CINI::CurrentTheater->GetInteger("General", "WaterSet", 21);
		for (int i = 8; i < 13; ++i)
		{
			TheaterInfo::CurrentSmallWaters.insert(CMapDataExt::TileSet_starts[waterSet] + i);
		}
	}

	CMapDataExt::GetExtension()->InitOreValue();

	CTerrainGenerator::RangeFirstCell.X = -1;
	CTerrainGenerator::RangeFirstCell.Y = -1;
	CTerrainGenerator::RangeSecondCell.X = -1;
	CTerrainGenerator::RangeSecondCell.Y = -1;
	CTerrainGenerator::UseMultiSelection = false;

	CIsoViewExt::IsPressingTube = false;
	CIsoViewExt::TubeNodes.clear();

	if (reloadImages)
	{
		BuildingDataExts.clear();

		BuildingDataExt tempBuildingData;
		tempBuildingData.Width = 1;
		tempBuildingData.Height = 1;
		tempBuildingData.BottomCoords = { {0,0} };
		CMapDataExt::BuildingDataExts[-1] = tempBuildingData;

		CMapDataExt::PowersUpBuildings.clear();
		CMapDataExt::PowersUpBuildingSet.clear();
		auto buildings = Variables::RulesMap.ParseIndicies("BuildingTypes", true);
		const auto Types = Variables::RulesMap.GetSection("BuildingTypes");
		for (auto& [_, building] : Types)
		{
			CMapDataExt::GetExtension()->ProcessBuildingType(building);

			auto parent = Variables::RulesMap.GetString(building, "PowersUpBuilding");
			if (!parent.IsEmpty())
			{
				CMapDataExt::PowersUpBuildings[parent].insert(building);
				CMapDataExt::PowersUpBuildingSet.insert(building);
			}
			auto parents = Variables::RulesMap.GetString(building, "PowersUp.Buildings");
			if (!parents.IsEmpty())
			{
				auto atoms = STDHelpers::SplitString(parents);
				for (auto& p : atoms)
				{
					CMapDataExt::PowersUpBuildings[p].insert(building);
					CMapDataExt::PowersUpBuildingSet.insert(building);
				}
			}
			if (CLoadingExt::IsBioReactor(building))
			{
				auto types = STDHelpers::SplitString(Variables::RulesMap.GetString(building, "InitialPayload.Types"));
				auto numbers = STDHelpers::SplitString(Variables::RulesMap.GetString(building, "InitialPayload.Nums"));

				int extraPower = Variables::RulesMap.GetInteger(building, "ExtraPower");
				int totalPower = 0;
				for (int i = 0; i < types.size(); ++i)
				{
					int num = i < numbers.size() ? atoi(numbers[i]) : 1;
					totalPower += num * extraPower;
				}
				CLoadingExt::BioReactors[building] = totalPower;
			}
		}

		const char* InsigniaVeteran = "FA2spInsigniaVeteran";
		const char* InsigniaElite = "FA2spInsigniaElite";
		const char* DefaultInsigniaFile = "pips.shp";
		const char* PaletteName = "palette.pal";
		CLoadingExt::LoadShp(InsigniaVeteran, "pips.shp", PaletteName, 14);
		CLoadingExt::LoadShp(InsigniaElite, "pips.shp", PaletteName, 15);
		CLoadingExt::DamageFires.clear();
		auto fires = STDHelpers::SplitString(Variables::RulesMap.GetString("General", "DamageFireTypes"));
		for (const auto& fire : fires)
		{
			CLoadingExt::LoadFires(fire);
		}
		TechnoAttachments.clear();
		int loopCount = Variables::RulesMap.ParseIndicies("AttachmentTypes").size();
		std::vector<FString> Type(loopCount);
		std::vector<FString> TechnoType(loopCount);
		std::vector<FString> FLH(loopCount);
		std::vector<FString> IsOnTurret(loopCount);
		std::vector<FString> RotationAdjust(loopCount);
		for (int i = 0; i < loopCount; ++i)
		{
			Type[i].Format("Attachment%d.Type", i);
			TechnoType[i].Format("Attachment%d.TechnoType", i);
			FLH[i].Format("Attachment%d.FLH", i);
			IsOnTurret[i].Format("Attachment%d.IsOnTurret", i);
			RotationAdjust[i].Format("Attachment%d.RotationAdjust", i);
		}
		auto GetFLH = [](int& F, int& L, int& H, const ppmfc::CString value)
		{
			int s_count = sscanf_s(value, "%d,%d,%d", &F, &L, &H);
			if (s_count == 0) F = L = H = 0;
			else if (s_count == 1) L = H = 0;
			else if (s_count == 2) H = 0;
		};
		auto GetTechnoAttachments = [&](const ppmfc::CString& ID)
		{
			for (int i = 0; i < loopCount; ++i)
			{
				if (Variables::RulesMap.KeyExists(ID, TechnoType[i]))
				{
					auto taType = Variables::RulesMap.GetString(ID, Type[i]);
					if (!Variables::RulesMap.GetBool(taType, "RespawnAtCreation", true))
						continue;

					auto& ret = TechnoAttachments[ID];
					auto& ta = ret.emplace_back();
					ta.ID = Variables::RulesMap.GetString(ID, TechnoType[i]);
					auto ySort = Variables::RulesMap.GetString(taType, "YSortPosition");
					if (ySort == "underparent")
						ta.YSortPosition = TechnoAttachment::YSortPosition::Bottom;
					else if (ySort == "overparent")
						ta.YSortPosition = TechnoAttachment::YSortPosition::Top;
					else
						ta.YSortPosition = TechnoAttachment::YSortPosition::Default;

					GetFLH(ta.F, ta.L, ta.H, Variables::RulesMap.GetString(ID, FLH[i], "0,0,0"));

					if (Variables::RulesMap.GetBool(ID, IsOnTurret[i]))
					{
						ta.IsOnTurret = true;
						FString ArtID = CLoadingExt::GetArtID(ID);
						int F, L, H;
						GetFLH(F, L, H, CINI::Art->GetString(ArtID, "TurretOffset", "0,0,0"));
						ta.F += F;
						ta.L += L;
						ta.H += H;
						ta.DeltaX = Variables::RulesMap.GetInteger(ID, "TurretAnimX");
						ta.DeltaY = Variables::RulesMap.GetInteger(ID, "TurretAnimY");
					}

					ta.RotationAdjust = Variables::RulesMap.GetInteger(ID, RotationAdjust[i]);
				}
			}

			auto aeTypes = STDHelpers::SplitString(Variables::RulesMap.GetString(ID, "AttachEffectTypes"));
			for (auto& ae : aeTypes)
			{
				if (!Variables::RulesMap.TryGetString(ae, "Stand.Type"))
					continue;

				auto& ret = TechnoAttachments[ID];
				auto& ta = ret.emplace_back();
				ta.ID = Variables::RulesMap.GetString(ae, "Stand.Type");
				ta.YSortPosition = Variables::RulesMap.GetInteger(ae, "Stand.ZOffset") < 0 ? 
					TechnoAttachment::YSortPosition::Bottom: TechnoAttachment::YSortPosition::Top;
				GetFLH(ta.F, ta.L, ta.H, Variables::RulesMap.GetString(ae, "Stand.Offset", "0,0,0"));

				if (Variables::RulesMap.GetBool(ae, "Stand.IsOnTurret"))
				{
					ta.IsOnTurret = true;
					FString ArtID = CLoadingExt::GetArtID(ID);
					int F, L, H;
					GetFLH(F, L, H, CINI::Art->GetString(ArtID, "TurretOffset", "0,0,0"));
					ta.F += F;
					ta.L += L;
					ta.H += H;
					ta.DeltaX = Variables::RulesMap.GetInteger(ID, "TurretAnimX");
					ta.DeltaY = Variables::RulesMap.GetInteger(ID, "TurretAnimY");
				}
				ta.RotationAdjust = Variables::RulesMap.GetInteger(ae, "Stand.Direction") * 16;
			}

			auto extraUnits = STDHelpers::SplitString(Variables::RulesMap.GetString(ID, "ExtraUnit.Definations"));
			for (auto& ex : extraUnits)
			{
				if (!Variables::RulesMap.TryGetString(ex, "ExtraUnit.Type"))
					continue;

				if (auto binds = Variables::RulesMap.TryGetString(ex, "ExtraUnit.BindType"))
				{
					auto units = STDHelpers::SplitString(*binds);
					bool valid = false;
					for (auto& unit : units)
					{
						unit.Trim();
						if (unit == ID)
							valid = true;
					}
					if (!valid)
						continue;
				}

				auto& ret = TechnoAttachments[ID];
				auto& ta = ret.emplace_back();
				ta.ID = Variables::RulesMap.GetString(ex, "ExtraUnit.Type");

				auto getLayer = [](const ppmfc::CString& value)
				{
					if (value == "air")
						return 1;
					if (value == "top")
						return 2;
					return 0;
				};
				int mainLayer = getLayer(Variables::RulesMap.GetString(ID, "Render.ForceLayer"));
				int exLayer = getLayer(Variables::RulesMap.GetString(ex, "Render.ForceLayer"));

				if (exLayer >= mainLayer)
					ta.YSortPosition = TechnoAttachment::YSortPosition::Top;
				else
					ta.YSortPosition = TechnoAttachment::YSortPosition::Bottom;
				GetFLH(ta.F, ta.L, ta.H, Variables::RulesMap.GetString(ex, "ExtraUnit.Position", "0,0,0"));
				if (Variables::RulesMap.GetBool(ex, "ExtraUnit.BindTurret"))
				{
					ta.IsOnTurret = true;
					FString ArtID = CLoadingExt::GetArtID(ID);
					int F, L, H;
					GetFLH(F, L, H, CINI::Art->GetString(ArtID, "TurretOffset", "0,0,0"));
					ta.F += F;
					ta.L += L;
					ta.H += H;
					ta.DeltaX = Variables::RulesMap.GetInteger(ID, "TurretAnimX");
					ta.DeltaY = Variables::RulesMap.GetInteger(ID, "TurretAnimY");
				}
				ta.RotationAdjust = Variables::RulesMap.GetInteger(ex, "ExtraUnit.FacingAngleAdjust") * 256 / 360;
			}

			auto virtualUnits = STDHelpers::SplitString(Variables::RulesMap.GetString(ID, "VirtualUnits"));
			for (auto& vr : virtualUnits)
			{
				if (!Variables::RulesMap.TryGetString(vr, "Techno"))
					continue;

				auto& ret = TechnoAttachments[ID];
				auto& ta = ret.emplace_back();
				ta.ID = Variables::RulesMap.GetString(vr, "Techno");
				if (Variables::RulesMap.GetBool(vr, "DisplayUpon", true))
					ta.YSortPosition = TechnoAttachment::YSortPosition::Top;
				else
					ta.YSortPosition = TechnoAttachment::YSortPosition::Bottom;
				GetFLH(ta.F, ta.L, ta.H, Variables::RulesMap.GetString(vr, "FLH", "0,0,0"));
				if (Variables::RulesMap.GetBool(vr, "OnTurret"))
				{
					ta.IsOnTurret = true;
					FString ArtID = CLoadingExt::GetArtID(ID);
					int F, L, H;
					GetFLH(F, L, H, CINI::Art->GetString(ArtID, "TurretOffset", "0,0,0"));
					ta.F += F;
					ta.L += L;
					ta.H += H;
					ta.DeltaX = Variables::RulesMap.GetInteger(ID, "TurretAnimX");
					ta.DeltaY = Variables::RulesMap.GetInteger(ID, "TurretAnimY");
				}
				ta.RotationAdjust = Variables::RulesMap.GetInteger(vr, "Rotation");
			}
		};

		for (auto& [_, ID] : Variables::RulesMap.GetSection("InfantryTypes"))
			GetTechnoAttachments(ID);
		for (auto& [_, ID] : Variables::RulesMap.GetSection("VehicleTypes"))
			GetTechnoAttachments(ID);
		for (auto& [_, ID] : Variables::RulesMap.GetSection("BuildingTypes"))
			GetTechnoAttachments(ID);
		for (auto& [_, ID] : Variables::RulesMap.GetSection("AircraftTypes"))
			GetTechnoAttachments(ID);
	}

	if (reloadCellDataExt)
	{
		// Re-allocate instead of resize: opening / creating / resizing a map is a rare operation,
		// and keeping the capacity of the biggest map that was ever opened wastes hundreds of MB.
		CMapDataExt::CellDataExts = std::vector<CellDataExt>(CMapData::Instance->CellDataCount);
		// The map pack stores the base tile and subcell. Drop variants that
		// the editor assigns while loading the terrain around a bridge pier.
		for (int i = 0; i < CMapData::Instance->CellDataCount; ++i) {
			auto& cell = CMapData::Instance->CellDatas[i];
			if (cell.Flag.AltIndex && IsBridgeTerrainTile(cell.TileIndex))
				cell.Flag.AltIndex = 0;
		}
		// Cold data is keyed by the CellDataExts index, so it must not survive a re-allocation.
		CMapDataExt::ClearColds();
		UndoRedoDatas.clear();
		UndoRedoDataIndex = -1;
	}

	for (auto& [_, ID] : Variables::RulesMap.GetSection("InfantryTypes"))
	{
		auto ArtID = CLoadingExt::GetArtID(ID);
		auto ImageID = CLoadingExt::GetExtension()->GetInfantryFileID(ID);

		auto sequenceName = CINI::Art->GetString(ImageID, "Sequence");
		bool deployable = Variables::RulesMap.GetBool(ID, "Deployer") && CINI::Art->KeyExists(sequenceName, "Deployed");
		bool waterable = Variables::RulesMap.GetString(ID, "MovementZone") == "AmphibiousDestroyer"
			&& CINI::Art->KeyExists(sequenceName, "Swim");
		if (ExtConfigs::InGameDisplay_Water && waterable)
		{
			CLoadingExt::SwimableInfantries.insert(ID);
		}
	}
	CNewTrigger::ActionParamAffectedParams.clear();
	CNewTrigger::EventParamAffectedParams.clear();
	if (auto pSection = CINI::FAData->GetSection("ParamAffectedParams"))
	{
		for (const auto& [_, value] : pSection->GetEntities())
		{
			auto atoms = FString::SplitString(value, 5);
			auto& list = atoms[0] == "Event" ? CNewTrigger::EventParamAffectedParams : CNewTrigger::ActionParamAffectedParams;
			auto& target = list.emplace_back();
			target.Index = atoi(atoms[1]);
			target.SourceParam = atoi(atoms[2]);
			target.AffectedParam = atoi(atoms[3]);
			for (int i = 4; i < atoms.size() - 1; i = i + 2)
			{
				target.ParamMap[atoms[i]] = atoms[i + 1];
			}
		}
	}
	UpdateAnnotation();
	UpdateGeometricAnnotation();
	CIsoViewExt::LiveDistanceRuler.clear();

	CustomWaypointColors.clear();
	CustomCelltagColors.clear();
	if (auto pColors = CINIExt::CurrentDocument->GetSection("FA2spColors"))
	{
		if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				ppmfc::CString colorkey = "Wp";
				colorkey += key;
				if (CINIExt::CurrentDocument->KeyExists("FA2spColors", colorkey))
				{
					auto color = CINIExt::CurrentDocument->GetColor(pColors, colorkey, ExtConfigs::DisplayColor_Waypoint);
					CMapDataExt::CustomWaypointColors[key] = color;
				}
			}
		}
		if (auto pSection = CINIExt::CurrentDocument->GetSection("CellTags"))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				ppmfc::CString colorkey = "Tag";
				colorkey += value;
				if (CINIExt::CurrentDocument->KeyExists("FA2spColors", colorkey))
				{
					auto color = CINIExt::CurrentDocument->GetColor(pColors, colorkey, ExtConfigs::DisplayColor_Celltag);
					CMapDataExt::CustomCelltagColors[value] = color;
				}
			}
		}
	}
	CLoadingExt::DrawTurretShadow = Variables::RulesMap.GetBool("AudioVisual", "DrawTurretShadow");
	// ArtImageSwap only available in rulesmd.ini
	ExtConfigs::ArtImageSwap = Variables::Rules.GetBool("General", "ArtImageSwap");

	if (reloadImages && ExtConfigs::UseDefaultUnitImage)
	{
		TempValueHolder facingTmp(ExtConfigs::ExtFacings, true);
		CINI::Art->WriteString("FA2DEFAULT_UNIT", "Voxel", "yes");
		CINI::Rules->WriteString("FA2DEFAULT_UNIT", "Turret", "yes");
		CINI::Art->WriteString("FA2DEFAULT_AIRCRAFT", "Voxel", "yes");
		Renderer::GetOrCreateVehicle("FA2DEFAULT_UNIT");
		Renderer::GetOrCreateAircraft("FA2DEFAULT_AIRCRAFT");
		Renderer::GetOrCreateInfantry("FA2DEFAULT_INFANTRY");
	}

	LoadHouseColors();

	SmudgeSizes.clear();
	for (auto& [_, value] : Variables::RulesMap.GetSection("SmudgeTypes"))
	{
		int Width = Variables::RulesMap.GetInteger(value, "Width", 1);
		int Height = Variables::RulesMap.GetInteger(value, "Height", 1);
		SmudgeSizes[value] = { Width , Height };
	}

	GridObjectViewer::Instance.UpdateControls();

	UpdateExtraLighting();

	CIsoViewExt::GetInstance()->Drag = FALSE;
	CIsoViewExt::GetInstance()->CurrentCellObjectIndex = -1;
	CIsoViewExt::GetInstance()->CurrentCellObjectType = -1;

	WAETriggerColors.clear();
	const char* WAESections[3] =
		{
			"EditorTriggerInfo",
			"EditorScriptInfo",
			"EditorTeamTypeInfo",
		};
	for (int i = 0; i < 3; ++i)
	{
		if (auto pSection = CINIExt::CurrentDocument->GetSection(WAESections[i]))
		{
			for (auto& [key, value] : pSection->GetEntities())
			{
				auto it = colorMap.find(value);
				if (it != colorMap.end())
				{
					WAETriggerColors[key] = it->second;
				}
			}
		}
	} 
}

VertexHeight VertexHeight::GetCoordVertexHeight(const MapCoord& coord, VertexType type, bool IgnoreMorphable, bool considerRamp)
{
	VertexHeight ret;
	switch (type)
	{
	case VertexType_Top:
		ret.X = coord.X;
		ret.Y = coord.Y;
		break;
	case VertexType_Right:
		ret.X = coord.X;
		ret.Y = coord.Y + 1;
		break;
	case VertexType_Bottom:
		ret.X = coord.X + 1;
		ret.Y = coord.Y + 1;
		break;
	case VertexType_Left:
		ret.X = coord.X + 1;
		ret.Y = coord.Y;
		break;
	default:
		ret.X = 0;
		ret.Y = 0;
		break;
	}
	
	// The four cells of this vertex are (ret.X-1, ret.Y-1), (ret.X-1, ret.Y), (ret.X, ret.Y),
	// (ret.X, ret.Y-1). Cells outside the map are not part of the terrain surface: they can
	// neither be the reference cell nor contribute their height or their ramp offset.
	const MapCoord cellCoords[4] = { {ret.X - 1, ret.Y - 1}, {ret.X - 1, ret.Y}, {ret.X, ret.Y}, {ret.X, ret.Y - 1} };
	auto isCellInMap = [&cellCoords](int i)
	{
		return CMapData::Instance->IsCoordInMap(cellCoords[i].X, cellCoords[i].Y);
	};

	bool basicCellInMap = CMapData::Instance->IsCoordInMap(coord.X, coord.Y);
	auto basicCell = basicCellInMap ? CMapDataExt::TryGetCellAt(coord.X, coord.Y) : nullptr;
	char basicHeight = basicCell ? basicCell->Height : 0;
	auto cells = ret.GetVertexCells();
	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return 0;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return 0;
		if (IgnoreMorphable) return 1;
		int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
		return CMapDataExt::TileData[groundClick].Morphable ? 1 : 0;
	};
	
	int basicCellIndex = -1;
	int oppositeCellIndex = -1;
	int basicNeighbourNonmorphableCount = 0;
	for (int i = 0; i < 4; ++i)
	{
		if (!isCellInMap(i)) continue;
		auto cell = cells.at(i);
		if (cell == basicCell && cell != &CMapDataExt::ExtTempCellData)
		{
			basicCellIndex = i;
			oppositeCellIndex = (i + 2) % 4;
		}
	}
	if (basicCellIndex != -1)
	{
		for (int i = 0; i < 4; ++i)
		{
			if (i == basicCellIndex || i == oppositeCellIndex)
				continue;
			if (!isCellInMap(i)) continue;
			auto cell = cells.at(i);
			if (!isMorphable(cell))
				basicNeighbourNonmorphableCount++;
		}
	}

	ret.Height = 0;
	for (int i = 0; i < 4; ++i)
	{
		if (!isCellInMap(i)) continue;
		auto cell = cells.at(i);
		int h = cell->Height;
		if (considerRamp)
		{
			const auto& tileData = CMapDataExt::TileData[CMapDataExt::GetSafeTileIndex(cell->TileIndex)];
			if (tileData.TileBlockCount > cell->TileSubIndex)
			{
				auto type = int(tileData.TileBlockDatas[cell->TileSubIndex].RampType) - 1;
				if (type >= 0 && type < RampTypes.size())
				{
					auto rampType = RampTypes.at(type);
					switch (VertexType(i))
					{	
					case VertexType_Top:
						h += rampType.bottom;
						break;
					case VertexType_Right:
						h += rampType.left;
						break;
					case VertexType_Bottom:
						h += rampType.top;
						break;
					case VertexType_Left:
						h += rampType.right;
						break;	
					default:
						break;
					}
				}
			}
		}

		if (!isMorphable(cell))
		{
			if (abs(h - basicHeight) > 2)
				h = basicHeight;
		}
		if (i == oppositeCellIndex && basicNeighbourNonmorphableCount == 2)
			h = basicHeight;
		ret.Height = std::max(ret.Height, h); 
		ret.Height = std::min(ret.Height, 14);
	}

	return ret;
}

void VertexHeight::GetVertexHeight(bool IgnoreMorphable, bool considerRamp)
{
	Height = 0;
	auto cells = GetVertexCells();
	// The four cells of this vertex are (X-1, Y-1), (X-1, Y), (X, Y), (X, Y-1). Cells
	// outside the map are not part of the terrain surface and must not contribute their
	// height or their ramp offset, otherwise the invisible terrain beyond the map edge
	// leaks into every vertex on the boundary.
	const MapCoord cellCoords[4] = { {X - 1, Y - 1}, {X - 1, Y}, {X, Y}, {X, Y - 1} };
	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return 0;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return 0;
		if (IgnoreMorphable) return 1;
		int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
		return CMapDataExt::TileData[groundClick].Morphable ? 1 : 0;
	};
	
	for (int i = 0; i < 4; ++i)
	{
		if (!CMapData::Instance->IsCoordInMap(cellCoords[i].X, cellCoords[i].Y))
			continue;
		auto cell = cells.at(i);
		int h = cell->Height;
		if (considerRamp)
		{
			const auto& tileData = CMapDataExt::TileData[CMapDataExt::GetSafeTileIndex(cell->TileIndex)];
			if (tileData.TileBlockCount > cell->TileSubIndex)
			{
				auto type = int(tileData.TileBlockDatas[cell->TileSubIndex].RampType) - 1;
				if (type >= 0 && type < RampTypes.size())
				{
					auto rampType = RampTypes.at(type);
					switch (VertexType(i))
					{	
					case VertexType_Top:
						h += rampType.bottom;
						break;
					case VertexType_Right:
						h += rampType.left;
						break;
					case VertexType_Bottom:
						h += rampType.top;
						break;
					case VertexType_Left:
						h += rampType.right;
						break;	
					default:
						break;
					}
				}
			}
		}

		if (!isMorphable(cell))
		{
			h = 0;
		}
		Height = std::max(Height, h); 
		Height = std::min(Height, 14);
	}
}

std::array<CellData*, 4> VertexHeight::GetVertexCells()
{
	std::array<CellData*, 4> ret;
	ret.at(0) = CMapDataExt::TryGetCellAt(X - 1, Y - 1);
	ret.at(1) = CMapDataExt::TryGetCellAt(X - 1, Y);
	ret.at(2) = CMapDataExt::TryGetCellAt(X, Y);
	ret.at(3) = CMapDataExt::TryGetCellAt(X, Y - 1);
	return ret;
}

bool VertexHeight::IsVertexInMap() const
{
	return X > 0 && Y > 0 &&
	X + Y > CMapData::Instance->Size.Width &&
	X + Y <= CMapData::Instance->Size.Width + 2 * CMapData::Instance->Size.Height + 2 &&
	(Y < CMapData::Instance->Size.Width || X > Y - CMapData::Instance->Size.Width - 1) &&
	(X < CMapData::Instance->Size.Width || X < Y + CMapData::Instance->Size.Width + 1);
}

bool VertexHeight::IsVertexInFullMap() const
{
	return X >= 0 && Y >= 0 &&
		X < CMapData::Instance->MapWidthPlusHeight + 1 &&
		Y < CMapData::Instance->MapWidthPlusHeight + 1;
}

std::array<int, 4> VertexHeight::GetRelativeHeights(const std::array<VertexHeight, 4>& vertexHeights)
{
	std::array<int,4> ret;
	int min = GetBasicHeight(vertexHeights);
	for (int i = 0; i < 4; ++i)
	{
		ret.at(i) = vertexHeights.at(i).Height - min; 
	}
	return ret;
}

int VertexHeight::GetBasicHeight(const std::array<VertexHeight, 4>& vertexHeights)
{
	int min = vertexHeights.at(0).Height;
	for (int i = 1; i < 4; ++i)
	{
		min = std::min(min, vertexHeights.at(i).Height);
	}
	return min;
}

int VertexHeight::GetRampType(const std::array<VertexHeight, 4>& vertexHeights, bool strict)
{
	std::array<int,4> relativeHeights = GetRelativeHeights(vertexHeights);
	if (relativeHeights.at(0) == relativeHeights.at(1) 
		&& relativeHeights.at(1) == relativeHeights.at(2) 
		&& relativeHeights.at(2) == relativeHeights.at(3))
	{
		return -1;
	}
	// Collect all matching ramp types and randomly return one
	std::vector<int> matches;
	for (int i = 0; i < RampTypes.size(); ++i)
	{
		const auto& type = RampTypes.at(i);
		if (type.top == relativeHeights.at(0) 
			&& type.right == relativeHeights.at(1) 
			&& type.bottom == relativeHeights.at(2) 
			&& type.left == relativeHeights.at(3))
		{
			matches.push_back(i);
		}
	}
	if (!matches.empty())
	{
		static std::mt19937 gen(std::random_device{}());
		std::uniform_int_distribution<std::size_t> dist(0, matches.size() - 1);
		return matches[dist(gen)];
	}
	if (strict)
	{
		return -2;
	}
	
	// Find the most similar ramp type by minimum L1 distance
	int bestMatch = -2;
	int bestDistance = std::numeric_limits<int>::max();

	for (int i = 0; i < RampTypes.size(); ++i)
	{
		const auto& type = RampTypes.at(i);
		int distance = 0;
		distance += std::abs(static_cast<int>(type.top) - static_cast<int>(relativeHeights.at(0)));
		distance += std::abs(static_cast<int>(type.right) - static_cast<int>(relativeHeights.at(1)));
		distance += std::abs(static_cast<int>(type.bottom) - static_cast<int>(relativeHeights.at(2)));
		distance += std::abs(static_cast<int>(type.left) - static_cast<int>(relativeHeights.at(3)));

		if (distance < bestDistance)
		{
			bestDistance = distance;
			bestMatch = i;
		}
	}

	return bestMatch;
}

std::set<MapCoord> VertexHeight::GetCellsFromVertices(const std::set<VertexHeight>& points) {
    std::set<MapCoord> cells;
    for (const auto& p : points) {
        cells.insert({p.X, p.Y}); 
        cells.insert({p.X - 1, p.Y});
        cells.insert({p.X, p.Y - 1}); 
        cells.insert({p.X - 1, p.Y - 1}); 
    }
    return cells;
}

std::set<VertexHeight> VertexHeight::GetVerticesFromCells(const std::set<MapCoord>& coords)
{
    std::set<VertexHeight> vertices;
    for (const auto& c : coords) {
        vertices.insert({c.X, c.Y}); 
        vertices.insert({c.X + 1, c.Y});
        vertices.insert({c.X, c.Y + 1}); 
        vertices.insert({c.X + 1, c.Y + 1}); 
    }
    return vertices;
}

void VertexHeight::ApplyRamps(const std::set<VertexHeight>& vertexHeights,
	 std::set<MapCoord>* restrictedCoords, bool ignoreBoundary, bool IgnoreMorphable)
{	
	const std::set<VertexHeight>* points;
	std::set<VertexHeight> inners;
	if (ignoreBoundary)
	{
		points = &inners;
		for (auto& v : vertexHeights)
		{
			bool hasUp    = vertexHeights.find({v.X, v.Y + 1}) != vertexHeights.end();
			bool hasDown  = vertexHeights.find({v.X, v.Y - 1}) != vertexHeights.end();
			bool hasLeft  = vertexHeights.find({v.X - 1, v.Y}) != vertexHeights.end();
			bool hasRight = vertexHeights.find({v.X + 1, v.Y}) != vertexHeights.end();
			bool hasUp2    = vertexHeights.find({v.X, v.Y + 2}) != vertexHeights.end();
			bool hasDown2  = vertexHeights.find({v.X, v.Y - 2}) != vertexHeights.end();
			bool hasLeft2  = vertexHeights.find({v.X - 2, v.Y}) != vertexHeights.end();
			bool hasRight2 = vertexHeights.find({v.X + 2, v.Y}) != vertexHeights.end();
			bool hasUp3    = vertexHeights.find({v.X + 1, v.Y + 1}) != vertexHeights.end();
			bool hasDown3  = vertexHeights.find({v.X + 1, v.Y - 1}) != vertexHeights.end();
			bool hasLeft3  = vertexHeights.find({v.X - 1, v.Y + 1}) != vertexHeights.end();
			bool hasRight3 = vertexHeights.find({v.X - 1, v.Y - 1}) != vertexHeights.end();
			if (hasUp && hasDown && hasLeft && hasRight && 
				hasUp2 && hasDown2 && hasLeft2 && hasRight2 && 
				hasUp3 && hasDown3 && hasLeft3 && hasRight3) {
				inners.insert(v);
			}
		}
	}
	else
	{
		points = &vertexHeights;
	}
	auto coords = GetCellsFromVertices(*points);
	// An anchor whose four cells are all outside the map cannot describe the surface of an
	// in-map cell; such an anchor is not used, the cell's own height is the fallback.
	auto isAnchorInMap = [](const VertexHeight& vh)
	{
		return CMapData::Instance->IsCoordInMap(vh.X - 1, vh.Y - 1)
			|| CMapData::Instance->IsCoordInMap(vh.X - 1, vh.Y)
			|| CMapData::Instance->IsCoordInMap(vh.X, vh.Y - 1)
			|| CMapData::Instance->IsCoordInMap(vh.X, vh.Y);
	};
	for (const auto& coord : coords)
	{
		if (restrictedCoords && !restrictedCoords->contains(coord))
			continue;
		// The map edge is the end of the terrain: never write cells outside the map,
		// otherwise a stroke creates invisible terrain (and anchors) beyond the edge
		// which come back as slopes on the next stroke.
		if (!CMapData::Instance->IsCoordInMap(coord.X, coord.Y))
			continue;
		auto cell = CMapDataExt::TryGetCellAt(coord.X, coord.Y);
		
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			continue;
		int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
		std::array<VertexHeight, 4> cellVertexHeights;
		for (int i = 0; i < 4; ++i)
		{
			VertexHeight ret;
			switch (VertexType(i))
			{
			case VertexType_Top:
				ret.X = coord.X;
				ret.Y = coord.Y;
				break;
			case VertexType_Right:
				ret.X = coord.X;
				ret.Y = coord.Y + 1;
				break;
			case VertexType_Bottom:
				ret.X = coord.X + 1;
				ret.Y = coord.Y + 1;
				break;
			case VertexType_Left:
				ret.X = coord.X + 1;
				ret.Y = coord.Y;
				break;
			default:
				ret.X = 0;
				ret.Y = 0;
				break;
			}

			auto itr = vertexHeights.find(ret);
			if (itr != vertexHeights.end() && isAnchorInMap(*itr))
			{				
				cellVertexHeights.at(i) = *itr;
			}
			else
			{
				cellVertexHeights.at(i) = VertexHeight{ ret.X, ret.Y, cell->Height };
			}
		}
		ApplyRampToCell(coord, cellVertexHeights, IgnoreMorphable);
	}
}

void VertexHeight::ApplyRampToCell(const MapCoord& coord, const std::array<VertexHeight, 4>& cellVertexHeights, bool IgnoreMorphable)
{
	auto cell = CMapDataExt::TryGetCellAt(coord.X, coord.Y);

	if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
		return;
	int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
	int type = VertexHeight::GetRampType(cellVertexHeights);
	int basicHeight = VertexHeight::GetBasicHeight(cellVertexHeights);
	auto isMorphable = [IgnoreMorphable](CellData* cell)
	{
		if (!cell) return 0;
		if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
			return 0;
		if (IgnoreMorphable) return 1;
		int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
		return CMapDataExt::TileData[groundClick].Morphable ? 1 : 0;
	};
	if (isMorphable(cell))
	{
		int tileIndex = CMapDataExt::GetRampIndex(groundClick, type);
		if (type >= 0 || CMapDataExt::TileData[groundClick].TileBlockDatas[cell->TileSubIndex].RampType != 0)
		{
			cell->TileIndex = tileIndex;
			cell->TileSubIndex = 0;
			cell->Flag.AltIndex = STDHelpers::RandomSelectInt(0, CMapDataExt::TileData[tileIndex].AltTypeCount + 1);
			cell->Height = basicHeight;
		}
		else {			
			cell->Height = basicHeight;
		}
	}
}
