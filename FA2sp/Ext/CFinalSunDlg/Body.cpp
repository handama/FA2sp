#include "Body.h"
#include "../../MapObjects/CellLayers.h"
#include "../../Miscs/Hooks.INI.h"

#include "../../FA2sp.h"
#include "../CIsoView/Body.h"
#include "../CIsoView/DirectXCore.h"
#include "../CIsoView/MapExport.h"
#include "../CMapData/Body.h"
#include "../CMapData/HeightGenerator.h"
#include "../CFinalSunApp/Body.h"
#include "../CTileSetBrowserView/Body.h"
#include "../CTileSetBrowserFrame/TabPages/MapObjectList.h"
#include <CMapData.h>
#include <CLoading.h>
#include <CInputMessageBox.h>
#include "../../Miscs/Palettes.h"
#include "../../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "../../ExtraWindow/CNewTaskforce/CNewTaskforce.h"
#include "../../ExtraWindow/CNewScript/CNewScript.h"
#include "../../ExtraWindow/CNewTrigger/CNewTrigger.h"
#include "../../ExtraWindow/CNewEasterEgg/CNewEasterEgg.h"
#include "../../ExtraWindow/CBatchTrigger/CBatchTrigger.h"
#include "../../ExtraWindow/CSearhReference/CSearhReference.h"
#include "../../ExtraWindow/CNewINIEditor/CNewINIEditor.h"
#include "../../ExtraWindow/CTriggerAnnotation/CTriggerAnnotation.h"
#include "../../ExtraWindow/CLuaConsole/CMcpServer.h"
#include "../../ExtraWindow/CCsfEditor/CCsfEditor.h"
#include "../../ExtraWindow/CNewAITrigger/CNewAITrigger.h"
#include "../../ExtraWindow/CNewHouse/CNewHouse.h"
#include "../../ExtraWindow/CObjectSearch/CObjectSearch.h"
#include "../../ExtraWindow/CLuaConsole/CLuaConsole.h"
#include "../../ExtraWindow/CFScriptConsole/CFScriptConsole.h"
#include "../../ExtraWindow/CNewLocalVariables/CNewLocalVariables.h"
#include "../../ExtraWindow/CFA2spOptions/CFA2spOptions.h"
#include "../../ExtraWindow/CNewTag/CNewTag.h"
#include "../../ExtraWindow/CMiscSettings/CMiscSettings.h"
#include "../../Helpers/STDHelpers.h"

#include "../../Helpers/Translations.h"
#include "../CTileSetBrowserFrame/Body.h"
#include "../CLoading/Body.h"
#include "../../ExtraWindow/CSelectAutoShore/CSelectAutoShore.h"
#include <thread>
#include "../../Miscs/MultiSelection.h"
#include "../../Miscs/DialogStyle.h"
#include "../../Helpers/Helper.h"
#include "../../ExtraWindow/CMapRendererDlg/CMapRendererDlg.h"
#include <CUpdateProgress.h>
#include <filesystem>
#include "../../Miscs/SaveMap.h"
#include "../../ExtraWindow/CNewTipsOfTheDay/CNewTipsOfTheDay.h"
#include "../../ExtraWindow/CTechnoDialog/CTechnoDialog.h"
#include "../../ExtraWindow/CMeasurementToolbox/CMeasurementToolbox.h"
namespace fs = std::filesystem;

bool CFinalSunDlgExt::HasMinimap = false;
bool CFinalSunDlgExt::HasViewObjectsFloating = true;
bool CFinalSunDlgExt::HasTileSetBrowserFloating = true;
float CFinalSunDlgExt::SavedViewObjectsWidthPercentage = -1.0f;
float CFinalSunDlgExt::SavedTileSetBrowserSizePercentage = -1.0f;
bool CFinalSunDlgExt::MapValidatorAlive = false;
int CFinalSunDlgExt::CurrentLighting = 31000;
std::pair<FString, int> CFinalSunDlgExt::SearchObjectIndex("", -1);
std::map<UINT, CheckButtonInfo> CFinalSunDlgExt::CheckButtonMap;
int CFinalSunDlgExt::CurrentToolbarIconSize = 16;
std::unique_ptr<CTechnoDialog> CFinalSunDlgExt::TechnoDialog = nullptr;
int CFinalSunDlgExt::SearchObjectType = -1;
enum FindType { Aircraft = 0, Infantry, Structure, Unit };

void CFinalSunDlgExt::ProgramStartupInit()
{
	RunTime::ResetMemoryContentAt(0x5937E8, &CFinalSunDlgExt::PreTranslateMessageExt);
	RunTime::ResetMemoryContentAt(0x5937D0, &CFinalSunDlgExt::OnCommandExt);
}

class UpdateMenuHelper
{
public:
	UpdateMenuHelper(HMENU menu) { hMenu = menu; };
	~UpdateMenuHelper() {
		DarkTheme::EnableOwnerDrawMenu(hMenu);
	};
	HMENU hMenu;
};

static void ChangeBrushSize(int index)
{
	auto pSection = CINI::FAData().GetSection("BrushSizes");
	if (pSection && pSection->GetEntities().size() > index && index >= 0)
	{
		auto pIsoView = (CIsoViewExt*)CIsoView::GetInstance();
		auto value = pSection->GetValueAt(index);
		auto bs = STDHelpers::SplitString(*value, 1, "x");
		pIsoView->BrushSizeX = atoi(bs[1]);
		pIsoView->BrushSizeY = atoi(bs[0]);

		POINT pt;
        GetCursorPos(&pt);
		ScreenToClient(pIsoView->GetSafeHwnd(), &pt);
		pIsoView->OnMouseMove(0, pt);
	}
};

void CFinalSunDlgExt::CheckToolBarButton(UINT dwID, bool check)
{
	auto it = CheckButtonMap.find(dwID);
	if (it != CheckButtonMap.end())
	{
		::SendMessage(it->second.hParent, TB_CHECKBUTTON, it->second.cmdID, MAKELPARAM(check ? TRUE :FALSE, 0));
		it->second.isChecked = check;
	}
}

BOOL CFinalSunDlgExt::OnCommandExt(WPARAM wParam, LPARAM lParam)
{
	WORD wmID = LOWORD(wParam);
	WORD wmMsg = HIWORD(wParam);

	HMENU hMenu = *this->GetMenu();
	auto updateMenu = UpdateMenuHelper(hMenu);
	auto SetLayerStatus = [this, &hMenu, wmID](int id, bool& param)
	{
		if (GetMenuState(hMenu, id, MF_BYCOMMAND) & MF_CHECKED)
		{
			param = false;
			CheckMenuItem(hMenu, id, MF_UNCHECKED);
		}
		else
		{
			param = true;
			CheckMenuItem(hMenu, id, MF_CHECKED);

		}
		CheckToolBarButton(wmID, param);
		if (wmID >= 30000 && wmID < 31000)
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
	};
	auto SetFilterStatus = [this, &hMenu, wmID](int id, bool& param)
		{
			if (GetMenuState(hMenu, id, MF_BYCOMMAND) & MF_CHECKED)
			{
				param = false;
				CheckMenuItem(hMenu, id, MF_UNCHECKED);
			}
			else
			{
				param = true;
				CheckMenuItem(hMenu, id, MF_CHECKED);


				const FString title = Translations::TranslateOrDefault(
					"ObjectFilterTitle", "Object Filter"
				);
				const FString message = Translations::TranslateOrDefault(
					"ObjectFilterMessage", "Please input Object ID(s):\n\nSeparate multiple objects with \",\". Leave it blank to display all.\nAfter confirmation, set object property filtering (optional)."
				);
				const FString message2 = Translations::TranslateOrDefault(
					"ObjectFilterMessageCT", "Please input Tag ID(s):\n\nSeparate multiple tags with \",\". You can only fill in the last digits."
				);
				ppmfc::CString result;
				if (wmID != 30020)
					result = CInputMessageBox::GetString(message, title);
				else
					result = CInputMessageBox::GetString(message2, title);

				if (STDHelpers::IsNullOrWhitespace(result))
					result = "";
				STDHelpers::TrimString(result);


				CViewObjectsExt::InitPropertyDlgFromProperty = true;
				if (wmID == 30020)
				{
					auto& tags = CViewObjectsExt::ObjectFilterCT;
					tags.clear();
					// Expand shortened numeric IDs once when the filter changes.
					for (const auto& name : FString::SplitString(result))
					{
						tags.emplace(name);
						if (!STDHelpers::IsNumber(name))
							continue;
						const int number = atoi(name);
						if (number >= 0 && number < 1000000)
						{
							FString fullId;
							fullId.Format("%08d", number + 1000000);
							tags.emplace(std::move(fullId));
						}
					}
					if (STDHelpers::IsNullOrWhitespace(result))
						CheckMenuItem(hMenu, id, MF_UNCHECKED);

				}
				if (wmID == 30015)
				{
					CViewObjectsExt::ObjectFilterB.clear();
					CViewObjectsExt::ObjectFilterB = FString::SplitString(result);

					if (CViewObjectsExt::BuildingBrushDlgBF.get() == nullptr)
						CViewObjectsExt::BuildingBrushDlgBF = std::make_unique<CNewPropertyBuilding>();

					for (auto& v : CViewObjectsExt::BuildingBrushBools)
						v = false;

					CViewObjectsExt::BuildingBrushDlgBF->DoModal();

					int index = 0;
					for (auto& v : CViewObjectsExt::BuildingBrushBools)
					{
						CViewObjectsExt::BuildingBrushBoolsBF[index] = v;
						index++;
					}
				}
				else if (wmID == 30016)
				{
					CViewObjectsExt::ObjectFilterI.clear();
					CViewObjectsExt::ObjectFilterI = FString::SplitString(result);

					if (CViewObjectsExt::InfantryBrushDlgF.get() == nullptr)
						CViewObjectsExt::InfantryBrushDlgF = std::make_unique<CNewPropertyInfantry>();

					for (auto& v : CViewObjectsExt::InfantryBrushBools)
						v = false;

					CViewObjectsExt::InfantryBrushDlgF->DoModal();

					int index = 0;
					for (auto& v : CViewObjectsExt::InfantryBrushBools)
					{
						CViewObjectsExt::InfantryBrushBoolsF[index] = v;
						index++;
					}
				}
				else if (wmID == 30017)
				{
					CViewObjectsExt::ObjectFilterV.clear();
					CViewObjectsExt::ObjectFilterV = FString::SplitString(result);

					if (CViewObjectsExt::VehicleBrushDlgF.get() == nullptr)
						CViewObjectsExt::VehicleBrushDlgF = std::make_unique<CNewPropertyUnit>();

					for (auto& v : CViewObjectsExt::VehicleBrushBools)
						v = false;

					CViewObjectsExt::VehicleBrushDlgF->DoModal();

					int index = 0;
					for (auto& v : CViewObjectsExt::VehicleBrushBools)
					{
						CViewObjectsExt::VehicleBrushBoolsF[index] = v;
						index++;
					}
				}
				else if (wmID == 30018)
				{
					CViewObjectsExt::ObjectFilterA.clear();
					CViewObjectsExt::ObjectFilterA = FString::SplitString(result);

					if (CViewObjectsExt::AircraftBrushDlgF.get() == nullptr)
						CViewObjectsExt::AircraftBrushDlgF = std::make_unique<CNewPropertyAircraft>();

					for (auto& v : CViewObjectsExt::AircraftBrushBools)
						v = false;

					CViewObjectsExt::AircraftBrushDlgF->DoModal();

					int index = 0;
					for (auto& v : CViewObjectsExt::AircraftBrushBools)
					{
						CViewObjectsExt::AircraftBrushBoolsF[index] = v;
						index++;
					}
				}
				else if (wmID == 30019)
				{
					CViewObjectsExt::ObjectFilterBN.clear();
					CViewObjectsExt::ObjectFilterBN = FString::SplitString(result);

					if (CViewObjectsExt::BuildingBrushDlgBNF.get() == nullptr)
						CViewObjectsExt::BuildingBrushDlgBNF = std::make_unique<CNewPropertyBuilding>();

					for (auto& v : CViewObjectsExt::BuildingBrushBools)
						v = false;

					CViewObjectsExt::BuildingBrushDlgBNF->DoModal();

					int index = 0;
					for (auto& v : CViewObjectsExt::BuildingBrushBools)
					{
						CViewObjectsExt::BuildingBrushBoolsBNF[index] = v;
						index++;
					}
				}


				CViewObjectsExt::InitPropertyDlgFromProperty = false;
			}

			CheckToolBarButton(wmID, param);
			if (wmID >= 30000 && wmID < 31000)
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		};
	auto SetMenuStatusTrue = [this, &hMenu](int id, bool& param)
	{
		param = true;
		CheckMenuItem(hMenu, id, MF_CHECKED);
		CheckToolBarButton(id, param);
	};
	auto SetMenuStatusFalse = [this, &hMenu](int id, bool& param)
	{
		param = false;
		CheckMenuItem(hMenu, id, MF_UNCHECKED);
		CheckToolBarButton(id, param);
	};

	auto SetLightingStatus = [this, &hMenu](int id)
	{
		CheckMenuRadioItem(hMenu, 31000, 31003, id, MF_UNCHECKED);
		if (CFinalSunDlgExt::CurrentLighting != id)
		{
			CFinalSunDlgExt::CurrentLighting = id;
			LightingStruct::GetCurrentLighting();

			for (int i = 0; i < CMapData::Instance->MapWidthPlusHeight; i++) {
				for (int j = 0; j < CMapData::Instance->MapWidthPlusHeight; j++) {
					CMapData::Instance->UpdateMapPreviewAt(i, j);
				}
			}
			LightingSourceTint::CalculateMapLamps();
			
			CIsoViewExt::MouseCenterPosition = {-1919810, -1919810};
			this->MyViewFrame.Minimap.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
			::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
			CIsoViewExt::BackupCurrentCommand();
			TempValueHolder tmp(CTileSetBrowserViewExt::KeepCurrentCommand, true);
			if (this->MyViewFrame.pTileSetBrowserFrame->View.CurrentMode == 1) {
				HWND hParent = this->MyViewFrame.pTileSetBrowserFrame->DialogBar.GetSafeHwnd();
				HWND hTileComboBox = ::GetDlgItem(hParent, 1366);
				::SendMessage(hParent, WM_COMMAND, MAKEWPARAM(1366, CBN_SELCHANGE), (LPARAM)hTileComboBox);
				CIsoViewExt::RestoreCurrentCommand();
			}
			else if (this->MyViewFrame.pTileSetBrowserFrame->View.CurrentMode == 2) {
				HWND hParent = this->MyViewFrame.pTileSetBrowserFrame->DialogBar.GetSafeHwnd();
				HWND hOverlayComboBox = ::GetDlgItem(hParent, 1367);
				::SendMessage(hParent, WM_COMMAND, MAKEWPARAM(1367, CBN_SELCHANGE), (LPARAM)hOverlayComboBox);
				CIsoViewExt::RestoreCurrentCommand();
			}
		}
	};

	auto isInIsoView = []()
	{
		POINT pt;
		GetCursorPos(&pt);
		HWND hTopWnd = WindowFromPoint(pt);
		return hTopWnd == CIsoView::GetInstance()->GetSafeHwnd();
	};

	switch (wmID)
	{
	case 30000:
		SetLayerStatus(30000, CIsoViewExt::DrawStructures);
		return TRUE;
	case 30001:
		SetLayerStatus(30001, CIsoViewExt::DrawInfantries);
		return TRUE;
	case 30002:
		SetLayerStatus(30002, CIsoViewExt::DrawUnits);
		return TRUE;
	case 30003:
		SetLayerStatus(30003, CIsoViewExt::DrawAircrafts);
		return TRUE;
	case 30004:
		SetLayerStatus(30004, CIsoViewExt::DrawBasenodes);
		return TRUE;
	case 30005:
		SetLayerStatus(30005, CIsoViewExt::DrawWaypoints);
		return TRUE;
	case 30006:
		SetLayerStatus(30006, CIsoViewExt::DrawCelltags);
		return TRUE;
	case 30007:
		SetLayerStatus(30007, CIsoViewExt::DrawMoneyOnMap);
		return TRUE;
	case 30008:
		SetLayerStatus(30008, CIsoViewExt::DrawOverlays);
		return TRUE;
	case 30009:
		SetLayerStatus(30009, CIsoViewExt::DrawTerrains);
		return TRUE;
	case 30010:
		SetLayerStatus(30010, CIsoViewExt::DrawSmudges);
		return TRUE;
	case 30011:
		SetLayerStatus(30011, CIsoViewExt::DrawTubes);
		return TRUE;
	case 30012:
		SetLayerStatus(30012, CIsoViewExt::DrawBounds);
		return TRUE;	
	case 30013:
		SetLayerStatus(30013, CIsoViewExt::DrawBaseNodeIndex);
		return TRUE;
	case 30014:
		SetLayerStatus(30014, CIsoViewExt::RockCells);
		return TRUE;
	case 30015:
		SetFilterStatus(30015, CIsoViewExt::DrawStructuresFilter);
		return TRUE;
	case 30016:
		SetFilterStatus(30016, CIsoViewExt::DrawInfantriesFilter);
		return TRUE;
	case 30017:
		SetFilterStatus(30017, CIsoViewExt::DrawUnitsFilter);
		return TRUE;
	case 30018:
		SetFilterStatus(30018, CIsoViewExt::DrawAircraftsFilter);
		return TRUE;
	case 30019:
		SetFilterStatus(30019, CIsoViewExt::DrawBasenodesFilter);
		return TRUE;
	case 30020:
		SetFilterStatus(30020, CIsoViewExt::DrawCellTagsFilter);
		return TRUE;
	case 30021:
		SetLayerStatus(30021, CIsoViewExt::DrawVeterancy);
		return TRUE;
	case 30022:
		SetLayerStatus(30022, CIsoViewExt::DrawShadows);
		return TRUE;
	case 30023:
		SetLayerStatus(30023, CIsoViewExt::DrawAlphaImages);
		return TRUE;
	case 30024:
		SetLayerStatus(30024, CIsoViewExt::DrawAnnotations);
		return TRUE;
	case 30025:
		SetLayerStatus(30025, CIsoViewExt::DrawFires);
		return TRUE;
	case 30050:
		SetMenuStatusTrue(30000, CIsoViewExt::DrawStructures);
		SetMenuStatusTrue(30001, CIsoViewExt::DrawInfantries);
		SetMenuStatusTrue(30002, CIsoViewExt::DrawUnits);
		SetMenuStatusTrue(30003, CIsoViewExt::DrawAircrafts);
		SetMenuStatusTrue(30004, CIsoViewExt::DrawBasenodes);
		SetMenuStatusTrue(30005, CIsoViewExt::DrawWaypoints);
		SetMenuStatusTrue(30006, CIsoViewExt::DrawCelltags);
		SetMenuStatusTrue(30007, CIsoViewExt::DrawMoneyOnMap);
		SetMenuStatusTrue(30008, CIsoViewExt::DrawOverlays);
		SetMenuStatusTrue(30009, CIsoViewExt::DrawTerrains);
		SetMenuStatusTrue(30010, CIsoViewExt::DrawSmudges);
		SetMenuStatusTrue(30011, CIsoViewExt::DrawTubes);
		SetMenuStatusTrue(30012, CIsoViewExt::DrawBounds);
		SetMenuStatusTrue(30013, CIsoViewExt::DrawBaseNodeIndex);
		SetMenuStatusTrue(30021, CIsoViewExt::DrawVeterancy);
		SetMenuStatusTrue(30022, CIsoViewExt::DrawShadows);
		SetMenuStatusTrue(30023, CIsoViewExt::DrawAlphaImages);
		SetMenuStatusTrue(30024, CIsoViewExt::DrawAnnotations);
		SetMenuStatusTrue(30025, CIsoViewExt::DrawFires);
		SetMenuStatusFalse(30014, CIsoViewExt::RockCells);
		SetMenuStatusFalse(30015, CIsoViewExt::DrawStructuresFilter);
		SetMenuStatusFalse(30016, CIsoViewExt::DrawInfantriesFilter);
		SetMenuStatusFalse(30017, CIsoViewExt::DrawUnitsFilter);
		SetMenuStatusFalse(30018, CIsoViewExt::DrawAircraftsFilter);
		SetMenuStatusFalse(30019, CIsoViewExt::DrawBasenodesFilter);
		SetMenuStatusFalse(30020, CIsoViewExt::DrawCellTagsFilter);
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		return TRUE;
	case 30052:
	{
		CIsoViewExt::Zoom(0.25);
		return TRUE;
	}
	case 30053:
	{
		CIsoViewExt::Zoom(-0.25);
		return TRUE;
	}
	case 30054:
	{
		auto pBrushSize = (ppmfc::CComboBox*)CFinalSunDlg::Instance->BrushSize.GetDlgItem(1377);
		int index = std::max(pBrushSize->GetCurSel() - 1, 0);
		pBrushSize->SetCurSel(index);
		ChangeBrushSize(index);		
		return TRUE;
	}
	case 30055:
	{
		auto pBrushSize = (ppmfc::CComboBox*)CFinalSunDlg::Instance->BrushSize.GetDlgItem(1377);
		int index = std::min(pBrushSize->GetCurSel() + 1, pBrushSize->GetCount() - 1);
		pBrushSize->SetCurSel(index);
		ChangeBrushSize(index);
		return TRUE;
	}
	case 30056:
	{
		MultiSelection::Control_D_IsDown = true;
		MultiSelection::Clear();
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		return TRUE;
	}
	case 31000:
	case 31001:
	case 31002:
	case 31003:
		SetLightingStatus(wmID);
		break;
	case 32000:
	case 32001:
	case 32002:
	case 32003:
	{
		HMENU hMenu = *this->GetMenu();
		if (GetMenuState(hMenu, wmID, MF_BYCOMMAND) & MF_CHECKED)
		{
			// set to false
			CIsoViewExt::AutoPropertyBrush[wmID - 32000] = false;
			CheckMenuItem(hMenu, wmID, MF_UNCHECKED);
		}
		else
		{
			// set to true
			CIsoViewExt::AutoPropertyBrush[wmID - 32000] = true;
			CheckMenuItem(hMenu, wmID, MF_CHECKED);
		}
		break;
	}
	case 33000:
	case 33001:
	case 33002:
	case 33003:
	case 33004:
	case 33005:
	case 33006:
	{
		const auto& url = CFinalSunAppExt::ExternalLinks[wmID - 33000].first;
		if (url.empty())
			break;
		std::string command = "cmd.exe /c start \"\" \"" + url + "\"";

		STARTUPINFOA si = { sizeof(si) };
		si.dwFlags = STARTF_USESHOWWINDOW;
		si.wShowWindow = SW_HIDE;

		PROCESS_INFORMATION pi;
		BOOL success = CreateProcessA(
			NULL,
			const_cast<LPSTR>(command.c_str()),
			NULL, NULL, FALSE,
			CREATE_NO_WINDOW,
			NULL, NULL,
			&si, &pi
		);

		if (success) {
			CloseHandle(pi.hProcess);
			CloseHandle(pi.hThread);
		}
		else
		{
			if (!ShellExecute(NULL, "open", url.c_str(), NULL, NULL, SW_SHOWNORMAL))
			{
				ppmfc::CString pMessage = Translations::TranslateOrDefault("FailedToOpenLink",
					"Unable to open link, please try manually:");
				pMessage += " ";
				pMessage += url.c_str();
				MessageBox(pMessage);
			}
		}
		break;
	}
	case 34001:
		SetLayerStatus(34001, CIsoViewExt::PasteGround);
		return TRUE;
	case 34002:
		SetLayerStatus(34002, CIsoViewExt::PasteOverlays);
		return TRUE;
	case 34003:
		SetLayerStatus(34003, CIsoViewExt::PasteStructures);
		return TRUE;
	case 34004:
		SetLayerStatus(34004, CIsoViewExt::PasteInfantries);
		return TRUE;
	case 34005:
		SetLayerStatus(34005, CIsoViewExt::PasteUnits);
		return TRUE;
	case 34006:
		SetLayerStatus(34006, CIsoViewExt::PasteAircrafts);
		return TRUE;
	case 34007:
		SetLayerStatus(34007, CIsoViewExt::PasteTerrains);
		return TRUE;
	case 34008:
		SetLayerStatus(34008, CIsoViewExt::PasteSmudges);
		return TRUE;
	case 34051:
		SetLayerStatus(34051, CIsoViewExt::PasteOverriding);
		return TRUE;
	case 34052:
		SetLayerStatus(34052, CIsoViewExt::PasteShowOutline);
		return TRUE;
	case 34050:
		SetMenuStatusTrue(34001, CIsoViewExt::PasteGround);
		SetMenuStatusTrue(34002, CIsoViewExt::PasteOverlays);
		SetMenuStatusTrue(34003, CIsoViewExt::PasteStructures);
		SetMenuStatusTrue(34004, CIsoViewExt::PasteInfantries);
		SetMenuStatusTrue(34005, CIsoViewExt::PasteUnits);
		SetMenuStatusTrue(34006, CIsoViewExt::PasteAircrafts);
		SetMenuStatusTrue(34007, CIsoViewExt::PasteTerrains);
		SetMenuStatusTrue(34008, CIsoViewExt::PasteSmudges);
		return TRUE;
	case 34053:
		SetMenuStatusTrue(34001, CIsoViewExt::PasteGround);
		SetMenuStatusTrue(34002, CIsoViewExt::PasteOverlays);
		SetMenuStatusFalse(34003, CIsoViewExt::PasteStructures);
		SetMenuStatusFalse(34004, CIsoViewExt::PasteInfantries);
		SetMenuStatusFalse(34005, CIsoViewExt::PasteUnits);
		SetMenuStatusFalse(34006, CIsoViewExt::PasteAircrafts);
		SetMenuStatusFalse(34007, CIsoViewExt::PasteTerrains);
		SetMenuStatusFalse(34008, CIsoViewExt::PasteSmudges);
		return TRUE;
	case 40159:
	{
		SetLayerStatus(40159, ExtConfigs::TreeViewCameo_Display);
		((CViewObjectsExt*)(this->MyViewFrame.pViewObjects))->Redraw();

		CINI ini;
		ppmfc::CString path = CFinalSunAppExt::ExePathExt;
		path += "\\FinalAlert.ini";
		ini.ClearAndLoad(path);
		ini.WriteString("UserInterface", "ShowTreeViewCameo", ExtConfigs::TreeViewCameo_Display ? "1" : "0");
		ini.WriteToFile(path);

		return TRUE;
	}
	case 30110:
	{
		SetLayerStatus(30110, ExtConfigs::DisableAutoConnectWall);

		CINI ini;
		ppmfc::CString path = CFinalSunAppExt::ExePathExt;
		path += "\\FinalAlert.ini";
		ini.ClearAndLoad(path);
		ini.WriteString("UserInterface", "DisableAutoConnectWall", ExtConfigs::DisableAutoConnectWall ? "1" : "0");
		ini.WriteToFile(path);

		return TRUE;
	}
	default:
		break;
	}

	if (wmID >= 40140 && wmID < 40149)
	{
		if (MapValidatorAlive)
		{
			this->PlaySound(FASoundType::Error);
			return TRUE;
		}

		auto& file = CFinalSunAppExt::RecentFilesExt[wmID - 40140];
		if (CLoading::IsFileExists(file.c_str()))
			this->LoadMap(file.c_str());
	}
	else if (wmID == 40018 && CMapData::Instance->MapWidthPlusHeight)
	{
		if (MapValidatorAlive)
		{
			this->PlaySound(FASoundType::Error);
			return TRUE;
		}

		ppmfc::CString buffer;
		buffer = CFinalSunApp::MapPath;
		if (CLoading::IsFileExists(buffer))
		{
			const FString title = Translations::TranslateOrDefault(
				"ReloadMapConfirmTitle", "Reload Map Confirm"
			);
			const FString message = Translations::TranslateOrDefault(
				"ReloadMapConfirmMessage", "Are you sure you want to reload the map?"
			);
			int result = ::MessageBox(CFinalSunDlg::Instance()->MyViewFrame.pIsoView->m_hWnd,
			 	message, title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION);

			if (result == IDYES)
			{	
				this->LoadMap(CFinalSunApp::MapPath);
			}
		}
	}
	else if (wmID == 40001 || wmID == 57600 || wmID == 57603 || wmID == 40002 || wmID == 40025) // open map related buttons
	{
		if (MapValidatorAlive)
		{
			this->PlaySound(FASoundType::Error);
			return TRUE;
		}
	}
	// object search
	else if (wmID == 40134 || wmID == 40161)
	{
		auto pTSB = (CTileSetBrowserFrameExt*)CFinalSunDlg::Instance()->MyViewFrame.pTileSetBrowserFrame;
		pTSB->OnBNSearchClicked();
	}
	else if (wmID == 30108)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			auto pTSB = (CTileSetBrowserFrameExt*)CFinalSunDlg::Instance()->MyViewFrame.pTileSetBrowserFrame;
			pTSB->OnBNTerrainGeneratorClicked();
		}
	}
	else if (wmID == 40137 && CMapData::Instance->MapWidthPlusHeight)
	{
		auto pTSB = (CTileSetBrowserFrameExt*)CFinalSunDlg::Instance()->MyViewFrame.pTileSetBrowserFrame;
		pTSB->OnBNTileManagerClicked();
	}
	else if (wmID == 40138 || wmID == 41283)
	{
		auto& editor = wmID == 41283 ? CNewTeamTypes::Combined : CNewTeamTypes::Instance;
		if (!editor.GetHandle())
			editor.Create((CFinalSunDlg*)this);
		else
			::SendMessage(editor.GetHandle(), 114514, 0, 0);

	}
	else if (wmID == 40139)
	{
		if (CNewTaskforce::Instance.GetHandle() == NULL)
			CNewTaskforce::Instance.Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewTaskforce::Instance.GetHandle(), 114514, 0, 0);
		}

	}
	else if (wmID == 40150)
	{
		if (CNewScript::Instance.GetHandle() == NULL)
			CNewScript::Instance.Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewScript::Instance.GetHandle(), 114514, 0, 0);
		}

	}
	else if (wmID == 40151)
	{
		if (CNewTrigger::Instance[0].GetHandle() == NULL)
			CNewTrigger::Instance[0].Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewTrigger::Instance[0].GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40042)
	{
		if (CNewTag::GetHandle() == NULL)
			CNewTag::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewTag::GetHandle(), 114514, 0, 0);
		}
		return TRUE;
	}
	else if (wmID == 40168)
	{
		if (CBatchTrigger::GetHandle() == NULL)
			CBatchTrigger::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CBatchTrigger::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40154)
	{
		if (CNewINIEditor::GetHandle() == NULL)
			CNewINIEditor::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewINIEditor::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40155)
	{
		if (CCsfEditor::GetHandle() == NULL)
			CCsfEditor::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CCsfEditor::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40156)
	{
		if (CNewAITrigger::GetHandle() == NULL)
			CNewAITrigger::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewAITrigger::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40157)
	{
		const FString title = Translations::TranslateOrDefault(
			"Error", "Error"
		);
		const FString message = Translations::TranslateOrDefault(
			"SelectAutoShoreNotFound", "This theater does not have available shore options."
		);
		bool found = false;
		if (auto pSection = CINI::FAData->GetSection("AutoShoreTypes"))
		{
			for (const auto& type : pSection->GetEntities())
			{
				auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
				if (STDHelpers::SplitString(type.second)[0] == thisTheater)
				{
					found = true;
				}
			}
		}
		if (found)
		{
			CSelectAutoShore dlg;
			dlg.DoModal();
			if (dlg.m_Combo != "" && !dlg.Groups.empty())
			{
				CMapDataExt::AutoShore_ShoreTileSet = dlg.Groups[atoi(dlg.m_Combo)].first;
				CMapDataExt::AutoShore_GreenTileSet = dlg.Groups[atoi(dlg.m_Combo)].second;
			}
		}
		else
		{
			::MessageBox(CFinalSunDlg::Instance()->MyViewFrame.pIsoView->m_hWnd, message, title, MB_ICONWARNING);
		}
	}
	else if (wmID == 40022)
	{
		CNewTipsOfTheDay::ShowNewTipsOfTheDay();
		return TRUE;
	}
	else if (wmID == 40163)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CMeasurementToolbox::ShowMeasurementToolbox();
		}
		return TRUE;
	}
	else if (wmID == 40135)
	{
		CFScriptConsole::Show(GetSafeHwnd());
		return TRUE;
	}
	else if (wmID == 40158)
	{
		if (CLuaConsole::GetHandle() == NULL)
			CLuaConsole::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CLuaConsole::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40160 && CMapData::Instance->MapWidthPlusHeight)
	{
		if (CNewLocalVariables::GetHandle() == NULL)
			CNewLocalVariables::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewLocalVariables::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40162)
	{
		if (CFA2spOptions::GetHandle() == NULL)
			CFA2spOptions::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CFA2spOptions::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40164)
	{
		if (CTriggerAnnotation::GetHandle() == NULL)
			CTriggerAnnotation::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CTriggerAnnotation::GetHandle(), 114514, 0, 0);
		}
	}
	else if (wmID == 40039)
	{
		if (CNewHouse::GetHandle() == NULL)
			CNewHouse::Create((CFinalSunDlg*)this);
		else
		{
			::SendMessage(CNewHouse::GetHandle(), 114514, 0, 0);
		}
		return TRUE;
	}
	else if (wmID == 40165)
	{
		if (MapValidatorAlive || CIsoViewExt::RenderingMap)
		{
			this->PlaySound(FASoundType::Error);
			return TRUE;
		}

		bool endConfirmDialog = false;
		int failedMaps = 0;
		FString failedMapDetails;
		auto setLighting = [](int id)
		{
			if (CFinalSunDlgExt::CurrentLighting != id)
			{
				CFinalSunDlgExt::CurrentLighting = id;
				LightingStruct::GetCurrentLighting();
				LightingSourceTint::CalculateMapLamps();
			}
		};
		auto renderMap = [&](FString path, bool batchProcess)
		{
			CIsoViewExt::InitGdiplus();
			CIsoViewExt::RenderingMap = true;
			if (batchProcess)
			{
				CMapData::Instance->LoadMap(path);
				FString str;
				str = Translations::TranslateOrDefault("MainDialogCaption", "%9");
				str += " (";
				str += path;
				str += ")";
				CFinalSunDlg::Instance->SetWindowText(str);
				strcpy_s(CFinalSunApp::MapPath(), path);
			}
			Gdiplus::Status result = Gdiplus::Status::AccessDenied;
			if (path.empty())
				path = CFinalSunAppExt::ExePathExt + "New map";
			size_t lastSlash = path.find_last_of("\\/");
			size_t lastDot = path.find_last_of('.');
			if (lastDot != std::string::npos && (lastSlash == std::string::npos || lastDot > lastSlash))
				path = path.substr(0, lastDot);
			path += CIsoViewExt::RenderSaveAsPNG ? ".png" : ".jpg";

			auto wpath = STDHelpers::StringToWString(path);
			int currentlighting = CFinalSunDlgExt::CurrentLighting;

			switch (CIsoViewExt::RenderLighing)
			{
			case None:
				setLighting(31000);
				break;
			case Normal:
				setLighting(31001);
				break;
			case LightningStorm:
				setLighting(31002);
				break;
			case Dominator:
				setLighting(31003);
				break;
			case Current:
			default:
				break;
			}

			auto thisTheater = CINIExt::CurrentDocument().GetString("Map", "Theater");
			thisTheater.MakeUpper();
			if (thisTheater == "NEWURBAN")
				thisTheater = "UBN";
			FString theaterSuffix = thisTheater.Mid(0, 3);
			auto oldIgnoreObjects = std::move(CIsoViewExt::MapRendererIgnoreObjects);
			CIsoViewExt::MapRendererIgnoreObjects.clear();
			if (CIsoViewExt::RenderIgnoreObjects)
			{
				FString ignoreSection = "MapRendererIgnoreObjects";
				if (auto pSection = CINI::FAData->GetSection(ignoreSection))
				{
					for (auto& [_, ID] : pSection->GetEntities())
					{
						CIsoViewExt::MapRendererIgnoreObjects.insert(ID);
					}
				}
				if (auto pSection = CINI::FAData->GetSection(ignoreSection + theaterSuffix))
				{
					for (auto& [_, ID] : pSection->GetEntities())
					{
						CIsoViewExt::MapRendererIgnoreObjects.insert(ID);
					}
				}
			}
			if (!CIsoViewExt::RenderInvisibleInGame)
			{
				const auto&& buildings = Variables::RulesMap.GetSection("BuildingTypes");
				for (auto& [_, ID] : buildings)
				{
					if (CINI::Rules->GetBool(ID, "InvisibleInGame")
						|| CINIExt::CurrentDocument->GetBool(ID, "InvisibleInGame"))
						CIsoViewExt::MapRendererIgnoreObjects.insert(ID);
				}
				const auto& overlays = Variables::RulesMap.ParseIndicies("OverlayTypes", true);
				for (int i = 0; i < overlays.size(); ++i)
				{
					const auto& value = overlays[i];
					if (Variables::RulesMap.GetBool(value, "IsRubble"))
						CIsoViewExt::MapRendererIgnoreObjects.insert(value);
					if (i == 100 || i == 101 || i == 231 || i == 232) // hidden bridges
						CIsoViewExt::MapRendererIgnoreObjects.insert(value);
				}
			}

			auto pIsoView = CIsoViewExt::GetExtension();

 			// Save the current view so it can be restored after rendering.
			// MoveToMapCoord below is computed with ScaledFactor forced to 1.0,
			// so it is wrong when the user is zoomed; leaving the view there
			// makes subsequent draws/screenshots target an out-of-map area
			// (black output and bogus observe coordinates).
			ppmfc::CPoint oldViewPos = pIsoView->ViewPosition;
			auto scrollState = [&](LONG object)
			{
				SCROLLBARINFO info{};
				info.cbSize = sizeof(info);
				if (!GetScrollBarInfo(pIsoView->GetSafeHwnd(), object, &info)) return UINT(ESB_ENABLE_BOTH);
				return UINT((info.rgstate[1] & STATE_SYSTEM_UNAVAILABLE ? ESB_DISABLE_LEFT : 0)
					| (info.rgstate[5] & STATE_SYSTEM_UNAVAILABLE ? ESB_DISABLE_RIGHT : 0));
			};
			const UINT oldVerticalScroll = scrollState(OBJID_VSCROLL);
			const UINT oldHorizontalScroll = scrollState(OBJID_HSCROLL);

			int& height = CMapData::Instance->Size.Height;
			int& width = CMapData::Instance->Size.Width;
			int startX, startY, endX, endY;
			int startPointX, startPointY, endPointX, endPointY;

			std::vector<std::unique_ptr<TempValueHolder<bool>>> rangeHolders;
			if (!CIsoViewExt::RenderFullMap)
			{
				const int localWidth = std::min(CMapData::Instance->LocalSize.Width, CMapData::Instance->Size.Width);
				const int localHeight = std::min(CMapData::Instance->LocalSize.Height, CMapData::Instance->Size.Height);
				if (localWidth <= 0 || localHeight <= 0)
				{
					const auto& local = CMapData::Instance->LocalSize;
					Logger::Info("Local size %d,%d,%d,%d is invalid for a %dx%d map; exporting the full map instead\n",
						local.Left, local.Top, local.Width, local.Height, width, height);
					ADD_TEMP_HOLDER(rangeHolders, CIsoViewExt::RenderFullMap, true);
				}
			}
			if (CIsoViewExt::RenderFullMap)
			{
				startX = width - 1;
				startY = 0;
				endX = height;
				endY = width + height + 1;
			}
			else
			{
				int mpL = std::max(CMapData::Instance->LocalSize.Left, 0);
				int mpT = std::max(CMapData::Instance->LocalSize.Top, 0);
				int mpW = std::min(CMapData::Instance->LocalSize.Width, CMapData::Instance->Size.Width);
				int mpH = std::min(CMapData::Instance->LocalSize.Height, CMapData::Instance->Size.Height);

				startY = mpT + mpL - 2;
				startX = width + mpT - mpL - 3;

				endX = width - mpL - mpW + mpT - 3 + mpH + 4;
				endY = mpT + mpL + mpW - 2 + mpH + 4;
			}

			startPointX = startX;
			startPointY = startY;
			endPointX = endX;
			endPointY = endY;
			pIsoView->MapCoord2ScreenCoord_Flat(startPointX, startPointY);
			pIsoView->MapCoord2ScreenCoord_Flat(endPointX, endPointY);
			if (CIsoViewExt::RenderFullMap)
				endPointY -= 15;

			FString failureStage = "Output dimensions";
			HRESULT exportStatus = S_OK;
			const int outputW = endPointX - startPointX;
			const int outputH = endPointY - startPointY;
			const uint64_t stride = outputW > 0 ? (uint64_t(outputW) * 3 + 3) & ~uint64_t(3) : 0;
			const uint64_t imageBytes = outputH > 0 ? stride * uint64_t(outputH) : 0;
			const bool streaming = imageBytes > (uint64_t(1) << 29);
			// The WIC encoders reject a single dimension above 65535 pixels, so
			// PNG beyond that cannot use the in-memory GDI+ save path and is
			// written by the built-in streaming encoder instead.
			const bool exceedsWicDimension = outputW > 65535 || outputH > 65535;
			bool saveAsPng = CIsoViewExt::RenderSaveAsPNG;
			bool useEncoder = streaming;
			MapExportFile output;
			std::unique_ptr<Bitmap> bitmap;
			VEHGuard v(false);
			try
			{
				do
				{
					result = Gdiplus::InvalidParameter;
					if (outputW <= 0 || outputH <= 0 || stride > INT_MAX) break;
					if (!saveAsPng && (outputW > 65535 || outputH > 65535))
					{
						saveAsPng = true;
						const size_t extension = path.find_last_of('.');
						if (extension != std::string::npos)
							path = path.substr(0, extension);
						path += ".png";
						wpath = STDHelpers::StringToWString(path);
						Logger::Info("JPEG output exceeds 65535 pixels; automatically switched to PNG: %s\n", path.c_str());
					}
					useEncoder = streaming || (saveAsPng && exceedsWicDimension);
					const char* backend = !useEncoder ? "GDI+ in-memory bitmap"
						: (saveAsPng ? "built-in PNG" : "WIC streaming JPEG");
					Logger::Info("Map export %dx%d, %s bytes, %s: %s\n", outputW, outputH,
						std::to_string(imageBytes).c_str(), backend, path.c_str());
					failureStage = "Create output file";
					exportStatus = output.Create(wpath);
					result = Gdiplus::GenericError;
					if (FAILED(exportStatus)) break;
					if (useEncoder)
					{
						// PNG never uses the WIC encoder: the built-in one has no
						// 65535 per-side limit. Only large JPEG still goes to WIC.
						if (saveAsPng)
						{
							failureStage = "Initialize built-in PNG encoder";
							exportStatus = output.InitializePng(outputW, outputH);
						}
						else
						{
							failureStage = "Initialize streaming JPEG encoder";
							exportStatus = output.InitializeJpeg(outputW, outputH);
						}
						if (FAILED(exportStatus)) break;
					}
					const int bandHeight = streaming ? static_cast<int>((std::min)(uint64_t(2048),
						(std::max)(uint64_t(1), (uint64_t(64) << 20) / stride))) : outputH;
					CRect r, cr;
					pIsoView->GetWindowRect(&r);
					pIsoView->AdaptRectForSecondScreen(&r);
					pIsoView->GetClientRect(&cr);
					int tileW = cr.Width(), tileH = cr.Height();
					if (tileW <= 0 || tileH <= 0) { tileW = r.Width(); tileH = r.Height(); }
					result = Gdiplus::InvalidParameter;
					failureStage = "Render viewport dimensions";
					if (tileW <= 0 || tileH <= 0) break;
					auto gridStep = [](int tile, int quantum)
					{
						int step = ((tile - 1) / quantum) * quantum;
						return step > 0 ? step : tile;
					};
					const int stepX = gridStep(tileW, 60), stepY = gridStep(tileH, 30);
					CRect validRange;
					validRange.left = 30 * (height + width + startY - startX) - r.Width() / 2 - r.left;
					validRange.top = 15 * (startY + startX) - r.Height() / 2 - r.top;
					validRange.right = 30 * (height + width + endY - endX) - r.Width() / 2 - r.left;
					validRange.bottom = 15 * (endY + endX) - r.Height() / 2 - r.top;
					const int64_t columns = (int64_t(validRange.right) + tileW - validRange.left + stepX - 1) / stepX;
					const int64_t rows = (int64_t(validRange.bottom) + tileH - validRange.top + stepY - 1) / stepY;
					const int64_t totalTiles = columns * rows;
					if (columns <= 0 || rows <= 0) break;
					CUpdateProgress progress(Translations::TranslateOrDefault("MapRendererProgressText",
						"Rendering, please wait..."), NULL);
					progress.ShowWindow(SW_SHOW);
					progress.UpdateWindow();
					progress.ProgressBar.SetRange(0, 1000);
					EnableScrollBar(pIsoView->GetSafeHwnd(), SB_BOTH, ESB_DISABLE_BOTH);
					result = Gdiplus::Ok;
					for (int bandY = 0; bandY < outputH && result == Gdiplus::Ok; )
					{
						const int currentH = (std::min)(bandHeight, outputH - bandY);
						failureStage = "Bitmap allocation";
						if (!bitmap || bitmap->GetHeight() != static_cast<UINT>(currentH))
						{
							CIsoViewExt::pFullBitmap = nullptr;
							bitmap.reset();
							bitmap.reset(new Bitmap(outputW, currentH, PixelFormat24bppRGB));
						}
						CIsoViewExt::pFullBitmap = bitmap.get();
						CIsoViewExt::RenderBitmapOffsetY = bandY;
						result = bitmap->GetLastStatus();
						if (result != Gdiplus::Ok) break;
						failureStage = "Initialize bitmap";
						{
							Graphics g(bitmap.get());
							result = g.GetLastStatus();
							if (result == Gdiplus::Ok) result = g.Clear(Color(0, 0, 0, 0));
						}
						if (result != Gdiplus::Ok) break;
						failureStage = "Render tile";
						for (int64_t row = 0; row < rows && result == Gdiplus::Ok; ++row)
						{
							const int viewY = static_cast<int>(validRange.top + row * stepY);
							const int tileY = r.top + viewY - startPointY + (CIsoViewExt::RenderFullMap ? 0 : 15);
							if (streaming && (tileY >= bandY + currentH || int64_t(tileY) + tileH <= bandY)) continue;
							pIsoView->ViewPosition.y = viewY;
							for (int64_t column = 0; column < columns; ++column)
							{
								pIsoView->ViewPosition.x = static_cast<int>(validRange.left + column * stepX);
								::SetScrollPos(pIsoView->GetSafeHwnd(), SB_VERT, viewY / 30 - width / 2 + 4, TRUE);
								::SetScrollPos(pIsoView->GetSafeHwnd(), SB_HORZ, pIsoView->ViewPosition.x / 60 - height / 2 + 1, TRUE);
								bool tileSuccess = false;
								for (int attempt = 0; attempt < 32 && !tileSuccess; ++attempt)
								{
									CIsoViewExt::RenderTileSuccess = false;
									pIsoView->Draw();
									tileSuccess = CIsoViewExt::RenderTileSuccess;
									if (!tileSuccess) Sleep(1);
								}
								if (!tileSuccess)
								{
									Logger::Error("Map export tile failed at (%d,%d), band %d\n", pIsoView->ViewPosition.x, viewY, bandY);
									result = Gdiplus::GenericError;
									break;
								}
								const int64_t completed = row * columns + column + 1;
								const int progressValue = streaming ? static_cast<int>(int64_t(bandY) * 1000 / outputH)
									: static_cast<int>(completed * 1000 / totalTiles);
								progress.ProgressBar.SetPos(progressValue);
								progress.ProgressBar.UpdateWindow();
								MSG msg;
								if (PeekMessage(&msg, nullptr, WM_PAINT, WM_PAINT, PM_REMOVE)) DispatchMessage(&msg);
							}
						}
						if (result != Gdiplus::Ok) break;
						if (useEncoder)
						{
							failureStage = "Encode image rows";
							exportStatus = output.Write(*bitmap);
							if (FAILED(exportStatus))
							{
								Logger::Error("Map export encoder write failed: %s\n", output.PngError());
								result = Gdiplus::GenericError;
								break;
							}
						}
						bandY += currentH;
					}
					if (result != Gdiplus::Ok) break;
					failureStage = "Save image";
					if (useEncoder)
					{
						exportStatus = output.Finish();
						if (FAILED(exportStatus))
						{
							Logger::Error("Map export encoder commit failed: %s\n", output.PngError());
							result = Gdiplus::GenericError;
							break;
						}
					}
					else
					{
						CLSID clsidEncoder{};
						UINT num = 0, size = 0;
						result = GetImageEncodersSize(&num, &size);
						if (result != Gdiplus::Ok) break;
						if (!num || !size) { result = Gdiplus::UnknownImageFormat; break; }
						std::vector<BYTE> codecs(size);
						auto info = reinterpret_cast<ImageCodecInfo*>(codecs.data());
						result = GetImageEncoders(num, size, info);
						if (result != Gdiplus::Ok) break;
						bool found = false;
						for (UINT i = 0; i < num; ++i)
							if (wcscmp(info[i].MimeType, saveAsPng ? L"image/png" : L"image/jpeg") == 0)
							{ clsidEncoder = info[i].Clsid; found = true; break; }
						if (!found) { result = Gdiplus::UnknownImageFormat; break; }
						ULONG quality = 80;
						EncoderParameters params{};
						params.Count = 1;
						params.Parameter[0].Guid = EncoderQuality;
						params.Parameter[0].Type = EncoderParameterValueTypeLong;
						params.Parameter[0].NumberOfValues = 1;
						params.Parameter[0].Value = &quality;
						result = bitmap->Save(output.Path(), &clsidEncoder, saveAsPng ? nullptr : &params);
						if (result != Gdiplus::Ok) break;
					}
					failureStage = "Publish output file";
					exportStatus = output.Publish();
					if (FAILED(exportStatus)) result = Gdiplus::GenericError;
				} while (false);
			}
			catch (const std::bad_alloc&) { result = Gdiplus::OutOfMemory; }
			catch (...) { result = Gdiplus::GenericError; }
			CIsoViewExt::pFullBitmap = nullptr;
			CIsoViewExt::RenderBitmapOffsetY = 0;
			CIsoViewExt::RenderStagingTexture.Reset();
			bitmap.reset();
			output.Close();
			CIsoViewExt::RenderingMap = false;
			pIsoView->ViewPosition = oldViewPos;
			if (CIsoViewExt::RenderLighing != Current) setLighting(currentlighting);
			CIsoViewExt::MapRendererIgnoreObjects = std::move(oldIgnoreObjects);
			EnableScrollBar(pIsoView->GetSafeHwnd(), SB_VERT, oldVerticalScroll);
			EnableScrollBar(pIsoView->GetSafeHwnd(), SB_HORZ, oldHorizontalScroll);
			::SetScrollPos(pIsoView->GetSafeHwnd(), SB_VERT, oldViewPos.y / 30 - width / 2 + 4, TRUE);
			::SetScrollPos(pIsoView->GetSafeHwnd(), SB_HORZ, oldViewPos.x / 60 - height / 2 + 1, TRUE);
			if (result != Gdiplus::Ok)
			{
				++failedMaps;
				Logger::Error("Map export failed: %s, %dx%d, GDI+ %d, HRESULT 0x%08X, %s\n",
					failureStage.c_str(), outputW, outputH, int(result), static_cast<int>(static_cast<uint32_t>(exportStatus)), path.c_str());
				FString message = Translations::TranslateOrDefault(result == Gdiplus::OutOfMemory ? "AllocFullMapBitmapFailed" : "MapRendererFailed",
					result == Gdiplus::OutOfMemory ? "Memory allocation failed, cannot render full map." : "Map export failed.");
				FString detail;
				detail.Format("\n%s\n%s (%dx%d)\nGDI+: %d; HRESULT: 0x%08X", path.c_str(), failureStage.c_str(), outputW, outputH,
					int(result), static_cast<int>(static_cast<uint32_t>(exportStatus)));
				message += detail;
				if (!batchProcess)
					::MessageBox(pIsoView->m_hWnd, message, Translations::TranslateOrDefault("Error", "Error"), MB_ICONWARNING);
				else if (failedMaps <= 10) { failedMapDetails += message; failedMapDetails += "\n\n"; }
			}
			CIsoViewExt::RenderingMap = false;

			if (CIsoViewExt::RenderLighing != Current)
				setLighting(currentlighting);

			if (ExtConfigs::EnableDarkMode)
			{
				::RedrawWindow(AfxGetMainWnd()->GetSafeHwnd(), NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
				::SendMessage(AfxGetMainWnd()->GetSafeHwnd(), WM_THEMECHANGED, 0, 0);
			}

			// Restore the user's view position. The rendering loop moved the
			// view while tiling the map; restoring avoids leaving the camera at
			// a position computed for ScaledFactor=1.0 that is wrong whenever
			// the user is zoomed (black screenshots, wrong observe coords).
			pIsoView->ViewPosition = oldViewPos;
			::SetScrollPos(pIsoView->GetSafeHwnd(), SB_VERT, pIsoView->ViewPosition.y / 30 - height / 2 + 4, TRUE);
			::SetScrollPos(pIsoView->GetSafeHwnd(), SB_HORZ, pIsoView->ViewPosition.x / 60 - width / 2 + 1, TRUE);

			if (result == Gdiplus::Status::Ok && !batchProcess)
			{
				FString templ = Translations::TranslateOrDefault(
					"MapRendererSuccess", "Saving output to"
				);
				templ += "\n%s";
				FString message;
				message.Format(templ, path);
				::MessageBox(CFinalSunDlg::Instance()->MyViewFrame.pIsoView->m_hWnd, message, "FA2sp", MB_ICONINFORMATION);
				endConfirmDialog = true;
			}

			CIsoViewExt::pFullBitmap = nullptr;

		};

		CMapRendererDlg dlg;
		if (dlg.DoModal() != IDCANCEL)
		{
			bool batchProcess = false;
			if (!dlg.BatchPaths.empty())
			{
				dlg.BatchPaths.erase(
					std::remove_if(dlg.BatchPaths.begin(), dlg.BatchPaths.end(),
						[](const FString& p) {
					return !fs::exists(fs::path(p.c_str()));
				}),
					dlg.BatchPaths.end());
				batchProcess = !dlg.BatchPaths.empty();
			}

			if (!CMapData::Instance->MapWidthPlusHeight && !batchProcess)
				return TRUE;

			auto tempScaledFactor = CIsoViewExt::ScaledFactor;
			CIsoViewExt::ScaledFactor = 1.0;
			if (ExtConfigs::DirectXRendering)
			{
				CIsoViewExt::g_pDX->SetZoomOut(CIsoViewExt::ScaledFactor);
			}
			std::vector<std::unique_ptr<TempValueHolder<bool>>> holders;
			std::vector<std::unique_ptr<TempValueHolder<BOOL>>> holders2;
			
			if (!CIsoViewExt::RenderCurrentLayers)
			{
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawStructures, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawInfantries, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawUnits, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawAircrafts, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawBasenodes, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawWaypoints, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawCelltags, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawMoneyOnMap, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawOverlays, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawTerrains, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawSmudges, true);
				if (dlg.b_Tube)
					ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawTubes, true);
				else
					ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawTubes, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawBounds, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawVeterancy, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawShadows, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawAlphaImages, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawAnnotations, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawFires, true);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawBaseNodeIndex, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::RockCells, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawStructuresFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawInfantriesFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawUnitsFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawAircraftsFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawBasenodesFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawCellTagsFilter, false);
				ADD_TEMP_HOLDER(holders, CIsoViewExt::EnableLiveDistanceRuler, false);
				ADD_TEMP_HOLDER(holders, ExtConfigs::InGameDisplay_Cloakable, true);
				ADD_TEMP_HOLDER(holders2, CFinalSunApp::Instance->ShowBuildingCells, FALSE);
				ADD_TEMP_HOLDER(holders2, CFinalSunApp::Instance->FlatToGround, FALSE);
				ADD_TEMP_HOLDER(holders2, CFinalSunApp::Instance->FrameMode, FALSE);
				ADD_TEMP_HOLDER(holders, ExtConfigs::UseDefaultUnitImage, false);
				ADD_TEMP_HOLDER(holders, ExtConfigs::UseDefaultUnitImage_TechnoAttachment, false);
			}
			else if (dlg.b_Tube)
			{
				ADD_TEMP_HOLDER(holders, CIsoViewExt::DrawTubes, true);
			}

			if (!batchProcess)
			{
				renderMap(CFinalSunApp::MapPath(), false);
			}
			else
			{
				for (const auto& p : dlg.BatchPaths)
				{
					renderMap(p, true);
					MyViewFrame.Minimap.Update();
					endConfirmDialog = true;
				}
			}

			if (batchProcess && failedMaps)
			{
				FString summary;
				summary.Format(Translations::TranslateOrDefault("MapRendererBatchFailed", "%d map export(s) failed. See log for details."), failedMaps);
				summary += "\n\n";
				summary += failedMapDetails;
				::MessageBox(CIsoViewExt::GetExtension()->m_hWnd, summary, Translations::TranslateOrDefault("Error", "Error"), MB_ICONWARNING);
			}
			CIsoViewExt::ScaledFactor = tempScaledFactor;
			if (ExtConfigs::DirectXRendering)
			{
				CIsoViewExt::g_pDX->SetZoomOut(CIsoViewExt::ScaledFactor);
			}
		}
		if (endConfirmDialog)
		{
			::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		}
	}
	else if (wmID == 40167)
	{
		if (!CMapData::Instance->MapWidthPlusHeight || MapValidatorAlive)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			FString path(CFinalSunApp::MapPath);
			if (path != "")
			{
				MessageBeep(MB_ICONWARNING);
				SaveMapExt::SaveMapSilent(path);
			}
			else
			{
				this->SaveMapAs();
			}
		}
		return TRUE;
	}
	else if (wmID == 30100)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitPropertyDlgFromProperty = true;
			if (CViewObjectsExt::DoPropertyBrush_Building())
			{
				CViewObjectsExt::InitializeOnUpdateEngine();
				CIsoView::CurrentCommand->Command = 0x17;
				CIsoView::CurrentCommand->Type = CViewObjectsExt::Set_Building;
			}
			CViewObjectsExt::InitPropertyDlgFromProperty = false;
		}
	}
	else if (wmID == 30101)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitPropertyDlgFromProperty = true;
			if (CViewObjectsExt::DoPropertyBrush_Infantry())
			{
				CViewObjectsExt::InitializeOnUpdateEngine();
				CIsoView::CurrentCommand->Command = 0x17;
				CIsoView::CurrentCommand->Type = CViewObjectsExt::Set_Infantry;
			}
			CViewObjectsExt::InitPropertyDlgFromProperty = false;
		}
	}
	else if (wmID == 30102)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitPropertyDlgFromProperty = true;
			if (CViewObjectsExt::DoPropertyBrush_Vehicle())
			{
				CViewObjectsExt::InitializeOnUpdateEngine();
				CIsoView::CurrentCommand->Command = 0x17;
				CIsoView::CurrentCommand->Type = CViewObjectsExt::Set_Vehicle;
			}
			CViewObjectsExt::InitPropertyDlgFromProperty = false;
		}
	}
	else if (wmID == 30103)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitPropertyDlgFromProperty = true;
			if (CViewObjectsExt::DoPropertyBrush_Aircraft())
			{
				CViewObjectsExt::InitializeOnUpdateEngine();
				CIsoView::CurrentCommand->Command = 0x17;
				CIsoView::CurrentCommand->Type = CViewObjectsExt::Set_Aircraft;
			}
			CViewObjectsExt::InitPropertyDlgFromProperty = false;
		}
	}
	else if (wmID == 30109)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			TechnoDialog = nullptr;
			TechnoDialog = std::make_unique<CTechnoDialog>();
			if (TechnoDialog->DoModal() == IDOK)
			{
				CViewObjectsExt::InitializeOnUpdateEngine();
				CIsoView::CurrentCommand->Command = 0x17;
				CIsoView::CurrentCommand->Type = CViewObjectsExt::Set_Count;
			}
		}
	}
	else if (wmID == 30104)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitializeOnUpdateEngine();
			CIsoView::CurrentCommand->Command = 1;
			CIsoView::CurrentCommand->Type = 6;
			CIsoView::CurrentCommand->Param = 1;
		}
	}
	else if (wmID == 30105)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitializeOnUpdateEngine();
			CIsoView::CurrentCommand->Command = 0x2; // delete
			CIsoView::CurrentCommand->Type = 0;
		}
	}
	else if (wmID == 30106)
	{
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			CViewObjectsExt::InitializeOnUpdateEngine();
			CIsoView::CurrentCommand->Command = 0x1B; // view object
			CIsoView::CurrentCommand->Type = CViewObjectsExt::ObjectTerrainType::All;
		}
	}
	else if (wmID == 40038)
	{
		CMiscSettings::InitNewSpecialFlags();
		return TRUE;
	}
	else if (wmID == 40037)
	{
		CMiscSettings::InitNewSinglePlayer();
		return TRUE;
	}
	else if (wmID == 40036)
	{
		CMiscSettings::InitNewBasic();
		return TRUE;
	}
	for (auto& [id, info] : CheckButtonMap)
	{
		if (wmID == id)
		{
			info.ToggleExternalValue();
			bool isChecked = info.GetExternalValue();
			CFinalSunDlgExt::CheckToolBarButton(id, isChecked);
			CheckMenuItem(hMenu, wmID, isChecked ? MF_CHECKED : MF_UNCHECKED);

			auto writeToConfig = [](const char* lpSection, const char* lpKey, const char* lpValue)
			{
				CINI ini;
				ppmfc::CString path = CFinalSunAppExt::ExePathExt;
				path += "\\FinalAlert.ini";
				ini.ClearAndLoad(path);
				ini.WriteString(lpSection, lpKey, lpValue);
				ini.WriteToFile(path);
			};

			switch (id)
			{
			case 40123:
			{
				writeToConfig("UserInterface", "ShowBuildingCells", isChecked ? "1" : "0");
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
				break;
			}
			case 40104:
			{
				writeToConfig("UserInterface", "DisableAutoShore", isChecked ? "1" : "0");
				break;
			}
			case 40105:
			{
				writeToConfig("UserInterface", "DisableAutoLat", isChecked ? "1" : "0");
				break;
			}
			case 40115:
			{
				if (!CMapData::Instance->MapWidthPlusHeight)
				{
					info.SetExternalValue(false);
					CFinalSunDlgExt::CheckToolBarButton(id, false);
					this->PlaySound(FASoundType::Error);
					break;
				}
				auto& view = this->MyViewFrame.pTileSetBrowserFrame->View;
				if (view.CurrentMode == 1)
					view.SelectTileSet(view.CurrentTileset, TRUE);
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
				break;
			}
			case 40085:
			{
				if (!CMapData::Instance->MapWidthPlusHeight)
				{
					info.SetExternalValue(false);
					CFinalSunDlgExt::CheckToolBarButton(id, false);
					this->PlaySound(FASoundType::Error);
					break;
				}
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
				break;
			}
			case 30107:
			{
				if (!CMapData::Instance->MapWidthPlusHeight)
				{
					info.SetExternalValue(false);
					CFinalSunDlgExt::CheckToolBarButton(id, false);
					this->PlaySound(FASoundType::Error);
					break;
				}
				if (isChecked)
					MyViewFrame.Minimap.Update();
				else
					::ShowWindow(MyViewFrame.Minimap, SW_HIDE);
				break;
			}
			case 30111:
			{
				if (ExtConfigs::ViewObjectsFloating)
				{
					if (MyViewFrame.pViewObjects)
					{

						HWND hFrame = ::GetParent(MyViewFrame.pViewObjects->GetSafeHwnd());
						if (hFrame)
							::ShowWindow(hFrame, isChecked ? SW_SHOW : SW_HIDE);
					}
				}
				else if (MyViewFrame.SplitterWnd.m_hWnd)
				{
					int cxCur, cxMin;
					MyViewFrame.SplitterWnd.GetColumnInfo(0, cxCur, cxMin);
					if (isChecked)
					{
						CRect rcFrame;
						MyViewFrame.GetClientRect(&rcFrame);
						int totalWidth = std::max(1, rcFrame.Width());
						float percent = CFinalSunDlgExt::SavedViewObjectsWidthPercentage > 0.0f
							? CFinalSunDlgExt::SavedViewObjectsWidthPercentage
							: 0.25f;
						int viewWidth = static_cast<int>(totalWidth * percent);
						const int minView = 20;
						if (viewWidth < minView) viewWidth = minView;
						if (viewWidth > totalWidth - minView) viewWidth = totalWidth - minView;
						MyViewFrame.SplitterWnd.SetColumnInfo(0, viewWidth, minView);
						MyViewFrame.SplitterWnd.RecalcLayout();
						if (MyViewFrame.pIsoView)
							MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
					}
					else
					{
						if (cxCur > 0)
						{
							CRect rcFrame;
							MyViewFrame.GetClientRect(&rcFrame);
							int totalWidth = std::max(1, rcFrame.Width() - GetSystemMetrics(SM_CXVSCROLL));
							CFinalSunDlgExt::SavedViewObjectsWidthPercentage = static_cast<float>(cxCur) / totalWidth;
						}
						MyViewFrame.SplitterWnd.SetColumnInfo(0, 0, 0);

						if (!CFinalSunDlgExt::HasTileSetBrowserFloating)
						{
							MyViewFrame.SplitterWnd.RecalcLayout();
							if (ExtConfigs::VerticalLayout)
							{							
								CRect rcFrame;
								GetClientRect(&rcFrame);						
								MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(0, rcFrame.Width(), 20);
								MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(1, 0, 0);
								MyViewFrame.pRightFrame->CSplitter.RecalcLayout();
							}
						}
						else
						{				
							MyViewFrame.SplitterWnd.RecalcLayout();
						}
						
						if (MyViewFrame.pIsoView)
							MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
					}
				}
				break;
			}
			case 30112:
			{
				if (ExtConfigs::TileSetBrowserFloating)
				{
					if (MyViewFrame.pTileSetBrowserFrame)
					{
						HWND hTileBrowser = MyViewFrame.pTileSetBrowserFrame->GetSafeHwnd();
						if (hTileBrowser)
							::ShowWindow(hTileBrowser, isChecked ? SW_SHOW : SW_HIDE);
					}
				}
				else if (MyViewFrame.pRightFrame && MyViewFrame.pRightFrame->CSplitter.m_hWnd)
				{
					CRect rcFrame;
					MyViewFrame.pRightFrame->GetClientRect(&rcFrame);
					const int minIso = 20;
					const int minTile = 20;
					if (ExtConfigs::VerticalLayout)
					{
						int cxCur, cxMin;
						MyViewFrame.pRightFrame->CSplitter.GetColumnInfo(1, cxCur, cxMin);
						int totalWidth = std::max(1, rcFrame.Width());
						if (isChecked)
						{
							float percent = CFinalSunDlgExt::SavedTileSetBrowserSizePercentage > 0.0f
								? CFinalSunDlgExt::SavedTileSetBrowserSizePercentage
								: 0.375f;
							int tileWidth = static_cast<int>(totalWidth * percent);
							if (tileWidth < minTile) tileWidth = minTile;
							if (tileWidth > totalWidth - minIso) tileWidth = totalWidth - minIso;
							MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(0, totalWidth - tileWidth, minIso);
							MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(1, tileWidth, minTile);
						}
						else
						{
							if (cxCur > 0)
								CFinalSunDlgExt::SavedTileSetBrowserSizePercentage = static_cast<float>(cxCur) / totalWidth;					
							MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(0, totalWidth, minIso);
							MyViewFrame.pRightFrame->CSplitter.SetColumnInfo(1, 0, 0);
						}
					}
					else
					{
						int cyCur, cyMin;
						MyViewFrame.pRightFrame->CSplitter.GetRowInfo(1, cyCur, cyMin);
						int totalHeight = std::max(1, rcFrame.Height());
						if (isChecked)
						{
							float percent = CFinalSunDlgExt::SavedTileSetBrowserSizePercentage > 0.0f
								? CFinalSunDlgExt::SavedTileSetBrowserSizePercentage
								: 0.375f;
							int tileHeight = static_cast<int>(totalHeight * percent);
							if (tileHeight < minTile) tileHeight = minTile;
							if (tileHeight > totalHeight - minIso) tileHeight = totalHeight - minIso;
							MyViewFrame.pRightFrame->CSplitter.SetRowInfo(0, totalHeight -tileHeight, minIso);
							MyViewFrame.pRightFrame->CSplitter.SetRowInfo(1, tileHeight, minTile);
						}
						else
						{
							if (cyCur > 0)
								CFinalSunDlgExt::SavedTileSetBrowserSizePercentage = static_cast<float>(cyCur) / totalHeight;
							MyViewFrame.pRightFrame->CSplitter.SetRowInfo(0, totalHeight, minIso);
							MyViewFrame.pRightFrame->CSplitter.SetRowInfo(1, 0, 0);
						}
					}
					MyViewFrame.pRightFrame->CSplitter.RecalcLayout();
					if (MyViewFrame.pIsoView)
						MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
				}
				break;
			}
			default:
				break;
			}

			return TRUE;
		}
	}


	auto closeFA2Window = [this, &wmID](int wmID2, ppmfc::CDialog& dialog)
	{
		if (wmID2 == wmID)
		{
			if (dialog.m_hWnd != NULL)
			{
				dialog.EndDialog(NULL);
			}
		}
	};

	closeFA2Window(40040, this->MapD);
	closeFA2Window(40039, this->Houses);
	closeFA2Window(40043, this->Lighting);
	closeFA2Window(40048, this->AITriggerTypesEnable);

	if (wmID == 40152 || wmID == 40153)
	{
		auto& map = CMapData::Instance();
		const bool lat = wmID == 40152;
		const auto& selected = MultiSelection::SelectedCoords;
		if (!map.MapWidthPlusHeight || !map.CellDataCount)
			this->PlaySound(FASoundType::Error);
		else
		{
			std::vector<BYTE> mask;
			RECT bounds{};
			bool apply = false;
			if (selected.empty())
			{
				const FString title = lat
					? Translations::TranslateOrDefault("AutocreateLAT", "Autocreate LAT")
					: Translations::TranslateOrDefault("SmoothWater", "Smooth Water");
				const FString message = lat
					? Translations::TranslateOrDefault("AutocreateLATmessage", "FA2 will recalculate LAT for the entire Map according to the rules of the game engine, which can be undone using the undo key. Do you want to continue?")
					: Translations::TranslateOrDefault("SmoothWatermessage", "FA2 will regenerate the water and eliminate fragmented terrain tiles, which can be undone using the undo key. Do you want to continue?");
				apply = ::MessageBox(CFinalSunDlg::Instance()->MyViewFrame.pIsoView->m_hWnd, message, title, MB_YESNO) == IDYES;
			}
			else
			{
				mask.resize(map.CellDataCount);
				for (const auto& p : selected)
				{
					if (!map.IsCoordInMap(p.X, p.Y))
						continue;
					mask[map.GetCoordIndex(p.X, p.Y)] = 1;
					if (!apply)
						bounds = { p.X, p.Y, p.X + 1, p.Y + 1 };
					else
					{
						bounds.left = (std::min<LONG>)(bounds.left, p.X);
						bounds.top = (std::min<LONG>)(bounds.top, p.Y);
						bounds.right = (std::max<LONG>)(bounds.right, p.X + 1);
						bounds.bottom = (std::max<LONG>)(bounds.bottom, p.Y + 1);
					}
					apply = true;
				}
			}
			if (apply)
			{
				map.SaveUndoRedoData(true, bounds.left, bounds.top, bounds.right, bounds.bottom);
				if (lat)
					CMapDataExt::SmoothLAT(mask);
				else
					CMapDataExt::SmoothWater(mask);
				for (const auto& p : selected)
					if (map.IsCoordInMap(p.X, p.Y))
						map.UpdateMapPreviewAt(p.X, p.Y);
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
			}
		}
	}
	//delete objects
	if (wmID == 40136)
	{
		if (!isInIsoView())
			return TRUE;
		if (!CMapData::Instance->MapWidthPlusHeight)
		{
			this->PlaySound(FASoundType::Error);
		}
		else
		{
			MessageBeep(MB_ICONWARNING);

			auto point = CIsoViewExt::GetExtension()->GetCurrentMapCoord(CIsoViewExt::GetExtension()->MouseCurrentPosition);
			if (DeleteMousePointedObjects(point.X, point.Y))
				::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		}
	}

	//F5
	if (wmID == 40053)
	{
		HWND hWnd = GetActiveWindow();
		if (hWnd == CNewAITrigger::GetHandle()) {
			::SendMessage(CNewAITrigger::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewINIEditor::GetHandle()) {
			::SendMessage(CNewINIEditor::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewScript::Instance.GetHandle()) {
			::SendMessage(CNewScript::Instance.GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewTaskforce::Instance.GetHandle()) {
			::SendMessage(CNewTaskforce::Instance.GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewTeamTypes::Instance.GetHandle() || hWnd == CNewTeamTypes::Combined.GetHandle()) {
			::SendMessage(hWnd, 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CSearhReference::GetHandle()) {
			::SendMessage(CSearhReference::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CTriggerAnnotation::GetHandle()) {
			::SendMessage(CTriggerAnnotation::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CObjectSearch::GetHandle()) {
			::SendMessage(CObjectSearch::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CTerrainGenerator::GetHandle()) {
			::SendMessage(CTerrainGenerator::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CFA2spOptions::GetHandle()) {
			::SendMessage(CFA2spOptions::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewLocalVariables::GetHandle()) {
			::SendMessage(CNewLocalVariables::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CTriggerAnnotation::GetHandle()) {
			::SendMessage(CTriggerAnnotation::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CCsfEditor::GetHandle()) {
			::SendMessage(CCsfEditor::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CFScriptConsole::GetHandle()) {
			CFScriptConsole::Show(GetSafeHwnd());
			return TRUE;
		}
		else if (hWnd == CLuaConsole::GetHandle()) {
			::SendMessage(CLuaConsole::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CBatchTrigger::GetHandle()) {
			::SendMessage(CBatchTrigger::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewTaskforce::Instance.GetHandle()) {
			::SendMessage(CNewTaskforce::Instance.GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CNewHouse::GetHandle()) {
			::SendMessage(CNewHouse::GetHandle(), 114514, 0, 0);
			return TRUE;
		}
		else if (hWnd == CMiscSettings::NewSpecialFlags.m_hWnd) {
			CMiscSettings::InitNewSpecialFlags();
			return TRUE;
		}
		else if (hWnd == CMiscSettings::NewBasic.m_hWnd) {
			CMiscSettings::InitNewBasic();
			return TRUE;
		}
		else if (hWnd == CMiscSettings::NewSinglePlayer.m_hWnd) {
			CMiscSettings::InitNewSinglePlayer();
			return TRUE;
		}
		for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
		{
			if (hWnd == CNewTrigger::Instance[i].GetHandle()) {
				::SendMessage(CNewTrigger::Instance[i].GetHandle(), 114514, 0, 0);
				return TRUE;
			}
		}

		int newParam = 0;
		auto refreshFA2Window = [this, &hWnd, &newParam, wmMsg](int wmID2, ppmfc::CDialog& dialog)
			{
				if (dialog.m_hWnd == hWnd)
				{
					dialog.EndDialog(IDCANCEL);
					newParam = MAKELONG(wmID2, wmMsg);
				}
				return false;
			};

		refreshFA2Window(40040, this->MapD);
		refreshFA2Window(40039, this->Houses);
		refreshFA2Window(40043, this->Lighting);
		refreshFA2Window(40048, this->AITriggerTypesEnable);

		if (newParam != 0)
			return this->ppmfc::CDialog::OnCommand(newParam, lParam);

	}
	// CTRL+C CTRL+V CTRL+Z CTRL+Y CTRL+X
	if (wmID == 57634 || wmID == 57637 || wmID == 57643 || wmID == 57644 || wmID == 40166)
	{
		if (!isInIsoView())
			return TRUE;
	}

	if (wmID == 40169)
	{
		auto newParam = MAKELONG(57643, wmMsg);
		return this->ppmfc::CDialog::OnCommand(newParam, lParam);
	}
	if (wmID == 40170)
	{
		auto newParam = MAKELONG(57644, wmMsg);
		return this->ppmfc::CDialog::OnCommand(newParam, lParam);
	}
	if (wmID == 40171)
	{
		auto newParam = MAKELONG(57634, wmMsg);
		return this->ppmfc::CDialog::OnCommand(newParam, lParam);
	}
	if (wmID == 40173)
	{
		auto newParam = MAKELONG(57637, wmMsg);
		return this->ppmfc::CDialog::OnCommand(newParam, lParam);
	}
	CopyPaste::IsCutting = false;
	if (wmID == 40166 || wmID == 40172)
	{
		// cutting also uses copying logic
		CopyPaste::IsCutting = true;
		auto newParam = MAKELONG(57634, wmMsg);
		return this->ppmfc::CDialog::OnCommand(newParam, lParam);
	}

	return this->ppmfc::CDialog::OnCommand(wParam, lParam);
}
bool CFinalSunDlgExt::CheckProperty_Vehicle(CUnitData data)
{
	if (!CViewObjectsExt::VehicleBrushDlg)
		return true;

	auto CheckValue = [&](int nCheckBoxIdx, ppmfc::CString& src, ppmfc::CString& dst)
		{
			if (CViewObjectsExt::VehicleBrushBools[nCheckBoxIdx - 1300])
			{
				if (dst == src) return true;
				else return false;
			}
			return true;
		};
	if (
		CheckValue(1300, CViewObjectsExt::VehicleBrushDlg->CString_House, data.House) &&
		CheckValue(1301, CViewObjectsExt::VehicleBrushDlg->CString_HealthPoint, data.Health) &&
		CheckValue(1302, CViewObjectsExt::VehicleBrushDlg->CString_State, data.Status) &&
		CheckValue(1303, CViewObjectsExt::VehicleBrushDlg->CString_Direction, data.Facing) &&
		CheckValue(1304, CViewObjectsExt::VehicleBrushDlg->CString_VeteranLevel, data.VeterancyPercentage) &&
		CheckValue(1305, CViewObjectsExt::VehicleBrushDlg->CString_Group, data.Group) &&
		CheckValue(1306, CViewObjectsExt::VehicleBrushDlg->CString_OnBridge, data.IsAboveGround) &&
		CheckValue(1307, CViewObjectsExt::VehicleBrushDlg->CString_FollowerID, data.FollowsIndex) &&
		CheckValue(1308, CViewObjectsExt::VehicleBrushDlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
		CheckValue(1309, CViewObjectsExt::VehicleBrushDlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
		CheckValue(1310, CViewObjectsExt::VehicleBrushDlg->CString_Tag, data.Tag)
		)
		return true;
	else
		return false;
}

bool CFinalSunDlgExt::CheckProperty_Building(CBuildingData data)
{
	if (!CViewObjectsExt::BuildingBrushDlg)
		return true;

	auto CheckValue = [&](int nCheckBoxIdx, ppmfc::CString& src, ppmfc::CString& dst)
		{
			if (CViewObjectsExt::BuildingBrushBools[nCheckBoxIdx - 1300])
			{
				if (dst == src) return true;
				else return false;
			}
			return true;
		};
	if (
		CheckValue(1300, CViewObjectsExt::BuildingBrushDlg->CString_House, data.House) &&
		CheckValue(1301, CViewObjectsExt::BuildingBrushDlg->CString_HealthPoint, data.Health) &&
		CheckValue(1302, CViewObjectsExt::BuildingBrushDlg->CString_Direction, data.Facing) &&
		CheckValue(1303, CViewObjectsExt::BuildingBrushDlg->CString_Sellable, data.AISellable) &&
		CheckValue(1304, CViewObjectsExt::BuildingBrushDlg->CString_Rebuildable, data.AIRebuildable) &&
		CheckValue(1305, CViewObjectsExt::BuildingBrushDlg->CString_EnergySupport, data.PoweredOn) &&
		CheckValue(1306, CViewObjectsExt::BuildingBrushDlg->CString_UpgradeCount, data.Upgrades) &&
		CheckValue(1307, CViewObjectsExt::BuildingBrushDlg->CString_Spotlight, data.SpotLight) &&
		CheckValue(1308, CViewObjectsExt::BuildingBrushDlg->CString_Upgrade1, data.Upgrade1) &&
		CheckValue(1309, CViewObjectsExt::BuildingBrushDlg->CString_Upgrade2, data.Upgrade2) &&
		CheckValue(1310, CViewObjectsExt::BuildingBrushDlg->CString_Upgrade3, data.Upgrade3) &&
		CheckValue(1311, CViewObjectsExt::BuildingBrushDlg->CString_AIRepairs, data.AIRepairable) &&
		CheckValue(1312, CViewObjectsExt::BuildingBrushDlg->CString_ShowName, data.Nominal) &&
		CheckValue(1313, CViewObjectsExt::BuildingBrushDlg->CString_Tag, data.Tag)
		)
	return true;
	else
		return false;
}

bool CFinalSunDlgExt::CheckProperty_Infantry(CInfantryData data)
{
	if (!CViewObjectsExt::InfantryBrushDlg)
		return true;

	auto CheckValue = [&](int nCheckBoxIdx, ppmfc::CString& src, ppmfc::CString& dst)
		{
			if (CViewObjectsExt::InfantryBrushBools[nCheckBoxIdx - 1300])
			{
				if (dst == src) return true;
				else return false;
			}
			return true;
		};
	if (
		CheckValue(1300, CViewObjectsExt::InfantryBrushDlg->CString_House, data.House) &&
		CheckValue(1301, CViewObjectsExt::InfantryBrushDlg->CString_HealthPoint, data.Health) &&
		CheckValue(1302, CViewObjectsExt::InfantryBrushDlg->CString_State, data.Status) &&
		CheckValue(1303, CViewObjectsExt::InfantryBrushDlg->CString_Direction, data.Facing) &&
		CheckValue(1304, CViewObjectsExt::InfantryBrushDlg->CString_VerteranStatus, data.VeterancyPercentage) &&
		CheckValue(1305, CViewObjectsExt::InfantryBrushDlg->CString_Group, data.Group) &&
		CheckValue(1306, CViewObjectsExt::InfantryBrushDlg->CString_OnBridge, data.IsAboveGround) &&
		CheckValue(1307, CViewObjectsExt::InfantryBrushDlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
		CheckValue(1308, CViewObjectsExt::InfantryBrushDlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
		CheckValue(1309, CViewObjectsExt::InfantryBrushDlg->CString_Tag, data.Tag)
		)
	return true;
	else
		return false;
}

bool CFinalSunDlgExt::CheckProperty_Aircraft(CAircraftData data)
{
	if (!CViewObjectsExt::AircraftBrushDlg)
		return true;

	auto CheckValue = [&](int nCheckBoxIdx, ppmfc::CString& src, ppmfc::CString& dst)
		{
			if (CViewObjectsExt::AircraftBrushBools[nCheckBoxIdx - 1300])
			{
				if (dst == src) return true;
				else return false;
			}
			return true;
		};
	if (
		CheckValue(1300, CViewObjectsExt::AircraftBrushDlg->CString_House, data.House) &&
		CheckValue(1301, CViewObjectsExt::AircraftBrushDlg->CString_HealthPoint, data.Health) &&
		CheckValue(1302, CViewObjectsExt::AircraftBrushDlg->CString_Direction, data.Facing) &&
		CheckValue(1303, CViewObjectsExt::AircraftBrushDlg->CString_State, data.Status) &&
		CheckValue(1304, CViewObjectsExt::AircraftBrushDlg->CString_VeteranLevel, data.VeterancyPercentage) &&
		CheckValue(1305, CViewObjectsExt::AircraftBrushDlg->CString_Group, data.Group) &&
		CheckValue(1306, CViewObjectsExt::AircraftBrushDlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
		CheckValue(1307, CViewObjectsExt::AircraftBrushDlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
		CheckValue(1308, CViewObjectsExt::AircraftBrushDlg->CString_Tag, data.Tag)
		)
	return true;
	else
		return false;
}

bool CFinalSunDlgExt::DeleteMousePointedObjects(int X, int Y)
{
	auto makeOrAppendRecord = [](int recordType)
	{
		if (!ObjectRecord::ObjectRecord_HoldingPtr)
			ObjectRecord::ObjectRecord_HoldingPtr = CMapDataExt::MakeObjectRecord(recordType, true);
		else
			ObjectRecord::ObjectRecord_HoldingPtr->appendRecord(recordType);
	};

	if (!CMapDataExt::IsCoordInFullMap(X, Y))
		return false;

	auto cell = CMapData::Instance->GetCellAt(X, Y);

	using namespace MapObjects;
	LayerSelection targets;
	const auto layers = CellLayers::At(X, Y);
	for (auto kind : {Kind::Infantry, Kind::Building, Kind::Unit, Kind::Aircraft})
		targets.Add(layers, kind, Layers::All);
	int flags = targets.Flags();
	if (cell->Terrain >= 0) flags |= ObjectRecord::RecordType::Terrain;
	if (cell->Smudge >= 0) flags |= ObjectRecord::RecordType::Smudge;
	if (flags)
	{
		makeOrAppendRecord(flags);
		targets.Erase();
		if (cell->Terrain >= 0) CMapData::Instance->DeleteTerrainData(cell->Terrain);
		if (cell->Smudge >= 0) CMapData::Instance->DeleteSmudgeData(cell->Smudge);
	}
	CIsoViewExt::HistoryRecord_IsHoldingLButton = false;
	ObjectRecord::ObjectRecord_HoldingPtr = nullptr;

	return flags != 0;
}

BOOL CFinalSunDlgExt::PreTranslateMessageExt(MSG* pMsg)
{
	if (CViewObjectsExt::LoadingBrowser)
		CViewObjectsExt::SetBrowserLoad(false);
	if (pMsg->message == WM_SYSKEYDOWN || pMsg->message == WM_SYSKEYUP) {
		if (pMsg->wParam == VK_MENU) {
			return TRUE;
		}
		// Alt+X / Alt+C / Alt+V work whenever a trigger or script editor is the
		// active window, no matter which control inside it has the focus.
		if (pMsg->message == WM_SYSKEYDOWN &&
			(pMsg->wParam == 'X' || pMsg->wParam == 'C' || pMsg->wParam == 'V')) {
			if (CNewScript::Combined.HandleClipboardShortcut(pMsg->wParam) ||
				CNewScript::Instance.HandleClipboardShortcut(pMsg->wParam) ||
				CNewTrigger::HandleClipboardShortcut(pMsg->wParam)) {
				return TRUE;
			}
		}
	}
	switch (pMsg->message)
	{
	// A stroke can end over another control instead of the map view.
	case WM_LBUTTONUP:
	case WM_NCLBUTTONUP:
		MapObjectList::Instance.EndPlacement();
		break;
	case WM_TIMER:
	{
		// Animation preview: frames are advanced by a timer on the main dialog
		// (the timer is created in AnimPreview::Play).
		if (AnimPreview::IsTimerMessage(pMsg->wParam))
		{
			AnimPreview::OnTimer();
			// Return TRUE so the message is not dispatched: the game's own
			// OnTimer must not receive this unknown timer id.
			return TRUE;
		}
		break;
	}
	//case WM_INITDIALOG:
	//	;
	//  SetWindowTheme(*this, L"DarkMode_Explorer", NULL);
	case WM_KEYDOWN:
		if (pMsg->wParam == VK_RETURN)
		{
			HWND hWnd = GetFocus();					// EDIT		COMBOBOX_DROPDOWN
			HWND hParent1 = ::GetParent(hWnd);		// WINDOW	COMBOBOX
			HWND hParent2 = ::GetParent(hParent1);	//			WINDOW
			
			if (hWnd == ::GetDlgItem(CObjectSearch::GetHandle(), CObjectSearch::Input)) {
				::ShowWindow(CObjectSearch::GetHandle(), SW_SHOW);
				::SendMessage(CObjectSearch::GetHandle(), 114516, 0, 0);
				return TRUE;
			}
		}
		if (CIsoView::CurrentCommand->Command == 0x1E)
		{
			if (pMsg->wParam == 'A')
			{
				CViewObjectsExt::AutoConnect_Cancel();
				CViewObjectsExt::PlaceConnectedTile_AutoConnect = !CViewObjectsExt::PlaceConnectedTile_AutoConnect;
				return TRUE;
			}
			for (int i = 0; i < 10; ++i)
			{
				if (pMsg->wParam == i + '0' || pMsg->wParam == i + VK_NUMPAD0)
				{
					int ctIndex = CIsoView::CurrentCommand->Type;
					auto& info = CViewObjectsExt::TreeView_ConnectedTileMap[ctIndex];
					auto& tileSet = CViewObjectsExt::ConnectedTileSets[info.Index];
					if (tileSet.ToSetPress[i] > -1)
					{
						// switching the connected tile set discards a pending preview
						CViewObjectsExt::AutoConnect_Cancel();
						for (auto& [ctIndex2, info2] : CViewObjectsExt::TreeView_ConnectedTileMap)
						{
							if (info2.Index == tileSet.ToSetPress[i] && info2.Front == info.Front)
							{
								CIsoView::CurrentCommand->Type = ctIndex2;
							}
						}
					}
				}
			}
		}

		break;
	case WM_MOUSEWHEEL:
	{		        
		if (GetKeyState(VK_CONTROL) & 0x8000)
		{
			POINT pt;
			GetCursorPos(&pt);
			if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
			{
				int zDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
				if (zDelta < 0) {
					CIsoViewExt::Zoom(0.1);
				}
				else {
					CIsoViewExt::Zoom(-0.1);
				}
			}
		}
		else if (GetKeyState(VK_MENU) & 0x8000)
		{
			POINT pt;
			GetCursorPos(&pt);
			if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
			{
				int zDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
				auto pBrushSize = (ppmfc::CComboBox*)CFinalSunDlg::Instance->BrushSize.GetDlgItem(1377);
				int index = std::clamp(pBrushSize->GetCurSel() + (zDelta > 0 ? -1 : 1), 0, pBrushSize->GetCount() - 1);
				pBrushSize->SetCurSel(index);
				ChangeBrushSize(index);
			}
		}
		else if (CIsoView::CurrentCommand->Command == 1)
		{
			int facingIndex = -1;
			switch (CIsoView::CurrentCommand->Type)
			{
			case 1: facingIndex = 2; break; // Infantry
			case 2: facingIndex = 1; break; // Building
			case 3: facingIndex = 0; break; // Aircraft
			case 4: facingIndex = 3; break; // Vehicle
			}

			if (facingIndex >= 0
				&& !(CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 7)
				&& !CIsoView::GetInstance()->Drag
				&& CIsoView::CurrentCommand->Command != 21)
			{
				POINT pt;
				GetCursorPos(&pt);
				if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
				{
					int zDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
					// infantry always stays at 8 directions (step 32), others follow ExtFacings
					const int step = (facingIndex == 2) ? 32 : (ExtConfigs::ExtFacings_Scroll ? 8 : 32);
					const int count = 256 / step;
					// snap the stored value onto the current preset grid, then step one preset
					int idx = (CIsoViewExt::AutoPropertyBrushFacing[facingIndex] + step / 2) / step;
					idx %= count;
					idx = (idx + (zDelta < 0 ? 1 : -1)) % count;
					if (idx < 0)
						idx += count;
					CIsoViewExt::AutoPropertyBrushFacing[facingIndex] = idx * step;
					::ScreenToClient(CIsoView::GetInstance()->GetSafeHwnd(), &pt);
					CIsoView::GetInstance()->OnMouseMove(0, pt);
				}
			}
		}
		// last one
		else if (CIsoView::CurrentCommand->Command == 0x27 && CMapData::Instance->MapWidthPlusHeight)
		{
			POINT pt;
			GetCursorPos(&pt);
			if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
			{
				int zDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
				CMapDataExt::RampGeneratorAnchorHeight += zDelta > 0 ? 1 : -1;
				CMapDataExt::RampGeneratorAnchorHeight = std::clamp(CMapDataExt::RampGeneratorAnchorHeight, 0, 14);	
				if (CTerrainGenerator::GetHandle())	
				{
					::SendMessage(CTerrainGenerator::hRampAnchorHeight, WM_SETTEXT, 0, 
					 (LPARAM)std::to_string(CMapDataExt::RampGeneratorAnchorHeight).c_str());
				}
			}
		}
		else if (CIsoView::CurrentCommand->Command == 15 && CMapData::Instance->MapWidthPlusHeight)
		{
			POINT pt;
			GetCursorPos(&pt);
			if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
			{
				auto point = CIsoViewExt::GetExtension()->GetCurrentMapCoord(CIsoViewExt::GetExtension()->MouseCurrentPosition);
				if (CMapData::Instance->IsCoordInMap(point.X, point.Y))
				{
					int zDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
					CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
					if (CIsoViewExt::UsingNewRaiseGround)
					{
						CMapDataExt::RaiseVertices(point.X, point.Y, zDelta > 0, 
							false, GetKeyState(VK_SHIFT) & 0x8000);
					}
					else
					{	
						CMapDataExt::RaiseGrounds(point.X, point.Y, zDelta > 0, (GetKeyState(VK_SHIFT) & 0x8000) ? MK_SHIFT : 0);
					}
					CIsoView::GetInstance()->Draw();
				}
			}
		}
		break;
	}
	case WM_MBUTTONUP:
	{
		POINT pt;
		GetCursorPos(&pt);
		if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
		{
			CIsoViewExt::Zoom(0.0);
		}
		break;
	}
	case 114810:
	{
		ppmfc::CString caption;
		CFinalSunDlg::Instance->GetWindowTextA(caption);
		FString title(caption);
		title += " - ";
		title += Translations::TranslateOrDefault("NewVersionAvailable", "New version available:");
		title += " ";
		title += CFinalSunAppExt::NewVersion;
		CFinalSunDlg::Instance->SetWindowTextA(title);
		break;
	}

	// MCP Server messages
	case WM_MCP_RUN_LUA:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleRunLua(req);
		return TRUE;
	}
	case WM_MCP_LIST_KNOWLEDGE:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleListKnowledge(req);
		return TRUE;
	}
	case WM_MCP_GET_KNOWLEDGE:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleGetKnowledge(req);
		return TRUE;
	}
	case WM_MCP_SEARCH_KNOWLEDGE:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleSearchKnowledge(req);
		return TRUE;
	}
	case WM_MCP_LIST_SKILL:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleListSkill(req);
		return TRUE;
	}
	case WM_MCP_GET_SKILL:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleGetSkill(req);
		return TRUE;
	}
	case WM_MCP_LIST_SCRIPTS:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleListScripts(req);
		return TRUE;
	}
	case WM_MCP_GET_SCRIPT:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleGetScript(req);
		return TRUE;
	}
	case WM_MCP_SAVE_SCRIPT:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleSaveScript(req);
		return TRUE;
	}
	case WM_MCP_OBSERVE:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleObserve(req);
		return TRUE;
	}
	case WM_MCP_SPEC:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleSpec(req);
		return TRUE;
	}
	case WM_MCP_DESPEC:
	{
		MCPRequest* req = reinterpret_cast<MCPRequest*>(pMsg->lParam);
		CMcpServer::HandleDespec(req);
		return TRUE;
	}
	}
	return ppmfc::CDialog::PreTranslateMessage(pMsg);
}