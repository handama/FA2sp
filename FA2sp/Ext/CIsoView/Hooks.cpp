#include "Body.h"
#include "../../Miscs/Hooks.INI.h"
#include "../../FA2sp.h"

#include <Drawing.h>
#include <CINI.h>
#include <CMapData.h>

#include "../../Miscs/MultiSelection.h"
#include "../../Helpers/STDHelpers.h"

#include "../CLoading/Body.h"
#include "../CMapData/Body.h"

#include "../../Source/CIsoView.h"
#include "../../Helpers/Translations.h"
#include "../CFinalSunDlg/Body.h"
#include <Miscs/Miscs.h>
#include "../../ExtraWindow/CTerrainGenerator/CTerrainGenerator.h"
#include "../../ExtraWindow/CNewPropertyBuilding/CNewPropertyBuilding.h"
#include "../../ExtraWindow/CNewPropertyAircraft/CNewPropertyAircraft.h"
#include "../../ExtraWindow/CNewPropertyInfantry/CNewPropertyInfantry.h"
#include "../../ExtraWindow/CNewPropertyUnit/CNewPropertyUnit.h"
#include "../../Miscs/Palettes.h"
#include <CShpFile.h>
#include <CMixFile.h>
#include "../../Miscs/TheaterInfo.h"
#include "../../Helpers/Helper.h"
#include "../../Miscs/StringtableLoader.h"
#include "../CTileSetBrowserFrame/Body.h"
#include "../CTileSetBrowserFrame/TabPages/GridObjectViewer.h"
#include "RendererTypes.h"
#include "../../ExtraWindow/CLuaConsole/CLuaConsole.h"
#include "../CFinalSunApp/Body.h"
#include "../../ExtraWindow/CMeasurementToolbox/CMeasurementToolbox.h"

namespace CIsoViewDrawTemp
{
	int BuildingIndex;
}

/*
 * FinalAlert 2 coordinate system just reversed the game's one
 * Which means game's (X, Y) is (Y, X) in FinalAlert 2.
 * Therefore we just replace the display function here but
 * keep use FinalAlert's coordinate system in our codes.
 */
DEFINE_HOOK(45AEFF, CIsoView_OnMouseMove_UpdateCoordinateYXToXY, B)
{
	GET_STACK(int, nPointX, 0x30);
	GET_STACK(int, nPointY, 0x38);
	REF_STACK(ppmfc::CString, lpBuffer, STACK_OFFS(0x3D540, 0x3D4FC));

	lpBuffer.Format("%d / %d - ", nPointX, nPointY);

	R->EBX(nPointX);
	R->EDI(nPointY);

	if (CIsoView::CurrentCommand->Command != 0x17 && CIsoView::CurrentCommand->Command != 0x25)
	{
		CIsoViewExt::DrawEditedMarks.clear();
	}

	return 0x45AF76;
}

DEFINE_HOOK(46CB96, CIsoView_DrawMouseAttachedStuff_OverlayAutoConnectionFix, 5)
{
	GET_STACK(CIsoView *, pThis, STACK_OFFS(0x94, 0x84));

	pThis->AutoConnectOverlayAt(R->EBP(), R->EBX());

	return 0x46CC86;
}

DEFINE_HOOK(469A69, CIsoView_CalculateOverlayConnection_OverlayAutoConnectionFix, 8)
{
	GET(unsigned char, nOverlayIndex, ESI);
	GET(bool, bConnectAsWall, ECX);

	enum
	{
		CanConnect = 0x469A71,
		NotAWall = 0x469B07
	};

	if (bConnectAsWall)
		return CanConnect;

	if (nOverlayIndex >= 0 && nOverlayIndex < 255)
	{
		char lpKey[4];
		_itoa(nOverlayIndex, lpKey, 10);
		auto pRegName = Variables::RulesMap.GetString("OverlayTypes", lpKey, "");
		bool bWall = Variables::RulesMap.GetBool(pRegName, "Wall", false);
		if (bWall)
			return CanConnect;
	}

	return NotAWall;
}

DEFINE_HOOK(46BDFA, CIsoView_DrawMouseAttachedStuff_Structure, 5)
{
	GET_STACK(const int, X, STACK_OFFS(0x94, -0x4));
	GET_STACK(const int, Y, STACK_OFFS(0x94, -0x8));

	const int nMapCoord = CMapData::Instance->GetCoordIndex(X, Y);
	const auto &cell = CMapData::Instance->CellDatas[nMapCoord];
	if (ExtConfigs::PlaceStructurePlaceUpgrade)
	{
		bool isPowerUp = CMapDataExt::PowersUpBuildingSet.find(CIsoView::CurrentCommand->ObjectID) != CMapDataExt::PowersUpBuildingSet.end();
		if (cell.Structure < 0 || isPowerUp)
			CMapData::Instance->SetBuildingData(nullptr, CIsoView::CurrentCommand->ObjectID, CIsoView::CurrentHouse(), nMapCoord, "");
	}
	else
	{
		if (cell.Structure < 0)
			CMapData::Instance->SetBuildingData(nullptr, CIsoView::CurrentCommand->ObjectID, CIsoView::CurrentHouse(), nMapCoord, "");
	}

	return 0x46BF98;
}

DEFINE_HOOK(457E9D, CIsoView_OnMouseMove_AutoLAT, 6)
{
	CMapDataExt::SmoothAll();
	return 0x459AA8;
}

DEFINE_HOOK(46242B, CIsoView_OnLBButtonDown_AutoLAT, 6)
{
	CMapDataExt::SmoothAll();
	return 0x463F19;
}

DEFINE_HOOK(45EC07, CIsoView_OnCommand_Skip_wParamCheck, 9)
{
	return 0x45EC10;
}

DEFINE_HOOK(45CDB8, CIsoView_OnMouseMove_SkipOverlayUndoRedo1, 6)
{
	if (!ExtConfigs::UndoRedo_HoldPlaceOverlay)
		return 0;
	return 0x45CDCC;
}

DEFINE_HOOK(45CD4F, CIsoView_OnMouseMove_SkipOverlayUndoRedo2, 6)
{
	if (!ExtConfigs::UndoRedo_HoldPlaceOverlay)
		return 0;
	return 0x45CD6D;
}

DEFINE_HOOK(46684D, CIsoView_OnLButtonDown_OverlayUndoRedo, 6)
{
	if (!ExtConfigs::UndoRedo_HoldPlaceOverlay)
		return 0;

	if (CIsoView::CurrentCommand->Command == 0x1 && CIsoView::CurrentCommand->Type == 6)
	{
		CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
	}

	return 0;
}

bool IsPlacingTiles = false;
DEFINE_HOOK(46855D, CIsoView_OnLButtonUp_OverlayUndoRedo, 5)
{
	IsPlacingTiles = false;

	if (!ExtConfigs::UndoRedo_HoldPlaceOverlay)
		return 0;

	return 0;
}

DEFINE_HOOK(45B53E, CIsoView_OnMouseMove_SkipPlaceTileUndoRedo_Notify, 7)
{
	if (!IsPlacingTiles || !ExtConfigs::UndoRedo_ShiftPlaceTile)
		CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
	IsPlacingTiles = true;
	R->EDX(R->Stack<int>(STACK_OFFS(0x3D528, -0xC)));
	R->EAX(R->Stack<int>(STACK_OFFS(0x3D528, -0x8)));
	R->ECX(R->Stack<int>(STACK_OFFS(0x3D528, -0x4)));
	CIsoViewExt::OnLButtonDown_CalledFromOnMouseMove = true;

	return 0x45B55D;
}

DEFINE_HOOK(46D620, CIsoView_FillArea, 9)
{
	GET_STACK(int, dwX, 0x4);
	GET_STACK(int, dwY, 0x8);
	GET_STACK(int, dwID, 0xC);
	GET_STACK(byte, bSubTile, 0x10);

	CIsoViewExt::FillArea(dwX, dwY, dwID, bSubTile, dwX, dwY);

	return 0x46D808;
}

DEFINE_HOOK(4691D0, CIsoView_ReInitializeDDraw_Begin, 6)
{
	CIsoViewExt::ReInitializingDDraw = true;
	return 0;
}

DEFINE_HOOK(469410, CIsoView_ReInitializeDDraw_ReloadFA2SPHESettings, 6)
{
	auto currentLighting = CFinalSunDlgExt::CurrentLighting;
	Logger::Debug("CIsoView::ReInitializeDDraw(): About to call InitializeAllHdmEdition()\n");
	CMapDataExt::InitializeAllHdmEdition(false, false, false);
	CViewObjectsExt::Redraw_ConnectedTile(nullptr);
	CFinalSunDlgExt::CurrentLighting = currentLighting;

	if (CFinalSunDlgExt::CurrentLighting != 31000)
	{
		CheckMenuRadioItem(*CFinalSunDlg::Instance->GetMenu(), 31000, 31003, CFinalSunDlgExt::CurrentLighting, MF_UNCHECKED);
		LightingSourceTint::CalculateMapLamps();

		CFinalSunDlg::Instance->MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
		auto tmp = CIsoView::CurrentCommand->Command;
		if (CTileSetBrowserFrameExt::TileSetBrowserView_Instance->CurrentMode == 1)
		{
			HWND hParent = CFinalSunDlg::Instance->MyViewFrame.pTileSetBrowserFrame->DialogBar.GetSafeHwnd();
			HWND hTileComboBox = ::GetDlgItem(hParent, 1366);
			::SendMessage(hParent, WM_COMMAND, MAKEWPARAM(1366, CBN_SELCHANGE), (LPARAM)hTileComboBox);
			CIsoView::CurrentCommand->Command = tmp;
		}
	}

	CIsoViewExt::ReInitializingDDraw = false;

	return 0;
}

DEFINE_HOOK(461766, CIsoView_OnLButtonDown_DragObjects, 5)
{
	auto pThis = CIsoViewExt::GetExtension();
	if (CIsoView::CurrentCommand->Command != 0 || pThis->LeftButtonDoubleClick_8C != FALSE || pThis->Drag == TRUE)
	{
		return 0x461964;
	}
	if (!pThis->Drag)
	{
		pThis->DragCell = pThis->StartCell;
	}
	int pos = CMapData::Instance->GetCoordIndex(pThis->DragCell.X, pThis->DragCell.Y);
	auto cell = CMapData::Instance->TryGetCellAt(pos);
	pThis->CurrentCellObjectIndex = -1;
	pThis->CurrentCellObjectType = -1;
	if (CIsoViewExt::DrawInfantries)
	{
		if (!ExtConfigs::InfantrySubCell_Edit)
		{
			pThis->CurrentCellObjectIndex = CMapDataExt::GetInfantryAt(pos);
		}
		else
		{
			pThis->CurrentCellObjectIndex = CIsoViewExt::GetSelectedSubcellInfantryIdx(pThis->DragCell.X, pThis->DragCell.Y);
		}
		if (pThis->CurrentCellObjectIndex != -1 && !Renderer::Infantries[pThis->CurrentCellObjectIndex].IsVisible())
			pThis->CurrentCellObjectIndex = -1;
		pThis->CurrentCellObjectType = 0;
	}
	if (CIsoViewExt::DrawAircrafts && pThis->CurrentCellObjectIndex < 0 && cell->Aircraft > -1)
	{
		pThis->CurrentCellObjectIndex = cell->Aircraft;
		if (!Renderer::Aircrafts[cell->Aircraft].IsVisible())
			pThis->CurrentCellObjectIndex = -1;
		pThis->CurrentCellObjectType = 2;
	}
	if (CIsoViewExt::DrawUnits && pThis->CurrentCellObjectIndex < 0 && cell->Unit > -1)
	{
		pThis->CurrentCellObjectIndex = cell->Unit;
		if (!Renderer::Vehicles[cell->Unit].IsVisible())
			pThis->CurrentCellObjectIndex = -1;
		pThis->CurrentCellObjectType = 3;
	}
	if (CIsoViewExt::DrawStructures && pThis->CurrentCellObjectIndex < 0)
	{
		pThis->CurrentCellObjectIndex = cell->Structure;
		pThis->CurrentCellObjectType = 1;
		if (cell->Structure < CMapDataExt::StructureIndexMap.size())
		{
			auto StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
			if (StrINIIndex != -1)
			{
				if (!Renderer::Buildings[cell->Structure].IsVisible())
					pThis->CurrentCellObjectIndex = -1;
				else
				{
					const auto &objRender = CMapDataExt::BuildingRenderDatasFix[StrINIIndex];
					pThis->DragCell.X = objRender.X;
					pThis->DragCell.Y = objRender.Y;
				}
			}
			else
			{
				pThis->CurrentCellObjectIndex = -1;
			}
		}
		else
		{
			pThis->CurrentCellObjectIndex = -1;
		}
	}
	if (CIsoViewExt::DrawTerrains && pThis->CurrentCellObjectIndex < 0)
	{
		pThis->CurrentCellObjectIndex = cell->Terrain;
		pThis->CurrentCellObjectType = 4;
	}
	if (CIsoViewExt::DrawWaypoints && pThis->CurrentCellObjectIndex < 0)
	{
		pThis->CurrentCellObjectIndex = cell->Waypoint;
		pThis->CurrentCellObjectType = 6;
	}
	if (CIsoViewExt::DrawCelltags && pThis->CurrentCellObjectIndex < 0)
	{
		pThis->CurrentCellObjectIndex = cell->CellTag;
		pThis->CurrentCellObjectType = 5;
	}
	if (CIsoViewExt::DrawBasenodes && pThis->CurrentCellObjectIndex < 0)
	{
		if (cell->BaseNode.BasenodeID > -1)
		{
			auto pCold = CMapDataExt::GetColdOrNull(pos);
			if (pCold && !pCold->BaseNodes.empty())
			{
				const auto &node = pCold->BaseNodes[0];
				pThis->CurrentCellObjectIndex = cell->BaseNode.BasenodeID;
				CIsoViewExt::CurrentCellObjectHouse = cell->BaseNode.House;
				pThis->DragCell.X = node.X;
				pThis->DragCell.Y = node.Y;
				pThis->CurrentCellObjectType = 8;
			}
		}
	}
	if (CIsoViewExt::DrawSmudges && pThis->CurrentCellObjectIndex < 0)
	{
		if (pos < CMapData::Instance->CellDataCount)
		{
			auto pCold = CMapDataExt::GetColdOrNull(pos);
			bool hasSmudgeParts = pCold != nullptr && !pCold->SmudgeParts.empty();
			pThis->CurrentCellObjectIndex = hasSmudgeParts ? pCold->SmudgeParts.back() : cell->Smudge;

			if (pThis->CurrentCellObjectIndex > -1
				&& static_cast<size_t>(pThis->CurrentCellObjectIndex) < CMapData::Instance->SmudgeDatas.size())
			{
				auto &data = CMapData::Instance->SmudgeDatas[pThis->CurrentCellObjectIndex];
				pThis->DragCell.X = data.Y;
				pThis->DragCell.Y = data.X;
				pThis->CurrentCellObjectType = 9;
			}
		}
	}
	if (CIsoViewExt::DrawAnnotations && pThis->CurrentCellObjectIndex < 0)
	{
		if (CMapDataExt::HasAnnotation(pos))
		{
			pThis->CurrentCellObjectIndex = pos;
			pThis->CurrentCellObjectType = 7;
		}
	}

	auto bound = CMapDataExt::IsBlueMapBound();
	if (bound && CMapDataExt::CellCannotDrag(pThis->DragCell.X, pThis->DragCell.Y))
	{
		pThis->CurrentCellObjectIndex = 0;
		pThis->CurrentCellObjectType = 10 + bound;
	}

	if (pThis->CurrentCellObjectIndex < 0)
	{
		return 0x461964;
	}
	pThis->Drag = TRUE;
	pThis->Moved = FALSE;
	return 0x46686A;
}

static UINT nLButtonUpFlags = 0;
DEFINE_HOOK(466970, CIsoView_OnLButtonUp_GetnFlags, 6)
{
	nLButtonUpFlags = R->Stack<UINT>(0x4);
	return 0;
}

DEFINE_HOOK(466DDE, CIsoView_OnLButtonUp_DragOthers, 7)
{
	auto isoView = CIsoView::GetInstance();
	auto &m_id = isoView->CurrentCellObjectIndex;
	auto &m_type = isoView->CurrentCellObjectType;
	int X = R->EBX();
	int Y = R->EDI();
	// annotation
	if (m_type == 7)
	{
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Annotation);

		int oldX = CMapData::Instance->GetXFromCoordIndex(m_id);
		int oldY = CMapData::Instance->GetYFromCoordIndex(m_id);
		ppmfc::CString key;
		key.Format("%d", oldX * 1000 + oldY);
		if (CINIExt::CurrentDocument->KeyExists("Annotations", key))
		{
			auto value = CINIExt::CurrentDocument->GetString("Annotations", key);
			if (nLButtonUpFlags != MK_SHIFT)
			{
				auto &cellExt = CMapDataExt::CellDataExts[CMapData::Instance->GetCoordIndex(oldX, oldY)];
				cellExt.HasAnnotation = false;
				CINIExt::CurrentDocument->DeleteKey("Annotations", key);
			}
			key.Format("%d", X * 1000 + Y);
			CINIExt::CurrentDocument->WriteString("Annotations", key, value);
			auto &cellExt = CMapDataExt::CellDataExts[CMapData::Instance->GetCoordIndex(X, Y)];
			cellExt.HasAnnotation = true;
		}
		m_id = -1;
		m_type = -1;
	}
	// base nodes
	if (m_type == 8)
	{
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Basenode);
		char key[10];
		sprintf(key, "%03d", m_id);
		if (CINIExt::CurrentDocument->KeyExists(CIsoViewExt::CurrentCellObjectHouse, key))
		{
			auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetString(CIsoViewExt::CurrentCellObjectHouse, key), 2);
			ppmfc::CString value;
			value.Format("%s,%d,%d", atoms[0], Y, X);
			if (nLButtonUpFlags == MK_SHIFT)
			{
				int nodeCount = CINIExt::CurrentDocument->GetInteger(CIsoViewExt::CurrentCellObjectHouse, "NodeCount");
				if (nodeCount < 1000)
				{
					for (int i = 0; i < 1000; ++i)
					{
						sprintf(key, "%03d", i);
						if (!CINIExt::CurrentDocument->KeyExists(CIsoViewExt::CurrentCellObjectHouse, key))
						{
							break;
						}
					}
					char count[10];
					sprintf(count, "%d", nodeCount + 1);
					CINIExt::CurrentDocument->WriteString(CIsoViewExt::CurrentCellObjectHouse, "NodeCount", count);
				}
			}
			CINIExt::CurrentDocument->WriteString(CIsoViewExt::CurrentCellObjectHouse, key, value);
			CMapData::Instance->UpdateFieldBasenodeData(false);
		}
		m_id = -1;
		m_type = -1;
	}
	// smudges
	if (m_type == 9)
	{
		if (m_id > -1 && static_cast<size_t>(m_id) < CMapData::Instance->SmudgeDatas.size())
		{
			CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Smudge);
			auto smudge = CMapData::Instance->SmudgeDatas[m_id];
			smudge.X = Y;
			smudge.Y = X;
			if (nLButtonUpFlags != MK_SHIFT)
				CMapData::Instance->DeleteSmudgeData(m_id);
			CMapData::Instance->SetSmudgeData(&smudge);
		}
		m_id = -1;
		m_type = -1;
	}
	// bounds
	if (m_type > 10)
	{
		int height = CMapData::Instance->TryGetCellAt(X, Y)->Height;
		Y -= height / 2;
		X -= height / 2;
		const int& mapwidth = CMapData::Instance->Size.Width;
		const int& mapheight = CMapData::Instance->Size.Height;

		int& mpL = CMapData::Instance->LocalSize.Left;
		int& mpT = CMapData::Instance->LocalSize.Top;
		int& mpW = CMapData::Instance->LocalSize.Width;
		int& mpH = CMapData::Instance->LocalSize.Height;

		int y1 = mpT + mpL - 2;
		int x1 = mapwidth + mpT - mpL - 3;

		int y4 = mpT + mpL + mpW - 2 + mpH + 4;
		int x4 = mapwidth - mpL - mpW + mpT - 3 + mpH + 4;

		int yr1 = 1;
		int xr1 = mapwidth;

		int yr4 = mapheight + mapwidth - 1;
		int xr4 = mapheight;

		if (x1 - y1 > x4 - y4 && x1 + y1 < x4 + y4)
		{
			int x2 = (x1 + y1 + x4 - y4) / 2;
			int y2 = (x1 + y1 - x4 + y4) / 2;
			int x3 = (x4 + y4 + x1 - y1) / 2;
			int y3 = (x4 + y4 - x1 + y1) / 2;

			auto updateINI = [&]()
			{
				FString size;
				size.Format("%d,%d,%d,%d", mpL, mpT, mpW, mpH);
				CINIExt::CurrentDocument->WriteString("Map", "LocalSize", size);
				if (IsWindowVisible(CFinalSunDlg::Instance->MapD))
				{
					auto dlg = GetDlgItem(CFinalSunDlg::Instance->MapD, 1045);
					SetWindowText(dlg, size);
				}
			};

			if (m_type == 11)
			{
				if (X - Y > x2 - y2 + 1 && X - Y < xr1 - yr1)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x1 - y1 - X + Y + 1) / 2;
					mpL += dl;
					mpW -= dl;
					updateINI();
				}
			}
			else if (m_type == 13)
			{
				if (X - Y < x1 - y1 && X - Y > xr4 - yr4)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x2 - y2 - X + Y + 1) / 2;
					mpW += dl;
					updateINI();
				}
			}
			else if (m_type == 12)
			{
				if (X + Y < x4 + y4 - 1 && X + Y > xr1 + yr1)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dt = (x1 + y1 - X - Y) / 2;
					mpT -= dt;
					mpH += dt;
					updateINI();
				}
			}
			else if (m_type == 14)
			{
				if (X + Y < xr4 + yr4 - 1 && X + Y > x1 + y1)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dt = (x4 + y4 - X - Y) / 2;
					mpH -= dt;
					updateINI();
				}
			}
			else if (m_type == 15)
			{
				if (X - Y > x2 - y2 + 1 && X - Y < xr1 - yr1 && X + Y < x4 + y4 - 1 && X + Y > xr1 + yr1)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x1 - y1 - X + Y + 1) / 2;
					mpL += dl;
					mpW -= dl;
					int dt = (x1 + y1 - X - Y) / 2;
					mpT -= dt;
					mpH += dt;
					updateINI();
				}
			}
			else if (m_type == 16)
			{
				if (X + Y < x4 + y4 - 1 && X + Y > xr1 + yr1 && X - Y < x1 - y1 && X - Y > xr4 - yr4)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x2 - y2 - X + Y + 1) / 2;
					mpW += dl;
					int dt = (x1 + y1 - X - Y) / 2;
					mpT -= dt;
					mpH += dt;
					updateINI();
				}
			}
			else if (m_type == 17)
			{
				if (X - Y > x2 - y2 + 1 && X - Y < xr1 - yr1 && X + Y < xr4 + yr4 - 1 && X + Y > x1 + y1)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x1 - y1 - X + Y + 1) / 2;
					mpL += dl;
					mpW -= dl;
					int dt = (x4 + y4 - X - Y) / 2;
					mpH -= dt;
					updateINI();
				}
			}
			else if (m_type == 18)
			{
				if (X + Y < xr4 + yr4 - 1 && X + Y > x1 + y1 && X - Y < x1 - y1 && X - Y > xr4 - yr4)
				{
					CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::LocalSize);
					int dl = (x2 - y2 - X + Y + 1) / 2;
					mpW += dl;
					int dt = (x4 + y4 - X - Y) / 2;
					mpH -= dt;
					updateINI();
				}
			}
		}
		m_id = -1;
		m_type = -1;
		X += height / 2;
		Y += height / 2;
	}
	return 0;
}

DEFINE_HOOK(466E00, CIsoView_OnLButtonUp_DragFacing, 7)
{
    const int objectType = static_cast<int>(R->EAX());
    if (objectType >= 3 && objectType <= 5
        && !CIsoViewExt::CheckPackedCell(R->EBX(), R->EDI()))
        return 0x467682;
	if (nLButtonUpFlags == MK_CONTROL)
	{
		auto Map = &CMapData::Instance();
		auto isoView = CIsoView::GetInstance();
		auto m_id = isoView->CurrentCellObjectIndex;
		auto m_type = isoView->CurrentCellObjectType;

		int X = R->EBX();
		int Y = R->EDI();
		MapCoord newMapCoord = {X, Y};

		// order: inf unit air str
		if (m_type == 0)
		{
			CInfantryData infantry;
			CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Infantry);
			Map->GetInfantryData(m_id, infantry);
			auto oldMapCoord = MapCoord{atoi(infantry.X), atoi(infantry.Y)};
			infantry.Facing = CMapDataExt::GetFacing(oldMapCoord, newMapCoord, infantry.Facing, ExtConfigs::ExtFacings_Drag ? 32 : 8);
			Map->DeleteInfantryData(m_id);
			Map->SetInfantryData(&infantry, NULL, NULL, 0, -1);
		}
		else if (m_type == 3)
		{
			CUnitData unit;
			CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Unit);
			Map->GetUnitData(m_id, unit);
			auto oldMapCoord = MapCoord{atoi(unit.X), atoi(unit.Y)};
			unit.Facing = CMapDataExt::GetFacing(oldMapCoord, newMapCoord, unit.Facing, ExtConfigs::ExtFacings_Drag ? 32 : 8);
			Map->DeleteUnitData(m_id);
			Map->SetUnitData(&unit, NULL, NULL, 0, "");
		}
		else if (m_type == 2)
		{
			CAircraftData aircraft;
			CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Aircraft);
			Map->GetAircraftData(m_id, aircraft);
			auto oldMapCoord = MapCoord{atoi(aircraft.X), atoi(aircraft.Y)};
			aircraft.Facing = CMapDataExt::GetFacing(oldMapCoord, newMapCoord, aircraft.Facing, ExtConfigs::ExtFacings_Drag ? 32 : 8);
			Map->DeleteAircraftData(m_id);
			Map->SetAircraftData(&aircraft, NULL, NULL, 0, "");
		}
		else if (m_type == 1)
		{
			TempValueHolder<bool> skipCheck(CMapDataExt::SkipBuildingOverlappingCheck, true);
			CBuildingData structure;
			CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Building);
			Map->GetBuildingData(m_id, structure);
			auto oldMapCoord = MapCoord{atoi(structure.X), atoi(structure.Y)};
			structure.Facing = CMapDataExt::GetFacing(oldMapCoord, newMapCoord, structure.Facing, ExtConfigs::ExtFacings_Drag ? 32 : 8);
			Map->DeleteBuildingData(m_id);
			Map->SetBuildingData(&structure, NULL, NULL, 0, "");
		}

		return 0x467682;
	}

	return 0;
}

DEFINE_HOOK(45EBE0, CIsoView_OnCommand_ConfirmTube, 7)
{
	if (CIsoViewExt::IsPressingTube)
	{
		if (CIsoViewExt::TubeNodes.front() == CIsoViewExt::TubeNodes.back())
			return 0;

		((CIsoViewExt *)CIsoView::GetInstance())->ConfirmTube(CIsoView::CurrentCommand->Type == 0);

		CIsoViewExt::IsPressingTube = false;
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
		return 0x45EDB6;
	}
	return 0;
}

DEFINE_HOOK(45C850, CIsoView_OnMouseMove_Delete, 5)
{
	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);

	auto makeOrAppendRecord = [](int recordType)
	{
		if (!ObjectRecord::ObjectRecord_HoldingPtr)
			ObjectRecord::ObjectRecord_HoldingPtr = CMapDataExt::MakeObjectRecord(recordType, true);
		else
			ObjectRecord::ObjectRecord_HoldingPtr->appendRecord(recordType);
	};

	for (int gx = point.X - pIsoView->BrushSizeX / 2; gx <= point.X + pIsoView->BrushSizeX / 2; gx++)
	{
		for (int gy = point.Y - pIsoView->BrushSizeY / 2; gy <= point.Y + pIsoView->BrushSizeY / 2; gy++)
		{
			if (!CMapDataExt::IsCoordInFullMap(gx, gy))
				continue;

			int nIndex = CMapData::Instance->GetCoordIndex(gx, gy);
			const auto &CellData = CMapData::Instance->CellDatas[nIndex];

			if (CellData.Structure != -1)
			{
				const bool validStructure =
					CellData.Structure < CMapDataExt::StructureIndexMap.size()
					&& CMapDataExt::StructureIndexMap[CellData.Structure] != -1;

				if (CIsoViewExt::DrawStructures
					&& (!validStructure || Renderer::Buildings[CellData.Structure].IsVisible()))
				{
					makeOrAppendRecord(ObjectRecord::RecordType::Building);
					CMapData::Instance->DeleteBuildingData(CellData.Structure);
				}
			}

			if (CIsoViewExt::DrawInfantries)
			{
				if (ExtConfigs::InfantrySubCell_Edit &&
					pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1)
				{
					int idx = CIsoViewExt::GetSelectedSubcellInfantryIdx(point.X, point.Y);
					if (idx != -1 && Renderer::Infantries[idx].IsVisible())
					{
						makeOrAppendRecord(ObjectRecord::RecordType::Infantry);
						CMapData::Instance->DeleteInfantryData(idx);
					}
				}
				else
				{
					for (int i = 0; i < 3; ++i)
					{
						const int idx = CellData.Infantry[i];
						if (idx != -1 && Renderer::Infantries[idx].IsVisible())
						{
							makeOrAppendRecord(ObjectRecord::RecordType::Infantry);
							CMapData::Instance->DeleteInfantryData(idx);
						}
					}
				}
			}
			if (CIsoViewExt::DrawUnits && CellData.Unit != -1
				&& Renderer::Vehicles[CellData.Unit].IsVisible())
			{
				makeOrAppendRecord(ObjectRecord::RecordType::Unit);
				CMapData::Instance->DeleteUnitData(CellData.Unit);
			}

			if (CIsoViewExt::DrawAircrafts && CellData.Aircraft != -1
				&& Renderer::Aircrafts[CellData.Aircraft].IsVisible())
			{
				makeOrAppendRecord(ObjectRecord::RecordType::Aircraft);
				CMapData::Instance->DeleteAircraftData(CellData.Aircraft);
			}

			if (CIsoViewExt::DrawTerrains && CellData.Terrain != -1)
			{
				makeOrAppendRecord(ObjectRecord::RecordType::Terrain);
				CMapData::Instance->DeleteTerrainData(CellData.Terrain);
			}

			if (CIsoViewExt::DrawSmudges && CellData.Smudge != -1)
			{
				makeOrAppendRecord(ObjectRecord::RecordType::Smudge);
				CMapData::Instance->DeleteSmudgeData(CellData.Smudge);
			}
		}
	}
	::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);

	return 0x45C961;
}

DEFINE_HOOK(45EC1A, CIsoView_OnCommand_HandleProperty, A)
{
	auto pIsoView = CIsoView::GetInstance();
	auto &coord = pIsoView->StartCell;
	auto cell = CMapData::Instance->TryGetCellAt(coord.X, coord.Y);
	int pos = CMapData::Instance->GetCoordIndex(coord.X, coord.Y);

	int index = -1;
	int type = -1;
	if (CIsoViewExt::DrawInfantries)
	{
		if (!ExtConfigs::InfantrySubCell_Edit)
		{
			index = CMapDataExt::GetInfantryAt(pos);
		}
		else
		{
			index = CIsoViewExt::GetSelectedSubcellInfantryIdx(pIsoView->StartCell.X, pIsoView->StartCell.Y);
		}
		if (index != -1 && !Renderer::Infantries[index].IsVisible())
			index = -1;
		type = 0;
	}
	if (CIsoViewExt::DrawAircrafts && index < 0 && cell->Aircraft > -1)
	{
		index = cell->Aircraft;
		if (!Renderer::Aircrafts[cell->Aircraft].IsVisible())
			index = -1;
		type = 2;
	}
	if (CIsoViewExt::DrawUnits && index < 0 && cell->Unit > -1)
	{
		index = cell->Unit;
		if (!Renderer::Vehicles[cell->Unit].IsVisible())
			index = -1;
		type = 3;
	}
	if (CIsoViewExt::DrawStructures && index < 0 && cell->Structure > -1)
	{
		index = cell->Structure;
		type = 1;
		if (cell->Structure < CMapDataExt::StructureIndexMap.size())
		{
			auto StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
			if (StrINIIndex != -1 && Renderer::Buildings[cell->Structure].IsVisible())
			{
				const auto &objRender = CMapDataExt::BuildingRenderDatasFix[StrINIIndex];
				pIsoView->StartCell.X = objRender.X;
				pIsoView->StartCell.Y = objRender.Y;
			}
			else
			{
				index = -1;
			}
		}
		else
		{
			index = -1;
		}
	}
	if (index > -1 && type > -1)
	{
		if (type == 0 && !ExtConfigs::InfantrySubCell_Edit)
		{
			for (int i = 0; i < 3; ++i)
			{
				if (cell->Infantry[i] > -1)
					pIsoView->HandleProperties(cell->Infantry[i], 0);
			}
		}
		else
			pIsoView->HandleProperties(index, type);
	}

	if (pos < CMapData::Instance->CellDataCount)
	{
		ppmfc::CString key;
		key.Format("%d", coord.X * 1000 + coord.Y);
		if (CINIExt::CurrentDocument->KeyExists("Annotations", key))
		{
			if ((GetKeyState(VK_CONTROL) & 0x8000))
			{
				auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetString("Annotations", key), 6);
				ppmfc::CString value;
				bool folded = STDHelpers::IsTrue(atoms[2]);
				for (int i = 0; i < atoms.size(); ++i)
				{
					if (i != 0)
						value += ",";
					if (i != 2)
						value += atoms[i];
					else
					{
						if (folded)
							value += "no";
						else
							value += "yes";
					}
				}
				CINIExt::CurrentDocument->WriteString("Annotations", key, value);
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
			}
			else
			{
				CViewObjectsExt::AddAnnotation(coord.X, coord.Y);
			}
		}
	}

	return 0x45ED9E;
}

DEFINE_HOOK(46CB77, CIsoView_DrawMouseAttachedStuff_Overlay_1, 6)
{
	GET(int, dwPos, ESI);

	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	auto pMapData = CMapDataExt::GetExtension();
	int X = CMapData::Instance->GetXFromCoordIndex(dwPos);
	int Y = CMapData::Instance->GetYFromCoordIndex(dwPos);
	for (int i = 0; i < pIsoView->BrushSizeX; i++)
	{
		for (int e = 0; e < pIsoView->BrushSizeY; e++)
		{
			if (!pMapData->IsCoordInMap(i + X, e + Y))
				continue;

			int curPos = dwPos + i + e * pMapData->MapWidthPlusHeight;
			int curground = pMapData->GetSafeTileIndex(pMapData->GetCellAt(curPos)->TileIndex);

			pMapData->SetNewOverlayAt(curPos, CIsoView::CurrentCommand->Overlay);
			pMapData->SetOverlayDataAt(curPos, 0);
			pIsoView->HandleTrail(i + X, e + Y);
		}
	}

	return 0x46CC86;
}

DEFINE_HOOK(46CC03, CIsoView_DrawMouseAttachedStuff_Overlay_2, 5)
{
	GET(int, pos, ESI);
	GET(int, i, EBP);
	GET(int, e, EDI);
	CMapDataExt::GetExtension()->SetNewOverlayAt(pos + i + e * CMapData::Instance->MapWidthPlusHeight, CIsoView::CurrentCommand->Overlay);
	return 0x46CC21;
}

DEFINE_HOOK(46CC5C, CIsoView_DrawMouseAttachedStuff_Overlay_3, 5)
{
	GET(int, pos, ESI);
	CMapDataExt::GetExtension()->SetNewOverlayAt(pos, CIsoView::CurrentCommand->Overlay);
	return 0x46CC86;
}

DEFINE_HOOK(46C290, CIsoView_DrawMouseAttachedStuff_EraseOverlay, 5)
{
	GET_STACK(const int, X, STACK_OFFS(0x94, -0x4));
	GET_STACK(const int, Y, STACK_OFFS(0x94, -0x8));
	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	for (int gx = X - pIsoView->BrushSizeX / 2; gx <= X + pIsoView->BrushSizeX / 2; gx++)
	{
		for (int gy = Y - pIsoView->BrushSizeY / 2; gy <= Y + pIsoView->BrushSizeY / 2; gy++)
		{
			int pos = CMapDataExt::GetExtension()->GetCoordIndex(gx, gy);
			CMapDataExt::GetExtension()->SetNewOverlayAt(pos, 0xFFFF);
			CMapDataExt::GetExtension()->SetOverlayDataAt(pos, 0xFF);

			pIsoView->HandleTrail(gx - 1, gy - 1);
			pIsoView->HandleTrail(gx + 1, gy - 1);
			pIsoView->HandleTrail(gx - 1, gy + 1);
			pIsoView->HandleTrail(gx + 1, gy + 1);
			pIsoView->HandleTrail(gx - 0, gy - 1);
			pIsoView->HandleTrail(gx + 0, gy + 1);
			pIsoView->HandleTrail(gx - 1, gy + 0);
			pIsoView->HandleTrail(gx + 1, gy + 0);
		}
	}
	return 0x46CC86;
}

DEFINE_HOOK(46C38B, CIsoView_DrawMouseAttachedStuff_Ore, 9)
{
	GET(int, param, EAX);
	GET(int, dwPos, ESI);

	constexpr int GEM_DEAFULT = 30;
	constexpr int ORE_DEAFULT = 112;
	constexpr int ORE2_DEAFULT = VINIFERA_BEGIN;
	constexpr int ORE3_DEAFULT = ABOREUS_BEGIN;
	constexpr std::array<int, RIPARIUS_END - RIPARIUS_BEGIN> ORES = []
	{
		std::array<int, RIPARIUS_END - RIPARIUS_BEGIN> v{};
		for (int i = 0; i < RIPARIUS_END - RIPARIUS_BEGIN; ++i)
			v[i] = RIPARIUS_BEGIN + i;
		return v;
	}();
	constexpr std::array<int, CRUENTUS_END - CRUENTUS_BEGIN> GEMS = []
	{
		std::array<int, CRUENTUS_END - CRUENTUS_BEGIN> v{};
		for (int i = 0; i < CRUENTUS_END - CRUENTUS_BEGIN; ++i)
			v[i] = CRUENTUS_BEGIN + i;
		return v;
	}();
	constexpr std::array<int, VINIFERA_END - VINIFERA_BEGIN> ORE2S = []
	{
		std::array<int, VINIFERA_END - VINIFERA_BEGIN> v{};
		for (int i = 0; i < VINIFERA_END - VINIFERA_BEGIN; ++i)
			v[i] = VINIFERA_BEGIN + i;
		return v;
	}();
	constexpr std::array<int, ABOREUS_END - ABOREUS_BEGIN> ORE3S = []
	{
		std::array<int, ABOREUS_END - ABOREUS_BEGIN> v{};
		for (int i = 0; i < ABOREUS_END - ABOREUS_BEGIN; ++i)
			v[i] = ABOREUS_BEGIN + i;
		return v;
	}();

	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	auto pMapData = CMapDataExt::GetExtension();
	int X = CMapData::Instance->GetXFromCoordIndex(dwPos);
	int Y = CMapData::Instance->GetYFromCoordIndex(dwPos);
	// ore
	if (param == 2 || param == 3 || param == 6 || param == 7)
	{
		int i, e;
		for (i = 0; i < pIsoView->BrushSizeX; i++)
		{
			for (e = 0; e < pIsoView->BrushSizeY; e++)
			{
				if (!pMapData->IsCoordInMap(i + X, e + Y))
					continue;

				int curPos = dwPos + i + e * pMapData->MapWidthPlusHeight;
				auto cell = pMapData->GetCellAt(curPos);
				int curground = pMapData->GetSafeTileIndex(cell->TileIndex);
				auto &tileData = pMapData->TileData[curground];

				if (tileData.AllowTiberium && tileData.TileBlockDatas[cell->TileSubIndex].RampType == 0)
				{
					int targetOre;
					if (param == 2)
					{
						targetOre = ExtConfigs::ObjectBrowser_Ore_RandomPlacement ? STDHelpers::RandomSelectArray(ORES) : ORE_DEAFULT;
					}
					else if (param == 3)
					{
						targetOre = ExtConfigs::ObjectBrowser_Ore_RandomPlacement ? STDHelpers::RandomSelectArray(GEMS) : GEM_DEAFULT;
					}
					else if (param == 6)
					{
						targetOre = ExtConfigs::ObjectBrowser_Ore_RandomPlacement ? STDHelpers::RandomSelectArray(ORE2S) : ORE2_DEAFULT;
					}
					else if (param == 7)
					{
						targetOre = ExtConfigs::ObjectBrowser_Ore_RandomPlacement ? STDHelpers::RandomSelectArray(ORE3S) : ORE3_DEAFULT;
					}

					pMapData->SetNewOverlayAt(curPos, targetOre);
					pMapData->SetOverlayDataAt(curPos, 5);
				}
			}
		}
	}

	return 0x46CA82;
}

DEFINE_HOOK(46CB19, CIsoView_DrawMouseAttachedStuff_VeinholeMonster_SetHeight, 5)
{
	GET(int, pos, ESI);

	int x = CMapData::Instance->GetXFromCoordIndex(pos);
	int y = CMapData::Instance->GetYFromCoordIndex(pos);

	bool allMorphable = true;
	int gx, gy;
	for (gx = x - 1; gx <= x + 1; gx++)
	{
		for (gy = y - 1; gy <= y + 1; gy++)
		{
			if (!CMapData::Instance->IsCoordInMap(gx, gy))
				continue;

			auto cell = CMapData::Instance->GetCellAt(gx, gy);
			auto tileIndex = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
			allMorphable = CMapDataExt::TileData[tileIndex].Morphable;
			if (!allMorphable)
				break;
		}
	}
	if (allMorphable)
	{
		int basicHeight = CMapDataExt::TryGetCellAt(x, y)->Height - 1;
		for (gx = x - 1; gx <= x + 1; gx++)
		{
			for (gy = y - 1; gy <= y + 1; gy++)
			{
				CMapDataExt::GetExtension()->SetHeightAt(gx, gy, basicHeight);
			}
		}
		for (gx = x - 2; gx <= x + 2; gx++)
		{
			for (gy = y - 2; gy <= y + 2; gy++)
			{
				CMapDataExt::CreateSlopeAt(gx, gy);
			}
		}
	}
	else
	{
		auto cell = CMapDataExt::TryGetCellAt(x, y);
		CMapDataExt::GetExtension()->SetHeightAt(x, y, cell->Height - 1);
	}

	return 0x46CC86;
}

DEFINE_HOOK(46CBDC, CIsoView_DrawMouseAttachedStuff_Overlay_TerrainBrowser, 5)
{
	GET(int, param, EAX);
	GET(int, dwPos, ESI);
	if (param == 33)
	{
		auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
		auto pMapData = CMapDataExt::GetExtension();
		int X = pMapData->GetXFromCoordIndex(dwPos);
		int Y = pMapData->GetYFromCoordIndex(dwPos);
		int i, e;
		for (i = 0; i < pIsoView->BrushSizeX; i++)
		{
			for (e = 0; e < pIsoView->BrushSizeY; e++)
			{
				if (!pMapData->IsCoordInMap(i + X, e + Y))
					continue;

				pMapData->SetNewOverlayAt(i + X, e + Y, CIsoView::CurrentCommand->Overlay, false);
				pMapData->SetNewOverlayDataAt(i + X, e + Y, CIsoView::CurrentCommand->OverlayData, false);
			}
		}
		return 0x46CC86;
	}
	return 0x46CC57;
}

DEFINE_HOOK(461A01, CIsoView_OnLButtonDown_PlaceTile, 6)
{
	GET_BASE(UINT, nFlags, 0x8);
	GET(int, x, EDI);
	GET(int, y, ESI);

	((CIsoViewExt *)CIsoView::GetInstance())->PlaceTileOnMouse(x, y, nFlags, !(IsPlacingTiles && ExtConfigs::UndoRedo_ShiftPlaceTile));

	return 0x4616D8;
}

DEFINE_HOOK(457336, CIsoView_OnMouseMove_PlaceTile, 6)
{
	GET_STACK(UINT, nFlags, STACK_OFFS(0x3D528, -0x4));
	GET(CIsoViewExt *, pIsoView, EBP);

	auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
	const int &x = point.X;
	const int &y = point.Y;
	CIsoView::CancelDraw = true;

	CMapDataExt::RecordingPreviewHistory = true;
	pIsoView->PlaceTileOnMouse(x, y, nFlags, true);

	CIsoView::CancelDraw = false;
	pIsoView->Draw();
	CMapDataExt::RecordingPreviewHistory = true;
	CMapData::Instance->DoUndo();
	pIsoView->Drag = FALSE;

	R->Stack(STACK_OFFS(0x3D528, 0x3D424), &pIsoView->Drag);
	return 0x45AEF6;
}

DEFINE_HOOK(45A081, CIsoView_OnMouseMove_Place_Enter_Overlay, 9)
{
	GET(int, command_param, EAX);
	switch (command_param)
	{
	case 3:
	case 6:
	case 7:
		return 0x45A08A;
	default:
		break;
	}
	return 0x45ACCA;
}

DEFINE_HOOK(45A08A, CIsoView_OnMouseMove_Place, 5)
{
	auto Map = CMapDataExt::GetExtension();
	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
	const int &x = point.X;
	const int &y = point.Y;
	TempValueHolder tmp(CMapDataExt::PlaceStructure_Preview, true);
	TempValueHolder skipUpdate(CMapDataExt::SkipUpdateMinimap, true);
	CMapDataExt::PlaceStructure_OldData.clear();

	constexpr int MapBlockSize = 32;
	constexpr int Padding = 4;
	constexpr int TotalSize = MapBlockSize + Padding;

	std::unique_ptr<CellData[]> oldData = std::make_unique<CellData[]>(TotalSize * TotalSize);
	WORD oldNewOverlay[TotalSize][TotalSize];
	int i, e;

	for (i = -Padding; i < MapBlockSize; i++)
	{
		for (e = -Padding; e < MapBlockSize; e++)
		{
			int ix = i + Padding;
			int ex = e + Padding;

			DWORD dwPos = i + x + (e + y) * Map->MapWidthPlusHeight;
			if (dwPos >= Map->CellDataCount || dwPos < 0)
				continue;

			auto &cur_fieldExt = Map->CellDataExts[dwPos];
			oldData[ix * TotalSize + ex] = *Map->GetCellAt(dwPos);
			oldNewOverlay[ix][ex] = cur_fieldExt.NewOverlay;
		}
	}
	int money = Map->MoneyCount;

	if (CViewObjectsExt::PlacingWall >= 0)
	{
		int overlay = CViewObjectsExt::PlacingWall / 5;
		int damageLevel = CViewObjectsExt::PlacingWall % 5 - 1;
		if (damageLevel == 3)
			damageLevel = -2;
		if (damageLevel == -1)
			damageLevel = 0;

		for (int i = 0; i < pIsoView->BrushSizeX; i++)
			for (int j = 0; j < pIsoView->BrushSizeY; j++)
				CMapDataExt::PlaceWallAt(Map->GetCoordIndex(x + i, y + j), overlay, damageLevel);
	}
	else
	{
		pIsoView->DrawMouseAttachedStuff(x, y);
	}
	::RedrawWindow(pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);

	auto RestoreCellRegion = [&](int i, int e)
	{
		int ix = i + Padding;
		int ex = e + Padding;

		DWORD dwPos = i + x + (e + y) * Map->MapWidthPlusHeight;
		if (dwPos >= Map->CellDataCount || dwPos < 0)
			return;

		auto cur_field = Map->GetCellAt(dwPos);
		auto &cur_fieldExt = Map->CellDataExts[dwPos];

		if (cur_field->Aircraft != oldData[ix * TotalSize + ex].Aircraft)
			Map->DeleteAircraftData(cur_field->Aircraft);

		for (int z = 0; z < 3; z++)
			if (cur_field->Infantry[z] != oldData[ix * TotalSize + ex].Infantry[z])
				Map->DeleteInfantryData(cur_field->Infantry[z]);

		if (cur_field->Structure != oldData[ix * TotalSize + ex].Structure)
			Map->DeleteBuildingData(cur_field->Structure);

		if (ExtConfigs::PlaceStructurePlaceUpgrade && oldData[ix * TotalSize + ex].Structure > -1)
		{
			auto StrINIIndex = CMapDataExt::StructureIndexMap[oldData[ix * TotalSize + ex].Structure];
			if (StrINIIndex != -1)
			{
				auto itr = CMapDataExt::PlaceStructure_OldData.find(StrINIIndex);
				if (itr != CMapDataExt::PlaceStructure_OldData.end())
				{
					CMapDataExt::BuildingRenderDatasFix[itr->first] = itr->second;
				}
			}
		}

		if (cur_field->Terrain != oldData[ix * TotalSize + ex].Terrain)
			Map->DeleteTerrainData(cur_field->Terrain);

		if (cur_field->Smudge != oldData[ix * TotalSize + ex].Smudge)
			Map->DeleteSmudgeData(cur_field->Smudge);

		if (cur_field->Unit != oldData[ix * TotalSize + ex].Unit)
			Map->DeleteUnitData(cur_field->Unit);

		if (cur_fieldExt.NewOverlay != oldNewOverlay[ix][ex])
			Map->SetNewOverlayAt(dwPos, oldNewOverlay[ix][ex], false);

		if (cur_field->OverlayData != oldData[ix * TotalSize + ex].OverlayData)
			Map->SetNewOverlayDataAt(dwPos, oldData[ix * TotalSize + ex].OverlayData, false);

		Map->DeleteTiberium(std::min(cur_fieldExt.NewOverlay, (word)0xFF), cur_field->OverlayData);
		Map->AssignCellData(Map->CellDatas[dwPos], oldData[ix * TotalSize + ex]);
		cur_fieldExt.NewOverlay = oldNewOverlay[ix][ex];
		Map->AddTiberium(std::min(cur_fieldExt.NewOverlay, (word)0xFF), cur_field->OverlayData);
	};

	RestoreCellRegion(0, 0);
	for (i = -Padding; i < MapBlockSize; i++)
	{
		for (e = -Padding; e < MapBlockSize; e++)
		{
			if (i == 0 && e == 0)
				continue;

			RestoreCellRegion(i, e);
		}
	}
	Map->MoneyCount = money;

	return 0x45AEF6;
}

DEFINE_HOOK(461B8E, CIsoView_PlaceTile_CustomWater, 5)
{
	R->EAX(CIsoViewExt::GetRandomTileIndex());
	return 0x461BB4;
}

DEFINE_HOOK(4C4480, CIsoView_SmoothTiberium, 5)
{
	GET_STACK(int, dwPos, 0x4);

	auto Map = CMapDataExt::GetExtension();
	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();

	auto &ovrl = Map->CellDataExts[dwPos].NewOverlay;
	auto &ovrld = Map->CellDatas[dwPos].OverlayData;

	if (!CMapDataExt::IsOre(ovrl))
		return 0x4C45E9;

	Map->DeleteTiberium(std::min(ovrl, (word)0xFF), ovrld);

	int i, e;
	int x, y;
	x = dwPos % Map->MapWidthPlusHeight;
	y = dwPos / Map->MapWidthPlusHeight;
	int count = 0;

	for (i = -1; i < 2; i++)
	{
		for (e = -1; e < 2; e++)
		{
			int xx = x + i;
			int yy = y + e;

			if (xx < 0 || xx >= Map->MapWidthPlusHeight || yy < 0 || yy >= Map->MapWidthPlusHeight)
				continue;

			int pos = Map->GetCoordIndex(xx, yy);
			auto &ovrl = Map->CellDataExts[pos].NewOverlay;

			count += CMapDataExt::IsOre(ovrl);
		}
	}
	if (count > 0)
	{
		static constexpr BYTE overlayLevels[]{0, 0, 1, 3, 4, 6, 7, 8, 10, 11};
		const BYTE data = overlayLevels[count];
		Map->CellDatas[dwPos].OverlayData = data;
		Map->NewOverlayData[y + x * CMapDataExt::X_PLUS_Y_LIMIT] = data;

		Map->AddTiberium(std::min(ovrl, (word)0xFF), data);
	}
	else
	{
		Map->AddTiberium(std::min(ovrl, (word)0xFF), ovrld);
	}
	return 0x4C45E9;
}

static inline bool commandHasBorderRange(int command, int x = 1919, int y = 810)
{
	switch (command)
	{
	case 20:
	case 21:
	case 0x1F:
	case 0x1E:
		return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
	case 0x1B:
	case 0x2:
	case 0:
		if (ExtConfigs::DisplayObjectsOutside && !CIsoView::GetInstance()->Drag)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 1:
		// delete overlays
		if (ExtConfigs::DisplayObjectsOutside && CIsoView::CurrentCommand->Type == 6 && CIsoView::CurrentCommand->Param == 1)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 5:
		// delete nodes
		if (ExtConfigs::DisplayObjectsOutside && CIsoView::CurrentCommand->Type == 2)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 3:
		// delete waypoint
		if (ExtConfigs::DisplayObjectsOutside && CIsoView::CurrentCommand->Type == 1)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 4:
		// delete celltag
		if (ExtConfigs::DisplayObjectsOutside && CIsoView::CurrentCommand->Type == 1)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 6:
		// delete tube
		if (ExtConfigs::DisplayObjectsOutside)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 0x1D:
		// add/delete multi-selection
		if (ExtConfigs::DisplayObjectsOutside &&
			(CIsoView::CurrentCommand->Type == 3 || CIsoView::CurrentCommand->Type == 4 || CIsoView::CurrentCommand->Type == 10 || CIsoView::CurrentCommand->Type == 11))
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	case 0x21:
		// delete annotation
		if (ExtConfigs::DisplayObjectsOutside && CIsoView::CurrentCommand->Type != 0)
			return (x == 1919 && y == 810) ? true : CMapDataExt::IsCoordInFullMap(x, y);
		break;
	default:
		break;
	}
	return false;
}

#pragma comment(lib, "imm32.lib")
DEFINE_HOOK(457223, CIsoView_OnMouseMove_MouseRange_1_DisableIME, 9)
{
	auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
	HIMC hIMC = ::ImmGetContext(pIsoView->GetSafeHwnd());
	if (hIMC)
	{
		::ImmAssociateContext(pIsoView->GetSafeHwnd(), NULL);
		::ImmReleaseContext(pIsoView->GetSafeHwnd(), hIMC);
	}

	if (CIsoView::CurrentCommand->Command != 0x26)
	{
		if (!CIsoViewExt::TwoPointDistance.empty())
		{
			if (CIsoViewExt::TwoPointDistance.back().Point1 != MapCoord{0, 0} && CIsoViewExt::TwoPointDistance.back().Point2 == MapCoord{0, 0})
			{
				CIsoViewExt::TwoPointDistance.back().Point1 = MapCoord{0, 0};
				CIsoViewExt::TwoPointDistance.back().Point2 = MapCoord{0, 0};
			}
		}
		if (CIsoViewExt::AxialSymmetryLine[0] != MapCoord{0, 0} && CIsoViewExt::AxialSymmetryLine[1] == MapCoord{0, 0})
		{
			CIsoViewExt::AxialSymmetryLine[0] = MapCoord{0, 0};
			CIsoViewExt::AxialSymmetryLine[1] = MapCoord{0, 0};
		}
	}

	GET(int, command, EDX);
	if (commandHasBorderRange(command))
		return 0x4572B9;
	return 0x457235;
}

DEFINE_HOOK(4572B9, CIsoView_OnMouseMove_MouseRange_2, 5)
{
	GET(int, X, EBX);
	GET(int, Y, ESI);
	if (CMapDataExt::IsCoordInFullMap(X, Y))
		return 0x4572E1;

	return 0x456EB6;
}

DEFINE_HOOK(4615F0, CIsoView_OnLButtonDown_MouseRange, 5)
{
	GET(int, command, ECX);
	GET(int, x, EDI);
	GET(int, y, ESI);
	if (commandHasBorderRange(command, x, y))
		return 0x461651;
	return 0x4615FA;
}

// DEFINE_HOOK(466C8E, CIsoView_OnLButtonUp_MouseRange, 5)
//{
//	GET(int, command, EDX);
//	if (commandHasBorderRange(command))
//		return 0x466CEC;
//	return 0x466C98;
// }

DEFINE_HOOK(459D50, CIsoView_OnMouseMove_CliffBack_Alt_1, 6)
{
	if (TheaterInfo::CurrentInfoHasCliff2 && CIsoView::GetInstance()->KeyboardAMode)
		CIsoViewExt::CliffBackAlt = true;
	return 0;
}

DEFINE_HOOK(459D7B, CIsoView_OnMouseMove_CliffBack_Alt__2, 7)
{
	CIsoViewExt::CliffBackAlt = false;
	return 0;
}

DEFINE_HOOK(459BFA, CIsoView_OnMouseMove_CliffFront_Alt__1, 7)
{
	if (TheaterInfo::CurrentInfoHasCliff2 && CIsoView::GetInstance()->KeyboardAMode)
		CIsoViewExt::CliffBackAlt = true;
	return 0;
}

DEFINE_HOOK(459C28, CIsoView_OnMouseMove_CliffFront_Alt_2, 7)
{
	CIsoViewExt::CliffBackAlt = false;
	return 0;
}

DEFINE_HOOK(41B250, CIsoView_DrawCliff_NewUrban, 7)
{
	if (CIsoViewExt::CliffBackAlt)
		R->Stack(0x14, TRUE);
	return 0;
}

DEFINE_HOOK(45EDC0, CIsoView_HandleProperties, 6)
{
	GET(CIsoView*, pThis, ECX);
	GET_STACK(int, index, 0x4);
	GET_STACK(int, type, 0x8);

	if (index < 0) return 0x4609B5;
	switch (type)
	{
	case 0:
	{
		CInfantryData data;
		CMapData::Instance->GetInfantryData(index, data);

		CNewPropertyInfantry dlg;
		dlg.CString_ObjectID = data.TypeID;
		dlg.CString_HealthPoint = data.Health;
		dlg.CString_Direction = data.Facing;
		dlg.CString_House = data.House;
		dlg.CString_VerteranStatus = data.VeterancyPercentage;
		dlg.CString_Group = data.Group;
		dlg.CString_OnBridge = data.IsAboveGround; 
		dlg.CString_AutoCreateNoRecruitable = data.AutoNORecruitType; 
		dlg.CString_State = data.Status;
		dlg.CString_Tag = data.Tag;
		dlg.CString_AutoCreateYesRecruitable = data.AutoYESRecruitType;

		bool accepted = dlg.DoModal();
		if (!accepted) return 0x4609B5;
		
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Infantry);
		data.Health = dlg.CString_HealthPoint;
		data.Facing = dlg.CString_Direction;
		data.House = dlg.CString_House;
		data.VeterancyPercentage = dlg.CString_VerteranStatus;
		data.Group = dlg.CString_Group;
		data.IsAboveGround = dlg.CString_OnBridge;
		data.AutoNORecruitType = dlg.CString_AutoCreateNoRecruitable;
		data.Status = dlg.CString_State;
		data.Tag = dlg.CString_Tag;
		data.AutoYESRecruitType = dlg.CString_AutoCreateYesRecruitable;

		CMapData::Instance->DeleteInfantryData(index);
		CMapData::Instance->SetInfantryData(&data, NULL, NULL, 0, -1);

		::RedrawWindow(pThis->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		break;
	}
	case 1:
	case 100: // get building data by ini index
	{
		CBuildingData data;
		if (type == 1)
			CMapData::Instance->GetBuildingData(index, data);
		else
			CMapDataExt::GetBuildingDataByIniID(index, data);

		CNewPropertyBuilding dlg;
		dlg.CString_HealthPoint = data.Health;
		dlg.CString_Direction = data.Facing;
		dlg.CString_House = data.House;
		dlg.CString_Tag = data.Tag;
		dlg.CString_Sellable = data.AISellable;
		dlg.CString_Rebuildable = data.AIRebuildable;
		dlg.CString_EnergySupport = data.PoweredOn;
		dlg.CString_UpgradeCount = data.Upgrades;
		dlg.CString_Spotlight = data.SpotLight;
		dlg.CString_Upgrade1 = data.Upgrade1;
		dlg.CString_Upgrade2 = data.Upgrade2;
		dlg.CString_Upgrade3 = data.Upgrade3;
		dlg.CString_AIRepairs = data.AIRepairable;
		dlg.CString_ShowName = data.Nominal;
		dlg.CString_ObjectID = data.TypeID;

		bool accepted = dlg.DoModal();
		if (!accepted) return 0x4609B5;
		
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Building);
		data.Health = dlg.CString_HealthPoint;
		data.Facing = dlg.CString_Direction;
		data.House = dlg.CString_House;
		data.Tag = dlg.CString_Tag;
		data.AISellable = dlg.CString_Sellable;
		data.AIRebuildable = dlg.CString_Rebuildable;
		data.PoweredOn = dlg.CString_EnergySupport;
		data.Upgrades = dlg.CString_UpgradeCount;
		data.SpotLight = dlg.CString_Spotlight;
		data.Upgrade1 = dlg.CString_Upgrade1;
		data.Upgrade2 = dlg.CString_Upgrade2;
		data.Upgrade3 = dlg.CString_Upgrade3;
		data.AIRepairable = dlg.CString_AIRepairs;
		data.Nominal = dlg.CString_ShowName;
		
		CMapDataExt::SkipBuildingOverlappingCheck = true;
		if (type != 1)
			CMapDataExt::DeleteBuildingByIniID = true;
		CMapData::Instance->DeleteBuildingData(index);
		if (type != 1)
			CMapDataExt::DeleteBuildingByIniID = false;
		CMapData::Instance->SetBuildingData(&data, NULL, NULL, 0, "");
		CMapDataExt::SkipBuildingOverlappingCheck = false;

		::RedrawWindow(pThis->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		break;
	}
	case 2:
	{
		CAircraftData data;
		CMapData::Instance->GetAircraftData(index, data);

		CNewPropertyAircraft dlg;
		dlg.CString_ObjectID = data.TypeID;
		dlg.CString_HealthPoint = data.Health;
		dlg.CString_Direction = data.Facing;
		dlg.CString_House = data.House;
		dlg.CString_Tag = data.Tag;
		dlg.CString_VeteranLevel = data.VeterancyPercentage;
		dlg.CString_Group = data.Group;
		dlg.CString_AutoCreateNoRecruitable = data.AutoNORecruitType;
		dlg.CString_AutoCreateYesRecruitable = data.AutoYESRecruitType;
		dlg.CString_State = data.Status;

		bool accepted = dlg.DoModal();
		if (!accepted) return 0x4609B5;
		
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Aircraft);
		data.Health = dlg.CString_HealthPoint;
		data.Facing = dlg.CString_Direction;
		data.House = dlg.CString_House;
		data.Tag = dlg.CString_Tag;
		data.VeterancyPercentage = dlg.CString_VeteranLevel;
		data.Group = dlg.CString_Group;
		data.AutoNORecruitType = dlg.CString_AutoCreateNoRecruitable;
		data.AutoYESRecruitType = dlg.CString_AutoCreateYesRecruitable;
		data.Status = dlg.CString_State;

		CMapData::Instance->DeleteAircraftData(index);
		CMapData::Instance->SetAircraftData(&data, NULL, NULL, 0, "");

		::RedrawWindow(pThis->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		break;
	}
	case 3:
	{
		CUnitData data;
		CMapData::Instance->GetUnitData(index, data);

		CNewPropertyUnit dlg;
		dlg.CString_ObjectID = data.TypeID;
		dlg.CString_HealthPoint = data.Health;
		dlg.CString_Direction = data.Facing;
		dlg.CString_House = data.House;
		dlg.CString_Tag = data.Tag;
		dlg.CString_VeteranLevel = data.VeterancyPercentage;
		dlg.CString_Group = data.Group;
		dlg.CString_OnBridge = data.IsAboveGround;
		dlg.CString_FollowerID = data.FollowsIndex;
		dlg.CString_AutoCreateNoRecruitable = data.AutoNORecruitType;
		dlg.CString_AutoCreateYesRecruitable = data.AutoYESRecruitType;
		dlg.CString_State = data.Status;

		bool accepted = dlg.DoModal();
		if (!accepted) return 0x4609B5;
		
		CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Unit);
		data.Health = dlg.CString_HealthPoint;
		data.Facing = dlg.CString_Direction;
		data.House = dlg.CString_House;
		data.Tag = dlg.CString_Tag;
		data.VeterancyPercentage = dlg.CString_VeteranLevel;
		data.Group = dlg.CString_Group;
		data.IsAboveGround = dlg.CString_OnBridge;
		data.FollowsIndex = dlg.CString_FollowerID;
		data.AutoNORecruitType = dlg.CString_AutoCreateNoRecruitable;
		data.AutoYESRecruitType = dlg.CString_AutoCreateYesRecruitable;
		data.Status = dlg.CString_State;

		CMapData::Instance->DeleteUnitData(index);
		CMapData::Instance->SetUnitData(&data, NULL, NULL, 0, "");

		::RedrawWindow(pThis->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		break;
	}
	}

	return 0x4609B5;
}

DEFINE_HOOK(466E50, CIsoView_OnLButtonUp_Drag_Infantry, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Infantry);
	return 0;
}

// building in CMapData/Hooks.cpp
// DEFINE_HOOK(467035, CIsoView_OnLButtonUp_Drag_Building, 5)
//{
//	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Building);
//	return 0;
//}

DEFINE_HOOK(467212, CIsoView_OnLButtonUp_Drag_Aircraft, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Aircraft);
	return 0;
}

DEFINE_HOOK(4673A2, CIsoView_OnLButtonUp_Drag_Unit, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Unit);
	return 0;
}

DEFINE_HOOK(467521, CIsoView_OnLButtonUp_Drag_Terrain, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Terrain);
	return 0;
}

DEFINE_HOOK(46759C, CIsoView_OnLButtonUp_Drag_Celltag, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Celltag);
	return 0;
}

DEFINE_HOOK(467615, CIsoView_OnLButtonUp_Drag_Waypoint, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Waypoint);
	return 0;
}

DEFINE_HOOK(45BFA6, CIsoView_OnMouseMove_Waypoint_Delete, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Waypoint, true);
	return 0;
}

namespace
{
    bool CanPlaceMorePlayerLocations()
    {
        auto& map = CMapData::Instance();
        return ExtConfigs::Vera20kPlayerLocations && map.FieldDataAllocated && map.IsMultiOnly()
            && map.MapWidthPlusHeight <= MapFormat::Vera20kMaxSpan;
    }

    bool ConfirmMorePlayerLocation(int nextId, int currentLimit)
    {
        if (nextId >= 0 && !MapFormat::PromotesExistingWaypoints(nextId, currentLimit))
            return true;

        const auto window = CFinalSunDlg::Instance->GetSafeHwnd();
        const auto title = Translations::TranslateOrDefault("StartpointsObList", "Player locations");
        if (nextId < 0)
        {
            ::MessageBoxA(window, Translations::TranslateOrDefault("Vera20k.NoFreePlayerLocation",
                "Waypoints 0 through 119 are all in use."), title, MB_OK | MB_ICONINFORMATION);
            return false;
        }
        auto message = Translations::TranslateOrDefault("Vera20k.ConfirmPlayerLocation",
            "Place waypoint %1 as a player location? Existing waypoints with lower IDs will also become player locations.");
        message.ReplaceNumString(1, STDHelpers::IntToString(nextId));
        return ::MessageBoxA(window, message, title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    }
}

void CIsoViewExt::SelectMorePlayerLocation()
{
    auto& command = CIsoView::CurrentCommand();
    command.Command = FACurrentCommand::Nothing;
    if (!CanPlaceMorePlayerLocations())
    {
        SetStatusBarText(Translations::TranslateOrDefault("Vera20k.MapSizeLimit",
            "VERA20k requires the map width plus height to be at most 1024."));
        return;
    }

    command.Command = PlaceMorePlayerLocationCommand;
    command.Type = 0;
    command.Param = 0;
}

bool CIsoViewExt::CheckPackedCell(int x, int y)
{
    if (MapFormat::CanPackCell(x, y))
        return true;

	MessageBeep(MB_ICONWARNING);
    SetStatusBarText(Translations::TranslateOrDefault("Vera20k.PackedCellLimit",
        "The low coordinate of a packed cell number must be below 1000."));
    return false;
}

void CIsoViewExt::PlaceMorePlayerLocation(int x, int y)
{
    auto& map = CMapData::Instance();
    if (!CanPlaceMorePlayerLocations() || !map.IsCoordInMap(x, y))
        return;

    if (!CheckPackedCell(x, y))
        return;
    if (map.GetCellAt(x, y)->Waypoint >= 0)
    {
        SetStatusBarText(Translations::TranslateOrDefault("Vera20k.OccupiedWaypointCell",
            "This cell already has a waypoint."));
        return;
    }

    auto& document = CINIExt::CurrentDocument();
    const auto cells = CMapDataExt::ReadPlayerWaypointCells(document);
    const int nextId = MapFormat::FirstUnusedPlayerStart(cells);
    if (!ConfirmMorePlayerLocation(nextId, CMapDataExt::GetPlayerWaypointLimit()))
        return;

    CMapDataExt::MakeObjectRecord(ObjectRecord::Waypoint | ObjectRecord::MaxPlayers);
    document.WriteString("Waypoints", STDHelpers::IntToString(nextId),
        STDHelpers::IntToString(x * MapFormat::PackedCellBase + y));
    document.WriteString("Basic", "MaxPlayers", STDHelpers::IntToString(nextId + 1));
    map.UpdateFieldWaypointData(false);
    CIsoView::GetInstance()->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}

DEFINE_HOOK(45BFE1, CIsoView_OnMouseMove_Waypoint_Add, 8)
{
	GET(int, pos, EAX);

	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Waypoint, true);
	if (!CMapData::Instance->IsMultiOnly())
	{
		CMapData::Instance->SetWaypointData("", pos);
	}
	else
	{
		int id = CMapDataExt::FirstOrdinaryWaypoint();
		ppmfc::CString key;
		key.Format("%d", id);
		while (CINIExt::CurrentDocument->KeyExists("Waypoints", key))
			key.Format("%d", ++id);
		CMapData::Instance->SetWaypointData(key, pos);
	}
	return 0x45C1A6;
}

DEFINE_HOOK(523A23, CWaypointID_GetFreeWaypoint, 6)
{
	if (CMapData::Instance->IsMultiOnly())
		R->ECX(CMapDataExt::FirstOrdinaryWaypoint());
	return 0;
}

DEFINE_HOOK(466562, CIsoView_OnLButtonDown_Waypoint_Add, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Waypoint);
	return 0;
}

DEFINE_HOOK(45C0CF, CIsoView_OnMouseMove_Waypoint_AddPlayerLocation, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Waypoint, true);
	auto deleteWaypoint = [](ppmfc::CString key)
	{
		if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
		{
			if (CINIExt::CurrentDocument->KeyExists("Waypoints", key))
			{
				const int packedCell = pSection->GetInteger(key);
				CINIExt::CurrentDocument->DeleteKey(pSection, key);
				CMapData::Instance->UpdateFieldWaypointData(false);
				CMapDataExt::RedrawWaypointAt(packedCell);
			}
		}
	};

	if (CMapData::Instance->IsMultiOnly())
	{
		GET(int, waypoint, ECX);
		ppmfc::CString key;
		key.Format("%d", waypoint - 3);
		deleteWaypoint(key);
	}
	else
	{
		deleteWaypoint("98");
		deleteWaypoint("99");
	}
	return 0;
}

DEFINE_HOOK(45C1C7, CIsoView_OnMouseMove_Celltag_Add, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Celltag, true);
	return 0;
}

DEFINE_HOOK(45C19B, CIsoView_OnMouseMove_Celltag_Delete, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Celltag, true);
	return 0;
}

DEFINE_HOOK(46661C, CIsoView_OnLButtonDown_Celltag_Add, 5)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Celltag);
	return 0;
}

DEFINE_HOOK(4667E8, CIsoView_OnLButtonDown_Celltag_Modify, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Celltag);
	return 0;
}

DEFINE_HOOK(466970, CIsoView_OnLButtonUp_ResetRecordStatus, 6)
{
	CIsoViewExt::HistoryRecord_IsHoldingLButton = false;
	ObjectRecord::ObjectRecord_HoldingPtr = nullptr;
	return 0;
}

DEFINE_HOOK(45C37D, CIsoView_OnMouseMove_Basenode_Add_Del_Building, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Basenode | ObjectRecord::RecordType::Building, true);
	return 0;
}

DEFINE_HOOK(45C813, CIsoView_OnMouseMove_Basenode_Delete, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Basenode, true);
	return 0;
}

DEFINE_HOOK(45C6D2, CIsoView_OnMouseMove_Basenode_Add, 6)
{
	CMapDataExt::MakeObjectRecord(ObjectRecord::RecordType::Basenode, true);
	return 0;
}

DEFINE_HOOK(456E90, CIsoView_OnMouseMove_ScrollInRendering, 6)
{
	if (CIsoViewExt::RenderingMap)
		return 0x456EC0;

	return 0;
}

DEFINE_HOOK(469520, CIsoView_GetOverlayDirection, 6)
{
	GET_STACK(int, x, 0x4);
	GET_STACK(int, y, 0x8);

	auto Map = CMapDataExt::GetExtension();
	const auto &dwIsoSize = Map->MapWidthPlusHeight;
	int p = -1;
	auto overlay = Map->GetOverlayAt(x + y * dwIsoSize);

	bool isWall = CViewObjectsExt::WallDamageStages.find(overlay) != CViewObjectsExt::WallDamageStages.end();

	auto isTrack = [](int type)
	{
		return (type >= OVRL_TRACK_BEGIN && type <= OVRL_TRACK_END);
	};

	if (isTrack(overlay))
	{
		p = 0;

		if (isTrack(Map->GetOverlayAt((x - 1) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 1) * dwIsoSize)))
			p = 0;
		else if (isTrack(Map->GetOverlayAt((x + 1) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x - 1) + (y + 1) * dwIsoSize)))
			p = 1;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 0) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 0) * dwIsoSize)))
			p = 2;
		else if (isTrack(Map->GetOverlayAt((x - 0) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 0) + (y + 1) * dwIsoSize)))
			p = 3;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 0) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 1) * dwIsoSize)))
			p = 4;
		else if (isTrack(Map->GetOverlayAt((x - 0) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 1) * dwIsoSize)))
			p = 5;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x - 0) + (y + 1) * dwIsoSize)))
			p = 6;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 0) * dwIsoSize)))
			p = 7;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 0) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y - 1) * dwIsoSize)))
			p = 8;
		else if (isTrack(Map->GetOverlayAt((x + 0) + (y + 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y - 1) * dwIsoSize)))
			p = 9;
		else if (isTrack(Map->GetOverlayAt((x - 0) + (y - 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x - 1) + (y + 1) * dwIsoSize)))
			p = 10;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y + 1) * dwIsoSize)) && isTrack(Map->GetOverlayAt((x + 1) + (y + 0) * dwIsoSize)))
			p = 11;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 1) * dwIsoSize)))
			p = 0;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y + 1) * dwIsoSize)))
			p = 1;
		else if (isTrack(Map->GetOverlayAt((x - 1) + (y - 0) * dwIsoSize)))
			p = 2;
		else if (isTrack(Map->GetOverlayAt((x - 0) + (y - 1) * dwIsoSize)))
			p = 3;
		else if (isTrack(Map->GetOverlayAt((x + 1) + (y + 1) * dwIsoSize)))
			p = 0;
		else if (isTrack(Map->GetOverlayAt((x + 1) + (y - 1) * dwIsoSize)))
			p = 1;
		else if (isTrack(Map->GetOverlayAt((x + 1) + (y + 0) * dwIsoSize)))
			p = 2;
		else if (isTrack(Map->GetOverlayAt((x + 0) + (y + 1) * dwIsoSize)))
			p = 3;
	}
	else if (isWall && !ExtConfigs::DisableAutoConnectWall)
	{
		p = 0;
		auto overlayData = Map->GetOverlayDataAt(x + y * dwIsoSize);
		auto damageStage = overlayData / 16;
		damageStage = std::min(damageStage, CViewObjectsExt::WallDamageStages[overlay] - 1);

		bool dir1 = Map->GetOverlayAt(x - 1 + y * dwIsoSize) == overlay;
		bool dir2 = Map->GetOverlayAt(x + (y + 1) * dwIsoSize) == overlay;
		bool dir3 = Map->GetOverlayAt(x + 1 + y * dwIsoSize) == overlay;
		bool dir4 = Map->GetOverlayAt(x + (y - 1) * dwIsoSize) == overlay;

		if (dir1)
			p |= 1 + damageStage * 16;
		if (dir2)
			p |= 2 + damageStage * 16;
		if (dir3)
			p |= 4 + damageStage * 16;
		if (dir4)
			p |= 8 + damageStage * 16;
		if (!dir1 && !dir2 && !dir3 && !dir4)
			p = damageStage * 16;
	}

	R->EAX(p);

	return 0x4695E6;
}

DEFINE_HOOK(469B71, CIsoView_HandleTrail_Range, 8)
{
	R->Stack<int>(STACK_OFFS(0x14, -0x8), R->EBP() - 2);
	R->EBP(R->EBP() + 2);
	return 0x469B79;
}

DEFINE_HOOK(469BA5, CIsoView_HandleTrail_Track, A)
{
	if (!CIsoViewExt::EnableAutoTrack)
		return 0x469BC9;
	return 0;
}

DEFINE_HOOK(469BED, CIsoView_HandleTrail_Range_2, 8)
{
	R->Stack<int>(STACK_OFFS(0x14, -0x8), R->EBP() - 2);
	R->EBP(R->EBP() + 2);
	return 0x469BF5;
}

DEFINE_HOOK(469E70, CIsoView_UpdateStatusBar, 7)
{
	GET_STACK(int, X, 0x4);
	GET_STACK(int, Y, 0x8);

	if (CIsoView::CurrentCommand->Command == 10)
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("TilePlaceStatus",
																	   "Ctrl: Fill mode, Shift: continuous drawing, Ctrl+Shift: no auto smoothing of LAT or coast/shore, Alt: line tool, PageUp/Down: adjust painting height"));
		return 0x46AAA1;
	}
	else if (CIsoView::CurrentCommand->Command == 20)
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("CopyHelp",
																	   "Please specify the area that you want to be copied by clicking on the start and end position"));
		return 0x46AAA1;
	}
	else if (CIsoView::CurrentCommand->Command == 15)
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("FlattenGroundMessage",
																	   "Shift: Steep slope, Ctrl+Shift:  Ignore non-morphable tiles"));
		return 0x46AAA1;
	}
	else if (CIsoView::CurrentCommand->Command == 13 || CIsoView::CurrentCommand->Command == 14)
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("HeightenAndLowerTileMessage",
																	   "Ctrl: Create slope on the edges"));
		return 0x46AAA1;
	}
	else if (TheaterInfo::CurrentInfoHasCliff2 && (CIsoView::CurrentCommand->Command == 18 || CIsoView::CurrentCommand->Command == 19))
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("PressAToSwitchCliff",
																	   "Press key 'A' to switch cliff type"));
		return 0x46AAA1;
	}
	else if (CIsoView::CurrentCommand->Command == 0x22)
	{
		CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("DrawTunnelMessage",
																	   "Click to draw the tunnel, double-click to set the endpoint and finish editing. The length of the tunnel cannot exceed 100."));
		return 0x46AAA1;
	}
	else if (CIsoView::CurrentCommand->Command == 0x1E)
	{
		ppmfc::CString text = "";
		ppmfc::CString buffer;
		for (int i = 0; i < 10; ++i)
		{
			int ctIndex = CIsoView::CurrentCommand->Type;
			auto &info = CViewObjectsExt::TreeView_ConnectedTileMap[ctIndex];
			auto &tileSet = CViewObjectsExt::ConnectedTileSets[info.Index];
			if (tileSet.ToSetPress[i] > -1)
			{
				for (auto &[ctIndex2, info2] : CViewObjectsExt::TreeView_ConnectedTileMap)
				{
					if (info2.Index == tileSet.ToSetPress[i] && info2.Front == info.Front)
					{
						auto &tileSet2 = CViewObjectsExt::ConnectedTileSets[info2.Index];
						buffer.Format(Translations::TranslateOrDefault("PressNumberToSwitchConnectedType", "Press number key %d to switch to %s"), i, tileSet2.Name);
						if (tileSet2.WaterCliff)
						{
							buffer += " ";
							buffer += Translations::TranslateOrDefault("SwitchConnectedTypeIsWaterCliff", "(Water)");
						}
						buffer += ", ";
						text += buffer;
					}
				}
			}
		}
		if (text != "")
		{
			text.Delete(text.GetLength() - 2, 2);
			CIsoViewExt::SetStatusBarText(text);
			return 0x46AAA1;
		}
	}

	FString statusbar;

	int pos = CMapData::Instance->GetCoordIndex(X, Y);
	auto cell = CMapData::Instance->GetCellAt(pos);
	auto &cellExt = CMapDataExt::CellDataExts[pos];
	int tileIndex = CMapDataExt::GetSafeTileIndex(cell->TileIndex);

	if (tileIndex < CMapDataExt::TileDataCount && cell->TileSubIndex < CMapDataExt::TileData[tileIndex].TileBlockCount)
	{
		statusbar.Format(Translations::TranslateOrDefault("StatusBarText1", "Terrain type: %#x, height %d /"),
						 (int)CMapDataExt::TileData[tileIndex].TileBlockDatas[cell->TileSubIndex].TerrainType, cell->Height);
	}

	if (cellExt.NewOverlay != 0xFFFF)
	{
		statusbar += " ";
		FString plus;
		plus.Format(Translations::TranslateOrDefault("StatusBarText2", "Overlay: %#x, OverlayData %#x /"),
					cellExt.NewOverlay, cell->OverlayData);
		statusbar += plus;
	}

	if (cell->Structure > -1)
	{
		int StrINIIndex = CMapDataExt::StructureIndexMap[cell->Structure];
		if (StrINIIndex > -1)
		{
			CBuildingData obj;
			CMapDataExt::GetBuildingDataByIniID(StrINIIndex, obj);
			statusbar += " ";
			FString plus;
			plus.Format(Translations::TranslateOrDefault("StatusBarText3", "Structure: ID %d, %s (%s, %s) /"),
						StrINIIndex, CViewObjectsExt::QueryUIName(obj.TypeID, true), Miscs::ParseHouseName(obj.House, true), obj.TypeID);
			statusbar += plus;
		}
	}

	if (cell->Unit > -1)
	{
		CUnitData obj;
		CMapData::Instance->GetUnitData(cell->Unit, obj);
		statusbar += " ";
		FString plus;
		plus.Format(Translations::TranslateOrDefault("StatusBarText4", "Vehicle: ID %d, %s (%s, %s) /"),
					cell->Unit, CViewObjectsExt::QueryUIName(obj.TypeID, true), Miscs::ParseHouseName(obj.House, true), obj.TypeID);
		statusbar += plus;
	}

	if (cell->Aircraft > -1)
	{
		CAircraftData obj;
		CMapData::Instance->GetAircraftData(cell->Aircraft, obj);
		statusbar += " ";
		FString plus;
		plus.Format(Translations::TranslateOrDefault("StatusBarText5", "Aircraft: ID %d, %s (%s, %s) /"),
					cell->Aircraft, CViewObjectsExt::QueryUIName(obj.TypeID, true), Miscs::ParseHouseName(obj.House, true), obj.TypeID);
		statusbar += plus;
	}

	int infantry = CMapDataExt::GetInfantryAt(pos);
	if (infantry > -1)
	{
		if (ExtConfigs::InfantrySubCell_Edit)
		{
			infantry = CIsoViewExt::GetSelectedSubcellInfantryIdx(X, Y);
		}
		if (infantry > -1)
		{
			CInfantryData obj;
			CMapData::Instance->GetInfantryData(infantry, obj);
			statusbar += " ";
			FString plus;
			plus.Format(Translations::TranslateOrDefault("StatusBarText6", "Infantry: ID %d, %s (%s, %s) /"),
						infantry, CViewObjectsExt::QueryUIName(obj.TypeID, true), Miscs::ParseHouseName(obj.House, true), obj.TypeID);
			statusbar += plus;
		}
	}

	if (cell->CellTag > -1)
	{
		FString id = "";
		if (CINIExt::CurrentDocument->SectionExists("CellTags"))
		{
			char tmp[10];
			_itoa((X * 1000 + Y), tmp, 10);
			id = CINIExt::CurrentDocument->GetString("CellTags", tmp);
		}
		if (id != "")
		{
			FString name = "MISSING";
			auto tag = CINIExt::CurrentDocument->GetString("Tags", id);
			auto atoms = FString::SplitString(tag);
			if (atoms.size() > 1)
			{
				name = atoms[1];
			}
			statusbar += " ";
			FString plus;
			plus.Format(Translations::TranslateOrDefault("StatusBarText7", "CellTag: %s (%s) /"),
						name, id);
			statusbar += plus;
		}
	}

	CIsoViewExt::SetStatusBarText(statusbar);

	return 0x46AAA1;
}

DEFINE_HOOK(469470, CIsoView_OnKeyDown, 5)
{
	if (!ExtConfigs::EnableMultiSelection)
		return 0;

	GET(CIsoView *, pThis, ECX);
	GET_STACK(UINT, nChar, 0x4);

	switch (nChar)
	{
	case 'D':
	{
		if (MultiSelection::Control_D_IsDown)
			MultiSelection::Control_D_IsDown = false;
		else
		{
			CFinalSunApp::Instance->FlatToGround = !CFinalSunApp::Instance->FlatToGround;
			CFinalSunDlgExt::GetExtension()->CheckToolBarButton(40085, CFinalSunApp::Instance->FlatToGround);
		}
		pThis->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
		break;
	}
	case 'A':
	{
		if (CIsoView::CurrentCommand->Command == 11 
			|| CIsoView::CurrentCommand->Command == 12 
			|| CIsoView::CurrentCommand->Command == 15)
		{
			CIsoViewExt::UsingNewRaiseGround = !CIsoViewExt::UsingNewRaiseGround;
		}
		else
		{
			pThis->KeyboardAMode = !pThis->KeyboardAMode;
		}
	}
	}

	R->EAX(pThis->Default());

	return 0x4694A9;
}

static POINT tempMouseCenterPosition{};
DEFINE_HOOK(456E0B, CIsoView_OnMouseMove_Scroll, 8)
{
	GET(CIsoViewExt *, pThis, EBP);
	GET_STACK(UINT, nFlags, STACK_OFFS(0x3D528, -0x4));

	POINT pt;
	GetCursorPos(&pt);
	::ScreenToClient(pThis->GetSafeHwnd(), &pt);

	pt.x -= ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0;
	pt.y -= ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;

	const bool rightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	const int dx = pt.x - pThis->MouseCenterPosition.x;
	const int dy = pt.y - pThis->MouseCenterPosition.y;
	const bool shouldScroll = rightDown && (abs(dx) > 2 || abs(dy) > 2) && pThis->MouseCenterPosition.x != -1919810;
	const bool highestBit = (nFlags >> 31) & 1u;

	if (shouldScroll)
	{
		pThis->IsScrolling = true;

		int adaptedDx = dx * 20 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);
		int adaptedDy = dy * 20 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);

		if (dx > 0)
			adaptedDx = std::max(1, adaptedDx);
		else if (dx < 0)
			adaptedDx = std::min(-1, adaptedDx);

		if (dy > 0)
			adaptedDy = std::max(1, adaptedDy);
		else if (dy < 0)
			adaptedDy = std::min(-1, adaptedDy);

		pThis->ViewPosition.x += adaptedDx;
		pThis->ViewPosition.y += adaptedDy;

		pThis->MoveTo(pThis->ViewPosition.x, pThis->ViewPosition.y);

		pThis->Draw();

		static auto lastTime = std::chrono::steady_clock::now();
		auto now = std::chrono::steady_clock::now();
		if (duration_cast<std::chrono::milliseconds>(now - lastTime).count() >= 50)
		{
			lastTime = now;
			CFinalSunDlg::Instance->MyViewFrame.Minimap.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
		}

		pThis->IsMouseMoving = false;

		LPARAM lParam = MAKELPARAM(
			pt.x + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0),
			pt.y + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0));

		WPARAM wParam = MK_RBUTTON;
		wParam |= (1u << 31);
		PostMessage(pThis->GetSafeHwnd(), WM_MOUSEMOVE, wParam, lParam);

		return 0x456EC0;
	}
	if (!rightDown)
	{
		pThis->MouseCenterPosition.x = pt.x;
		pThis->MouseCenterPosition.y = pt.y;
		if (!highestBit)
			pThis->IsScrolling = FALSE;
	}

	if (CIsoView::CurrentCommand->Command == 10)
		return 0x456EDB;

    int keyboard_dx = 0;
    int keyboard_dy = 0;

    if (GetAsyncKeyState(VK_LEFT) & 0x8000)  keyboard_dx -= 1200 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) keyboard_dx += 1200 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);

    if (GetAsyncKeyState(VK_UP) & 0x8000)    keyboard_dy -= 1200 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);
    if (GetAsyncKeyState(VK_DOWN) & 0x8000)  keyboard_dy += 1200 * CIsoViewExt::ScaledFactor / CFinalSunAppExt::ScreenRefreshRate * (ExtConfigs::DirectXRendering ? 1.2f : 1.0f);

	if (keyboard_dx != 0 || keyboard_dy != 0)
	{
		HWND hTopWnd = WindowFromPoint(pt);
		if (hTopWnd == pThis->GetSafeHwnd())
		{
			if (CViewObjectsExt::CurrentConnectedTileType < 0 
				|| CViewObjectsExt::CurrentConnectedTileType > CViewObjectsExt::ConnectedTileSets.size()
				|| CIsoView::CurrentCommand->Command != 0x1E)
			{
				auto& gov = GridObjectViewer::Instance;
				if (!gov.IsVisible() && CIsoView::CurrentCommand->Command != 15)
				{
					if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
					{
						keyboard_dx *= 3;
						keyboard_dy *= 3;
					}
					pThis->ViewPosition.x += keyboard_dx;
					pThis->ViewPosition.y += keyboard_dy;
					
					pThis->MoveTo(
						pThis->ViewPosition.x, 
						pThis->ViewPosition.y);  
					
					pThis->Draw();

					static auto lastTime = std::chrono::steady_clock::now();
					auto now = std::chrono::steady_clock::now();
					if (duration_cast<std::chrono::milliseconds>(now - lastTime).count() >= 50)
					{
						lastTime = now;
						CFinalSunDlg::Instance->MyViewFrame.Minimap.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
					}
			
					pThis->IsMouseMoving = false;
			
					LPARAM lParam = MAKELPARAM(
						pt.x + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0),
						pt.y + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0));
						
					PostMessage(pThis->GetSafeHwnd(), WM_MOUSEMOVE, nFlags, lParam);
			
					return 0x456EC0;
				}
			}
		}
	}
  
	return 0x456EDB;
}

DEFINE_HOOK(45EAF0, CIsoView_OnRButtonUp, 6)
{
	GET(CIsoViewExt *, pThis, ECX);
	GET_STACK(UINT, nFlags, 0x4);
	GET_STACK(ppmfc::CPoint, point, 0x8);

	if (ExtConfigs::SecondScreenSupport)
	{
		point.x -= GetSystemMetrics(SM_XVIRTUALSCREEN);
		point.y -= GetSystemMetrics(SM_YVIRTUALSCREEN);
	}

	if (!CIsoView::GetInstance()->IsScrolling)
		CIsoViewExt::LiveDistanceRuler.clear();

	if (pThis->IsScrolling)
	{
		if (pThis->IsInitializing)
		{
			return 0x45EBD1;
		}

		pThis->MoveCenterPosition.x = -1919810;
		pThis->MoveCenterPosition.y = -1919810;
		CFinalSunDlg::Instance->MyViewFrame.Minimap.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
	}

	if (nFlags == 0 && point.x == 0 && point.y == 0)
	{
		pThis->Drag = FALSE;
		pThis->CurrentCellObjectIndex = -1;
		pThis->CurrentCellObjectType = -1;
		return 0x45EBD1;
	}

	if (!pThis->IsScrolling)
	{
		int dx = abs(tempMouseCenterPosition.x - point.x);
		int dy = abs(tempMouseCenterPosition.y - point.y);
		if (dx <= 2 && dy <= 2)
		{
			pThis->Drag = FALSE;
			pThis->CurrentCellObjectIndex = -1;
			pThis->CurrentCellObjectType = -1;
			if (CIsoView::CurrentCommand->Command != 0x0)
			{
				if (!CopyPaste::PastedCoords.empty())
				{
					CopyPaste::PastedCoords.clear();
					::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
				}
				CIsoViewExt::EnableAutoTrack = false;
				if (CIsoView::CurrentCommand->Command == 0x1B)
				{
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoView::CurrentCommand->Type = 0;
				}
				if (CIsoView::CurrentCommand->Command == 0x25)
				{
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoView::CurrentCommand->Type = 0;
				}
				if (CIsoView::CurrentCommand->Command == 0x26)
				{
					CMeasurementToolbox::OnRightButtonDown();
				}
				if (CIsoView::CurrentCommand->Command == 0x1F)
				{
					CTerrainGenerator::RangeFirstCell.X = -1;
					CTerrainGenerator::RangeFirstCell.Y = -1;
					CTerrainGenerator::RangeSecondCell.X = -1;
					CTerrainGenerator::RangeSecondCell.Y = -1;
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoView::CurrentCommand->Type = 0;
				}
				if (CViewObjectsExt::MoveBaseNode_SelectedObj.X > -1)
				{
					CViewObjectsExt::MoveBaseNode_SelectedObj.House = "";
					CViewObjectsExt::MoveBaseNode_SelectedObj.ID = "";
					CViewObjectsExt::MoveBaseNode_SelectedObj.Key = "";
					CViewObjectsExt::MoveBaseNode_SelectedObj.X = -1;
					CViewObjectsExt::MoveBaseNode_SelectedObj.Y = -1;
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoView::CurrentCommand->Type = 0;
				}
				if (CIsoViewExt::IsPressingTube)
				{
					CIsoViewExt::IsPressingTube = false;
					CIsoViewExt::TubeNodes.clear();
				}
				if (CIsoView::CurrentCommand->Command == 0x23)
				{
					CLuaConsole::Lua.collect_garbage();
					CLuaConsole::applyingScript = false;
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoView::CurrentCommand->Type = 0;
				}
				if (CIsoView::CurrentCommand->Command == 0x1E)
				{
					// right click cancels a pending AutoConnect preview/session
					CViewObjectsExt::AutoConnect_Cancel();
					CViewObjectsExt::AutoConnect_ResetHistory();
				}
				if (!CIsoViewExt::DrawEditedMarks.empty())
				{
					CIsoView::CurrentCommand->Command = 0x0;
					CIsoViewExt::DrawEditedMarks.clear();
				}
				CIsoViewExt::LastAltCommand.reset();

				CViewObjectsExt::PlacingExtraBridge = -1;
				CIsoView::CurrentCommand->Command = 0x0;

				if (CViewObjectsExt::NeedChangeTreeViewSelect)
				{
					// fix wall & view property case
					for (int i = 0; i < 3; ++i)
					{
						auto hWnd = CFinalSunDlg::Instance->MyViewFrame.pViewObjects->m_hWnd;
						HTREEITEM hSelectedItem = TreeView_GetSelection(hWnd);
						HTREEITEM hParent = TreeView_GetParent(hWnd, hSelectedItem);
						HTREEITEM hPrevSibling = TreeView_GetPrevSibling(hWnd, hSelectedItem);
						if (hParent != NULL)
							TreeView_SelectItem(hWnd, hParent);
						else if (hPrevSibling != NULL)
						{
							TreeView_SelectItem(hWnd, hPrevSibling);
						}
						else
						{
							HTREEITEM hRoot = TreeView_GetRoot(hWnd);
							if (hRoot != NULL)
								TreeView_SelectItem(hWnd, hRoot);
						}
						if (CIsoView::CurrentCommand->Command == 0x0)
						{
							break;
						}
					}
				}
				CViewObjectsExt::NeedChangeTreeViewSelect = false;
			}
		}
	}
	else
	{
		pThis->IsScrolling = FALSE;
	}

	pThis->Draw();
	return 0x45EBD1;
}

DEFINE_HOOK(4763B0, CIsoView_OnRButtonDown_FixPos, 8)
{
	if (ExtConfigs::SecondScreenSupport)
	{
		R->Stack(0x8, R->Stack<int>(0x8) - GetSystemMetrics(SM_XVIRTUALSCREEN));
		R->Stack(0xC, R->Stack<int>(0xC) - GetSystemMetrics(SM_YVIRTUALSCREEN));
	}
	auto pThis = CIsoViewExt::GetExtension();
	if (!pThis->IsScrolling)
	{
		GetCursorPos(&pThis->MouseCenterPosition);
		::ScreenToClient(pThis->GetSafeHwnd(), &pThis->MouseCenterPosition);
		if (ExtConfigs::SecondScreenSupport)
		{
			pThis->MouseCenterPosition.x -= GetSystemMetrics(SM_XVIRTUALSCREEN);
			pThis->MouseCenterPosition.y -= GetSystemMetrics(SM_YVIRTUALSCREEN);
		}
		tempMouseCenterPosition = pThis->MouseCenterPosition;
		pThis->MoveCenterPosition.x = pThis->MouseCenterPosition.x;
		pThis->MoveCenterPosition.y = pThis->MouseCenterPosition.y;
	}

	return 0;
}
