#include "Body.h"
#include "../../Miscs/Hooks.INI.h"

#include <Helpers/Macro.h>
#include <CINI.h>
#include "../../Helpers/CINIOrderTracker.h"

#include "../../FA2sp.h"
#include "../../Helpers/TheaterHelpers.h"
#include "../../Helpers/STDHelpers.h"

#include <Miscs/Miscs.h>
#include "../CIsoView/Body.h"
#include "../CFinalSunDlg/Body.h"
#include "../../Miscs/MultiSelection.h"
#include "../CTileSetBrowserFrame/TabPages/TriggerSort.h"
#include "../CTileSetBrowserFrame/TabPages/TeamSort.h"
#include "../CTileSetBrowserFrame/TabPages/WaypointSort.h"
#include "../CTileSetBrowserFrame/TabPages/TaskForceSort.h"
#include "../CTileSetBrowserFrame/TabPages/ScriptSort.h"
#include "../../Miscs/Palettes.h"
#include "../../Miscs/Hooks.PreviewFix.h"
#include "../CLoading/Body.h"
#include "../../ExtraWindow/CLuaConsole/CLuaConsole.h"

DEFINE_HOOK(4C3E20, CMapData_CalculateMoneyCount, 7)
{
    auto pExt = CMapDataExt::GetExtension();

    int nCount = 0;

    for (int i = 0; i < pExt->CellDataCount; ++i)
        nCount += pExt->GetOreValue(pExt->CellDataExts[i].NewOverlay, pExt->CellDatas[i].OverlayData);

    R->EAX(nCount);

    return 0x4C4460;
}

DEFINE_HOOK(4A1DB0, CMapData_AddTiberium, 6)
{
    auto pExt = CMapDataExt::GetExtension();

    GET_STACK(unsigned char, nOverlay, 0x4);
    GET_STACK(unsigned char, nOverlayData, 0x8);
    
    pExt->MoneyCount += pExt->GetOreValue(nOverlay, nOverlayData);

    return 0x4A238E;
}

DEFINE_HOOK(4A17C0, CMapData_DeleteTiberium, 6)
{
    auto pExt = CMapDataExt::GetExtension();

    GET_STACK(unsigned char, nOverlay, 0x4);
    GET_STACK(unsigned char, nOverlayData, 0x8);

    pExt->MoneyCount -= pExt->GetOreValue(nOverlay, nOverlayData);

    return 0x4A1D9E;
}

DEFINE_HOOK(4BB04A, CMapData_AddTube_IgnoreUselessNegativeOne, 7)
{
    GET(CTubeData*, pTubeData, ESI);
    REF_STACK(ppmfc::CString, lpBuffer, STACK_OFFS(0x134, 0x124));

    for (int i = 0; i < 100; ++i)
    {
        if (pTubeData->Directions[i] == -1)
        {
            lpBuffer += ",-1";
            break;
        }

        lpBuffer += ',';
        lpBuffer += pTubeData->Directions[i] + '0';
    }

    return 0x4BB083;
}

DEFINE_HOOK(49DFB4, CMapData_LoadMap_InvalidTheater, 6)
{
    GET(const char*, lpTheaterName, EDI);

    for (const auto& lpStr : TheaterHelpers::GetEnabledTheaterNames()) 
    {
        if (_strcmpi(lpStr, lpTheaterName) == 0)
            return 0;
    }

    return 0x49EDD9;
}

#define DEFINE_THEATER_NAME_FIX(addr, name, reg) \
DEFINE_HOOK(addr, CMapData_LoadMap_SupportLowerCaseTheaterName_##name, 5) \
{R->EAX(_strcmpi(R->reg<const char*>(), #name)); return (0x##addr + 0xE);}

DEFINE_THEATER_NAME_FIX(49DFB4, TEMPERATE, EDI);
DEFINE_THEATER_NAME_FIX(49E1D9, SNOW, EDI);
DEFINE_THEATER_NAME_FIX(49E3FF, URBAN, EDI);
DEFINE_THEATER_NAME_FIX(49E631, NEWURBAN, EDI);
DEFINE_THEATER_NAME_FIX(49E863, LUNAR, EDI);
DEFINE_THEATER_NAME_FIX(49EAA4, DESERT, ESI);

#undef DEFINE_THEATER_NAME_FIX

namespace
{
    // FA2 passes cell slots to interactive queries. The native script engine,
    // map format detector, and waypoint enumerators pass dense INI ordinals
    // through the same ABI. These are return addresses in FinalAlert2YR.dat.
    int HostSlot(MapObjects::Kind kind, int index, DWORD caller)
    {
        switch (caller)
        {
        case 0x4C8D35: case 0x4C91F1: case 0x4C9567: // IsYRMap
        case 0x51463A: case 0x5146E1: case 0x5147DB: // script deletes
        case 0x5148D5: case 0x5149CF:
        case 0x514A99: case 0x514B99: case 0x51636A: // script reads
        case 0x42D76E: case 0x42D77A:               // remove first waypoint twice
        case 0x42713A: case 0x42809B: case 0x45C072:
        case 0x4766BF: // MoveToWP gets the selected ordinal from the waypoint dialog
        case 0x4CF3EB: case 0x4D1907: case 0x4D8F88:
        case 0x510268: case 0x514178: case 0x4D1664:
            return MapObjects::Objects(kind).SlotAt(index);
        default:
            return index;
        }
    }
}

DEFINE_HOOK(4A4A40, CMapData_UpdateFieldStructureData, 6)
{
	MapObjects::UpdateFields(MapObjects::Kind::Building, R->Stack<BOOL>(4) != FALSE);
	return 0x4A583F;
}


DEFINE_HOOK(4C3C20, CMapData_GetStructureRenderData, 6)
{
    GET_STACK(int, ID, 0x4);
    GET_STACK(CBuildingRenderData*, pRet, 0x8);

    if (ID >= 0 && ID < CMapDataExt::BuildingRenderDatasFix.size())
    {
        const auto& data = CMapDataExt::BuildingRenderDatasFix[ID];
        *reinterpret_cast<unsigned int*>(&pRet->HouseColor) = data.HouseColor.ToRGB();
        pRet->ID = data.ID.c_str();
        pRet->Strength = static_cast<unsigned char>(data.Strength);
        pRet->X = data.X;
        pRet->Y = data.Y;
        pRet->Facing = data.Facing;
        pRet->PowerUpCount = data.PowerUpCount;
        pRet->PowerUp1 = data.PowerUp1.c_str();
        pRet->PowerUp2 = data.PowerUp2.c_str();
        pRet->PowerUp3 = data.PowerUp3.c_str();

        CMapDataExt::CurrentRenderBuildingStrength = data.Strength;
    }

    return 0x4C3CCC;
}


DEFINE_HOOK(4A2AB0, CMapData_UpdateInfantry, 7)
{
    MapObjects::UpdateFields(MapObjects::Kind::Infantry, R->Stack<BOOL>(4) != FALSE);
    return 0x4A39B9;
}

DEFINE_HOOK(4A7B60, CMapData_DeleteInfantry, 5)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Infantry);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4A7CAA;
}

DEFINE_HOOK(4AC210, CMapData_AddInfantry, 7)
{
	GET_STACK(CInfantryData*, lpInfantry, 0x4);
	GET_STACK(LPCTSTR, lpType, 0x8);
	GET_STACK(LPCTSTR, lpHouse, 0xC);
	GET_STACK(DWORD, dwPos, 0x10);
	GET_STACK(int, suggestedIndex, 0x14);

	auto Map = &CMapData::Instance();
	if (Map->MapWidthPlusHeight <= 0) return 0x4ACA49;
	CInfantryData infantry;

	if (lpInfantry != NULL)
	{
		infantry = *lpInfantry;
		dwPos = atoi(infantry.X) + atoi(infantry.Y) * Map->MapWidthPlusHeight;

		// MW Bugfix: not checking if infantry.SubCell does already exist caused crashes with user scripts!
		const auto occupant = CMapDataExt::GetInfantryAt(dwPos, atoi(infantry.SubCell));
        if (occupant >= 0 && occupant != MapObjects::MovingInfantrySlot)
			infantry.SubCell = "-1";
	}
	else
	{
		infantry.House = lpHouse;
		infantry.TypeID = lpType;
		infantry.X.Format("%d", dwPos % Map->MapWidthPlusHeight);
		infantry.Y.Format("%d", dwPos / Map->MapWidthPlusHeight);
		infantry.SubCell = "-1";
		infantry.Status = ExtConfigs::DefaultInfantryProperty.Status;
		infantry.Tag = ExtConfigs::DefaultInfantryProperty.Tag;
		infantry.Facing = ExtConfigs::DefaultInfantryProperty.Facing;
		infantry.VeterancyPercentage = ExtConfigs::DefaultInfantryProperty.VeterancyPercentage;
		infantry.Group = ExtConfigs::DefaultInfantryProperty.Group;
		infantry.IsAboveGround = ExtConfigs::DefaultInfantryProperty.IsAboveGround;
		infantry.AutoNORecruitType = ExtConfigs::DefaultInfantryProperty.AutoNORecruitType;
		infantry.AutoYESRecruitType = ExtConfigs::DefaultInfantryProperty.AutoYESRecruitType;
		infantry.Health = ExtConfigs::DefaultInfantryProperty.Health;
	}
	if (!(CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 7)
		&& !CIsoView::GetInstance()->Drag
		&& CIsoView::CurrentCommand->Command != 21)
	{
		if (CViewObjectsExt::PlacingRandomInfantry < 0 && CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 1)
			infantry.Facing.Format("%d", CIsoViewExt::AutoPropertyBrushFacing[2]);
		if (CIsoViewExt::AutoPropertyBrush[2])
			CViewObjectsExt::ApplyPropertyBrush_Infantry(infantry);
	}

	if (dwPos >= static_cast<DWORD>(Map->CellDataCount)) return 0x4ACA49;
	if (infantry.SubCell == "-1")
	{
		int subpos = -1;
		int i;

		if (Map->GetInfantryCountAt(dwPos) == 0)
		{
			if (ExtConfigs::InfantrySubCell_GameDefault)
				subpos = 4;
			else
				subpos = 0;
		}

		else
		{
			int oldInf = Map->GetInfantryAt_pos(dwPos, 0);
			if (oldInf > -1)
			{
				CInfantryData inf;
				Map->GetInfantryData(oldInf, inf);
				if (inf.SubCell == "0")
					for (i = 1; i < 3; i++)
					{
						if (Map->GetInfantryAt_pos(dwPos, i) == -1)
						{
							char c[50];
							_itoa(i, c, 10);
							inf.SubCell = c;
							MapObjects::Edit(MapObjects::Kind::Infantry, oldInf, inf);
							break;
						}
					}
			}

			for (i = 0; i < 3; i++)
			{
				if (Map->GetInfantryAt_pos(dwPos, i) == -1)
				{
					subpos = i + 1;
					if (ExtConfigs::InfantrySubCell_GameDefault && i == 0)
						subpos = 4;
					break;
				}
			}
		}

		if (subpos < 0) return 0x4ACA49;
		char c[50];
		_itoa(subpos, c, 10);

		infantry.SubCell = c;
	}

	infantry.Flag = 0;

	if (ExtConfigs::InfantrySubCell_OccupationBits)
	{
		auto cell = Map->TryGetCellAt(atoi(infantry.X), atoi(infantry.Y));
		if (const auto* terrain = cell ? MapObjects::Objects(MapObjects::Kind::Terrain).At(cell->Terrain) : nullptr)
		{
			std::vector<int> availableSubcells;
			std::vector<int> availableAndEmptySubcells;
			const auto& name = terrain->TypeID;
			ppmfc::CString key = "TemperateOccupationBits";
			auto theaterIg = CINIExt::CurrentDocument->GetString("Map", "Theater");
			if (theaterIg == "SNOW")
				key = "SnowOccupationBits";

			int bits = (Variables::RulesMap.GetInteger(name, key, 7) % 8 + 8) % 8;
			switch (bits)
			{
			case 0:
				availableSubcells.push_back(2);
				availableSubcells.push_back(3);
				availableSubcells.push_back(4);
				break;
			case 1:
				availableSubcells.push_back(3);
				availableSubcells.push_back(4);
				break;
			case 2:
				availableSubcells.push_back(2);
				availableSubcells.push_back(4);
				break;
			case 3:
				availableSubcells.push_back(4);
				break;
			case 4:
				availableSubcells.push_back(2);
				availableSubcells.push_back(3);
				break;
			case 5:
				availableSubcells.push_back(3);
				break;
			case 6:
				availableSubcells.push_back(2);
				break;
			case 7:
				break;
			default:
				break;
			}

			if (availableSubcells.empty())
				return 0x4ACA49;

			for (int subcell : availableSubcells)
			{
				bool available = true;
				for (int i = 0; i < 3; i++)
				{
					int pos = CMapData::Instance->CellDatas[dwPos].Infantry[i];
					if (pos > -1 && pos != MapObjects::MovingInfantrySlot)
					{
						CInfantryData inf;
						Map->GetInfantryData(pos, inf);
						if (atoi(inf.SubCell) == subcell)
							available = false;
					}
				}
				if (available)
					availableAndEmptySubcells.push_back(subcell);
			}

			if (availableAndEmptySubcells.empty())
				return 0x4ACA49;

			int decidedSC = availableAndEmptySubcells[0];
			for (auto subcell : availableAndEmptySubcells)
			{
				if (atoi(infantry.SubCell) == subcell)
				{
					decidedSC = subcell;
					break;
				}
			}

			infantry.SubCell.Format("%d", decidedSC);
		}
	}

	if (MapObjects::InfantrySlot(atoi(infantry.SubCell)) >= 0)
    {
        if (MapObjects::MovingInfantrySlot >= 0)
            MapObjects::Edit(MapObjects::Kind::Infantry, MapObjects::MovingInfantrySlot, infantry);
        else
            MapObjects::Objects(MapObjects::Kind::Infantry).Add(MapObjects::FromHost(infantry), {}, suggestedIndex);
    }
    return 0x4ACA49;
}

DEFINE_HOOK(4ACB60, CMapData_Update_AddBuilding, 7)
{
	GET_STACK(CBuildingData*, lpStructure, 0x4);
	GET_STACK(LPCTSTR, lpType, 0x8);
	GET_STACK(LPCTSTR, lpHouse, 0xC);
	GET_STACK(DWORD, dwPos, 0x10);
	REF_STACK(ppmfc::CString, suggested, 0x14);
    FString suggestedID(suggested);
    std::destroy_at(&suggested);
    auto Map = &CMapData::Instance();
    if (Map->MapWidthPlusHeight <= 0) return 0x4AD921;
    auto& buildings = MapObjects::Objects(MapObjects::Kind::Building);

    bool skipOverlapping = false;
	bool overlappingWarning = false;
	int X = dwPos % Map->MapWidthPlusHeight;
	int Y = dwPos / Map->MapWidthPlusHeight;

	CBuildingData structure;
	if (lpStructure != NULL)
	{
		structure = *lpStructure;
		skipOverlapping = true;	
		X = atoi(structure.X);
		Y = atoi(structure.Y);
	}
	else
	{
		char cx[10], cy[10];
		_itoa(X, cx, 10);
		_itoa(Y, cy, 10);

		auto defaultFacing = Variables::RulesMap.TryGetString(lpType, "FA2DefaultFacing");
		structure.Health = ExtConfigs::DefaultBuildingProperty.Health;
		structure.Facing = defaultFacing ? *defaultFacing : ExtConfigs::DefaultBuildingProperty.Facing;
		structure.Tag = ExtConfigs::DefaultBuildingProperty.Tag;
		structure.AISellable = ExtConfigs::DefaultBuildingProperty.AISellable;
		structure.AIRebuildable = ExtConfigs::DefaultBuildingProperty.AIRebuildable;
		structure.PoweredOn = ExtConfigs::DefaultBuildingProperty.PoweredOn;
		structure.Upgrades = ExtConfigs::DefaultBuildingProperty.Upgrades;
		structure.SpotLight = ExtConfigs::DefaultBuildingProperty.SpotLight;
		structure.Upgrade1 = ExtConfigs::DefaultBuildingProperty.Upgrade1;
		structure.Upgrade2 = ExtConfigs::DefaultBuildingProperty.Upgrade2;
		structure.Upgrade3 = ExtConfigs::DefaultBuildingProperty.Upgrade3;
		structure.AIRepairable = ExtConfigs::DefaultBuildingProperty.AIRepairable;
		structure.Nominal = ExtConfigs::DefaultBuildingProperty.Nominal;
		structure.House = lpHouse;
		structure.TypeID = lpType;
		structure.X = cx;
		structure.Y = cy;
	}

	if (ExtConfigs::PlaceStructureUpgrades) 
	{
		int upgradeCount = 0;
		if (structure.Upgrade1 != "None")
			upgradeCount++;
		if (structure.Upgrade2 != "None")
			upgradeCount++;
		if (structure.Upgrade3 != "None")
			upgradeCount++;
		structure.Upgrades = STDHelpers::IntToString(upgradeCount);
	}
	if (ExtConfigs::PlaceStructureUpgradeStrength)
	{
		int upgradeCount = 0;
		if (structure.Upgrade1 != "None")
			upgradeCount++;
		if (structure.Upgrade2 != "None")
			upgradeCount++;
		if (structure.Upgrade3 != "None")
			upgradeCount++;
		if (upgradeCount > 0)
		{
			structure.Health = "256";
		}
	}

	if (!(CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 7)
		&& !CIsoView::GetInstance()->Drag
		&& CIsoView::CurrentCommand->Command != 21)
	{
		if (CViewObjectsExt::PlacingRandomStructure < 0 && CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 2)
			structure.Facing.Format("%d", CIsoViewExt::AutoPropertyBrushFacing[1]);
		if (CIsoViewExt::AutoPropertyBrush[1])
			CViewObjectsExt::ApplyPropertyBrush_Building(structure);
	}

	if (ExtConfigs::PlaceStructurePlaceUpgrade)
	{
		bool isPowerUp = CMapDataExt::PowersUpBuildingSet.find(structure.TypeID) != CMapDataExt::PowersUpBuildingSet.end();
		if (isPowerUp)
		{
			bool placePowerUp = false;
			int targetSlot = -1;
			int max = 0;
			if (CMapData::Instance->IsCoordInMap(X, Y))
			{
				auto cell = CMapData::Instance->GetCellAt(X, Y);
				if (cell->Structure > -1)
				{
					const auto occupied = cell->Structure;
					if (buildings.At(occupied))
					{
						auto& objRender = CMapDataExt::BuildingRenderDatasFix[occupied];
						auto itr = CMapDataExt::PowersUpBuildings.find(objRender.ID);
						if (itr != CMapDataExt::PowersUpBuildings.end())
						{
							if (itr->second.find(structure.TypeID) != itr->second.end())
							{
								placePowerUp = true;
								targetSlot = occupied;
								max = Variables::RulesMap.GetInteger(objRender.ID, "Upgrades", 0);
							}
						}
					}
				}
			}
			if (placePowerUp)
			{
				
				if (!CMapDataExt::PlaceStructure_Preview)
				{
					const auto* target = buildings.At(targetSlot);
                    if (!target) return 0x4AD921;
                    MapObjects::Data edit = *target;
                    const int level = std::clamp(edit.Upgrades, 0, std::clamp(max - 1, 0, 2));
                    edit.Upgrades = level + 1;
                    (level == 0 ? edit.Upgrade1 : level == 1 ? edit.Upgrade2 : edit.Upgrade3) = structure.TypeID;
                    buildings.Edit(target->Id, edit);
                    return 0x4AD921;
                }
                auto& renderData = CMapDataExt::BuildingRenderDatasFix[targetSlot];
				CMapDataExt::PlaceStructure_OldData[targetSlot] = renderData;
				if (renderData.PowerUpCount == max)
					renderData.PowerUpCount--;
				if (renderData.PowerUpCount == 0)
				{
					renderData.PowerUpCount++;
					renderData.PowerUp1 = structure.TypeID;
				}
				else if (renderData.PowerUpCount == 1)
				{
					renderData.PowerUpCount++;
					renderData.PowerUp2 = structure.TypeID;
				}
				else if (renderData.PowerUpCount == 2)
				{
					renderData.PowerUpCount++;
					renderData.PowerUp3 = structure.TypeID;
				}
				return 0x4AD921;
			}
		}
	}
	if (!CopyPaste::OnLButtonDownPasted && !CMapDataExt::SkipBuildingOverlappingCheck)
	{
		// check overlap
		auto& ignoreList = CINI::FAData->GetSection("StructureOverlappingCheckIgnores")->GetEntities();
		bool skipCheck = false;
		for (const auto& pair : ignoreList)
		{
			if (pair.second == structure.TypeID)
			{
				skipCheck = true;
				break;
			}
		}

		if (!skipCheck && ExtConfigs::PlaceStructureOverlappingCheck)
		{
			bool overlapping = false;
			const int Index = CMapDataExt::GetBuildingTypeIndex(structure.TypeID);
			const auto& DataExt = CMapDataExt::BuildingDataExts[Index];

			if (!DataExt.IsCustomFoundation())
			{
				for (int dx = 0; dx < DataExt.Height; ++dx)
				{
					for (int dy = 0; dy < DataExt.Width; ++dy)
					{
						if (CMapData::Instance->IsCoordInMap(X + dx, Y + dy))
						{
							auto cell = CMapData::Instance->GetCellAt(X + dx, Y + dy);
							if (cell->Structure > -1)
							{
								bool skipCheck = false;
								const auto occupied = cell->Structure;
								if (buildings.At(occupied))
								{
									auto& objRender = CMapDataExt::BuildingRenderDatasFix[occupied];
									for (const auto& pair : ignoreList)
									{
										if (pair.second == objRender.ID)
										{
											skipCheck = true;
											break;
										}
									}
									if (!skipCheck)
										overlapping = true;
								}
							}
						}
					}
				}
			}
			else
			{
				for (const auto& block : *DataExt.Foundations)
				{
					if (CMapData::Instance->IsCoordInMap(X + block.Y, Y + block.X))
					{
						auto cell = CMapData::Instance->GetCellAt(X + block.Y, Y + block.X);
						if (cell->Structure > -1)
						{
							bool skipCheck = false;
							const auto occupied = cell->Structure;
							if (buildings.At(occupied))
							{
								auto& objRender = CMapDataExt::BuildingRenderDatasFix[occupied];
								for (const auto& pair : ignoreList)
								{
									if (pair.second == objRender.ID)
									{
										skipCheck = true;
										break;
									}
								}
								if (!skipCheck)
									overlapping = true;
							}
						}
					}
				}
			}
	
			if (overlapping)
			{
				if (!skipOverlapping)
					return 0x4AD921;
				else
				{
					overlappingWarning = true;
				}
			}
		}

		if (overlappingWarning)
		{
			FString pMessage2;
			FString pMessage = Translations::TranslateOrDefault("PlaceStructureOverlapMessage",
				"The current operating structure %s overlaps with other structures.\nDelete or undo is strongly recommended!");
			pMessage2.Format(pMessage, structure.TypeID);

			MessageBox(CFinalSunDlg::Instance->m_hWnd, pMessage2, Translations::TranslateOrDefault("PlaceStructureOverlapTitle",
				"Structure Overlap"), MB_OK | MB_ICONEXCLAMATION);
		}
	}
		
	if (suggestedID.empty() || !STDHelpers::IsNumber(suggestedID) || buildings.Find(suggestedID))
        suggestedID.clear();
    buildings.Add(MapObjects::FromHost(structure), suggestedID);
    return 0x4AD921;
}

DEFINE_HOOK(4A8FB0, CMapData_DeleteStructure, 7)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Building);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4A98AC;
}

DEFINE_HOOK(4B4978, CMapData_UpdateMapFieldData_TileIndexSafeGuard, 5)
{
	GET(UINT, iTileIndex, EAX);

	if (iTileIndex >= CMapDataExt::TileDataCount)
		R->EAX(0);

	return 0x4B4981;
}

DEFINE_HOOK(4B4996, CMapData_UpdateMapFieldData_NoRndForBridge, 6)
{
	GET(DWORD, dwID6, EAX);

	int dwID = dwID6 >> 6;
	if (CMapDataExt::IsBridgeTerrainTile(dwID))
		return 0x4B4B7E;

	return 0x4B499C;
}

DEFINE_HOOK(49ED34, CMapData_LoadMap_InitializeMapDataExt, 5)
{
	Logger::Debug("CMapData::LoadMap(): About to call InitializeAllHdmEdition()\n");
	CMapDataExt::InitializeAllHdmEdition();
	CViewObjectsExt::SetBrowserLoad(true);
	CMapDataExt::IsNewMap = false;
	return 0;
}

DEFINE_HOOK(4B9E38, CMapData_CreateMap_InitializeMapDataExt, 5)
{
	CMapDataExt::IsUTF8File = false;
	Logger::Debug("CMapData::CreateMap(): About to call InitializeAllHdmEdition()\n");
	CMapDataExt::InitializeAllHdmEdition();
	CViewObjectsExt::SetBrowserLoad(true);
	CINIOrderTracker::Clear(&CINIExt::CurrentDocument);
	CMapDataExt::MapInlineComments.clear();
	CMapDataExt::MapFrontlineComments.clear();
	CMapDataExt::MapInsectionComments.clear();
	CMapDataExt::MapFrontsectionComments.clear();
	CMapDataExt::IsNewMap = true;

	return 0;
}

DEFINE_HOOK(4B9CB5, CMapData_CreateMap_ClearOverlay, 5)
{
	auto pThis = CMapDataExt::GetExtension();

	CMapDataExt::X_PLUS_Y_LIMIT = CMapDataExt::GetXPlusYLimit(pThis->MapWidthPlusHeight);

	MapPreviewFix::UpdateBuffer(pThis->Size.Width, pThis->Size.Height);

	CMapDataExt::NewOverlay = std::vector<WORD>(CMapDataExt::X_PLUS_Y_LIMIT * CMapDataExt::X_PLUS_Y_LIMIT, 0xFFFF);
	CMapDataExt::NewOverlayData = std::vector<BYTE>(CMapDataExt::X_PLUS_Y_LIMIT * CMapDataExt::X_PLUS_Y_LIMIT, 0);

	std::fill(CMapDataExt::NewOverlay.begin(), CMapDataExt::NewOverlay.end(), 0xFFFF);
	CMapDataExt::NewINIFormat = 4;
	return 0;
}

DEFINE_HOOK(4B8AD2, CMapData_CreateMap_FixLocalSize, 5)
{
	GET_BASE(char*, lpBuffer, -0x38);
	GET_BASE(int, dwWidth, 0x8);
	GET_BASE(int, dwHeight, 0xC);

	const int localWidth = std::max(dwWidth - 6, 1);
	const int localHeight = std::max(dwHeight - 11, 1);

	FString localSize;
	localSize.Format("%d,%d,%d,%d", 3, 5, localWidth, localHeight);

	memcpy(lpBuffer, localSize.c_str(), std::min(localSize.GetLength(), 40));
	lpBuffer[std::min(localSize.GetLength(), 40)] = '\0';

	return 0;
}

DEFINE_HOOK(4A6040, CMapData_UpdateUnit, 6)
{
    MapObjects::UpdateFields(MapObjects::Kind::Unit, R->Stack<BOOL>(4) != FALSE);
    return 0x4A67CD;
}

DEFINE_HOOK(4A87A0, CMapData_DeleteUnit, 7)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Unit);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4A8F9F;
}

DEFINE_HOOK(4A4270, CMapData_UpdateAircraft, 6)
{
    MapObjects::UpdateFields(MapObjects::Kind::Aircraft, R->Stack<BOOL>(4) != FALSE);
    return 0x4A4A09;
}

DEFINE_HOOK(4A98B0, CMapData_DeleteAircraft, 7)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Aircraft);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4AA0AF;
}

DEFINE_HOOK(4A67D0, CMapData_UpdateWaypoint, 6)
{
    MapObjects::UpdateFields(MapObjects::Kind::Waypoint, R->Stack<BOOL>(4) != FALSE);
    return 0x4A6FA3;
}

DEFINE_HOOK(4A7CB0, CMapData_DeleteWaypoint, 7)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Waypoint);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4A847F;
}

DEFINE_HOOK(4A7930, CMapData_UpdateCellTag, 6)
{
    MapObjects::UpdateFields(MapObjects::Kind::CellTag, R->Stack<BOOL>(4) != FALSE);
    return 0x4A7B26;
}

DEFINE_HOOK(4A8490, CMapData_DeleteCellTag, 7)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::CellTag);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4A8791;
}

DEFINE_HOOK(4A5850, CMapData_UpdateTerrain, 7)
{
    MapObjects::UpdateFields(MapObjects::Kind::Terrain, R->Stack<BOOL>(4) != FALSE);
    return 0x4A5D16;
}

DEFINE_HOOK(4AA0C0, CMapData_DeleteTerrain, 6)
{
    auto& pool = MapObjects::Objects(MapObjects::Kind::Terrain);
    pool.Remove(HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0)));
    return 0x4AA12D;
}

DEFINE_HOOK(4AEC30, CMapData_GetInfantry, 6)
{
    const int slot = HostSlot(MapObjects::Kind::Infantry, R->Stack<int>(4), R->Stack<DWORD>(0));
    if (auto* output = R->Stack<CInfantryData*>(8))
        MapObjects::Read(MapObjects::Kind::Infantry, slot, *output);
    return 0x4AED30;
}

DEFINE_HOOK(4B1760, CMapData_GetTerrainRecord, 5)
{
    const auto& pool = MapObjects::Objects(MapObjects::Kind::Terrain);
    const int slot = HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0));
    if (auto* output = R->Stack<CTerrainData*>(8))
    {
        const auto* obj = pool.At(slot);
        output->Flag = !obj;
        if (obj)
        {
            output->TypeID = obj->TypeID.c_str();
            output->Y = obj->X;
            output->X = obj->Y;
        }
    }
    return 0x4B179B;
}

DEFINE_HOOK(4CAE20, CMapData_GetInfantryString, 6)
{
    if (R->Stack<DWORD>(0) == 0x51636A)
    {
        const auto& pool = MapObjects::Objects(MapObjects::Kind::Infantry);
        const int slot = HostSlot(pool.Type(), R->Stack<int>(4), R->Stack<DWORD>(0));
        if (auto* output = R->Stack<ppmfc::CString*>(8))
            *output = pool.Value(slot).c_str();
        R->EAX(slot >= 0 ? 1 : 0);
        return 0x4CB281;
    }
    return 0;
}

DEFINE_HOOK(4AED40, CMapData_GetUnit, 7)
{
    GET_STACK(int, slot, 4);
    GET_STACK(CUnitData*, output, 8);
    if (output) MapObjects::Read(MapObjects::Kind::Unit, HostSlot(MapObjects::Kind::Unit, slot, R->Stack<DWORD>(0)), *output);
    return 0x4AF42C;
}

DEFINE_HOOK(4AF430, CMapData_GetAircraft, 7)
{
    GET_STACK(int, slot, 4);
    GET_STACK(CAircraftData*, output, 8);
    if (output) MapObjects::Read(MapObjects::Kind::Aircraft, HostSlot(MapObjects::Kind::Aircraft, slot, R->Stack<DWORD>(0)), *output);
    return 0x4AFA8D;
}

DEFINE_HOOK(4AADB0, CMapData_GetBuilding, 7)
{
    GET_STACK(int, slot, 4);
    GET_STACK(CBuildingData*, output, 8);
    if (output) MapObjects::Read(MapObjects::Kind::Building, HostSlot(MapObjects::Kind::Building, slot, R->Stack<DWORD>(0)), *output);
    return 0x4AB5B7;
}

namespace
{
    // Short-form queries used by the host's minimap and status bar.
    struct BasicFields
    {
        ppmfc::CString House, Type, Health, Y, X;
    };

    void ReadBasic(MapObjects::Kind kind, int slot, BasicFields* out)
    {
        const auto* obj = MapObjects::Objects(kind).At(slot);
        if (!out || !obj) return;
        out->House = obj->House.c_str();
        out->Type = obj->TypeID.c_str();
        out->Health.Format("%d", obj->Health);
        out->Y.Format("%d", obj->Y);
        out->X.Format("%d", obj->X);
    }

    void ReadLabel(MapObjects::Kind kind, int slot, ppmfc::CString* label, int* pos)
    {
        const auto* obj = MapObjects::Objects(kind).At(slot);
        if (label) *label = obj ? (kind == MapObjects::Kind::Waypoint ? obj->Key : obj->Tag).c_str() : "";
        if (pos)
        {
            // MoveToWP indexes CellDatas with this result without bounds checks.
            const auto& map = CMapData::Instance();
            const int span = map.MapWidthPlusHeight;
            const bool valid = obj && obj->X >= 0 && obj->Y >= 0 && obj->X < span && obj->Y < span;
            const int index = valid ? obj->X + obj->Y * span : 0;
            *pos = index < map.CellDataCount ? index : 0;
        }
    }
}

DEFINE_HOOK(4B22F0, CMapData_UnitCount, 7)
{
    // The native script immediately fetches the key/value from the INI tree.
    const auto caller = R->Stack<DWORD>(0);
    if (caller >= 0x514770 && caller <= 0x516615) MapObjects::Flush(MapObjects::Kind::Unit);
    R->EAX(MapObjects::Objects(MapObjects::Kind::Unit).Size());
    return 0x4B23E2;
}

DEFINE_HOOK(4B23F0, CMapData_BuildingCount, 7)
{
    // The native script immediately fetches the key/value from the INI tree.
    const auto caller = R->Stack<DWORD>(0);
    if (caller >= 0x514770 && caller <= 0x516615) MapObjects::Flush(MapObjects::Kind::Building);
    R->EAX(MapObjects::Objects(MapObjects::Kind::Building).Size());
    return 0x4B24E2;
}

DEFINE_HOOK(4B24F0, CMapData_AircraftCount, 7)
{
    // The native script immediately fetches the key/value from the INI tree.
    const auto caller = R->Stack<DWORD>(0);
    if (caller >= 0x514770 && caller <= 0x516615) MapObjects::Flush(MapObjects::Kind::Aircraft);
    R->EAX(MapObjects::Objects(MapObjects::Kind::Aircraft).Size());
    return 0x4B25E2;
}

DEFINE_HOOK(4B22C0, CMapData_InfantryCount, 6)
{
    R->EAX(MapObjects::Objects(MapObjects::Kind::Infantry).Size());
    return 0x4B22E8;
}

DEFINE_HOOK(4B25F0, CMapData_TerrainCount, 6)
{
    R->EAX(MapObjects::Objects(MapObjects::Kind::Terrain).Size());
    return 0x4B2608;
}

DEFINE_HOOK(4B34B0, CMapData_CellTagCount, 7)
{
    R->EAX(MapObjects::Objects(MapObjects::Kind::CellTag).Size());
    return 0x4B35A2;
}

DEFINE_HOOK(4B35B0, CMapData_WaypointCount, 7)
{
    R->EAX(MapObjects::Objects(MapObjects::Kind::Waypoint).Size());
    return 0x4B36A2;
}

DEFINE_HOOK(4B2070, CMapData_GetBasicUnit, 7)
{
    ReadBasic(MapObjects::Kind::Unit, R->Stack<int>(4), R->Stack<BasicFields*>(8));
    return 0x4B22B8;
}

DEFINE_HOOK(4B1E20, CMapData_GetBasicAircraft, 7)
{
    ReadBasic(MapObjects::Kind::Aircraft, R->Stack<int>(4), R->Stack<BasicFields*>(8));
    return 0x4B2068;
}

DEFINE_HOOK(4AB5C0, CMapData_GetBasicBuilding, 7)
{
    ReadBasic(MapObjects::Kind::Building, R->Stack<int>(4), R->Stack<BasicFields*>(8));
    return 0x4AB81D;
}

DEFINE_HOOK(4B1BD0, CMapData_GetWaypoint, 7)
{
    GET_STACK(int*, pos, 0xC);
    const int slot = HostSlot(MapObjects::Kind::Waypoint, R->Stack<int>(4), R->Stack<DWORD>(0));
    ReadLabel(MapObjects::Kind::Waypoint, slot, R->Stack<ppmfc::CString*>(8), pos);
    R->EAX(pos);
    return 0x4B1E17;
}

DEFINE_HOOK(4AFD70, CMapData_GetCellTag, 7)
{
    GET_STACK(int*, pos, 0xC);
    const int slot = HostSlot(MapObjects::Kind::CellTag, R->Stack<int>(4), R->Stack<DWORD>(0));
    ReadLabel(MapObjects::Kind::CellTag, slot, R->Stack<ppmfc::CString*>(8), pos);
    R->EAX(pos);
    return 0x4B005A;
}

DEFINE_HOOK(4AAA70, CMapData_SetWaypoint, 7)
{
    REF_STACK(ppmfc::CString, key, 4);
    GET_STACK(int, pos, 8);
    auto& map = CMapData::Instance();
    if (map.MapWidthPlusHeight > 0 && pos >= 0 && pos < map.CellDataCount)
        MapObjects::SetWaypoint(key, map.GetXFromCoordIndex(pos), map.GetYFromCoordIndex(pos));
    std::destroy_at(&key);
    return 0x4AAD9F;
}

DEFINE_HOOK(4B17A0, CMapData_SetTerrain, 7)
{
    GET_STACK(const char*, type, 4);
    GET_STACK(int, pos, 8);
    GET_STACK(int, suggested, 12);
    auto& map = CMapData::Instance();
    if (!type || pos < 0 || pos >= map.CellDataCount || map.MapWidthPlusHeight <= 0 ||
        map.TerrainTypes.find(type) == map.TerrainTypes.end())
        return 0x4B1B43;
    MapObjects::Data data;
    data.X = map.GetXFromCoordIndex(pos);
    data.Y = map.GetYFromCoordIndex(pos);
    if (!CIsoViewExt::CheckPackedCell(data.X, data.Y)) return 0x4B1B43;
    data.TypeID = type;
    MapObjects::Objects(MapObjects::Kind::Terrain).Add(data, {}, suggested);
    return 0x4B1B43;
}

DEFINE_HOOK(4AFA90, CMapData_SetCellTag, 7)
{
    GET_STACK(const char*, tag, 4);
    GET_STACK(int, pos, 8);
    auto& map = CMapData::Instance();
    if (tag && pos >= 0 && pos < map.CellDataCount && map.MapWidthPlusHeight > 0)
    {
        const int x = map.GetXFromCoordIndex(pos), y = map.GetYFromCoordIndex(pos);
        if (CIsoViewExt::CheckPackedCell(x, y)) MapObjects::SetCellTag(x, y, tag);
    }
    return 0x4AFD60;
}

DEFINE_HOOK(4A6FB0, CMapData_UpdateFieldBasenodeData, 6)
{
	GET_STACK(BOOL, bSave, 0x4);
	if (bSave == FALSE)
	{
		auto& mapData = CMapData::Instance;
		// Only cells that actually carry base nodes have an entry in the cold table.
		CMapDataExt::ClearColdFields([](CellDataExtColdData& cold)
		{
			cold.BaseNodes.clear();
		});
		for (int i = 0; i < mapData->CellDataCount; i++)
		{
			mapData->CellDatas[i].BaseNode.BuildingID = -1;
			mapData->CellDatas[i].BaseNode.BasenodeID = -1;
			mapData->CellDatas[i].BaseNode.House = "";
		}

		if (auto pSection = CINIExt::CurrentDocument->GetSection("Houses"))
		{
			for (const auto& [key, house] : pSection->GetEntities())
			{
				if (auto pHouse = CINIExt::CurrentDocument->GetSection(house))
				{
					for (int j = 0; j < pHouse->GetInteger("NodeCount"); ++j)
					{
						char key[10];
						sprintf(key, "%03d", j);
						auto&& atoms = STDHelpers::SplitString(pHouse->GetString(key), 2);
						const auto& ID = atoms[0];
						int bnX = atoi(atoms[2]);
						int bnY = atoi(atoms[1]);

						const int BuildingIndex = CMapDataExt::GetBuildingTypeIndex(ID);
						const auto& DataExt = CMapDataExt::BuildingDataExts[BuildingIndex];
						if (!DataExt.IsCustomFoundation())
						{
							for (int dy = 0; dy < DataExt.Width; ++dy)
							{
								for (int dx = 0; dx < DataExt.Height; ++dx)
								{
									if (!CMapDataExt::IsCoordInFullMap(bnX + dx, bnY + dy))
										continue;
									int pos = mapData->GetCoordIndex(bnX + dx, bnY + dy);
									auto cell = mapData->TryGetCellAt(pos);
									cell->BaseNode.BuildingID = BuildingIndex;
									cell->BaseNode.BasenodeID = j;
									cell->BaseNode.House = house;
									CMapDataExt::GetCold(pos).BaseNodes.push_back({ BuildingIndex , j, house, bnX, bnY, ID });
								}
							}
						}
						else
						{
							for (const auto& block : *DataExt.Foundations)
							{
								if (!CMapDataExt::IsCoordInFullMap(bnX + block.X, bnY + block.Y))
									continue;
								int pos = mapData->GetCoordIndex(bnX + block.X, bnY + block.Y);
								auto cell = mapData->TryGetCellAt(pos);
								cell->BaseNode.BuildingID = BuildingIndex;
								cell->BaseNode.BasenodeID = j;
								cell->BaseNode.House = house;
								CMapDataExt::GetCold(pos).BaseNodes.push_back({ BuildingIndex , j, house, bnX, bnY, ID });
							}
						}
					}
				}
			}
		}
	}
	return 0x4A781E;
}

DEFINE_HOOK(4A2872, CMapData_UpdateMapPreviewAt_OverlayColor, 7)
{
	GET_STACK(RGBTRIPLE*, Color_r, STACK_OFFS(0x78, 0x68));
	GET(RGBTRIPLE*, Color, EBP);
	GET_STACK(int, pos, STACK_OFFS(0x78, -0x4));
	auto setColor = [&](unsigned char R, unsigned char G, unsigned char B) {
		Color->rgbtBlue = B;
		Color->rgbtGreen = G;
		Color->rgbtRed = R;
		Color_r->rgbtBlue = B;
		Color_r->rgbtGreen = G;
		Color_r->rgbtRed = R;
		};
	auto overlay = CMapDataExt::GetExtension()->GetOverlayAt(pos);
	if (overlay != 0xFFFF)
	{
		const auto color = CMapDataExt::GetOverlayTypeData(overlay).RadarColor;
		setColor(color.R, color.G, color.B);
	}

	return 0;
}

DEFINE_HOOK(4A2927, CMapData_UpdateMapPreviewAt_PlayerLocation, 5)
{
	const int waypoint = static_cast<int>(R->EAX());
	// The overwritten short jump is relative to the host code, so resume at
	// the selected branch explicitly instead of replaying it in the trampoline.
	const bool isStart = waypoint < CMapDataExt::GetPlayerWaypointLimit()
		&& (waypoint >= 0 || !ExtConfigs::Vera20kPlayerLocations);
	return isStart ? 0x4A293A : 0x4A292C;
}

DEFINE_HOOK(4A28B1, CMapData_UpdateMapPreviewAt_Terrain, 7)
{
	GET_STACK(RGBTRIPLE*, Color_r, STACK_OFFS(0x78, 0x68));
	GET(RGBTRIPLE*, Color, EBP);
	REF_STACK(CellData, cell, STACK_OFFS(0x78, 0x4C));
	auto setColor = [&](unsigned char R, unsigned char G, unsigned char B) {
		Color->rgbtBlue = B;
		Color->rgbtGreen = G;
		Color->rgbtRed = R;
		Color_r->rgbtBlue = B;
		Color_r->rgbtGreen = G;
		Color_r->rgbtRed = R;
		};
	auto safeColorBtye = [](int x)
		{
			if (x > 255)
				x = 255;
			if (x < 0)
				x = 0;
			return (byte)x;
		};

	RGBTRIPLE result;
	auto& ret = LightingStruct::CurrentLighting;
	bool realColor = true;
	switch (CFinalSunDlgExt::CurrentLighting)
	{
	case 31001:
	case 31002:
	case 31003:
		break;
	default:
		result.rgbtRed = safeColorBtye(Color->rgbtRed + cell.Height * 2);
		result.rgbtGreen = safeColorBtye(Color->rgbtGreen + cell.Height * 2);
		result.rgbtBlue = safeColorBtye(Color->rgbtBlue + cell.Height * 2);
		realColor = false;
		break;
	}
	if (realColor) {
		result.rgbtRed = safeColorBtye((Color->rgbtRed * (ret.Ambient - ret.Ground + ret.Level * cell.Height)) * ret.Red);
		result.rgbtGreen = safeColorBtye((Color->rgbtGreen * (ret.Ambient - ret.Ground + ret.Level * cell.Height)) * ret.Green);
		result.rgbtBlue = safeColorBtye((Color->rgbtBlue * (ret.Ambient - ret.Ground + ret.Level * cell.Height)) * ret.Blue);
	}

	setColor(result.rgbtRed, result.rgbtGreen, result.rgbtBlue);

	return CMapData::Instance->IsMultiOnly() ? 0x4A28C0 : 0x4A2968;
}

DEFINE_HOOK(4C9EFB, CMapData_AddSmudge, 6)
{
	GET(int, pos, EBP);
	GET(uintptr_t, smudgeType, EDI);
	pos >>= 6;
	uint32_t value = *reinterpret_cast<uint32_t*>(smudgeType + 16);

	auto& cellExt = CMapDataExt::GetCold(pos);
	auto index = CMapData::Instance->CellDatas[pos].Smudge;
	cellExt.Smudges_insert(index, value);
	const auto& size = CMapDataExt::SmudgeSizes[CMapData::Instance->SmudgeDatas[index].TypeID];
	int X = CMapData::Instance->GetXFromCoordIndex(pos);
	int Y = CMapData::Instance->GetYFromCoordIndex(pos);

	for (byte i = 0; i < std::max(byte(1), size.first); ++i)
	{
		for (byte j = 0; j < std::max(byte(1), size.second); ++j)
		{
			if (!CMapData::Instance->IsCoordInMap(X + j, Y + i))
				continue;

			int newPos = CMapData::Instance->GetCoordIndex(X + j, Y + i);
			auto& cellExt2 = CMapDataExt::GetCold(newPos);
			cellExt2.SmudgeParts_insert(index);
		}
	}

	return 0;
}

DEFINE_HOOK(4CA1B4, CMapData_UpdateSmudge_Clear, 5)
{
	// Only cells that actually carry smudge data have an entry, so iterating the
	// cold table is far cheaper than walking all four million cells.
	CMapDataExt::ClearColdFields([](CellDataExtColdData& cold)
	{
		cold.Smudges.clear();
		cold.SmudgeParts.clear();
	});
	return 0;
}

DEFINE_HOOK(4CA41E, CMapData_UpdateSmudge, 8)
{
	GET(int, pos, EBP);
	GET(int, smudgeType, ECX);
	pos >>= 6;

	auto& cellExt = CMapDataExt::GetCold(pos);
	auto index = CMapData::Instance->CellDatas[pos].Smudge;
	cellExt.Smudges_insert(index, smudgeType);

	const auto& size = CMapDataExt::SmudgeSizes[CMapData::Instance->SmudgeDatas[index].TypeID];
	int X = CMapData::Instance->GetXFromCoordIndex(pos);
	int Y = CMapData::Instance->GetYFromCoordIndex(pos);
	for (byte i = 0; i < std::max(byte(1), size.first); ++i)
	{
		for (byte j = 0; j < std::max(byte(1), size.second); ++j)
		{
			if (!CMapData::Instance->IsCoordInMap(X + j, Y + i))
				continue;

			int newPos = CMapData::Instance->GetCoordIndex(X + j, Y + i);
			auto& cellExt2 = CMapDataExt::GetCold(newPos);
			cellExt2.SmudgeParts_insert(index);
		}
	}

	return 0;
}

DEFINE_HOOK(4C9F78, CMapData_DeleteSmudge, 6)
{
	GET(int, pos, EAX);
	auto& cellExt = CMapDataExt::GetCold(pos);
	auto cell = CMapData::Instance->GetCellAt(pos);
	auto index = cell->Smudge;
	cellExt.Smudges_erase(index);
	if (cellExt.Smudges.empty())
	{
		cell->Smudge = -1;
		cell->SmudgeType = -1;
	}
	else
	{
		cell->Smudge = cellExt.Smudges.begin()->first;
		cell->SmudgeType = cellExt.Smudges.begin()->second;
	}
	CMapDataExt::PruneColdIfEmpty(pos);

	const auto& size = CMapDataExt::SmudgeSizes[CMapData::Instance->SmudgeDatas[index].TypeID];
	int X = CMapData::Instance->GetXFromCoordIndex(pos);
	int Y = CMapData::Instance->GetYFromCoordIndex(pos);
	for (byte i = 0; i < std::max(byte(1), size.first); ++i)
	{
		for (byte j = 0; j < std::max(byte(1), size.second); ++j)
		{
			if (!CMapData::Instance->IsCoordInMap(X + j, Y + i))
				continue;
	
			int newPos = CMapData::Instance->GetCoordIndex(X + j, Y + i);
			auto& cellExt2 = CMapDataExt::GetCold(newPos);
			cellExt2.SmudgeParts_erase(index);
		}
	}

	return 0x4C9F93;
}

DEFINE_HOOK(4BA5F0, CMapData_UpdateFieldTubeData, 6)
{
	CMapDataExt::Tubes.clear();
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Tubes"))
	{
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto atom = STDHelpers::SplitString(value, 5);
			MapCoord StartCoord = { atoi(atom[1]),atoi(atom[0]) };
			MapCoord EndCoord = { atoi(atom[4]),atoi(atom[3]) };
			if (!CMapDataExt::IsCoordInFullMap(StartCoord) || !CMapDataExt::IsCoordInFullMap(EndCoord))
				continue;
			auto& tube = CMapDataExt::Tubes.emplace_back();
			tube.StartCoord = StartCoord;
			tube.EndCoord = EndCoord;
			tube.StartFacing = atoi(atom[2]);
			for (int i = 5; i < atom.size(); ++i)
			{
				int facing = atoi(atom[i]);
				if (facing < 0) break;
				tube.Facings.push_back(facing);
			}
			tube.PathCoords = CIsoViewExt::GetPathFromDirections(tube.StartCoord.X, tube.StartCoord.Y, tube.Facings);

			int pos_start = tube.StartCoord.X * 1000 + tube.StartCoord.Y;
			int pos_end = tube.EndCoord.X * 1000 + tube.EndCoord.Y;
			tube.PositiveFacing = pos_end > pos_start;
			tube.key = key;
		}
	}
	return 0x4BAEF8;
}

DEFINE_HOOK(4A7830, CMapData_UpdateFieldOverlayData, 5)
{
	GET(CMapDataExt*, pThis, ECX);
	GET_STACK(BOOL, bSave, 0x4);

	if (bSave == FALSE)
	{
		int u, v;
		for (u = 0; u < pThis->MapWidthPlusHeight; u++)
		{
			for (v = 0; v < pThis->MapWidthPlusHeight; v++)
			{
				pThis->CellDataExts[u + v * pThis->MapWidthPlusHeight].NewOverlay = pThis->NewOverlay[v + u * CMapDataExt::X_PLUS_Y_LIMIT];
				pThis->CellDatas[u + v * pThis->MapWidthPlusHeight].Overlay = std::min((WORD)0xff, pThis->NewOverlay[v + u * CMapDataExt::X_PLUS_Y_LIMIT]);
				pThis->CellDatas[u + v * pThis->MapWidthPlusHeight].OverlayData = pThis->NewOverlayData[v + u * CMapDataExt::X_PLUS_Y_LIMIT];

				pThis->UpdateMapPreviewAt(u, v);
			}
		}
	}
	else
	{
		int u, v;
		for (u = 0; u < pThis->MapWidthPlusHeight; u++)
		{
			for (v = 0; v < pThis->MapWidthPlusHeight; v++)
			{
				pThis->NewOverlay[v + u * CMapDataExt::X_PLUS_Y_LIMIT] = pThis->CellDataExts[u + v * pThis->MapWidthPlusHeight].NewOverlay;
				pThis->NewOverlayData[v + u * CMapDataExt::X_PLUS_Y_LIMIT] = pThis->CellDatas[u + v * pThis->MapWidthPlusHeight].OverlayData;
			}
		}
	}

	pThis->MoneyCount = 0;
	for (int i = 0; i < pThis->CellDataCount; ++i)
		pThis->MoneyCount += pThis->GetOreValue(pThis->CellDataExts[i].NewOverlay, pThis->CellDatas[i].OverlayData);

	return 0x4A7928;
}

DEFINE_HOOK(4A29E0, CMapData_GetOverlayAt, A)
{
	GET(CMapDataExt*, pThis, ECX);
	GET_STACK(int, dwPos, 0x4);
	if (dwPos >= pThis->CellDataCount || dwPos < 0)
		R->EAX(0);
	else
		R->EAX(pThis->CellDataExts[dwPos].NewOverlay);

	return 0x4A2A00;
}

DEFINE_HOOK(469557, CMapData_GetOverlayDirection_skip, 5)
{
	return 0x46955C;
}

DEFINE_HOOK(4A16A0, CMapData_ClearOverlay, 8)
{
	GET(CMapDataExt*, pThis, ECX);

	std::fill(pThis->NewOverlay.begin(), pThis->NewOverlay.end(), 0xFFFF);
	pThis->NewINIFormat = 4;

	return 0x4A16B4;
}

DEFINE_HOOK(4A1680, CMapData_ClearOverlayData, 8)
{
	GET(CMapDataExt*, pThis, ECX);

	std::fill(pThis->NewOverlayData.begin(), pThis->NewOverlayData.end(), 0xFF);

	return 0x4A1693;
}



