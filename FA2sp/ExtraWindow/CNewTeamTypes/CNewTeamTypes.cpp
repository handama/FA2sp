#include "CNewTeamTypes.h"
#include "../../Miscs/Hooks.INI.h"
#include "../CNewTaskforce/CNewTaskforce.h"
#include "../CNewScript/CNewScript.h"
#include "../CNewTrigger/CNewTrigger.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../../Ext/CMapData/Body.h"
#include <Miscs/Miscs.h>
#include "../CObjectSearch/CObjectSearch.h"
#include "../../Ext/CTileSetBrowserFrame/TabPages/TeamSort.h"
#include <numeric>
#include "../CSearhReference/CSearhReference.h"
#include <chrono>
#include "../CTriggerAnnotation/CTriggerAnnotation.h"
#include "../CNewAITrigger/CNewAITrigger.h"
#include "../CBatchTrigger/CBatchTrigger.h"

HWND CNewTeamTypes::m_hwnd;
CFinalSunDlg* CNewTeamTypes::m_parent;
CINIExt& CNewTeamTypes::map = CINIExt::CurrentDocument;
MultimapHelper& CNewTeamTypes::rules = Variables::RulesMap;
HWND CNewTeamTypes::hSelectedTeam;
HWND CNewTeamTypes::hNewTeam;
HWND CNewTeamTypes::hDelTeam;
HWND CNewTeamTypes::hCloTeam;
HWND CNewTeamTypes::hName;
HWND CNewTeamTypes::hHouse;
HWND CNewTeamTypes::hTaskforce;
HWND CNewTeamTypes::hScript;
HWND CNewTeamTypes::hTag;
HWND CNewTeamTypes::hVeteranLevel;
HWND CNewTeamTypes::hPriority;
HWND CNewTeamTypes::hMax;
HWND CNewTeamTypes::hTechlevel;
HWND CNewTeamTypes::hParaDropPlane;
HWND CNewTeamTypes::hTransportWaypoint;
HWND CNewTeamTypes::hGroup;
HWND CNewTeamTypes::hWaypoint;
HWND CNewTeamTypes::hMindControlDecision;
HWND CNewTeamTypes::hSetRecruitOnLiber;
HWND CNewTeamTypes::hTooltipSetRecruitOnLiber;
HWND CNewTeamTypes::hTooltipParaDropPlane;
HWND CNewTeamTypes::hCheckBoxLoadable;
HWND CNewTeamTypes::hCheckBoxFull;
HWND CNewTeamTypes::hCheckBoxAnnoyance;
HWND CNewTeamTypes::hCheckBoxGuardSlower;
HWND CNewTeamTypes::hCheckBoxRecruiter;
HWND CNewTeamTypes::hCheckBoxAutoCreate;
HWND CNewTeamTypes::hCheckBoxPrebuild;
HWND CNewTeamTypes::hCheckBoxReinforce;
HWND CNewTeamTypes::hCheckBoxCargoPlane;
HWND CNewTeamTypes::hCheckBoxWhiner;
HWND CNewTeamTypes::hCheckBoxLooseRecruit;
HWND CNewTeamTypes::hCheckBoxAggressive;
HWND CNewTeamTypes::hCheckBoxSuicide;
HWND CNewTeamTypes::hCheckBoxOnTransOnly;
HWND CNewTeamTypes::hCheckBoxAvoidThreats;
HWND CNewTeamTypes::hCheckBoxIonImmune;
HWND CNewTeamTypes::hCheckBoxTransportsReturnOnUnload;
HWND CNewTeamTypes::hCheckBoxAreTeamMembersRecruitable;
HWND CNewTeamTypes::hCheckBoxIsBaseDefense;
HWND CNewTeamTypes::hCheckBoxOnlyTargetHouseEnemy;
HWND CNewTeamTypes::hSearchReference;
HWND CNewTeamTypes::hTurnToTaskforce;
HWND CNewTeamTypes::hTurnToScript;
HWND CNewTeamTypes::hTurnToTag;
HWND CNewTeamTypes::hTurnToTransportWaypoint;
HWND CNewTeamTypes::hTurnToWaypoint;
bool CNewTeamTypes::TaskforceListChanged = false;
bool CNewTeamTypes::ScriptListChanged = false;
bool CNewTeamTypes::TagListChanged = false;

int CNewTeamTypes::SelectedTeamIndex = -1;
FString CNewTeamTypes::CurrentTeamID;
VirtualComboBoxEx CNewTeamTypes::vcbSelectedTeam;
VirtualComboBoxEx CNewTeamTypes::vcbTaskForce;
VirtualComboBoxEx CNewTeamTypes::vcbScript;
VirtualComboBoxEx CNewTeamTypes::vcbTag;
VirtualComboBoxEx CNewTeamTypes::vcbHouse;
VirtualComboBoxEx CNewTeamTypes::vcbWaypoint;
VirtualComboBoxEx CNewTeamTypes::vcbParaDropPlane;
VirtualComboBoxEx CNewTeamTypes::vcbTransportWaypoint;
std::vector<FString> CNewTeamTypes::mindControlDecisions;
std::vector<FString> CNewTeamTypes::setRecruitOnLiberOptions;
TooltipHelper CNewTeamTypes::tooltipSetRecruitOnLiber;
TooltipHelper CNewTeamTypes::tooltipParaDropPlane;
WNDPROC CNewTeamTypes::OrigDragDotProc;
WNDPROC CNewTeamTypes::OrigDragingDotProc;
bool CNewTeamTypes::m_dragging = false;
POINT CNewTeamTypes::m_dragOffset{};
HWND CNewTeamTypes::m_hDragGhost = nullptr;
HWND CNewTeamTypes::hDragPoint = nullptr;
TargetHighlighter CNewTeamTypes::hl;
TransparencyHelper CNewTeamTypes::m_transparency;

void CNewTeamTypes::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(304),
        pWnd->GetSafeHwnd(),
        CNewTeamTypes::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CNewTeamTypes.\n");
        m_parent = NULL;
        return;
    }
}

void CNewTeamTypes::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("TeamTypesTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };
    
	Translate(1110, "TeamTypesNewTeam");
	Translate(1111, "TeamTypesDelTeam");
	Translate(6001, "TeamTypesCloTeam");
	Translate(50200, "TeamTypesMainDesc");
	Translate(50201, "TeamTypesCurrentTeamLabel");
	Translate(50202, "TeamTypesSelectedTeam");
	Translate(50203, "TeamTypesLabelName");
	Translate(50204, "TeamTypesLabelHouse");
	Translate(50205, "TeamTypesLabelTaskforce");
	Translate(50206, "TeamTypesLabelScript");
	Translate(50207, "TeamTypesLabelTag");
	Translate(50208, "TeamTypesLabelVeteranLevel");
	Translate(50209, "TeamTypesLabelPriority");
	Translate(50210, "TeamTypesLabelMax");
	Translate(50211, "TeamTypesLabelTechlevel");
    Translate(1146, "TeamTypesLabelTransportPlane");
	Translate(1413 , "TeamTypesLabelTransportWaypoint");
	Translate(50212, "TeamTypesLabelGroup");
	Translate(50213, "TeamTypesLabelWaypoint");
	Translate(1446, "TeamTypesLabelMindControlDecision");
	Translate(1141, "TeamTypesLabelSetRecruitOnLiber");
	Translate(1113, "TeamTypesCheckBoxLoadable");
	Translate(1114, "TeamTypesCheckBoxFull");
	Translate(1115, "TeamTypesCheckBoxAnnoyance");
	Translate(1116, "TeamTypesCheckBoxGuardSlower");
	Translate(1117, "TeamTypesCheckBoxRecruiter");
	Translate(1119, "TeamTypesCheckBoxAutoCreate");
	Translate(1120, "TeamTypesCheckBoxPrebuild");
	Translate(1127, "TeamTypesCheckBoxReinforce");
	Translate(1128, "TeamTypesCheckBoxCargoPlane");
	Translate(1129, "TeamTypesCheckBoxWhiner");
	Translate(1130, "TeamTypesCheckBoxLooseRecruit");
	Translate(1131, "TeamTypesCheckBoxAggressive");
	Translate(1132, "TeamTypesCheckBoxSuicide");
	Translate(1133, "TeamTypesCheckBoxOnTransOnly");
	Translate(1134, "TeamTypesCheckBoxAvoidThreats");
	Translate(1135, "TeamTypesCheckBoxIonImmune");
	Translate(1136, "TeamTypesCheckBoxTransportsReturnOnUnload");
	Translate(1137, "TeamTypesCheckBoxAreTeamMembersRecruitable");
	Translate(1138, "TeamTypesCheckBoxIsBaseDefense");
	Translate(1139, "TeamTypesCheckBoxOnlyTargetHouseEnemy"); 
	Translate(1146, "TeamTypesParaDropPlane"); 
    Translate(1999, "SearchReferenceTitle");

    hSelectedTeam = GetDlgItem(hWnd, Controls::SelectedTeam);
    hNewTeam = GetDlgItem(hWnd, Controls::NewTeam);
    hDelTeam = GetDlgItem(hWnd, Controls::DelTeam);
    hCloTeam = GetDlgItem(hWnd, Controls::CloTeam);
    hName = GetDlgItem(hWnd, Controls::Name);
    hHouse = GetDlgItem(hWnd, Controls::House);
    hTaskforce = GetDlgItem(hWnd, Controls::Taskforce);
    hScript = GetDlgItem(hWnd, Controls::Script);
    hTag = GetDlgItem(hWnd, Controls::Tag);
    hVeteranLevel = GetDlgItem(hWnd, Controls::VeteranLevel);
    hPriority = GetDlgItem(hWnd, Controls::Priority);
    hMax = GetDlgItem(hWnd, Controls::Max);
    hTechlevel = GetDlgItem(hWnd, Controls::Techlevel);
    hParaDropPlane = GetDlgItem(hWnd, Controls::ParaDropPlane);
    hTransportWaypoint = GetDlgItem(hWnd, Controls::TransportWaypoint);
    hGroup = GetDlgItem(hWnd, Controls::Group);
    hWaypoint = GetDlgItem(hWnd, Controls::Waypoint);
    hMindControlDecision = GetDlgItem(hWnd, Controls::MindControlDecision);
    hSetRecruitOnLiber = GetDlgItem(hWnd, Controls::SetRecruitOnLiber);
    hTooltipSetRecruitOnLiber = GetDlgItem(hWnd, Controls::TooltipSetRecruitOnLiber);
    hTooltipParaDropPlane = GetDlgItem(hWnd, Controls::TooltipParaDropPlane);
    hCheckBoxLoadable = GetDlgItem(hWnd, Controls::CheckBoxLoadable);
    hCheckBoxFull = GetDlgItem(hWnd, Controls::CheckBoxFull);
    hCheckBoxAnnoyance = GetDlgItem(hWnd, Controls::CheckBoxAnnoyance);
    hCheckBoxGuardSlower = GetDlgItem(hWnd, Controls::CheckBoxGuardSlower);
    hCheckBoxRecruiter = GetDlgItem(hWnd, Controls::CheckBoxRecruiter);
    hCheckBoxAutoCreate = GetDlgItem(hWnd, Controls::CheckBoxAutoCreate);
    hCheckBoxPrebuild = GetDlgItem(hWnd, Controls::CheckBoxPrebuild);
    hCheckBoxReinforce = GetDlgItem(hWnd, Controls::CheckBoxReinforce);
    hCheckBoxCargoPlane = GetDlgItem(hWnd, Controls::CheckBoxCargoPlane);
    hCheckBoxWhiner = GetDlgItem(hWnd, Controls::CheckBoxWhiner);
    hCheckBoxLooseRecruit = GetDlgItem(hWnd, Controls::CheckBoxLooseRecruit);
    hCheckBoxAggressive = GetDlgItem(hWnd, Controls::CheckBoxAggressive);
    hCheckBoxSuicide = GetDlgItem(hWnd, Controls::CheckBoxSuicide);
    hCheckBoxOnTransOnly = GetDlgItem(hWnd, Controls::CheckBoxOnTransOnly);
    hCheckBoxAvoidThreats = GetDlgItem(hWnd, Controls::CheckBoxAvoidThreats);
    hCheckBoxIonImmune = GetDlgItem(hWnd, Controls::CheckBoxIonImmune);
    hCheckBoxTransportsReturnOnUnload = GetDlgItem(hWnd, Controls::CheckBoxTransportsReturnOnUnload);
    hCheckBoxAreTeamMembersRecruitable = GetDlgItem(hWnd, Controls::CheckBoxAreTeamMembersRecruitable);
    hCheckBoxIsBaseDefense = GetDlgItem(hWnd, Controls::CheckBoxIsBaseDefense);
    hCheckBoxOnlyTargetHouseEnemy = GetDlgItem(hWnd, Controls::CheckBoxOnlyTargetHouseEnemy);
    hSearchReference = GetDlgItem(hWnd, Controls::SearchReference);
    hTurnToTaskforce = GetDlgItem(hWnd, Controls::TurnToTaskforce);
    hTurnToScript = GetDlgItem(hWnd, Controls::TurnToScript);
    hTurnToTag = GetDlgItem(hWnd, Controls::TurnToTag);
    hTurnToTransportWaypoint = GetDlgItem(hWnd, Controls::TurnToTransportWaypoint);
    hTurnToWaypoint = GetDlgItem(hWnd, Controls::TurnToWaypoint);
    hDragPoint = GetDlgItem(hWnd, Controls::DragPoint);

    mindControlDecisions.clear();
    mindControlDecisions.push_back(FString("0 - ") + Translations::TranslateOrDefault("MindControlDecisions.0", "Don't use this logic"));
    mindControlDecisions.push_back(FString("1 - ") + Translations::TranslateOrDefault("MindControlDecisions.1", "Recruit"));
    mindControlDecisions.push_back(FString("2 - ") + Translations::TranslateOrDefault("MindControlDecisions.2", "Send to Grinder"));
    mindControlDecisions.push_back(FString("3 - ") + Translations::TranslateOrDefault("MindControlDecisions.3", "Send to Bio Reactor"));
    mindControlDecisions.push_back(FString("4 - ") + Translations::TranslateOrDefault("MindControlDecisions.4", "Assign to hunt"));
    mindControlDecisions.push_back(FString("5 - ") + Translations::TranslateOrDefault("MindControlDecisions.5", "Do nothing"));

    setRecruitOnLiberOptions.clear();
    setRecruitOnLiberOptions.push_back(FString("-1 - ") + Translations::TranslateOrDefault("SetRecruitOnLiber.-1", "Don't use this logic"));
    setRecruitOnLiberOptions.push_back(FString("0 - ") + Translations::TranslateOrDefault("SetRecruitOnLiber.0", "Marked as not recruitable"));
    setRecruitOnLiberOptions.push_back(FString("1 - ") + Translations::TranslateOrDefault("SetRecruitOnLiber.1", "Marked as recruitable"));

    if (hTooltipSetRecruitOnLiber)
        tooltipSetRecruitOnLiber.Attach(hTooltipSetRecruitOnLiber,
            Translations::TranslateOrDefault("TeamTypesTooltipSetRecruitOnLiber",
                "(Phobos v0.5-alpha+) In vanilla, when a unit is added to a team, "
                "its RecruitableB flag is overwritten by "
                "the team's AreTeamMembersRecruitable setting. "
                "When the unit is liberated from the team, "
                "the flag is not restored. "
                "This setting allows a team to reset this flag when liberating its members. "
                "Default [General]->SetRecruitableOnLiberate."));

    if (hTooltipParaDropPlane)
        tooltipParaDropPlane.Attach(hTooltipParaDropPlane,
            Translations::TranslateOrDefault("TeamTypesTooltipParaDropPlane",
                "(Phobos v0.6-alpha+) Customized transport plane for teams with Droppod=yes"));

    ExtraWindow::RegisterDropTarget(hTaskforce, DropType::TeamEditorTaskForce);
    ExtraWindow::RegisterDropTarget(hScript, DropType::TeamEditorScript);
    ExtraWindow::RegisterDropTarget(hTag, DropType::TeamEditorTag);

    if (hDragPoint)
    {
        OrigDragDotProc = (WNDPROC)SetWindowLongPtr(hDragPoint, GWLP_WNDPROC, (LONG_PTR)DragDotProc);
    }
    hl.SetBorderColor(ExtConfigs::EnableDarkMode ? RGB(0, 90, 0) : RGB(0, 180, 0));
    hl.SetBorderThickness(3);
    hl.SetBorderRadius(0);

    vcbSelectedTeam.Attach(hSelectedTeam, false);
    vcbSelectedTeam.EnableSortMenu("ComboSort.TeamEditor.SelectedTeam", "SortByLabelName.Team");
    vcbTaskForce.Attach(hTaskforce);
    vcbTaskForce.EnableSortMenu("ComboSort.TeamEditor.Taskforce", "SortByLabelName.Taskforce");
    vcbTaskForce.SetPreFilterCallback([]() { RebuildTaskforceList(); });
    vcbScript.Attach(hScript);
    vcbScript.EnableSortMenu("ComboSort.TeamEditor.Script", "SortByLabelName.Script");
    vcbScript.SetPreFilterCallback([]() { RebuildScriptList(); });
    vcbTag.Attach(hTag);
    vcbTag.EnableSortMenu("ComboSort.TeamEditor.Tag", "SortByLabelName.Tag");
    vcbTag.SetPreFilterCallback([]() { RebuildTagList(); });
    vcbHouse.Attach(hHouse);
    vcbWaypoint.Attach(hWaypoint);
    vcbWaypoint.SetAutoSearchRestriction(&ExtConfigs::SearchCombobox_Waypoint);
    vcbParaDropPlane.Attach(hParaDropPlane);
    vcbTransportWaypoint.Attach(hTransportWaypoint);
    vcbTransportWaypoint.SetAutoSearchRestriction(&ExtConfigs::SearchCombobox_Waypoint);

    Update(hWnd);
}

void CNewTeamTypes::Update(HWND& hWnd)
{
    ShowWindow(m_hwnd, SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

    if (TeamSort::Instance.IsVisible())
        TeamSort::Instance.LoadAllTriggers();

    ExtraWindow::SortTeams(vcbSelectedTeam, "TeamTypes", SelectedTeamIndex);
    int count = SendMessage(hSelectedTeam, CB_GETCOUNT, NULL, NULL);
    if (SelectedTeamIndex < 0)
        SelectedTeamIndex = 0;
    if (SelectedTeamIndex > count - 1)
        SelectedTeamIndex = count - 1;
    SendMessage(hSelectedTeam, CB_SETCURSEL, SelectedTeamIndex, NULL);

    ExtraWindow::ClearComboKeepText(hHouse);
    auto&& entries = rules.ParseIndicies("Countries", true);
    if (CMapData::Instance->IsMultiOnly())
    {
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ A>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ B>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ C>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ D>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ E>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ F>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ G>");
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<Player @ H>");
    }
    for (size_t i = 0, sz = entries.size(); i < sz; ++i)
    {
        auto& country = entries[i];
        if (country == "GDI" || country == "Nod")
            continue;
        
        SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)Translations::ParseHouseName(country, true));
    }
    SendMessage(hHouse, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<all>");

    int tmp = 0;
    ExtraWindow::SortTeams(vcbTaskForce, "TaskForces", tmp);
    ExtraWindow::SortTeams(vcbScript, "ScriptTypes", tmp);

    ExtraWindow::ClearComboKeepText(hTag);
    
    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("Tags")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.emplace_back(std::make_pair(pair.first, ExtraWindow::GetTagDisplayName(pair.first)));
        }
    }
    std::sort(labels.begin(), labels.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    vcbTag.AddBatch(labels.size() + 1, [&] {
        vcbTag.AddString("None");
        for (const auto& [id, name] : labels)
            vcbTag.AddString(name, ExtraWindow::GetTriggerColor(id));
    });

    ExtraWindow::ClearComboKeepText(hVeteranLevel);
    SendMessage(hVeteranLevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"1");
    SendMessage(hVeteranLevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"2");
    SendMessage(hVeteranLevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"3");

    ExtraWindow::ClearComboKeepText(hTechlevel);
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"0");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"1");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"2");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"3");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"4");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"5");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"6");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"7");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"8");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"9");
    SendMessage(hTechlevel, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"10");

    ExtraWindow::ClearComboKeepText(hWaypoint);
    ExtraWindow::ClearComboKeepText(hTransportWaypoint);
    vcbTransportWaypoint.AddString("None");
    if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
    {
        auto& waypoints = pSection->GetEntities();
        vcbTransportWaypoint.AddBatch(waypoints.size(), [&] {
            vcbWaypoint.AddBatch(waypoints.size(), [&] {
                FString output;
                for (const auto& [id, coord] : waypoints)
                {
                    const int point = atoi(coord);
                    output.Format("%s - (%d, %d)", id, point % 1000, point / 1000);
                    vcbTransportWaypoint.AddString(output);
                    vcbWaypoint.AddString(output);
                }
            });
        });
    }
    
    ExtraWindow::ClearComboKeepText(hParaDropPlane);
    vcbParaDropPlane.AddString("None");
    std::vector<FString> aircrafts;
    for (auto& [key, value] : Variables::RulesMap.GetSection("AircraftTypes"))
    {
        aircrafts.push_back(value);
    } 
    ExtraWindow::SortRawStrings(aircrafts);
    for (auto& aircraft : aircrafts)
    {
        FString uiname = CViewObjectsExt::QueryUIName(aircraft, true);
        if(uiname != aircraft)
            uiname.Format("%s - %s", aircraft, uiname);
        vcbParaDropPlane.AddString(uiname);
    }

    ExtraWindow::ClearComboKeepText(hGroup);
    SendMessage(hGroup, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"-1");

    ExtraWindow::ClearComboKeepText(hMindControlDecision);
    for (auto& decision : mindControlDecisions)
        SendMessage(hMindControlDecision, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)decision);

    ExtraWindow::ClearComboKeepText(hSetRecruitOnLiber);
    for (auto& option : setRecruitOnLiberOptions)
        SendMessage(hSetRecruitOnLiber, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)option);
    ExtraWindow::AdjustDropdownWidth(hSetRecruitOnLiber);

    OnSelchangeTeamtypes();
}

void CNewTeamTypes::Close(HWND& hWnd)
{
    ExtraWindow::UnregisterDropTargetsOfWindow(hWnd);
    EndDialog(hWnd, NULL);

    CNewTeamTypes::m_hwnd = NULL;
    CNewTeamTypes::m_parent = NULL;
}

LRESULT CALLBACK CNewTeamTypes::DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_SETCURSOR:
    {
        if (CurrentTeamID != "")
        {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        COLORREF clr = ExtraWindow::GetTriggerColor(CurrentTeamID);

        if (clr == CLR_INVALID)
        {
            HBRUSH out = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? LTGRAY_BRUSH : DKGRAY_BRUSH);
            FillRect(hdc, &ps.rcPaint, out);
    
            RECT inner = ps.rcPaint;
            InflateRect(&inner, -2 * CFinalSunAppExt::ProgramScaleFactor, -2 * CFinalSunAppExt::ProgramScaleFactor);
    
            HBRUSH in = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? BLACK_BRUSH : WHITE_BRUSH);
            FillRect(hdc, &inner, in);
        }
        else
        {
            HBRUSH hBrush = CreateSolidBrush(clr);
            FillRect(hdc, &ps.rcPaint, hBrush);
            DeleteObject(hBrush);
        }

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDBLCLK:
    {
        if (CurrentTeamID != "")
        {
            CHOOSECOLOR cc;
            static COLORREF acrCustClr[16];
            ZeroMemory(&cc, sizeof(cc));
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hWnd;
            cc.lpCustColors = acrCustClr;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            cc.rgbResult = ExtraWindow::GetTriggerColor(CurrentTeamID);
			auto old = cc.rgbResult;

			if (ChooseColor(&cc))
            {
                if (old != cc.rgbResult)
                {
                    ExtraWindow::SetTriggerColor(CurrentTeamID, cc.rgbResult);                
                    InvalidateRect(hDragPoint, nullptr, TRUE);
                    vcbSelectedTeam.SetItemColors(SelectedTeamIndex, cc.rgbResult);           
                    CNewAITrigger::TeamListChanged = true;
                    for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
                    {
                        if (CNewTrigger::Instance[i].GetHandle())
                            CNewTrigger::Instance[i].TeamListChanged = true;
                    }
                }
			}     
            return 0;
        }
        break;
    }
    case WM_LBUTTONDOWN:
    {
        if (CurrentTeamID != "")
        {
            m_dragging = true;
            SetCapture(hWnd);

            POINT pt;
            GetCursorPos(&pt);
            if (m_hDragGhost)
            {
                DestroyWindow(m_hDragGhost);
                m_hDragGhost = nullptr;
            }
            m_hDragGhost = CreateWindowEx(
                WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                "STATIC",
                nullptr,
                WS_POPUP,
                pt.x - 6 * CFinalSunAppExt::ProgramScaleFactor, pt.y - 6 * CFinalSunAppExt::ProgramScaleFactor,
                12 * CFinalSunAppExt::ProgramScaleFactor, 12 * CFinalSunAppExt::ProgramScaleFactor,
                nullptr, nullptr,
                static_cast<HINSTANCE>(FA2sp::hInstance),
                nullptr
            );

            if (m_hDragGhost)
            {
                OrigDragingDotProc = (WNDPROC)SetWindowLongPtr(m_hDragGhost, GWLP_WNDPROC, (LONG_PTR)DragingDotProc);
                SetLayeredWindowAttributes(m_hDragGhost, 0, 200, LWA_ALPHA);
                ShowWindow(m_hDragGhost, SW_SHOW);
            }
            return 0;
        }
        break;
    }
    case WM_MOUSEMOVE:
    {
        if (!m_dragging) break;

        POINT pt;
        GetCursorPos(&pt);

        SetWindowPos(
            m_hDragGhost,
            nullptr,
            pt.x - 6, pt.y - 6,
            0, 0,
            SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
        );

        auto target = ExtraWindow::FindDropTarget(pt);
        if (target.hWnd && IsWindowEnabled(target.hWnd) &&
            (
                target.type == DropType::AIEditorTeam0 ||
                target.type == DropType::AIEditorTeam1 ||
                target.type == DropType::ActionParam0 ||
                target.type == DropType::ActionParam1 ||
                target.type == DropType::ActionParam2 ||
                target.type == DropType::ActionParam3 ||
                target.type == DropType::ActionParam4 ||
                target.type == DropType::ActionParam5 ||
                target.type == DropType::EventParam0 ||
                target.type == DropType::EventParam1 ||
                target.type == DropType::BatchTriggerListView
                ))
        {
            if (!hl.IsActive())
            {
                hl.Attach(target);
            }
            else if (!hl.IsSameTarget(target))
            {
                hl.Detach();
                hl.Attach(target);
            }
        }
        else if (hl.IsActive())
        {
            hl.Detach();
        }

        return 0;
    }

    case WM_CAPTURECHANGED:
    {
        if (m_dragging)
        {
            m_dragging = false;
            ReleaseCapture();

            SetWindowLongPtr(
                m_hDragGhost,
                GWLP_WNDPROC,
                (LONG_PTR)OrigDragingDotProc
            );
            SetWindowLongPtr(m_hDragGhost, GWLP_USERDATA, 0);

            DestroyWindow(m_hDragGhost);
            m_hDragGhost = nullptr;
            hl.Detach();
        }
        break;
    }
    case WM_LBUTTONUP:
    {
        if (!m_dragging) break;

        m_dragging = false;
        ReleaseCapture();

        POINT pt;
        GetCursorPos(&pt);

        SetWindowLongPtr(
            m_hDragGhost,
            GWLP_WNDPROC,
            (LONG_PTR)OrigDragingDotProc
        );
        SetWindowLongPtr(m_hDragGhost, GWLP_USERDATA, 0);

        DestroyWindow(m_hDragGhost);
        m_hDragGhost = nullptr;
        hl.Detach();

        auto target = ExtraWindow::FindDropTarget(pt);
        if (target.hWnd)
        {
            auto teamID = CurrentTeamID + " ";
            switch (target.type)
            {          
            case DropType::ActionParam0:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(0);
                    }
                }
                break;
            case DropType::ActionParam1:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(1);
                    }
                }
                break;
            case DropType::ActionParam2:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(2);
                    }
                }
                break;
            case DropType::ActionParam3:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(3);
                    }
                }
                break;
            case DropType::ActionParam4:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(4);
                    }
                }
                break;
            case DropType::ActionParam5:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeActionListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeActionParam(5);
                    }
                }
                break;
            case DropType::EventParam0:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeEventListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeEventParam(0);
                    }
                }
                break;
            case DropType::EventParam1:
                if (target.triggerInstance && target.triggerInstance->GetHandle())
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        target.triggerInstance->OnSelchangeEventListbox();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        target.triggerInstance->OnSelchangeEventParam(1);
                    }
                }
                break;
            case DropType::AIEditorTeam0:
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        CNewAITrigger::OnDropdownTeam();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        CNewAITrigger::OnSelchangeTeam(0);
                    }
                }
                break;
            case DropType::AIEditorTeam1:
                {
                    auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    if (idx == CB_ERR)
                    {
                        CNewAITrigger::OnDropdownTeam();
                        idx = ExtraWindow::FindCBStringExactStart(target.hWnd, teamID);
                    }
                    if (idx != CB_ERR)
                    {
                        SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                        CNewAITrigger::OnSelchangeTeam(1);
                    }
                }
                break;
            case DropType::BatchTriggerListView:
            {
                ListViewHitResult hit;
                if (ExtraWindow::HitTestListView(target.hWnd, pt, hit))
                {
                    CBatchTrigger::OnDroppedIntoCell(hit.item, hit.subItem, CurrentTeamID);
                }
            }
            break;
            case DropType::Unknown:
            default:
                break;
            }
        }

        ReleaseCapture();
        return 0;
    }
    }

    return DefWindowProc(
        hWnd, message, wParam, lParam
    );
}

LRESULT CALLBACK CNewTeamTypes::DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        COLORREF clr = ExtraWindow::GetTriggerColor(CurrentTeamID);

        if (clr == CLR_INVALID)
        {
            HBRUSH out = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? LTGRAY_BRUSH : DKGRAY_BRUSH);
            FillRect(hdc, &ps.rcPaint, out);
    
            RECT inner = ps.rcPaint;
            InflateRect(&inner, -2 * CFinalSunAppExt::ProgramScaleFactor, -2 * CFinalSunAppExt::ProgramScaleFactor);
    
            HBRUSH in = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? BLACK_BRUSH : WHITE_BRUSH);
            FillRect(hdc, &inner, in);
        }
        else
        {
            HBRUSH hBrush = CreateSolidBrush(clr);
            FillRect(hdc, &ps.rcPaint, hBrush);
            DeleteObject(hBrush);
        }

        EndPaint(hWnd, &ps);
        return 0;
    }
    }

    return DefWindowProc(
        hWnd, message, wParam, lParam
    );
}

BOOL CALLBACK CNewTeamTypes::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_ACTIVATE:
    {
        if (SelectedTeamIndex >= 0 && SelectedTeamIndex < SendMessage(hSelectedTeam, CB_GETCOUNT, NULL, NULL))
        {
            if (CTriggerAnnotation::GetHandle())
            {
                CTriggerAnnotation::Type = AnnoTeam;
                CTriggerAnnotation::ID = CurrentTeamID;
                ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
            }

            if (CSearhReference::bFollowActiveWindow && CSearhReference::GetHandle())
            {
                CSearhReference::SetSearchType(0);
                CSearhReference::SetSearchID(CurrentTeamID);
                ::SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
            }
        }
        return TRUE;
    }
    case WM_INITDIALOG:
    {
        CNewTeamTypes::Initialize(hWnd);
        m_transparency.Init(hWnd, "TeamTypesEditorOpacity");
        return TRUE;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TeamTypesEditorOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::NewTeam:
            if (CODE == BN_CLICKED)
                OnClickNewTeam();
            break;
        case Controls::DelTeam:
            if (CODE == BN_CLICKED)
                OnClickDelTeam(hWnd);
            break;
        case Controls::CloTeam:
            if (CODE == BN_CLICKED)
                OnClickCloTeam(hWnd);
            break;
        case Controls::TurnToTaskforce:
            if (CODE == BN_CLICKED)
                OnClickTurnToTaskforce();
            break;
        case Controls::TurnToScript:
            if (CODE == BN_CLICKED)
                OnClickTurnToScript();
            break;
        case Controls::TurnToTag:
            if (CODE == BN_CLICKED)
                OnClickTurnToTag();
            break;
        case Controls::TurnToTransportWaypoint:
            if (CODE == BN_CLICKED)
                OnClickTurnToTransportWaypoint();
            break;
        case Controls::TurnToWaypoint:
            if (CODE == BN_CLICKED)
                OnClickTurnToWaypoint();
            break;
        case Controls::SelectedTeam:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTeamtypes();
            break;
        case Controls::Name:
            if (CODE == EN_CHANGE)
            {
                if (SelectedTeamIndex < 0)
                    break;
                char buffer[512]{ 0 };
                GetWindowText(hName, buffer, 511);
                map.WriteString(CurrentTeamID, "Name", buffer);

                CNewAITrigger::TeamListChanged = true;
                for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
                {
                    if (CNewTrigger::Instance[i].GetHandle())
                        CNewTrigger::Instance[i].TeamListChanged = true;
                }

                FString name = ExtraWindow::FormatTriggerDisplayName(CurrentTeamID, buffer);

                vcbSelectedTeam.ReplaceString(SelectedTeamIndex, name, ExtraWindow::GetTriggerColor(CurrentTeamID));
                vcbSelectedTeam.SetCurSel(SelectedTeamIndex);
            }
            break;
        case Controls::House:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeHouse();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeHouse(true);
            break;
        case Controls::Taskforce:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTaskForce();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTaskForce(true);
            else if (CODE == CBN_DROPDOWN && TaskforceListChanged && !vcbTaskForce.IsProgrammaticDropdown())
                OnDropdownTaskForce();
            break;
        case Controls::Script:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeScript();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeScript(true);
            else if (CODE == CBN_DROPDOWN && ScriptListChanged && !vcbScript.IsProgrammaticDropdown())
                OnDropdownScript();
            break;
        case Controls::Tag:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTag();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTag(true);
            else if (CODE == CBN_DROPDOWN && TagListChanged && !vcbTag.IsProgrammaticDropdown())
                OnDropdownTag();
            break;
        case Controls::TransportWaypoint:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTransportWaypoint(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeTransportWaypoint(hWnd, true);
            break;
        case Controls::ParaDropPlane:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeParaDropPlane();
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeParaDropPlane(true);
            break;
        case Controls::Waypoint:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeWaypoint(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeWaypoint(hWnd, true);
            break;
        case Controls::VeteranLevel:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeVeteranLevel(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeVeteranLevel(hWnd, true);
            break;
        case Controls::Techlevel:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTechlevel(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeTechlevel(hWnd, true);
            break;
        case Controls::MindControlDecision:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeMindControlDecision(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeMindControlDecision(hWnd, true);
            break;
        case Controls::SetRecruitOnLiber:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeSetRecruitOnLiber(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeSetRecruitOnLiber(hWnd, true);
            break;
        case Controls::Group:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeGroup(hWnd);
            else if (CODE == CBN_EDITCHANGE || CODE == CBN_CLOSEUP)
                OnSelchangeGroup(hWnd, true);
            break;
        case Controls::Priority:
            if (CODE == EN_CHANGE)
            {
                if (SelectedTeamIndex < 0)
                    break;
                char buffer[512]{ 0 };
                GetWindowText(hPriority, buffer, 511);
                map.WriteString(CurrentTeamID, "Priority", buffer);
            }
            break;
        case Controls::Max:
            if (CODE == EN_CHANGE)
            {
                if (SelectedTeamIndex < 0)
                    break;
                char buffer[512]{ 0 };
                GetWindowText(hMax, buffer, 511);
                map.WriteString(CurrentTeamID, "Max", buffer);
            }
            break;
        case Controls::SearchReference:
            if (CODE == BN_CLICKED)
                OnClickSearchReference(hWnd);
            break;
#if true
        case Controls::CheckBoxLoadable:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Loadable", SendMessage(hCheckBoxLoadable, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxFull:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Full", SendMessage(hCheckBoxFull, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxAnnoyance:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Annoyance", SendMessage(hCheckBoxAnnoyance, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxGuardSlower:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "GuardSlower", SendMessage(hCheckBoxGuardSlower, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxRecruiter:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Recruiter", SendMessage(hCheckBoxRecruiter, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxAutoCreate:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Autocreate", SendMessage(hCheckBoxAutoCreate, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxPrebuild:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Prebuild", SendMessage(hCheckBoxPrebuild, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxReinforce:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Reinforce", SendMessage(hCheckBoxReinforce, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxCargoPlane:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Droppod", SendMessage(hCheckBoxCargoPlane, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxWhiner:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Whiner", SendMessage(hCheckBoxWhiner, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxLooseRecruit:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "LooseRecruit", SendMessage(hCheckBoxLooseRecruit, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxAggressive:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Aggressive", SendMessage(hCheckBoxAggressive, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxSuicide:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "Suicide", SendMessage(hCheckBoxSuicide, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxOnTransOnly:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "OnTransOnly", SendMessage(hCheckBoxOnTransOnly, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxAvoidThreats:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "AvoidThreats", SendMessage(hCheckBoxAvoidThreats, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxIonImmune:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "IonImmune", SendMessage(hCheckBoxIonImmune, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxTransportsReturnOnUnload:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "TransportsReturnOnUnload", SendMessage(hCheckBoxTransportsReturnOnUnload, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxAreTeamMembersRecruitable:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "AreTeamMembersRecruitable", SendMessage(hCheckBoxAreTeamMembersRecruitable, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxIsBaseDefense:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "IsBaseDefense", SendMessage(hCheckBoxIsBaseDefense, BM_GETCHECK, 0, 0));
            break;
        case Controls::CheckBoxOnlyTargetHouseEnemy:
            if (CODE == BN_CLICKED && SelectedTeamIndex >= 0)
                map.WriteBool(CurrentTeamID, "OnlyTargetHouseEnemy", SendMessage(hCheckBoxOnlyTargetHouseEnemy, BM_GETCHECK, 0, 0));
            break;
#endif
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
    {
        CNewTeamTypes::Close(hWnd);
        return TRUE;
    }
    case WM_MOVE:
    case WM_SIZE:
    {
        ExtraWindow::UpdateDropTargetRect(hWnd);
        break;
    }
    case 114514: // used for update
    {
        Update(hWnd);
        return TRUE;
    }
    case WM_MEASUREITEM:
    {
        VirtualComboBoxEx::SetWindowHeight(hWnd, lParam);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TeamTypesEditorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

void CNewTeamTypes::OnSelchangeParaDropPlane(bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbParaDropPlane.GetSelectedText(edited);
    FString::TrimIndex(text);
    if (text == "None")
        text = "";

    if (text.IsEmpty())
        map.DeleteKey(CurrentTeamID, "ParaDropAircraft");
    else
        map.WriteString(CurrentTeamID, "ParaDropAircraft", text);
}

void CNewTeamTypes::OnSelchangeTransportWaypoint(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbTransportWaypoint.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "None")
    {
        map.WriteBool(CurrentTeamID, "UseTransportOrigin", false);
        map.DeleteKey(CurrentTeamID, "TransportWaypoint");
        return;
    }
    map.WriteBool(CurrentTeamID, "UseTransportOrigin", true);
    map.WriteString(CurrentTeamID, "TransportWaypoint", STDHelpers::WaypointToString(text));
}

void CNewTeamTypes::OnSelchangeWaypoint(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbWaypoint.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);

    map.WriteString(CurrentTeamID, "Waypoint", STDHelpers::WaypointToString(text));
}

void CNewTeamTypes::OnSelchangeTaskForce(bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbTaskForce.GetSelectedText(edited);
    if (text.empty())
        return;


    FString::TrimIndex(text);
    if (text == "None")
        text = "";

    map.WriteString(CurrentTeamID, "TaskForce", text);    
}

void CNewTeamTypes::OnSelchangeScript(bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbScript.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "None")
        text = "";

    map.WriteString(CurrentTeamID, "Script", text);
}

void CNewTeamTypes::OnSelchangeTag(bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbTag.GetSelectedText(edited);

    FString::TrimIndex(text);
    if (text == "None")
        text = "";

    if (text == "")
        map.DeleteKey(CurrentTeamID, "Tag");
    else
        map.WriteString(CurrentTeamID, "Tag", text);
}

void CNewTeamTypes::OnSelchangeHouse(bool edited)
{
    if (SelectedTeamIndex < 0)
        return;

    FString text = vcbHouse.GetSelectedText(edited);
    if (text.empty())
        return;

    text.Trim();
    map.WriteString(CurrentTeamID, "House", Translations::ParseHouseName(text, false));
}

void CNewTeamTypes::RebuildTaskforceList()
{
    if (!TaskforceListChanged) return;
    int tmp = 0;
    ExtraWindow::SortTeams(vcbTaskForce, "TaskForces", tmp);
    TaskforceListChanged = false;
}

void CNewTeamTypes::OnDropdownTaskForce()
{
    int curSel = SendMessage(hTaskforce, CB_GETCURSEL, NULL, NULL);
    char buffer[512]{ 0 };
    GetWindowText(hTaskforce, buffer, 511);
    FString text(buffer);
    FString::TrimIndex(text);
	text += " ";

    RebuildTaskforceList();

    int idx = vcbTaskForce.FindStringExactStart(text);
    if (idx != CB_ERR)
    {
        SendMessage(hTaskforce, CB_SETCURSEL, idx, NULL);
    }
    else
    {
        FString::TrimIndex(text);
        SendMessage(hTaskforce, WM_SETTEXT, NULL, text);
    }
}

void CNewTeamTypes::RebuildScriptList()
{
    if (!ScriptListChanged) return;
    int tmp = 0;
    ExtraWindow::SortTeams(vcbScript, "ScriptTypes", tmp);
    ScriptListChanged = false;
}

void CNewTeamTypes::OnDropdownScript()
{
    int curSel = SendMessage(hScript, CB_GETCURSEL, NULL, NULL);
    char buffer[512]{ 0 };
    GetWindowText(hScript, buffer, 511);
    FString text(buffer);
    FString::TrimIndex(text);
	text += " ";

    RebuildScriptList();

    int idx = vcbScript.FindStringExactStart(text);
    if (idx != CB_ERR)
    {
        SendMessage(hScript, CB_SETCURSEL, idx, NULL);
    }
    else
    {
        FString::TrimIndex(text);
        SendMessage(hScript, WM_SETTEXT, NULL, text);
    }
}

void CNewTeamTypes::RebuildTagList()
{
    if (!TagListChanged) return;
    vcbTag.Clear();
    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("Tags")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.emplace_back(std::make_pair(pair.first, ExtraWindow::GetTagDisplayName(pair.first)));
        }
    }
    std::sort(labels.begin(), labels.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    vcbTag.AddBatch(labels.size() + 1, [&] {
        vcbTag.AddString("None");
        for (const auto& [id, name] : labels)
            vcbTag.AddString(name, ExtraWindow::GetTriggerColor(id));
    });
    TagListChanged = false;
}

void CNewTeamTypes::OnDropdownTag()
{
    int curSel = SendMessage(hTag, CB_GETCURSEL, NULL, NULL);
    char buffer[512]{ 0 };
    GetWindowText(hTag, buffer, 511);
    FString text(buffer);
	FString::TrimIndex(text);
	text += " ";

    RebuildTagList();

    int idx = vcbTag.FindStringExactStart(text);
    if (idx != CB_ERR)
    {
        SendMessage(hTag, CB_SETCURSEL, idx, NULL);
    }
    else
    {
        FString::TrimIndex(text);
        SendMessage(hTag, WM_SETTEXT, NULL, text);
    }
}

void CNewTeamTypes::OnSelchangeVeteranLevel(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;
    int curSel = SendMessage(hVeteranLevel, CB_GETCURSEL, NULL, NULL);
    int count = SendMessage(hVeteranLevel, CB_GETCOUNT, NULL, NULL);
    char buffer[512]{ 0 };
    FString text;
    if (curSel >= 0 && curSel < count)
    {
        SendMessage(hVeteranLevel, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hVeteranLevel, buffer, 511);
        text = buffer;
        int idx = SendMessage(hVeteranLevel, CB_FINDSTRINGEXACT, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hVeteranLevel, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }
    if (!text)
        return;

    text.Trim();
    map.WriteString(CurrentTeamID, "VeteranLevel", text);
}

void CNewTeamTypes::OnSelchangeTechlevel(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;
    int curSel = SendMessage(hTechlevel, CB_GETCURSEL, NULL, NULL);
    int count = SendMessage(hTechlevel, CB_GETCOUNT, NULL, NULL);
    char buffer[512]{ 0 };
    FString text;
    if (curSel >= 0 && curSel < count)
    {
        SendMessage(hTechlevel, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hTechlevel, buffer, 511);
        text = buffer;
        int idx = SendMessage(hTechlevel, CB_FINDSTRINGEXACT, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hTechlevel, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }
    if (!text)
        return;

    text.Trim();
    map.WriteString(CurrentTeamID, "TechLevel", text);
}

void CNewTeamTypes::OnSelchangeGroup(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;
    int curSel = SendMessage(hGroup, CB_GETCURSEL, NULL, NULL);
    int count = SendMessage(hGroup, CB_GETCOUNT, NULL, NULL);
    char buffer[512]{ 0 };
    FString text;
    if (curSel >= 0 && curSel < count)
    {
        SendMessage(hGroup, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hGroup, buffer, 511);
        text = buffer;
        int idx = SendMessage(hGroup, CB_FINDSTRINGEXACT, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hGroup, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }
    if (!text)
        return;

    text.Trim();
    map.WriteString(CurrentTeamID, "Group", text);
}

void CNewTeamTypes::OnSelchangeMindControlDecision(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;
    int curSel = SendMessage(hMindControlDecision, CB_GETCURSEL, NULL, NULL);
    int count = SendMessage(hMindControlDecision, CB_GETCOUNT, NULL, NULL);
    char buffer[512]{ 0 };
    FString text;
    if (curSel >= 0 && curSel < count)
    {
        SendMessage(hMindControlDecision, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hMindControlDecision, buffer, 511);
        text = buffer;
        int idx = SendMessage(hMindControlDecision, CB_FINDSTRING, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hMindControlDecision, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }
    if (!text)
        return;

    int idx = 0;
    for (auto& decision : mindControlDecisions)
    {
        if (text == decision)
        {
            text.Format("%d", idx);
            break;
        }
        idx++;
    }

    text.Trim();
    map.WriteString(CurrentTeamID, "MindControlDecision", text);
}

void CNewTeamTypes::OnSelchangeSetRecruitOnLiber(HWND& hWnd, bool edited)
{
    if (SelectedTeamIndex < 0)
        return;
    int curSel = SendMessage(hSetRecruitOnLiber, CB_GETCURSEL, NULL, NULL);
    int count = SendMessage(hSetRecruitOnLiber, CB_GETCOUNT, NULL, NULL);
    char buffer[512]{ 0 };
    FString text;
    if (curSel >= 0 && curSel < count)
    {
        SendMessage(hSetRecruitOnLiber, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hSetRecruitOnLiber, buffer, 511);
        text = buffer;
        int idx = SendMessage(hSetRecruitOnLiber, CB_FINDSTRING, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hSetRecruitOnLiber, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }

    FString::TrimIndex(text);

    if (text.IsEmpty())
    { 
        map.DeleteKey(CurrentTeamID, "SetRecruitableOnLiberate");
    } 
    else
    {
        map.WriteString(CurrentTeamID, "SetRecruitableOnLiberate", text);
    }
}

void CNewTeamTypes::OnSelchangeTeamtypes(bool edited)
{
    SelectedTeamIndex = SendMessage(hSelectedTeam, CB_GETCURSEL, NULL, NULL);

    auto clear = []()
    {
        SendMessage(hName, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hName, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hHouse, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTaskforce, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hScript, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTag, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hVeteranLevel, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hPriority, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hMax, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTechlevel, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hParaDropPlane, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTransportWaypoint, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hGroup, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hWaypoint, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hMindControlDecision, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hSetRecruitOnLiber, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hCheckBoxLoadable, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxFull, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxAnnoyance, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxGuardSlower, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxRecruiter, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxAutoCreate, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxPrebuild, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxReinforce, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxCargoPlane, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxWhiner, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxLooseRecruit, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxAggressive, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxSuicide, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxOnTransOnly, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxAvoidThreats, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxIonImmune, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxTransportsReturnOnUnload, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxAreTeamMembersRecruitable, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxIsBaseDefense, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hCheckBoxOnlyTargetHouseEnemy, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hSearchReference, BM_SETCHECK, BST_UNCHECKED, 0);
    };

    if (SelectedTeamIndex < 0 || SelectedTeamIndex >= SendMessage(hSelectedTeam, CB_GETCOUNT, NULL, NULL))
    {
        CurrentTeamID = "";
        clear();
        InvalidateRect(hDragPoint, nullptr, TRUE);
        return;
    }

    FString pID = vcbSelectedTeam.GetItemText(SelectedTeamIndex);
    FString::TrimIndex(pID);

    CurrentTeamID = pID;
    InvalidateRect(hDragPoint, nullptr, TRUE);

    if (CTriggerAnnotation::GetHandle())
    {
        CTriggerAnnotation::Type = AnnoTeam;
        CTriggerAnnotation::ID = CurrentTeamID;
        ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
    }

    if (CSearhReference::bFollowActiveWindow && CSearhReference::GetHandle())
    {
        CSearhReference::SetSearchType(0);
        CSearhReference::SetSearchID(CurrentTeamID);
        ::SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
    }

    if (auto pTeam = map.GetSection(pID))
    {
        auto name = map.GetString(pID, "Name");
        auto house = map.GetString(pID, "House");
        auto taskforce = map.GetString(pID, "TaskForce");
        auto script = map.GetString(pID, "Script");
        auto tag = map.GetString(pID, "Tag");
        auto tParaDropPlane = map.GetString(pID, "ParaDropAircraft", "None");
        auto tWaypoint = STDHelpers::StringToWaypointStr(map.GetString(pID, "TransportWaypoint"));
        auto waypoint = STDHelpers::StringToWaypointStr(map.GetString(pID, "Waypoint"));

        SendMessage(hName, WM_SETTEXT, 0, (LPARAM)name.GetString());

        int houseidx = SendMessage(hHouse, CB_FINDSTRINGEXACT, 0, (LPARAM)Translations::ParseHouseName(house, true));
        if (houseidx != CB_ERR)
            SendMessage(hHouse, CB_SETCURSEL, houseidx, NULL);
        else
            SendMessage(hHouse, WM_SETTEXT, 0, (LPARAM)house.GetString());

        bool found = false;
        for (int idx = 0; idx < SendMessage(hTaskforce, CB_GETCOUNT, NULL, NULL); idx++)
        {
            FString id = vcbTaskForce.GetItemText(idx);
            FString::TrimIndex(id);
            if (id == taskforce)
            {
                SendMessage(hTaskforce, CB_SETCURSEL, idx, NULL);
                found = true;
                break;
            }
        }
        if (taskforce == "")
            taskforce = "None";
        if (!found)
            SendMessage(hTaskforce, WM_SETTEXT, 0, (LPARAM)taskforce.GetString());

        found = false;
        for (int idx = 0; idx < SendMessage(hScript, CB_GETCOUNT, NULL, NULL); idx++)
        {
            FString id = vcbScript.GetItemText(idx);
            FString::TrimIndex(id);
            if (id == script)
            {
                SendMessage(hScript, CB_SETCURSEL, idx, NULL);
                found = true;
                break;
            }
        }
        if (script == "")
            script = "None";
        if (!found)
            SendMessage(hScript, WM_SETTEXT, 0, (LPARAM)script.GetString());

        found = false;
        for (int idx = 0; idx < SendMessage(hTag, CB_GETCOUNT, NULL, NULL); idx++)
        {
            FString id = vcbTag.GetItemText(idx);
            FString::TrimIndex(id);
            if (id == tag)
            {
                SendMessage(hTag, CB_SETCURSEL, idx, NULL);
                found = true;
                break;
            }
        }
        if (tag == "")
            tag = "None";
        if (!found)
            SendMessage(hTag, WM_SETTEXT, 0, (LPARAM)tag.GetString());

        auto SetCurSel = [](HWND hwnd, const char* text)
        {
            int idx = SendMessage(hwnd, CB_FINDSTRINGEXACT, 0, (LPARAM)text);
            if (idx != CB_ERR)
                SendMessage(hwnd, CB_SETCURSEL, idx, NULL);
            else
                SendMessage(hwnd, WM_SETTEXT, 0, (LPARAM)text);
        };
        auto SetWpCurSel = [](VirtualComboBoxEx& vcb, const char* text)
        {
            FString wp = text;
            if (wp != "None")
			    wp += " ";
			int idx = vcb.FindStringExactStart(wp);
            if (idx != CB_ERR)
				vcb.SetCurSel(idx);
			else
				vcb.SetEditText(text);
        };

        SetCurSel(hVeteranLevel, map.GetString(pID, "VeteranLevel").GetString());
        SetCurSel(hTechlevel, map.GetString(pID, "TechLevel").GetString());
        SetWpCurSel(vcbTransportWaypoint, tWaypoint.GetString());
        SetWpCurSel(vcbWaypoint, waypoint.GetString());
        SendMessage(hPriority, WM_SETTEXT, 0, (LPARAM)map.GetString(pID, "Priority").GetString());
        SendMessage(hMax, WM_SETTEXT, 0, (LPARAM)map.GetString(pID, "Max").GetString());
        SetCurSel(hGroup, map.GetString(pID, "Group").GetString());
        int idxMCD = SendMessage(hMindControlDecision, CB_FINDSTRING, 0, (LPARAM)map.GetString(pID, "MindControlDecision").GetString());
        if (idxMCD != CB_ERR)
            SendMessage(hMindControlDecision, CB_SETCURSEL, idxMCD, NULL);
        else
            SendMessage(hMindControlDecision, WM_SETTEXT, 0, (LPARAM)map.GetString(pID, "MindControlDecision").GetString());

        int idxSROL = SendMessage(hSetRecruitOnLiber, CB_FINDSTRING, 0, (LPARAM)map.GetString(pID, "SetRecruitableOnLiberate").GetString());
        if (idxSROL != CB_ERR)
            SendMessage(hSetRecruitOnLiber, CB_SETCURSEL, idxSROL, NULL);
        else
            SendMessage(hSetRecruitOnLiber, WM_SETTEXT, 0, (LPARAM)map.GetString(pID, "SetRecruitableOnLiberate").GetString());

		int idxPDP = vcbParaDropPlane.FindStringExactStart(tParaDropPlane);
		if (idxPDP != CB_ERR)
            vcbParaDropPlane.SetCurSel(idxPDP);
		else
            vcbParaDropPlane.SetEditText(tParaDropPlane);

		SendMessage(hCheckBoxLoadable, BM_SETCHECK, map.GetBool(pID, "Loadable"), 0);
        SendMessage(hCheckBoxFull, BM_SETCHECK, map.GetBool(pID, "Full"), 0);
        SendMessage(hCheckBoxAnnoyance, BM_SETCHECK, map.GetBool(pID, "Annoyance"), 0);
        SendMessage(hCheckBoxGuardSlower, BM_SETCHECK, map.GetBool(pID, "GuardSlower"), 0);
        SendMessage(hCheckBoxRecruiter, BM_SETCHECK, map.GetBool(pID, "Recruiter"), 0);
        SendMessage(hCheckBoxAutoCreate, BM_SETCHECK, map.GetBool(pID, "Autocreate"), 0);
        SendMessage(hCheckBoxPrebuild, BM_SETCHECK, map.GetBool(pID, "Prebuild"), 0);
        SendMessage(hCheckBoxReinforce, BM_SETCHECK, map.GetBool(pID, "Reinforce"), 0);
        SendMessage(hCheckBoxCargoPlane, BM_SETCHECK, map.GetBool(pID, "Droppod"), 0);
        SendMessage(hCheckBoxWhiner, BM_SETCHECK, map.GetBool(pID, "Whiner"), 0);
        SendMessage(hCheckBoxLooseRecruit, BM_SETCHECK, map.GetBool(pID, "LooseRecruit"), 0);
        SendMessage(hCheckBoxAggressive, BM_SETCHECK, map.GetBool(pID, "Aggressive"), 0);
        SendMessage(hCheckBoxSuicide, BM_SETCHECK, map.GetBool(pID, "Suicide"), 0);
        SendMessage(hCheckBoxOnTransOnly, BM_SETCHECK, map.GetBool(pID, "OnTransOnly"), 0);
        SendMessage(hCheckBoxAvoidThreats, BM_SETCHECK, map.GetBool(pID, "AvoidThreats"), 0);
        SendMessage(hCheckBoxIonImmune, BM_SETCHECK, map.GetBool(pID, "IonImmune"), 0);
        SendMessage(hCheckBoxTransportsReturnOnUnload, BM_SETCHECK, map.GetBool(pID, "TransportsReturnOnUnload"), 0);
        SendMessage(hCheckBoxAreTeamMembersRecruitable, BM_SETCHECK, map.GetBool(pID, "AreTeamMembersRecruitable"), 0);
        SendMessage(hCheckBoxIsBaseDefense, BM_SETCHECK, map.GetBool(pID, "IsBaseDefense"), 0);
        SendMessage(hCheckBoxOnlyTargetHouseEnemy, BM_SETCHECK, map.GetBool(pID, "OnlyTargetHouseEnemy"), 0);
    }
    else
    {
        clear();
    }
}

void CNewTeamTypes::OnClickTurnToTaskforce()
{
    if (SelectedTeamIndex < 0)
        return;

    char buffer[512]{ 0 };
    GetWindowText(hTaskforce, buffer, 511);
    if (strcmp(buffer, "None") == 0)
        return;

    if (CNewTaskforce::GetHandle() == NULL)
        CNewTaskforce::Create(m_parent);

    auto dlg = GetDlgItem(CNewTaskforce::GetHandle(), CNewTaskforce::Controls::SelectedTaskforce);
    auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)(LPCSTR)buffer);
    if (idx == CB_ERR)
        return;
    SendMessage(dlg, CB_SETCURSEL, idx, NULL);
    CNewTaskforce::OnSelchangeTaskforce();
    SetWindowPos(CNewTaskforce::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CNewTeamTypes::OnClickTurnToScript()
{
    if (SelectedTeamIndex < 0)
        return;
    
    char buffer[512]{ 0 };
    GetWindowText(hScript, buffer, 511);
    if (strcmp(buffer, "None") == 0)
        return;

    if (CNewScript::GetHandle() == NULL)
        CNewScript::Create(m_parent);

    auto dlg = GetDlgItem(CNewScript::GetHandle(), CNewScript::Controls::SelectedScript);
    auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)(LPCSTR)buffer);
    if (idx == CB_ERR)
        return;
    SendMessage(dlg, CB_SETCURSEL, idx, NULL);
    CNewScript::OnSelchangeScript();
    SetWindowPos(CNewScript::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CNewTeamTypes::OnClickTurnToTag()
{
    if (SelectedTeamIndex < 0)
        return;

    char buffer[512]{ 0 };
    FString text;
    GetWindowText(hTag, buffer, 511);
    text = buffer;

    if (text == "None")
        return;

    FString::TrimIndex(text);

    // actually turn to first trigger with this tag, since tag is not important
    auto& editor = CNewTrigger::GetFirstValidInstance();
    if (editor.GetHandle() == NULL)
        editor.Create(m_parent);
    for (const auto& [ID, trigger] : CMapDataExt::Triggers)
    {
        if (trigger->Tag == text)
        {
            text = trigger->ID;
            break;
        }
    }

    auto dlg = GetDlgItem(editor.GetHandle(), CNewTrigger::Controls::SelectedTrigger);
    auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTriggerDisplayName(text));
    if (idx == CB_ERR)
        return;
    SendMessage(dlg, CB_SETCURSEL, idx, NULL);
    editor.OnSelchangeTrigger();
    SetWindowPos(editor.GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CNewTeamTypes::OnClickTurnToTransportWaypoint()
{
    if (SelectedTeamIndex < 0)
        return;

    FString value = vcbTransportWaypoint.GetSelectedText(true);
	FString::TrimIndex(value);
    if (auto pCord = CINIExt::CurrentDocument->TryGetString("Waypoints", value))
    {
        auto second = atoi(*pCord);
        if (second > 0)
        {
            CObjectSearch::MoveToMapCoord(second / 1000, second % 1000);
        }
    }
}

void CNewTeamTypes::OnClickTurnToWaypoint()
{
    if (SelectedTeamIndex < 0)
        return;

    FString value = vcbWaypoint.GetSelectedText(true);
    FString::TrimIndex(value);
    if (auto pCord = CINIExt::CurrentDocument->TryGetString("Waypoints", value))
    {
        auto second = atoi(*pCord);
        if (second > 0)
        {
            CObjectSearch::MoveToMapCoord(second / 1000, second % 1000);
        }
    }
}

void CNewTeamTypes::OnClickNewTeam()
{
    auto key = CINI::GetAvailableKey("TeamTypes");
    auto value = CMapDataExt::GetAvailableIndex(EIndexType::Team);
    FString buffer;

    FString newName = "";
    if (TeamSort::CreateFromTeamSort)
        newName = TeamSort::Instance.GetCurrentPrefix();
    newName += "New Teamtype";
    map.WriteString("TeamTypes", key, value);
    map.WriteString(value, "Max", "5");
    map.WriteString(value, "Full", "no");
    map.WriteString(value, "Name", newName);
    map.WriteString(value, "Group", "-1");
    if (SendMessage(hHouse, CB_GETCOUNT, NULL, NULL) > 0)
    {
        buffer = vcbHouse.GetItemText(0);
        map.WriteString(value, "House", Translations::ParseHouseName(buffer, false));
    }
    else
        map.WriteString(value, "House", "<all>");
    if (SendMessage(hScript, CB_GETCOUNT, NULL, NULL) > 0)
    {
        buffer = vcbScript.GetItemText(0);
        FString::TrimIndex(buffer);
        map.WriteString(value, "Script", buffer);
    }
    else
        map.WriteString(value, "Script", "");
    map.WriteString(value, "Whiner", "no");
    map.WriteString(value, "Droppod", "no");
    map.WriteString(value, "Suicide", "no");
    map.WriteString(value, "Loadable", "no");
    map.WriteString(value, "Prebuild", "no");
    map.WriteString(value, "Priority", "5");
    if (SendMessage(hWaypoint, CB_GETCOUNT, NULL, NULL) > 0)
    {
        buffer = vcbWaypoint.GetItemText(0);
        FString::TrimIndex(buffer);
        map.WriteString(value, "Waypoint", STDHelpers::WaypointToString(buffer));
    }
    else
        map.WriteString(value, "Waypoint", "A");
    map.WriteString(value, "Annoyance", "no");
    map.WriteString(value, "IonImmune", "no");
    map.WriteString(value, "Recruiter", "no");
    map.WriteString(value, "Reinforce", "no");
    if (SendMessage(hTaskforce, CB_GETCOUNT, NULL, NULL) > 0)
    {
        buffer = vcbTaskForce.GetItemText(0);
        FString::TrimIndex(buffer);
        map.WriteString(value, "TaskForce", buffer);
    }
    else
        map.WriteString(value, "TaskForce", "");
    map.WriteString(value, "TechLevel", "0");
    map.WriteString(value, "Aggressive", "no");
    map.WriteString(value, "Autocreate", "no");
    map.WriteString(value, "GuardSlower", "no");
    map.WriteString(value, "OnTransOnly", "no");
    map.WriteString(value, "AvoidThreats", "no");
    map.WriteString(value, "LooseRecruit", "no");    
    map.WriteString(value, "VeteranLevel", "1");
    map.WriteString(value, "IsBaseDefense", "no");
    map.WriteString(value, "UseTransportOrigin", "no");
    map.WriteString(value, "MindControlDecision", "0");
    map.WriteString(value, "OnlyTargetHouseEnemy", "no");
    map.WriteString(value, "TransportsReturnOnUnload", "no");
    map.WriteString(value, "AreTeamMembersRecruitable", "no");

    ExtraWindow::SortTeams(vcbSelectedTeam, "TeamTypes", SelectedTeamIndex, value);

    OnSelchangeTeamtypes();
    CNewAITrigger::TeamListChanged = true;
    for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
    {
        if (CNewTrigger::Instance[i].GetHandle())
            CNewTrigger::Instance[i].TeamListChanged = true;
    }

    TeamSort::Instance.AddTrigger(value);
}

void CNewTeamTypes::OnClickDelTeam(HWND& hWnd)
{
    if (SelectedTeamIndex < 0)
        return;
    int result = MessageBox(hWnd,
        Translations::TranslateOrDefault("TeamTypesDelTeamWarn", "Are you sure that you want to delete the selected team-type? If you delete it, don't forget to delete any reference to the team-type."),
        Translations::TranslateOrDefault("TeamTypesDelTeamTitle", "Delete team-type"), MB_YESNO | MB_ICONQUESTION);

    if (result == IDNO)
        return;

    map.DeleteSection(CurrentTeamID);
    std::vector<FString> deteleKeys;
    if (auto pSection = map.GetSection("TeamTypes"))
    {
        for (auto& pair : pSection->GetEntities())
        {
            if (CurrentTeamID == pair.second)
                deteleKeys.push_back(pair.first); 
        }
    }
    for (auto& key : deteleKeys)
        map.DeleteKey("TeamTypes", key);
    
    int idx = SelectedTeamIndex;
    SendMessage(hSelectedTeam, CB_DELETESTRING, idx, NULL);
    if (idx >= SendMessage(hSelectedTeam, CB_GETCOUNT, NULL, NULL))
        idx--;
    if (idx < 0)
        idx = 0;
    SendMessage(hSelectedTeam, CB_SETCURSEL, idx, NULL);
    OnSelchangeTeamtypes();
    CNewAITrigger::TeamListChanged = true;
    for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
    {
        if (CNewTrigger::Instance[i].GetHandle())
            CNewTrigger::Instance[i].TeamListChanged = true;
    }

    if (TeamSort::Instance.IsVisible())
        TeamSort::Instance.LoadAllTriggers();
}

void CNewTeamTypes::OnClickCloTeam(HWND& hWnd)
{
    if (SelectedTeamIndex < 0)
        return;
    if (SendMessage(hSelectedTeam, CB_GETCOUNT, NULL, NULL) > 0 && SelectedTeamIndex >= 0)
    {
        auto key = CINI::GetAvailableKey("TeamTypes");
        auto value = CMapDataExt::GetAvailableIndex(EIndexType::Team);

        CINIExt::CurrentDocument->WriteString("TeamTypes", key, value);

        auto oldname = CINIExt::CurrentDocument->GetString(CurrentTeamID, "Name", "New Teamtype");
        FString newName = ExtraWindow::GetCloneName(oldname);

        CINIExt::CurrentDocument->WriteString(value, "Name", newName);

        auto copyitem = [&value](FString key)
            {
                if (auto ppStr = map.TryGetString(CurrentTeamID, key)) {
                    FString str = *ppStr;
                    str.Trim();
                    map.WriteString(value, key, str);
                }
            };

        copyitem("Max");
        copyitem("Tag");
        copyitem("Full");
        copyitem("Group");
        copyitem("House");
        copyitem("Script");
        copyitem("Whiner");
        copyitem("Droppod");
        copyitem("Suicide");
        copyitem("Loadable");
        copyitem("Prebuild");
        copyitem("Priority");
        copyitem("Waypoint");
        copyitem("Annoyance");
        copyitem("IonImmune");
        copyitem("Recruiter");
        copyitem("Reinforce");
        copyitem("TaskForce");
        copyitem("TechLevel");
        copyitem("Aggressive");
        copyitem("Autocreate");
        copyitem("GuardSlower");
        copyitem("OnTransOnly");
        copyitem("AvoidThreats");
        copyitem("LooseRecruit");
        copyitem("VeteranLevel");
        copyitem("IsBaseDefense");
        copyitem("ParaDropAircraft");
        copyitem("TransportWaypoint");
        copyitem("UseTransportOrigin");
        copyitem("MindControlDecision");
        copyitem("SetRecruitableOnLiberate");
        copyitem("OnlyTargetHouseEnemy");
        copyitem("TransportsReturnOnUnload");
        copyitem("AreTeamMembersRecruitable");

        ExtraWindow::SetTriggerColor(value, ExtraWindow::GetTriggerColor(CurrentTeamID));    
        ExtraWindow::SortTeams(vcbSelectedTeam, "TeamTypes", SelectedTeamIndex, value);

        OnSelchangeTeamtypes();
        CNewAITrigger::TeamListChanged = true;
        for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
        {
            if (CNewTrigger::Instance[i].GetHandle())
                CNewTrigger::Instance[i].TeamListChanged = true;
        }
        TeamSort::Instance.AddTrigger(value);
    }
}

void CNewTeamTypes::OnClickSearchReference(HWND& hWnd)
{
    if (SelectedTeamIndex < 0)
        return;

    CSearhReference::SetSearchType(0);
    CSearhReference::SetSearchID(CurrentTeamID);
    if (CSearhReference::GetHandle() == NULL)
    {
        CSearhReference::Create(m_parent);
    }
    else
    {
        ::SendMessage(CSearhReference::GetHandle(), 114514, 0, 0);
    }
}

bool CNewTeamTypes::OnEnterKeyDown(HWND& hWnd)
{
    return false;
}
