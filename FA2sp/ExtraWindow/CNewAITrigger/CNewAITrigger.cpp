#include "CNewAITrigger.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"
#include "../Common.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../../Ext/CMapData/Body.h"
#include <Miscs/Miscs.h>
#include <numeric>
#include "../CTriggerAnnotation/CTriggerAnnotation.h"
#include "../CNewTeamTypes/CNewTeamTypes.h"

HWND CNewAITrigger::m_hwnd;
CFinalSunDlg* CNewAITrigger::m_parent;
CINIExt& CNewAITrigger::map = CINIExt::CurrentDocument;
MultimapHelper& CNewAITrigger::rules = Variables::RulesMap;
CINI& CNewAITrigger::fadata = CINI::FAData;
bool CNewAITrigger::AutoChangeName = false;

HWND CNewAITrigger::hSelectedAITrigger;
HWND CNewAITrigger::hEnabled;
HWND CNewAITrigger::hAdd;
HWND CNewAITrigger::hClone;
HWND CNewAITrigger::hDelete;
HWND CNewAITrigger::hName;
HWND CNewAITrigger::hSide;
HWND CNewAITrigger::hCountry;
HWND CNewAITrigger::hConditionType;
HWND CNewAITrigger::hComparator;
HWND CNewAITrigger::hAmount;
HWND CNewAITrigger::hComparisonObject;
HWND CNewAITrigger::hTeam1;
HWND CNewAITrigger::hTeam2;
HWND CNewAITrigger::hInitialWeight;
HWND CNewAITrigger::hMinWeight;
HWND CNewAITrigger::hMaxWeight;
HWND CNewAITrigger::hEasy;
HWND CNewAITrigger::hMedium;
HWND CNewAITrigger::hHard;
HWND CNewAITrigger::hBaseDefense;
HWND CNewAITrigger::hSkrimish;
HWND CNewAITrigger::hDragPoint;
HWND CNewAITrigger::hTurnToTeam1;
HWND CNewAITrigger::hTurnToTeam2;
WNDPROC CNewAITrigger::OrigDragDotProc;

int CNewAITrigger::SelectedAITriggerIndex = -1;
std::unique_ptr<AITrigger> CNewAITrigger::CurrentAITrigger;
TransparencyHelper CNewAITrigger::m_transparency;
VirtualComboBoxEx CNewAITrigger::vcbSelectedAITrigger;
VirtualComboBoxEx CNewAITrigger::vcbTeam[2];
VirtualComboBoxEx CNewAITrigger::vcbComparisonObject;
VirtualComboBoxEx CNewAITrigger::vcbCountry;
bool CNewAITrigger::TeamListChanged = false;

void CNewAITrigger::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(312),
        pWnd->GetSafeHwnd(),
        CNewAITrigger::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CNewAITrigger.\n");
        m_parent = NULL;
        return;
    }
}

void CNewAITrigger::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("AITriggerEditorTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };
    
    Translate(1000, "AITriggerEditorDesc");
    Translate(1001, "AITriggerEditorAITrigger");
    Translate(1003, "AITriggerEditorEnabled");
    Translate(1004, "AITriggerEditorAdd");
    Translate(1005, "AITriggerEditorClone");
    Translate(1006, "AITriggerEditorDelete");
    Translate(1007, "AITriggerEditorName");
    Translate(1009, "AITriggerEditorSide");
    Translate(1011, "AITriggerEditorCountry");
    Translate(1013, "AITriggerEditorCondition");
    Translate(1014, "AITriggerEditorConditionType");
    Translate(1016, "AITriggerEditorComparator");
    Translate(1018, "AITriggerEditorAmount");
    Translate(1020, "AITriggerEditorComparisonObject");
    Translate(1022, "AITriggerEditorTeams");
    Translate(1023, "AITriggerEditorTeam1");
    Translate(1025, "AITriggerEditorTeam2");
    Translate(1027, "AITriggerEditorWeights");
    Translate(1028, "AITriggerEditorInitial");
    Translate(1030, "AITriggerEditorMin");
    Translate(1032, "AITriggerEditorMax");
    Translate(1034, "AITriggerEditorDifficulties");
    Translate(1035, "AITriggerEditorEasy");
    Translate(1036, "AITriggerEditorMedium");
    Translate(1037, "AITriggerEditorHard");
    Translate(1038, "AITriggerEditorBaseDefense");
    Translate(1039, "AITriggerEditorSkirmish");

    hSelectedAITrigger = GetDlgItem(hWnd, Controls::SelectedAITrigger);
    hEnabled = GetDlgItem(hWnd, Controls::Enabled);
    hAdd = GetDlgItem(hWnd, Controls::Add);
    hClone = GetDlgItem(hWnd, Controls::Clone);
    hDelete = GetDlgItem(hWnd, Controls::Delete);
    hName = GetDlgItem(hWnd, Controls::Name);
    hSide = GetDlgItem(hWnd, Controls::Side);
    hCountry = GetDlgItem(hWnd, Controls::Country);
    hConditionType = GetDlgItem(hWnd, Controls::ConditionType);
    hComparator = GetDlgItem(hWnd, Controls::Comparator);
    hAmount = GetDlgItem(hWnd, Controls::Amount);
    hComparisonObject = GetDlgItem(hWnd, Controls::ComparisonObject);
    hTeam1 = GetDlgItem(hWnd, Controls::Team1);
    hTeam2 = GetDlgItem(hWnd, Controls::Team2);
    hInitialWeight = GetDlgItem(hWnd, Controls::InitialWeight);
    hMinWeight = GetDlgItem(hWnd, Controls::MinWeight);
    hMaxWeight = GetDlgItem(hWnd, Controls::MaxWeight);
    hEasy = GetDlgItem(hWnd, Controls::Easy);
    hMedium = GetDlgItem(hWnd, Controls::Medium);
    hHard = GetDlgItem(hWnd, Controls::Hard);
    hBaseDefense = GetDlgItem(hWnd, Controls::BaseDefense);
    hSkrimish = GetDlgItem(hWnd, Controls::Skrimish);
    hDragPoint = GetDlgItem(hWnd, 2001);
    hTurnToTeam1 = GetDlgItem(hWnd, Controls::TurnToTeam1);
    hTurnToTeam2 = GetDlgItem(hWnd, Controls::TurnToTeam2);
    
    if (hDragPoint)
    {
        OrigDragDotProc = (WNDPROC)SetWindowLongPtr(hDragPoint, GWLP_WNDPROC, (LONG_PTR)DragDotProc);
    }

    vcbSelectedAITrigger.Attach(hSelectedAITrigger, &ExtConfigs::SortByLabelName_AITrigger, false);
    vcbTeam[0].Attach(hTeam1);
    vcbTeam[0].SetPreFilterCallback([]() { RebuildTeamList(); });
    vcbTeam[1].Attach(hTeam2);
    vcbTeam[1].SetPreFilterCallback([]() { RebuildTeamList(); });
    vcbComparisonObject.Attach(hComparisonObject);
    vcbCountry.Attach(hCountry);

    ExtraWindow::RegisterDropTarget(hTeam1, DropType::AIEditorTeam0);
    ExtraWindow::RegisterDropTarget(hTeam2, DropType::AIEditorTeam1);

    Update(hWnd);
}

void CNewAITrigger::Update(HWND& hWnd)
{
    ShowWindow(m_hwnd, SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

    SortAITriggers(CurrentAITrigger ? CurrentAITrigger->ID : FString());
    int count = SendMessage(hSelectedAITrigger, CB_GETCOUNT, NULL, NULL);
    if (SelectedAITriggerIndex < 0)
        SelectedAITriggerIndex = 0;
    if (SelectedAITriggerIndex > count - 1)
        SelectedAITriggerIndex = count - 1;
    SendMessage(hSelectedAITrigger, CB_SETCURSEL, SelectedAITriggerIndex, NULL);

    ExtraWindow::ClearComboKeepText(hSide);

    auto transed = FinalAlertConfig::Language + "-" + "AITriggerSides";
    if (!CINI::FAData().SectionExists(transed))
        transed = "AITriggerSides";

    if (auto pSection = fadata.GetSection(transed))
    {
        for (auto& pair : pSection->GetEntities())
        {
            FString text;
            text.Format("%s - %s", pair.first, pair.second);
            SendMessage(hSide, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)text);
        }
    }
    
    ExtraWindow::ClearComboKeepText(hCountry);
    const auto& indicies = Variables::RulesMap.ParseIndicies("Countries", true);
    SendMessage(hCountry, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)"<all>");
    for (auto& value : indicies)
    {
        if (value == "GDI" || value == "Nod")
            continue;
        SendMessage(hCountry, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)Translations::ParseHouseName(value, true));
    }
    
    ExtraWindow::ClearComboKeepText(hComparator);
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("0 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator1", "Less than")));
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("1 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator2", "Less than or equal to")));
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("2 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator3", "Equal to")));
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("3 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator4", "Greater than or equal to")));
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("4 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator5", "Greater than")));
    SendMessage(hComparator, CB_ADDSTRING, 0, 
        (LPARAM)(LPCSTR)(FString("5 - ") + Translations::TranslateOrDefault("AITriggerEditorComparator6", "Not equal to")));

    ExtraWindow::ClearComboKeepText(hConditionType);
    auto conditionSection = ExtraWindow::GetTranslatedSectionName("AITriggerConditionTypes");
    if (auto pSection = fadata.GetSection(conditionSection))
    {
        FString text;
        for (const auto& [index, key] : fadata.ParseIndiciesData(conditionSection))
        {
            text.Format("%s - %s", key, fadata.GetString(conditionSection, key));
            SendMessage(hConditionType, CB_ADDSTRING, 0, text);
        }
    }
    else
    {
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("-1 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition-1", "Always true")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("0 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition0", "Enemy house owns X object <Comparator> N")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("1 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition1", "Owning house owns X object <Comparator> N")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("2 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition2", "Enemy house in low power (yellow)")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("3 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition3", "Enemy house in low power (red)")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("4 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition4", "Enemy house has credits <Comparator> N")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("5 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition5", "Iron Curtain is about to be ready")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("6 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition6", "ChronoSphere is about to be ready")));
        SendMessage(hConditionType, CB_ADDSTRING, 0,
            (LPARAM)(LPCSTR)(FString("7 - ") +
                Translations::TranslateOrDefault("AITriggerEditorCondition7", "Neutral/civilian house owns X object <Comparator> N")));
    }

    ExtraWindow::LoadParam_TechnoTypes(vcbComparisonObject, -1, 1);
    SendMessage(hComparisonObject, CB_ADDSTRING, SendMessage(hComparisonObject, CB_GETCOUNT, 0, 0), (LPARAM)(LPCSTR)"<none>");

    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("TeamTypes")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.push_back(std::make_pair(pair.second, ExtraWindow::GetTeamDisplayName(pair.second)));
        }
    }

    bool tmp = ExtConfigs::SortByLabelName;
    ExtConfigs::SortByLabelName = ExtConfigs::SortByLabelName_Team;
    ExtraWindow::SortLabels(labels, false);
    ExtConfigs::SortByLabelName = tmp;

    vcbTeam[0].Clear();
    vcbTeam[0].AddBatch(labels.size() + 1, [&] {
        vcbTeam[0].AddString("<none>");
        for (const auto& [id, name] : labels)
            vcbTeam[0].AddString(name, ExtraWindow::GetTriggerColor(id));
    });

    vcbTeam[1].CopyFrom(vcbTeam[0]);

    OnSelchangeAITrigger();
}

void CNewAITrigger::Close(HWND& hWnd)
{
    ExtraWindow::UnregisterDropTargetsOfWindow(hWnd);
    EndDialog(hWnd, NULL);

    CNewAITrigger::m_hwnd = NULL;
    CNewAITrigger::m_parent = NULL;
}

BOOL CALLBACK CNewAITrigger::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_ACTIVATE:
    {
        if (CurrentAITrigger)
        {
            CTriggerAnnotation::Type = AnnoAITrigger;
            CTriggerAnnotation::ID = CurrentAITrigger->ID;
            ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
        }
        return TRUE;
    }
    case WM_INITDIALOG:
    {
        CNewAITrigger::Initialize(hWnd);
        m_transparency.Init(hWnd, "AITriggerEditorOpacity");
        return TRUE;
    }	
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "AITriggerEditorOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::Add:
            if (CODE == BN_CLICKED)
                OnClickNewAITrigger();
            break;
        case Controls::Clone:
            if (CODE == BN_CLICKED)
                OnClickCloAITrigger();
            break;
        case Controls::Delete:
            if (CODE == BN_CLICKED)
                OnClickDelAITrigger();
            break;
        case Controls::SelectedAITrigger:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeAITrigger();
            break;
        case Controls::Name:
            if (CODE == EN_CHANGE && CurrentAITrigger && !AutoChangeName)
            {
                char buffer[512]{ 0 };
                GetWindowText(hName, buffer, 511);
                FString name(buffer);
                name.Replace(",", "");

                CurrentAITrigger->Name = name;
                CurrentAITrigger->Save();
  
                auto newName = ExtraWindow::FormatTriggerDisplayName(CurrentAITrigger->ID, CurrentAITrigger->Name);

                vcbSelectedAITrigger.ReplaceString(SelectedAITriggerIndex, newName, ExtraWindow::GetTriggerColor(CurrentAITrigger->ID));
                vcbSelectedAITrigger.SetCurSel(SelectedAITriggerIndex);
            }
            break;
        case Controls::Enabled:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->Enabled = SendMessage(hEnabled, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Easy:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->EnabledInE = SendMessage(hEasy, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Medium:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->EnabledInM = SendMessage(hMedium, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Hard:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->EnabledInH = SendMessage(hHard, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::BaseDefense:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->IsBaseDefense = SendMessage(hBaseDefense, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Skrimish:
            if (CODE == BN_CLICKED && CurrentAITrigger)
            {
                CurrentAITrigger->IsForSkirmish = SendMessage(hSkrimish, BM_GETCHECK, 0, 0);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::InitialWeight:
            if (CODE == EN_CHANGE && CurrentAITrigger)
            {
                char buffer[512]{ 0 };
                GetWindowText(hInitialWeight, buffer, 511);
                CurrentAITrigger->InitialWeight = safe_stod(buffer);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::MinWeight:
            if (CODE == EN_CHANGE && CurrentAITrigger)
            {
                char buffer[512]{ 0 };
                GetWindowText(hMinWeight, buffer, 511);
                CurrentAITrigger->MinWeight = safe_stod(buffer);
                CurrentAITrigger->Save();
            } 
            break;
        case Controls::MaxWeight:
            if (CODE == EN_CHANGE && CurrentAITrigger)
            {
                char buffer[512]{ 0 };
                GetWindowText(hMaxWeight, buffer, 511);
                CurrentAITrigger->MaxWeight = safe_stod(buffer);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Amount:
            if (CODE == EN_CHANGE && CurrentAITrigger)
            {
                char buffer[512]{ 0 };
                GetWindowText(hAmount, buffer, 511);
                CurrentAITrigger->Comparator[0] = atoi(buffer);
                CurrentAITrigger->Save();
            }
            break;
        case Controls::Country:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeCountry();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeCountry(true);
            break;
        case Controls::Side:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeSide();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeSide(true);
            break;
        case Controls::ConditionType:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeConditionType();
            break;
        case Controls::Comparator:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeComparator();
            break;
        case Controls::ComparisonObject:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeComparisonObject();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeComparisonObject(true);
            break;
        case Controls::Team1:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTeam(0);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTeam(0, true);
            else if (CODE == CBN_DROPDOWN && TeamListChanged && !vcbTeam[0].IsProgrammaticDropdown())
                OnDropdownTeam();
            break;
        case Controls::Team2:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTeam(1);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTeam(1, true);
            else if (CODE == CBN_DROPDOWN && TeamListChanged && !vcbTeam[1].IsProgrammaticDropdown())
                OnDropdownTeam();
            break;
        case Controls::TurnToTeam1:
            if (CODE == BN_CLICKED && CurrentAITrigger)
                OnClickTurnToTeam(0);
            break;
        case Controls::TurnToTeam2:
            if (CODE == BN_CLICKED && CurrentAITrigger)
                OnClickTurnToTeam(1);
            break;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
    {
        CNewAITrigger::Close(hWnd);
        return TRUE;
    }
    case WM_MOVE:
    case WM_SIZE:
    {
        ExtraWindow::UpdateDropTargetRect(hWnd);
        break;
    }
    case WM_MEASUREITEM:
    {
        VirtualComboBoxEx::SetWindowHeight(hWnd, lParam);
        return TRUE;
    }
    case 114514: // used for update
    {
        Update(hWnd);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "AITriggerEditorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

LRESULT CALLBACK CNewAITrigger::DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_SETCURSOR:
    {
        if (CurrentAITrigger)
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

        COLORREF clr = ExtraWindow::GetTriggerColor(CurrentAITrigger ? CurrentAITrigger->ID : FString());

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
        if (CurrentAITrigger)
        {
            CHOOSECOLOR cc;
            static COLORREF acrCustClr[16];
            ZeroMemory(&cc, sizeof(cc));
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hWnd;
            cc.lpCustColors = acrCustClr;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            cc.rgbResult = ExtraWindow::GetTriggerColor(CurrentAITrigger->ID);
			auto old = cc.rgbResult;

			if (ChooseColor(&cc))
            {
                if (old != cc.rgbResult)
                {
                    ExtraWindow::SetTriggerColor(CurrentAITrigger->ID, cc.rgbResult);                
                    InvalidateRect(hDragPoint, nullptr, TRUE);            

                    vcbSelectedAITrigger.SetItemColors(SelectedAITriggerIndex, cc.rgbResult);
                }
			}     
            return 0;
        }
        break;
    }
    }

    return DefWindowProc(
        hWnd, message, wParam, lParam
    );
}

double CNewAITrigger::safe_stod(const char* s) {
    auto v = VEHGuard(false);
    try {
        double val = std::stod(s);
        return val;
    }
    catch (const std::exception&) {
        return 0.0;
    }
}

void CNewAITrigger::OnSelchangeAITrigger(bool edited, int specificIdx)
{
    SelectedAITriggerIndex = SendMessage(hSelectedAITrigger, CB_GETCURSEL, NULL, NULL);
    if (SelectedAITriggerIndex < 0 || SelectedAITriggerIndex >= SendMessage(hSelectedAITrigger, CB_GETCOUNT, NULL, NULL))
    {
        SelectedAITriggerIndex = -1;
        CurrentAITrigger = nullptr;
        SendMessage(hEasy, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hHard, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hMedium, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hEnabled, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hBaseDefense, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hSkrimish, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hSide, CB_SETCURSEL, -1, NULL);
        SendMessage(hCountry, CB_SETCURSEL, -1, NULL);
        SendMessage(hConditionType, CB_SETCURSEL, -1, NULL);
        SendMessage(hComparator, CB_SETCURSEL, -1, NULL);
        SendMessage(hComparisonObject, CB_SETCURSEL, -1, NULL);
        SendMessage(hTeam1, CB_SETCURSEL, -1, NULL);
        SendMessage(hTeam2, CB_SETCURSEL, -1, NULL);
		AutoChangeName = true;
		SendMessage(hName, WM_SETTEXT, 0, (LPARAM)"");
		AutoChangeName = false;
		SendMessage(hAmount, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hInitialWeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hMinWeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hMaxWeight, WM_SETTEXT, 0, (LPARAM)"");
        return;
    }

    FString pID = vcbSelectedAITrigger.GetItemText(SelectedAITriggerIndex);
    FString::TrimIndex(pID);

    CurrentAITrigger = AITrigger::create(pID);
    if (!CurrentAITrigger) return;

    CTriggerAnnotation::Type = AnnoAITrigger;
    CTriggerAnnotation::ID = CurrentAITrigger->ID;
    ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
    InvalidateRect(hDragPoint, nullptr, TRUE); 

    SendMessage(hEasy, BM_SETCHECK, CurrentAITrigger->EnabledInE, 0);
    SendMessage(hHard, BM_SETCHECK, CurrentAITrigger->EnabledInH, 0);
    SendMessage(hMedium, BM_SETCHECK, CurrentAITrigger->EnabledInM, 0);
    SendMessage(hEnabled, BM_SETCHECK, CurrentAITrigger->Enabled, 0);
    SendMessage(hBaseDefense, BM_SETCHECK, CurrentAITrigger->IsBaseDefense, 0);
    SendMessage(hSkrimish, BM_SETCHECK, CurrentAITrigger->IsForSkirmish, 0);

    auto setCurselOrSetText = [](HWND& hwnd, FString text) {
            int idx = ExtraWindow::FindCBStringExactStart(hwnd, text + " ");
            if (idx != CB_ERR) {
                SendMessage(hwnd, CB_SETCURSEL, idx, NULL);
            }
            else {
                SendMessage(hwnd, WM_SETTEXT, 0, (LPARAM)text);
            }
        };

    int idx = SendMessage(hCountry, CB_FINDSTRINGEXACT, 0, (LPARAM)Translations::ParseHouseName(CurrentAITrigger->House, true));
    if (idx != CB_ERR) {
        SendMessage(hCountry, CB_SETCURSEL, idx, NULL);
    }
    else {
        SendMessage(hCountry, WM_SETTEXT, 0, (LPARAM)CurrentAITrigger->House);
    }

    setCurselOrSetText(hSide, CurrentAITrigger->Side);
    setCurselOrSetText(hConditionType, CurrentAITrigger->ConditionType);
    FString comparator;
    comparator.Format("%d", CurrentAITrigger->Comparator[1]);
    setCurselOrSetText(hComparator, comparator);
    setCurselOrSetText(hComparisonObject, CurrentAITrigger->ComparisonObject);
    setCurselOrSetText(hTeam1, CurrentAITrigger->Team1);
    setCurselOrSetText(hTeam2, CurrentAITrigger->Team2);
    AutoChangeName = true;
    SendMessage(hName, WM_SETTEXT, 0, (LPARAM)CurrentAITrigger->Name);
    AutoChangeName = false;
    FString amount;
    amount.Format("%d", CurrentAITrigger->Comparator[0]);
    SendMessage(hAmount, WM_SETTEXT, 0, (LPARAM)amount);
    std::ostringstream oss;
    oss.precision(6);
    oss << std::fixed << CurrentAITrigger->InitialWeight;
    FString initial = oss.str();
    oss.str("");
    oss.precision(6);
    oss << std::fixed << CurrentAITrigger->MinWeight;
    FString min = oss.str();
    oss.str("");
    oss.precision(6);
    oss << std::fixed << CurrentAITrigger->MaxWeight;
    FString max = oss.str();
    oss.str("");

    SendMessage(hInitialWeight, WM_SETTEXT, 0, (LPARAM)initial);
    SendMessage(hMinWeight, WM_SETTEXT, 0, (LPARAM)min);
    SendMessage(hMaxWeight, WM_SETTEXT, 0, (LPARAM)max);
}

void CNewAITrigger::RebuildTeamList()
{
    if (!TeamListChanged) return;
    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("TeamTypes")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.push_back(std::make_pair(pair.second, ExtraWindow::GetTeamDisplayName(pair.second)));
        }
    }

    bool tmp = ExtConfigs::SortByLabelName;
    ExtConfigs::SortByLabelName = ExtConfigs::SortByLabelName_Team;
    ExtraWindow::SortLabels(labels, false);
    ExtConfigs::SortByLabelName = tmp;

    vcbTeam[0].Clear();
    vcbTeam[0].AddBatch(labels.size() + 1, [&] {
        vcbTeam[0].AddString("<none>");
        for (const auto& [id, name] : labels)
            vcbTeam[0].AddString(name, ExtraWindow::GetTriggerColor(id));
    });

    vcbTeam[1].CopyFrom(vcbTeam[0]);

    TeamListChanged = false;
}

void CNewAITrigger::OnDropdownTeam()
{
    FString team1, team2;
    if (CurrentAITrigger)
    {
        team1 = CurrentAITrigger->Team1 + " ";
        team2 = CurrentAITrigger->Team2 + " ";
    }

    RebuildTeamList();

    int index1 = vcbTeam[0].FindStringExactStart(team1);
    int index2 = vcbTeam[1].FindStringExactStart(team2);
    if (index1 > 0)
        vcbTeam[0].SetCurSel(index1);
    else
        vcbTeam[0].SetCurSel(0);
    if (index2 > 0)
        vcbTeam[1].SetCurSel(index2);
    else
        vcbTeam[1].SetCurSel(0);
}

void CNewAITrigger::OnSelchangeCountry(bool edited)
{
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;

    FString text = vcbCountry.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "<all>";

    text.Replace(",", "");

    CurrentAITrigger->House = Translations::ParseHouseName(text, false);
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnSelchangeSide(bool edited)
{
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;
    int curSel = SendMessage(hSide, CB_GETCURSEL, NULL, NULL);

    FString text;
    char buffer[512]{ 0 };

    if (curSel >= 0 && curSel < SendMessage(hSide, CB_GETCOUNT, NULL, NULL))
    {
        SendMessage(hSide, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (edited)
    {
        GetWindowText(hSide, buffer, 511);
        text = buffer;
        int idx = SendMessage(hSide, CB_FINDSTRINGEXACT, 0, (LPARAM)text);
        if (idx != CB_ERR)
        {
            SendMessage(hSide, CB_GETLBTEXT, idx, (LPARAM)buffer);
            text = buffer;
        }
    }

    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "0";

    text.Replace(",", "");

    CurrentAITrigger->Side = text;
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnSelchangeConditionType()
{
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;
    int curSel = SendMessage(hConditionType, CB_GETCURSEL, NULL, NULL);

    FString text;
    char buffer[512]{ 0 };

    if (curSel >= 0 && curSel < SendMessage(hConditionType, CB_GETCOUNT, NULL, NULL))
    {
        SendMessage(hConditionType, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "-1";

    text.Replace(",", "");

    CurrentAITrigger->ConditionType = text;
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnSelchangeComparator()
{
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;
    int curSel = SendMessage(hComparator, CB_GETCURSEL, NULL, NULL);

    FString text;
    char buffer[512]{ 0 };

    if (curSel >= 0 && curSel < SendMessage(hComparator, CB_GETCOUNT, NULL, NULL))
    {
        SendMessage(hComparator, CB_GETLBTEXT, curSel, (LPARAM)buffer);
        text = buffer;
    }
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "0";

    text.Replace(",", "");

    CurrentAITrigger->Comparator[1] = atoi(text);
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnSelchangeComparisonObject(bool edited)
{
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;

    FString text = vcbComparisonObject.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "<none>";

    text.Replace(",", "");

    CurrentAITrigger->ComparisonObject = text;
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnSelchangeTeam(int index, bool edited)
{
    auto& hwnd = index == 1 ? hTeam2 : hTeam1;
    auto& vcb = index == 1 ? vcbTeam[1] : vcbTeam[0];
    if (SelectedAITriggerIndex < 0 || !CurrentAITrigger)
        return;
    int curSel = SendMessage(hwnd, CB_GETCURSEL, NULL, NULL);

    FString text = vcb.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "<none>";

    text.Replace(",", "");

    if (index == 1)
        CurrentAITrigger->Team2 = text;
    else
        CurrentAITrigger->Team1 = text;
    CurrentAITrigger->Save();
}

void CNewAITrigger::OnClickNewAITrigger()
{
    auto id = CMapDataExt::GetAvailableIndex(EIndexType::AITrigger);
    auto value = "New AI Trigger,<none>,<all>,1,-1,<none>,0000000000000000000000000000000000000000000000000000000000000000,50.000000,30.000000,50.000000,1,0,1,0,<none>,1,1,1";

    map.WriteString("AITriggerTypes", id, value);
    map.WriteBool("AITriggerTypesEnable", id, true);

    SortAITriggers(id);
    OnSelchangeAITrigger();
}

void CNewAITrigger::OnClickCloAITrigger()
{
    if (!CurrentAITrigger) return;

    auto id = CMapDataExt::GetAvailableIndex(EIndexType::AITrigger);
    AITrigger trigger2;
    trigger2 = *CurrentAITrigger;
    trigger2.ID = id;
    trigger2.Name = ExtraWindow::GetCloneName(CurrentAITrigger->Name);
    trigger2.Save();

    ExtraWindow::SetTriggerColor(id, ExtraWindow::GetTriggerColor(CurrentAITrigger->ID));
    SortAITriggers(id);
    OnSelchangeAITrigger();
}

void CNewAITrigger::OnClickTurnToTeam(int index)
{
    FString& team = index == 1 ? CurrentAITrigger->Team2 : CurrentAITrigger->Team1;
    if (team.empty() || team == "<none>")
        return;

    if (CNewTeamTypes::GetHandle() == NULL)
        CNewTeamTypes::Create(m_parent);

    auto dlg = GetDlgItem(CNewTeamTypes::GetHandle(), CNewTeamTypes::Controls::SelectedTeam);
    auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTeamDisplayName(team));
    if (idx == CB_ERR)
        return;
    SendMessage(dlg, CB_SETCURSEL, idx, NULL);
    CNewTeamTypes::OnSelchangeTeamtypes();
    SetWindowPos(CNewTeamTypes::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CNewAITrigger::OnClickDelAITrigger()
{
    if (!CurrentAITrigger) return;
    FString pMessage = Translations::TranslateOrDefault("AITriggerDeleteMessage",
        "Are you sure to delete this AI trigger?");

    int nResult = ::MessageBox(GetHandle(), pMessage, Translations::TranslateOrDefault("AITriggerDeleteTitle", "Delete AI Trigger"), 
        MB_YESNO | MB_ICONQUESTION);

    if (nResult == IDYES)
    {
        int idx = SelectedAITriggerIndex;
        SendMessage(hSelectedAITrigger, CB_DELETESTRING, idx, NULL);
        if (idx >= SendMessage(hSelectedAITrigger, CB_GETCOUNT, NULL, NULL))
            idx--;
        if (idx < 0)
            idx = 0;
        SendMessage(hSelectedAITrigger, CB_SETCURSEL, idx, NULL);

        map.DeleteKey("AITriggerTypes", CurrentAITrigger->ID);
        map.DeleteKey("AITriggerTypesEnable", CurrentAITrigger->ID);

        CurrentAITrigger = nullptr;
        OnSelchangeAITrigger();
    }
}

void CNewAITrigger::SortAITriggers(FString id)
{
    vcbSelectedAITrigger.Clear();
    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("AITriggerTypes")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.push_back(std::make_pair(pair.first, ExtraWindow::GetAITriggerDisplayName(pair.first)));
        }
    }

    bool tmp = ExtConfigs::SortByLabelName;
    ExtConfigs::SortByLabelName = ExtConfigs::SortByLabelName_AITrigger;
    ExtraWindow::SortLabels(labels, false);
    ExtConfigs::SortByLabelName = tmp;

    vcbSelectedAITrigger.AddBatch(labels.size(), [&] {
        for (const auto& [labelId, name] : labels)
            vcbSelectedAITrigger.AddString(name, ExtraWindow::GetTriggerColor(labelId));
    });

    if (id != "") {
        SelectedAITriggerIndex = SendMessage(hSelectedAITrigger, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetAITriggerDisplayName(id));
        SendMessage(hSelectedAITrigger, CB_SETCURSEL, SelectedAITriggerIndex, NULL);
    }
}

bool CNewAITrigger::OnEnterKeyDown(HWND& hWnd)
{
    return false;
}
