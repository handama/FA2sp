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

DEFINE_HOOK(4A4A40, CMapData_UpdateFieldStructureData, 6)
{
	CMapDataExt::UpdateFieldStructureData_Optimized();
	return 0x4A583F;
}


//DEFINE_HOOK(4A4AA6, CMapData_UpdateMapFieldData_Structures_RenderData_Clear, 6)
//{
//    CMapDataExt::BuildingRenderDatasFix.clear();
//    return 0;
//}
//
//DEFINE_HOOK(4A4C8E, CMapData_UpdateMapFieldData_Structures_RenderData_Load, 6)
//{
//    GET(ppmfc::CString*, pString, EAX);
//
//    const auto& splits = STDHelpers::SplitString(*pString);
//    
//    BuildingRenderData data;
//    data.HouseColor = Miscs::GetColorRef(splits[0]);
//    data.ID = splits[1];
//    data.Strength = std::clamp(atoi(splits[2]), 0, 256);
//    data.Y = atoi(splits[3]);
//    data.X = atoi(splits[4]);
//    data.Facing = atoi(splits[5]);
//    data.PowerUpCount = atoi(splits[10]);
//    data.PowerUp1 = splits[12];
//    data.PowerUp2 = splits[13];
//    data.PowerUp3 = splits[14];
//	int size = CMapDataExt::BuildingRenderDatasFix.size();
//    CMapDataExt::BuildingRenderDatasFix[size] = data;
//
//    R->ESP(R->ESP() + 0xC);
//    return 0x4A4F6D;
//}
//
//DEFINE_HOOK(4A4F7A, CMapData_UpdateMapFieldData_Structures_SKIPCOPY, 9)
//{
//    return 0x4A4F83;
//}
//
//DEFINE_HOOK(4A57CD, CMapData_UpdateMapFieldData_Structures_SKIPDTOR, F)
//{
//    return 0x4A5817;
//}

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
	GET_STACK(BOOL, bMapToINI, 0x4);
	auto Map = &CMapData::Instance();
	auto& m_infantry = Map->InfantryDatas;
	auto& m_mapfile = Map->INI;
	auto& fielddata_size = Map->CellDataCount;
	auto& fielddata = Map->CellDatas;

	if (bMapToINI == FALSE)
	{
		m_infantry.clear();

		int i;
		for (i = 0; i < Map->CellDataCount; i++)
		{
			int e;
			for (e = 0; e < 3; e++)
				fielddata[i].Infantry[e] = -1;
		}

		if (auto pSection = m_mapfile.GetSection("Infantry"))
		{
			m_infantry.reserve(pSection->GetEntities().size());
			std::vector<FString> values;
			for (const auto& [key, value] : pSection->GetEntities())
			{
				values.push_back(value);
				auto atoms = FString::SplitString(value, 13);

				int x = atoi(atoms[4]);
				int y = atoi(atoms[3]);
				int sp = atoi(atoms[5]);
				int pos = x + y * Map->MapWidthPlusHeight;

				CInfantryData id;
				id.House = atoms[0];
				id.TypeID = atoms[1];
				id.Health = atoms[2];
				id.Y = atoms[3];
				id.X = atoms[4];
				id.SubCell = atoms[5];
				id.Status = atoms[6];
				id.Facing = atoms[7];
				id.Tag = atoms[8];
				id.VeterancyPercentage = atoms[9];
				id.Group = atoms[10];
				id.IsAboveGround = atoms[11];
				id.AutoNORecruitType = atoms[12];
				id.AutoYESRecruitType = atoms[13];

				m_infantry.push_back(id);

				int spp = 10;
				switch (sp)
				{
				case 0:
				case 1:
				case 4:
					spp = 0;
					break;
				case 2:
					spp = 1;
					break;
				case 3:
					spp = 2;
					break;
				default:
					break;
				}

				if (spp < 3 && pos >= 0 && pos < fielddata_size)
					fielddata[pos].Infantry[spp] = (short)m_infantry.size() - 1;

				if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
					CMapData::Instance->UpdateMapPreviewAt(x, y);
			}
			// resort section to match the order of InfantryDatas
			m_mapfile.DeleteSection("Infantry");
			auto pSectionInf = m_mapfile.AddSection("Infantry");
			for (int i = 0; i < values.size(); ++i)
			{
				m_mapfile.WriteString(pSectionInf, STDHelpers::IntToString(i), values[i]);
			}
		}
	}
	else
	{
		m_mapfile.DeleteSection("Infantry");
		auto pSectionInf = m_mapfile.AddSection("Infantry");
		int count = 0;
		for (int i = 0; i < m_infantry.size(); ++i)
		{
			auto& infantry = m_infantry[i];
			if (!infantry.Flag)
			{
				FString value;
				value.Format("%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s"
					, infantry.House
					, infantry.TypeID
					, infantry.Health
					, infantry.Y
					, infantry.X
					, infantry.SubCell
					, infantry.Status
					, infantry.Facing
					, infantry.Tag
					, infantry.VeterancyPercentage
					, infantry.Group
					, infantry.IsAboveGround
					, infantry.AutoNORecruitType
					, infantry.AutoYESRecruitType);

				m_mapfile.WriteString(pSectionInf, STDHelpers::IntToString(count++), value);
			}
		}
	}
	return 0x4A39B9;
}

DEFINE_HOOK(4A7C74, CMapData_DeleteInfantry_InfantrySubCell, 5)
{
	GET(int, pos, EAX);
	if (pos > 0)
		pos--;
	if (pos == 3)
		pos = 0;
	R->EAX(pos);

	return 0x4A7C79;
}

DEFINE_HOOK(4A7C3D, CMapData_DeleteInfantry_UpdateIni, 6)
{
	GET(int, index, EDI);
	CMapData::Instance->INI.DeleteKey("Infantry", STDHelpers::IntToString(index / 60));
	return 0;
}

DEFINE_HOOK(4AC210, CMapData_AddInfantry, 7)
{
	GET_STACK(CInfantryData*, lpInfantry, 0x4);
	GET_STACK(LPCTSTR, lpType, 0x8);
	GET_STACK(LPCTSTR, lpHouse, 0xC);
	GET_STACK(DWORD, dwPos, 0x10);
	GET_STACK(int, suggestedIndex, 0x14);

	auto Map = &CMapData::Instance();
	auto& m_infantry = Map->InfantryDatas;
	auto& fielddata_size = Map->CellDataCount;
	auto& fielddata = Map->CellDatas;
	CInfantryData infantry;

	if (lpInfantry != NULL)
	{
		infantry = *lpInfantry;
		dwPos = atoi(infantry.X) + atoi(infantry.Y) * Map->MapWidthPlusHeight;

		// MW Bugfix: not checking if infantry.SubCell does already exist caused crashes with user scripts!
		if (CMapDataExt::GetInfantryAt(dwPos, atoi(infantry.SubCell)) >= 0)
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
							Map->DeleteInfantryData(oldInf);
							Map->SetInfantryData(&inf, NULL, NULL, 0, -1);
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
		if (cell->Terrain > -1
			&& cell->Terrain < CMapData::Instance->TerrainDatas.size())
		{
			std::vector<int> availableSubcells;
			std::vector<int> availableAndEmptySubcells;
			auto& name = CMapData::Instance->TerrainDatas[cell->Terrain].TypeID;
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
					if (pos > -1)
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

	int sp = atoi(infantry.SubCell);
	if (sp > 0) sp--;
	if (sp == 3)
		sp = 0;

	int i;
	int realIndex = -1;
	if (suggestedIndex >= 0 && suggestedIndex < m_infantry.size())
	{
		if (m_infantry[suggestedIndex].Flag)
		{
			m_infantry[suggestedIndex] = infantry;
			if (dwPos < fielddata_size) fielddata[dwPos].Infantry[sp] = suggestedIndex;
			realIndex = suggestedIndex;
		}
	}

	if (realIndex < 0)
	{
		for (i = 0; i < m_infantry.size(); i++)
		{
			if (m_infantry[i].Flag) // yep, found one, replace it
			{
				m_infantry[i] = infantry;
				if (dwPos < fielddata_size) fielddata[dwPos].Infantry[sp] = i;
				realIndex = i;
				break;
			}
		}
	}
	if (realIndex < 0)
	{
		m_infantry.push_back(infantry);
		realIndex = m_infantry.size() - 1;
		if (dwPos < fielddata_size) fielddata[dwPos].Infantry[sp] = (short)realIndex;
	}

	FString key;
	FString value;
	key.Format("%d", realIndex);
	value.Format("%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s"
		,infantry.House
		,infantry.TypeID
		,infantry.Health
		,infantry.Y
		,infantry.X
		,infantry.SubCell
		,infantry.Status
		,infantry.Facing
		,infantry.Tag
		,infantry.VeterancyPercentage
		,infantry.Group
		,infantry.IsAboveGround
		,infantry.AutoNORecruitType
		,infantry.AutoYESRecruitType);
	
	Map->INI.WriteString("Infantry", key, value);

	if (!CMapDataExt::SkipUpdateMinimap
		&& CMapDataExt::IsInMapPreviewRect(atoi(infantry.X), atoi(infantry.Y)))
		CMapData::Instance->UpdateMapPreviewAt(atoi(infantry.X), atoi(infantry.Y));

	return 0x4ACA49;
}

DEFINE_HOOK(4ACB60, CMapData_Update_AddBuilding, 7)
{
	GET_STACK(CBuildingData*, lpStructure, 0x4);
	GET_STACK(LPCTSTR, lpType, 0x8);
	GET_STACK(LPCTSTR, lpHouse, 0xC);
	GET_STACK(DWORD, dwPos, 0x10);
	GET_STACK(ppmfc::CString, suggestedID, 0x14);

	auto Map = &CMapData::Instance();
	auto& fielddata_size = Map->CellDataCount;
	auto& fielddata = Map->CellDatas;
	CMapData::Instance->UpdateCurrentDocument();
	auto m_mapfile = Map->GetMapDocument();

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

	auto pSection = m_mapfile->AddOrGetSection("Structures");
	if (ExtConfigs::PlaceStructurePlaceUpgrade)
	{
		bool isPowerUp = CMapDataExt::PowersUpBuildingSet.find(structure.TypeID) != CMapDataExt::PowersUpBuildingSet.end();
		if (isPowerUp)
		{
			bool placePowerUp = false;
			int iniIndex = -1;
			int max = 0;
			if (CMapData::Instance->IsCoordInMap(X, Y))
			{
				auto cell = CMapData::Instance->GetCellAt(X, Y);
				if (cell->Structure > -1)
				{
					auto StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
					if (StrINIIndex != -1)
					{
						auto& objRender = CMapDataExt::BuildingRenderDatasFix[StrINIIndex];
						auto itr = CMapDataExt::PowersUpBuildings.find(objRender.ID);
						if (itr != CMapDataExt::PowersUpBuildings.end())
						{
							if (itr->second.find(structure.TypeID) != itr->second.end())
							{
								placePowerUp = true;
								iniIndex = StrINIIndex;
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
					auto key = m_mapfile->GetKeyAt("Structures", iniIndex);
					FString value = m_mapfile->GetValueAt("Structures", iniIndex);
					auto powerUpCount = atoi(value.GetParam(10));
					if (powerUpCount == max)
						powerUpCount--;
					FString count;
					if (powerUpCount == 0)
					{
						value.SetParam(10, "1");
						value.SetParam(12, structure.TypeID);
					}
					else if (powerUpCount == 1)
					{
						value.SetParam(10, "2");
						value.SetParam(13, structure.TypeID);
					}
					else if (powerUpCount == 2)
					{
						value.SetParam(10, "3");
						value.SetParam(14, structure.TypeID);
					}

					m_mapfile->WriteString("Structures", key, value);
				}
				auto& renderData = CMapDataExt::BuildingRenderDatasFix[iniIndex];
				CMapDataExt::PlaceStructure_OldData[iniIndex] = renderData;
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
								auto StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
								if (StrINIIndex != -1)
								{
									auto& objRender = CMapDataExt::BuildingRenderDatasFix[StrINIIndex];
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
							auto StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
							if (StrINIIndex != -1)
							{
								auto& objRender = CMapDataExt::BuildingRenderDatasFix[StrINIIndex];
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
		
	ppmfc::CString id = "";
	
	if (suggestedID != "" && STDHelpers::IsNumber(suggestedID))
	{
		if (pSection->GetEntities().find(suggestedID) == pSection->GetEntities().end())
			id = suggestedID;
	}
	if (id == "")
		id = CINI::GetAvailableKey("Structures");

	FString value;
	value = structure.House + "," + structure.TypeID + "," + structure.Health + "," + structure.Y +
		"," + structure.X + "," + structure.Facing + "," + structure.Tag + "," + structure.AISellable + "," +
		structure.AIRebuildable + "," + structure.PoweredOn + "," + structure.Upgrades + "," + structure.SpotLight + ","
		+ structure.Upgrade1 + "," + structure.Upgrade2 + "," + structure.Upgrade3 + "," + structure.AIRepairable + "," + structure.Nominal;

	m_mapfile->WriteString("Structures", id, value);

	int realid = 0;
	for (const auto& pair : pSection->GetEntities())
	{
		if (pair.first == id)
			break;
		realid++;
	}
	CMapDataExt::UpdateFieldStructureData_Index(realid, value);
	bool isLamp = LightingSourceTint::IsLamp(structure.TypeID);

	if (isLamp)
		LightingSourceTint::CalculateMapLamps();

	return 0x4AD921;
}

DEFINE_HOOK(466FE0, CIsoView_OnLButtonUp_Drag_Building, 5)
{
	GET_STACK(UINT, nFlags, 0x218);
	GET_STACK(int, screenCoordX, 0x21C);
	GET_STACK(int, screenCoordY, 0x220);

	auto Map = &CMapData::Instance();
	auto isoView = CIsoViewExt::GetExtension();
	auto m_id = isoView->CurrentCellObjectIndex;
	
	int X = screenCoordX;
	int	Y = screenCoordY;
	CPoint point(X, Y);

	auto mapCoord = isoView->GetCurrentMapCoord(point);

	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Building);

	CBuildingData structure;
	Map->GetBuildingData(m_id, structure);
	structure.X = std::to_string(mapCoord.X).c_str();
	structure.Y = std::to_string(mapCoord.Y).c_str();

	if ((nFlags != MK_SHIFT))
	{
		Map->DeleteBuildingData(m_id);
	}
	Map->SetBuildingData(&structure, NULL, NULL, 0, "");


	return 0x467682;
}

DEFINE_HOOK(4A8FB0, CMapData_DeleteStructure, 7)
{
	GET_STACK(unsigned int, cellIndex, 0x4);

	auto& mapdata = CMapData::Instance();
	auto& ini = CINIExt::CurrentDocument;
	if (!ini->SectionExists("Structures"))
		return 0x4A98AC;

	if (cellIndex >= CMapDataExt::StructureIndexMap.size())
		return 0x4A98AC;
	int iniIndex = CMapDataExt::StructureIndexMap[cellIndex];
	if (CMapDataExt::DeleteBuildingByIniID)
	{
		iniIndex = cellIndex;
		bool found = false;
		for (int i = 0; i < CMapDataExt::StructureIndexMap.size(); ++i)
		{
			if (CMapDataExt::StructureIndexMap[i] == iniIndex)
			{
				cellIndex = i;
				found = true;
				break;
			}
		}
		if (!found)
			return 0x4A98AC;
	}
	if (iniIndex >= ini->GetKeyCount("Structures") || iniIndex < 0)
		return 0x4A98AC;

	ppmfc::CString key = ini->GetKeyAt("Structures", iniIndex);
	ppmfc::CString value = ini->GetValueAt("Structures", iniIndex);
	auto splits = STDHelpers::SplitString(value, 4);
	bool isLamp = LightingSourceTint::IsLamp(splits[1]);
	int Index = CMapDataExt::GetBuildingTypeIndex(splits[1]);
	int Y = atoi(splits[3]);
	int X = atoi(splits[4]);
	auto& DataExt = CMapDataExt::BuildingDataExts[Index];

	if (!DataExt.IsCustomFoundation())
	{
		for (int dy = 0; dy < DataExt.Width; ++dy)
		{
			for (int dx = 0; dx < DataExt.Height; ++dx)
			{
				const int x = X + dx;
				const int y = Y + dy;
				const int pos = CMapData::Instance->GetCoordIndex(x, y);
				if (pos >= 0 && pos < CMapData::Instance->CellDataCount)
				{
					auto pCell = CMapData::Instance->GetCellAt(pos);
					auto& cellExt = CMapDataExt::GetCold(pos);
					cellExt.Structures_erase(cellIndex);
					if (cellExt.Structures.empty())
					{
						pCell->Structure = -1;
						pCell->TypeListIndex = -1;
					}
					else
					{
						pCell->Structure = cellExt.Structures.begin()->first;
						pCell->TypeListIndex = cellExt.Structures.begin()->second;
					}
					CMapDataExt::PruneColdIfEmpty(pos);

					if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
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
			const int pos = CMapData::Instance->GetCoordIndex(x, y);
			if (pos >= 0 && pos < CMapData::Instance->CellDataCount)
			{
				auto pCell = CMapData::Instance->GetCellAt(pos);
				auto& cellExt = CMapDataExt::GetCold(pos);
				cellExt.Structures_erase(cellIndex);
				if (cellExt.Structures.empty())
				{
					pCell->Structure = -1;
					pCell->TypeListIndex = -1;
				}
				else
				{
					pCell->Structure = cellExt.Structures.begin()->first;
					pCell->TypeListIndex = cellExt.Structures.begin()->second;
				}
				CMapDataExt::PruneColdIfEmpty(pos);

				if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
					CMapData::Instance->UpdateMapPreviewAt(x, y);
			}
		}
	}
	CMapDataExt::StructureIndexMap[cellIndex] = -1;
	ini->DeleteKey("Structures", key);
	CMapDataExt::BuildingRenderDatasFix.erase(CMapDataExt::BuildingRenderDatasFix.begin() + iniIndex);
	CMapDataExt::BuildingDatasExt.erase(CMapDataExt::BuildingDatasExt.begin() + iniIndex);
	for (int i = 0; i < CMapDataExt::StructureIndexMap.size(); ++i)
	{
		if (CMapDataExt::StructureIndexMap[i] > iniIndex)
			CMapDataExt::StructureIndexMap[i]--;
	}

	if (isLamp)
	{
		LightingSourceTint::CalculateMapLamps();
	}

	CMapDataExt::RemapableOverlay_RemoveBuilding(cellIndex);

	return 0x4A98AC;
}

DEFINE_HOOK(456DA0, CIsoView_OnMouseMove_UpdateStructureData, 8)
{
	if (CMapDataExt::StructureIndexMap.size() > SHRT_MAX - 5)
	{
		CMapDataExt::UpdateFieldStructureData_Optimized();
	}
	return 0;
}

DEFINE_HOOK(4AB68D, CMapData_GetStdStructureData, 7)
{
	GET_STACK(int, cellIndex, STACK_OFFS(0x74, -0x4));
	R->Stack(STACK_OFFS(0x74, -0x4), CMapDataExt::StructureIndexMap[cellIndex]);
	return 0;
}

DEFINE_HOOK(4AAE98, CMapData_GetStructureData, A)
{
	GET_STACK(int, cellIndex, STACK_OFFS(0x90, -0x4));
	R->Stack(STACK_OFFS(0x90, -0x4), CMapDataExt::StructureIndexMap[cellIndex]);
	return 0;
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
	if (dwID < CMapDataExt::TileDataCount)
		if (CMapDataExt::TileData[dwID].TileSet == CMapDataExt::WoodBridgeSet)
			return 0x4B4B7E;

	return 0x4B499C;
}

DEFINE_HOOK(49ED34, CMapData_LoadMap_InitializeMapDataExt, 5)
{
	Logger::Debug("CMapData::LoadMap(): About to call InitializeAllHdmEdition()\n");
	CMapDataExt::InitializeAllHdmEdition();
	CMapDataExt::IsNewMap = false;
	return 0;
}

DEFINE_HOOK(4B9E38, CMapData_CreateMap_InitializeMapDataExt, 5)
{
	CMapDataExt::IsUTF8File = false;
	Logger::Debug("CMapData::CreateMap(): About to call InitializeAllHdmEdition()\n");
	CMapDataExt::InitializeAllHdmEdition();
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

DEFINE_HOOK(4A6040, CMapData_UpdateUnits, 6)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(BOOL, bSave, 0x4);
	if (bSave == FALSE)
	{
		int i;
		for (i = 0; i < pThis->CellDataCount; i++)
		{
			pThis->CellDatas[i].Unit = -1;
		}

		CMapDataExt::UnitDatasExt.clear();

		if (auto pSection = CINIExt::CurrentDocument->GetSection("Units"))
		{
			CMapDataExt::UnitDatasExt.reserve(pSection->GetEntities().size());
			int i = 0;
			for (const auto& data : pSection->GetEntities())
			{
				auto& obj = CMapDataExt::UnitDatasExt.emplace_back();
				CMapDataExt::GetUnitDataFS(data.second, obj);
				int x = atoi(obj.X);
				int y = atoi(obj.Y);
				int pos = pThis->GetCoordIndex(x, y);
				if (pos >= 0 && pos < pThis->CellDataCount)
					pThis->CellDatas[pos].Unit = i;

				if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
					pThis->UpdateMapPreviewAt(x, y);
				i++;		
			}
		}
	}
	return 0x4A67CD;
}

DEFINE_HOOK(4A87A0, CMapData_DeleteUnit, 7)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(int, index, 0x4);
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Units"))
	{
		if (index < pSection->GetEntities().size())
		{
			auto& value = *pSection->GetValueAt(index);
			auto atoms = STDHelpers::SplitString(value, 4);
			int x = atoi(atoms[4]);
			int y = atoi(atoms[3]);
			CINIExt::CurrentDocument->DeleteKey(pSection, *pSection->GetKeyAt(index));
			pThis->UpdateFieldUnitData(false);
			if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
				pThis->UpdateMapPreviewAt(x, y);
		}
	}
	return 0x4A8F9F;
}

DEFINE_HOOK(4A4270, CMapData_UpdateAircraft, 6)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(BOOL, bSave, 0x4);
	if (bSave == FALSE)
	{
		int i;
		for (i = 0; i < pThis->CellDataCount; i++)
		{
			pThis->CellDatas[i].Aircraft = -1;
		}
		CMapDataExt::AircraftDatasExt.clear();

		if (auto pSection = CINIExt::CurrentDocument->GetSection("Aircraft"))
		{
			int i = 0;
			CMapDataExt::AircraftDatasExt.reserve(pSection->GetEntities().size());
			for (const auto& data : pSection->GetEntities())
			{
				auto& obj = CMapDataExt::AircraftDatasExt.emplace_back();
				CMapDataExt::GetAircraftDataFS(data.second, obj);
				int x = atoi(obj.X);
				int y = atoi(obj.Y);
				int pos = pThis->GetCoordIndex(x, y);
				if (pos >= 0 && pos < pThis->CellDataCount)
					pThis->CellDatas[pos].Aircraft = i;

				if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
					pThis->UpdateMapPreviewAt(x, y);
				i++;
			}
		}
	}
	return 0x4A4A09;
}

DEFINE_HOOK(4A98B0, CMapData_DeleteAircraft, 7)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(int, index, 0x4);
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Aircraft"))
	{
		if (index < pSection->GetEntities().size())
		{
			auto& value = *pSection->GetValueAt(index);
			auto atoms = STDHelpers::SplitString(value, 4);
			int x = atoi(atoms[4]);
			int y = atoi(atoms[3]);
			CINIExt::CurrentDocument->DeleteKey(pSection, *pSection->GetKeyAt(index));
			pThis->UpdateFieldAircraftData(false);
			if (!CMapDataExt::SkipUpdateMinimap && CMapDataExt::IsInMapPreviewRect(x, y))
				pThis->UpdateMapPreviewAt(x, y);
		}
	}
	return 0x4AA0AF;
}

DEFINE_HOOK(4B17A0, CMapData_SetTerrainData_PackedCellLimit, 7)
{
	GET(CMapData*, map, ECX);
	GET_STACK(int, index, 0x8);
	if (map->MapWidthPlusHeight > 0 && index >= 0
		&& !CIsoViewExt::CheckPackedCell(map->GetXFromCoordIndex(index), map->GetYFromCoordIndex(index)))
		return 0x4B1B43; // ret 0xC, before the native prologue.
	return 0;
}

DEFINE_HOOK(4AFA90, CMapData_AddCellTag_PackedCellLimit, 7)
{
	GET(CMapData*, map, ECX);
	GET_STACK(int, index, 0x8);
	if (map->MapWidthPlusHeight > 0 && index >= 0
		&& !CIsoViewExt::CheckPackedCell(map->GetXFromCoordIndex(index), map->GetYFromCoordIndex(index)))
		return 0x4AFD60; // ret 8, before the native prologue.
	return 0;
}

DEFINE_HOOK(4A67D0, CMapData_UpdateWaypoints, 6)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(BOOL, bSave, 0x4);
	if (bSave == FALSE)
	{
		int i;
		for (i = 0; i < pThis->CellDataCount; i++)
		{
			pThis->CellDatas[i].Waypoint = -1;
		}

		if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
		{
			int i = 0;
			for (const auto& data : pSection->GetEntities())
			{
				const int packedCell = atoi(data.second);
				const int x = packedCell / MapFormat::PackedCellBase;
				const int y = packedCell % MapFormat::PackedCellBase;
				if (pThis->IsCoordInMap(x, y) && i <= SHRT_MAX)
					pThis->CellDatas[pThis->GetCoordIndex(x, y)].Waypoint = i;
				++i;
			}
		}
		CMapDataExt::RedrawPlayerWaypoints();
	}
	return 0x4A6FA3;
}

DEFINE_HOOK(4A7CB0, CMapData_DeleteWaypoints, 7)
{
	GET(CMapData*, pThis, ECX);
	GET_STACK(int, index, 0x4);
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
	{
		if (index < pSection->GetEntities().size())
		{
			auto& value = *pSection->GetValueAt(index);
			const int packedCell = atoi(value);
			CINIExt::CurrentDocument->DeleteKey(pSection, *pSection->GetKeyAt(index));
			pThis->UpdateFieldWaypointData(false);
			CMapDataExt::RedrawWaypointAt(packedCell);
		}
	}
	
	return 0x4A847F;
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

DEFINE_HOOK(4B1B1F, CMapData_AddTerrain, 8)
{
	GET(int, pos, EDI);
	pos >>= 6;
	auto cell = CMapData::Instance->GetCellAt(pos);
	if (cell->Terrain > -1)
	{
		auto& cellExt = CMapDataExt::GetCold(pos);
		cellExt.Terrains_insert(cell->Terrain, cell->TerrainType);
	}

	return 0;
}

DEFINE_HOOK(4A5A72, CMapData_UpdateTerrain_Clear, 5)
{
	CMapDataExt::ClearColdFields([](CellDataExtColdData& cold)
	{
		cold.Terrains.clear();
	});
	return 0;
}

DEFINE_HOOK(4A5C63, CMapData_UpdateTerrain, 8)
{
	GET(int, pos, EDI);
	GET(int, terrainType, ECX);
	pos >>= 6;

	auto& cellExt = CMapDataExt::GetCold(pos);
	cellExt.Terrains_insert(CMapData::Instance->CellDatas[pos].Terrain, terrainType);

	return 0;
}

DEFINE_HOOK(4AA111, CMapData_DeleteTerrain, 6)
{
	GET(int, pos, EAX);

	auto& cellExt = CMapDataExt::GetCold(pos);
	auto cell = CMapData::Instance->GetCellAt(pos);
	cellExt.Terrains_erase(cell->Terrain);
	if (cellExt.Terrains.empty())
	{
		cell->Terrain = -1;
		cell->TerrainType = -1;
	}
	else
	{
		cell->Terrain = cellExt.Terrains.begin()->first;
		cell->TerrainType = cellExt.Terrains.begin()->second;
	}
	CMapDataExt::PruneColdIfEmpty(pos);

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



