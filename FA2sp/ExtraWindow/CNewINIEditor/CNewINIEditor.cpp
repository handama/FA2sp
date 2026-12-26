#include "CNewINIEditor.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/WinVer.h"
#include "../Common.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include <richedit.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CMapData/Body.h"
#include <Miscs/Miscs.h>
#include "../CObjectSearch/CObjectSearch.h"
#include "../../Ext/CTileSetBrowserFrame/TabPages/TriggerSort.h"
#include "../CNewScript/CNewScript.h"
#include <numeric>
#include "../../Helpers/Helper.h"
#include "../../MapObjects/ObjectIni.h"

HWND CNewINIEditor::m_hwnd;
CFinalSunDlg* CNewINIEditor::m_parent;
HWND CNewINIEditor::m_hwndImporter;
CINIExt& CNewINIEditor::map = CINIExt::CurrentDocument;
CINI& CNewINIEditor::fadata = CINI::FAData;
MultimapHelper& CNewINIEditor::rules = Variables::RulesMap;

HWND CNewINIEditor::hSearchText;
HWND CNewINIEditor::hSectionList;
HWND CNewINIEditor::hNewSectionName;
HWND CNewINIEditor::hINIEdit;
HWND CNewINIEditor::hNewButton;
HWND CNewINIEditor::hDeleteButton;
HWND CNewINIEditor::hImportButton;
HWND CNewINIEditor::hImportTextButton;
HWND CNewINIEditor::hImporterDesc;
HWND CNewINIEditor::hImporterOK;
HWND CNewINIEditor::hImporterText;
std::vector<FString> CNewINIEditor::AllSections;
int CNewINIEditor::origWndWidth;
int CNewINIEditor::origWndHeight;
int CNewINIEditor::minWndWidth;
int CNewINIEditor::minWndHeight;
bool CNewINIEditor::minSizeSet;
bool CNewINIEditor::autoEdit = false;
int CNewINIEditor::i_origWndWidth;
int CNewINIEditor::i_origWndHeight;
int CNewINIEditor::i_minWndWidth;
int CNewINIEditor::i_minWndHeight;
bool CNewINIEditor::i_minSizeSet;

WNDPROC CNewINIEditor::OriginalListBoxProc;
UINT_PTR CNewINIEditor::m_changeDebounceTimer = 0;
FString CNewINIEditor::CurrentSection;
const UINT DEBOUNCE_MS = 250;

namespace
{
    uint64_t displayedVersion = 0, displayedSections = 0, displayedDocument = 0;

    uint64_t SectionVersion(const FString& name)
    {
        const auto kind = MapObjects::SectionKind(name);
        return kind == MapObjects::Kind::Count ? Logic::Active().SectionVersion(name) : MapObjects::Objects(kind).Version();
    }
}

TransparencyHelper CNewINIEditor::m_transparency;

void CNewINIEditor::Create(CFinalSunDlg* pWnd)
{
    HMODULE hScintilla = LoadLibrary(TEXT("Scintilla.dll"));
    if (!hScintilla) {
        MessageBox(NULL, Translations::TranslateOrDefault("FailedLoadScintillaDLL",
            "Could not Load Scintilla.dll!"), Translations::TranslateOrDefault("Error", "Error"), MB_ICONERROR);
    }

    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(308),
        pWnd->GetSafeHwnd(),
        CNewINIEditor::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CNewINIEditor.\n");
        m_parent = NULL;
        return;
    }
}

void CNewINIEditor::Initialize(HWND& hWnd)
{
    CurrentSection.clear();
    FString buffer;
    if (Translations::GetTranslationItem("INIEditorTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };

    Translate(1400, "INIEditorSearch");
    Translate(1401, "INIEditorNew");
    Translate(1402, "INIEditorDelete");
    Translate(1403, "INIEditorImport");
    Translate(1409, "INIEditorImportText");
    Translate(1408, "INIEditorDescription");


    hSearchText = GetDlgItem(hWnd, Controls::SearchText);
    hSectionList = GetDlgItem(hWnd, Controls::SectionList);
    hNewSectionName = GetDlgItem(hWnd, Controls::NewSectionName);
    hINIEdit = GetDlgItem(hWnd, Controls::INIEdit);
    hNewButton = GetDlgItem(hWnd, Controls::NewButton);
    hDeleteButton = GetDlgItem(hWnd, Controls::DeleteButton);
    hImportButton = GetDlgItem(hWnd, Controls::ImportButton);
    hImportTextButton = GetDlgItem(hWnd, Controls::ImportTextButton);

    ExtraWindow::SetEditControlFontSize(hSectionList, 1.2f, false, "Consolas");

    SetupIniHighlight(hINIEdit);

    int marginWidth = 35;
    ::SendMessage(hINIEdit, SCI_SETMARGINWIDTHN, 0, marginWidth);

    if (hSectionList)
        OriginalListBoxProc = (WNDPROC)SetWindowLongPtr(hSectionList, GWLP_WNDPROC, (LONG_PTR)ListBoxSubclassProc);

    Update(hWnd);
}

void CNewINIEditor::InitializeImporter(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("INIEditorImporterTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };

    Translate(1410, "INIEditorImporterDesc");
    Translate(1412, "INIEditorImporterOK");

    hImporterDesc = GetDlgItem(hWnd, Controls::ImporterDesc);
    hImporterOK = GetDlgItem(hWnd, Controls::ImporterOK);
    hImporterText = GetDlgItem(hWnd, Controls::ImporterText);

    SetupIniHighlight(hImporterText);

    int marginWidth = 35;
    ::SendMessage(hImporterText, SCI_SETMARGINWIDTHN, 0, marginWidth);
}

void CNewINIEditor::JumpToSection(CFinalSunDlg* parent, const char* name)
{
    // A UIName inherited from rules must never create an override on the map.
    auto it = map.Dict.find(name);
    if (it == map.Dict.end() || Logic::Current().RemovedSection(name) || IsMapPack(name)
        || (ExtConfigs::INIEditor_IgnoreTeams && IsTeam(name)))
        return;

    const FString section = it->first;
    if (!m_hwnd)
        Create(parent);
    if (!m_hwnd)
        return;

    CommitPendingEdit();
    if (GetWindowTextLength(hSearchText))
        SetWindowText(hSearchText, "");
    RefreshSections(false);
    const int index = FindLBTextCaseSensitive(hSectionList, section);
    if (index == LB_ERR)
        return;
    if (CurrentSection != section)
        OnSelchangeListbox(index);
    ShowWindow(m_hwnd, IsIconic(m_hwnd) ? SW_RESTORE : SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetFocus(hINIEdit);
}

void CNewINIEditor::Update(HWND& hWnd)
{
    CommitPendingEdit();
    ShowWindow(m_hwnd, SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    RefreshSections(true);
}

void CNewINIEditor::RefreshSections(bool reloadText)
{
    const auto prevSection = CurrentSection;
    const auto& logic = Logic::Current();
    displayedSections = logic.SectionListVersion();
    displayedDocument = logic.Document();

    AllSections.clear();
    auto itr = map.Dict.begin();
    for (size_t i = 0, sz = map.Dict.size(); i < sz; ++i, ++itr)
    {
        auto& sectionName = itr->first;
        if (IsMapPack(sectionName) || logic.RemovedSection(sectionName)) continue;
        if (ExtConfigs::INIEditor_IgnoreTeams && IsTeam(sectionName)) continue;
        AllSections.push_back(sectionName);
    }
    // A first placement may create a section which has no INI node yet.
    // Listing its name should not serialize this or any unrelated section.
    for (auto& pool : MapObjects::Current())
    {
        if (!pool.Dirty() || !pool.Size()) continue;
        const auto name = MapObjects::Section(pool.Type());
        if (map.Dict.find(name) == map.Dict.end())
            AllSections.insert(std::lower_bound(AllSections.begin(), AllSections.end(), FString(name)), name);
    }
    for (const auto& name : logic.Names())
    {
        if (ExtConfigs::INIEditor_IgnoreTeams && IsTeam(name)) continue;
        if (map.Dict.find(name) == map.Dict.end())
            AllSections.insert(std::lower_bound(AllSections.begin(), AllSections.end(), name), name);
    }
    OnEditchangeSearch();
    const int selected = prevSection.empty() ? LB_ERR : FindLBTextCaseSensitive(hSectionList, prevSection);
    // A new team can change the list without changing the current text.
    // Keep Scintilla selection and undo state in that case.
    if (reloadText || selected == LB_ERR || SectionVersion(prevSection) != displayedVersion)
        OnSelchangeListbox(selected);
    else
        SendMessage(hSectionList, LB_SETCURSEL, selected, 0);
}

void CNewINIEditor::CloseImporter(HWND& hWnd)
{
    EndDialog(hWnd, NULL);

    CNewINIEditor::m_hwndImporter = NULL;

}

void CNewINIEditor::Close(HWND& hWnd)
{
    EndDialog(hWnd, NULL);

    CNewINIEditor::m_hwnd = NULL;
    CNewINIEditor::m_parent = NULL;

}

LRESULT CALLBACK CNewINIEditor::ListBoxSubclassProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_MOUSEWHEEL:

        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(hWnd, &pt);
        RECT rc;
        GetClientRect(hWnd, &rc);

        if (pt.x >= rc.right)
        {
            return CallWindowProc(OriginalListBoxProc, hWnd, message, wParam, lParam);
        }
        else
        {
            int nCurSel = (int)SendMessage(hWnd, LB_GETCURSEL, 0, 0);
            int nCount = (int)SendMessage(hWnd, LB_GETCOUNT, 0, 0);

            if (nCurSel != LB_ERR && nCount > 0)
            {
                if ((short)HIWORD(wParam) > 0 && nCurSel > 0)
                {
                    SendMessage(hWnd, LB_SETCURSEL, nCurSel - 1, 0);
                }
                else if ((short)HIWORD(wParam) < 0 && nCurSel < nCount - 1)
                {
                    SendMessage(hWnd, LB_SETCURSEL, nCurSel + 1, 0);
                }
                OnSelchangeListbox();

            }
            else {
                SendMessage(hWnd, LB_SETCURSEL, 0, 0);
            }

            return TRUE;
        }
    }
    return CallWindowProc(OriginalListBoxProc, hWnd, message, wParam, lParam);
}

BOOL CALLBACK CNewINIEditor::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CNewINIEditor::Initialize(hWnd);
        RECT rect;
        GetClientRect(hWnd, &rect);
        origWndWidth = rect.right - rect.left;
        origWndHeight = rect.bottom - rect.top;
        minSizeSet = false;

        m_transparency.Init(hWnd, "INIEditorOpacity");

        return TRUE;
    }
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE)
            CommitPendingEdit();
        else if (m_hwnd && hSectionList)
        {
            const auto& logic = Logic::Current();
            const bool switched = displayedDocument != logic.Document();
            if (switched || displayedSections != logic.SectionListVersion())
                RefreshSections(switched);
            else if (SectionVersion(CurrentSection) != displayedVersion)
                OnSelchangeListbox();
        }
        break;
    case WM_GETMINMAXINFO: {
        if (!minSizeSet) {   
            int borderWidth = GetSystemMetrics(SM_CXBORDER);
            int borderHeight = GetSystemMetrics(SM_CYBORDER);
            int captionHeight = GetSystemMetrics(SM_CYCAPTION);
            minWndWidth = origWndWidth + 2 * borderWidth;
            minWndHeight = origWndHeight + captionHeight + 2 * borderHeight;
            minSizeSet = true;
        }
        MINMAXINFO* pMinMax = (MINMAXINFO*)lParam;
        pMinMax->ptMinTrackSize.x = minWndWidth;
        pMinMax->ptMinTrackSize.y = minWndHeight;
        return TRUE;
    }
    case WM_SIZE: {
        int newWndWidth = LOWORD(lParam);
        int newWndHeight = HIWORD(lParam);

        RECT rect;
        GetWindowRect(hSectionList, &rect);

        POINT topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);

        int newWidth = rect.right - rect.left;
        int newHeight = rect.bottom - rect.top + newWndHeight - origWndHeight;
        MoveWindow(hSectionList, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hINIEdit, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        newHeight = rect.bottom - rect.top + newWndHeight - origWndHeight;
        MoveWindow(hINIEdit, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        origWndWidth = newWndWidth;
        origWndHeight = newWndHeight;
        break;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "INIEditorOpacity"))
        {
            if (m_hwndImporter && IsWindow(m_hwndImporter))
            {
                BYTE alpha = 255;
                GetLayeredWindowAttributes(hWnd, NULL, &alpha, NULL);
                m_transparency.ApplyTransparency(m_hwndImporter, alpha, "INIEditorOpacity");
            }
            return TRUE;
        }

        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::SectionList:
            ListBoxProc(hWnd, CODE, lParam);
            break;
        case Controls::ImportButton:
            if (CODE == BN_CLICKED)
            {           
                CommitPendingEdit();
                MapObjects::FlushAll();
                CFinalSunDlg::Instance()->INIEditor.OnClickImportINI();
                UpdateAllGameObject();
                Update(hWnd);
            }
            break;
        case Controls::ImportTextButton:
            if (CODE == BN_CLICKED)
                OnClickImportText(hWnd);
            break;
        case Controls::NewButton:
            if (CODE == BN_CLICKED)
                OnClickNewSection();
            break;
        case Controls::DeleteButton:
            if (CODE == BN_CLICKED)
                OnClickDelSection(hWnd);
            break;
        //case Controls::INIEdit:
        //    if (CODE == EN_CHANGE)
        //        OnEditchangeINIEdit();
        //    break;
        case Controls::SearchText:
            if (CODE == EN_CHANGE)
                OnEditchangeSearch();
            break;
        default:
            break;
        }
        break;
    }
    case WM_NOTIFY:
    {
        SCNotification* scn = (SCNotification*)lParam;
        if (!autoEdit && scn->nmhdr.hwndFrom == hINIEdit && scn->nmhdr.code == SCN_MODIFIED)
        {
            if (scn->modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
            {
                if (m_changeDebounceTimer)
                {
                    KillTimer(m_hwnd, m_changeDebounceTimer);
                }

                m_changeDebounceTimer = SetTimer(m_hwnd, 1002, DEBOUNCE_MS, NULL);
            }
        }
        break;
    }
    case WM_TIMER:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "INIEditorOpacity"))
            return TRUE;

        if (wParam == 1002)
        {
            CommitPendingEdit();

            return 0;
        }
        break;
    }

    case WM_CLOSE:
    {
        CommitPendingEdit();
        CNewINIEditor::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        Update(hWnd);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "INIEditorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

BOOL CALLBACK CNewINIEditor::DlgProcImporter(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CNewINIEditor::InitializeImporter(hWnd);
        m_transparency.Init(hWnd, "INIEditorOpacity");
        RECT rect;
        GetClientRect(hWnd, &rect);
        i_origWndWidth = rect.right - rect.left;
        i_origWndHeight = rect.bottom - rect.top;
        i_minSizeSet = false;
        return TRUE;
    }
    case WM_GETMINMAXINFO: {
        if (!i_minSizeSet) {
            int borderWidth = GetSystemMetrics(SM_CXBORDER);
            int borderHeight = GetSystemMetrics(SM_CYBORDER);
            int captionHeight = GetSystemMetrics(SM_CYCAPTION);
            i_minWndWidth = i_origWndWidth + 2 * borderWidth;
            i_minWndHeight = i_origWndHeight + captionHeight + 2 * borderHeight;
            i_minSizeSet = true;
        }
        MINMAXINFO* pMinMax = (MINMAXINFO*)lParam;
        pMinMax->ptMinTrackSize.x = i_minWndWidth;
        pMinMax->ptMinTrackSize.y = i_minWndHeight;
        return TRUE;
    }
    case WM_SIZE: {
        int newWndWidth = LOWORD(lParam);
        int newWndHeight = HIWORD(lParam);

        RECT rect;
        GetWindowRect(hImporterText, &rect);
        POINT topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        int newWidth = rect.right - rect.left + newWndWidth - i_origWndWidth;
        int newHeight = rect.bottom - rect.top + newWndHeight - i_origWndHeight;
        MoveWindow(hImporterText, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        i_origWndWidth = newWndWidth;
        i_origWndHeight = newWndHeight;
        break;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "INIEditorOpacity"))
        {
            if (m_hwnd && IsWindow(m_hwnd))
            {
                BYTE alpha = 255;
                GetLayeredWindowAttributes(hWnd, NULL, &alpha, NULL);
                m_transparency.ApplyTransparency(m_hwnd, alpha, "INIEditorOpacity");
            }
            return TRUE;
        }
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::ImporterOK:
            if (CODE == BN_CLICKED)
                OnClickImporterOK(hWnd);
            break;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
    {
        CNewINIEditor::CloseImporter(hWnd);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "INIEditorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

void CNewINIEditor::ListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam)
{
    if (SendMessage(hSectionList, LB_GETCOUNT, NULL, NULL) <= 0)
        return;

    switch (nCode)
    {
    case LBN_SELCHANGE:
    case LBN_DBLCLK:
        OnSelchangeListbox();
        break;
    default:
        break;
    }

}

void CNewINIEditor::OnClickImportText(HWND& hWnd)
{
    m_hwndImporter = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(309),
        hWnd,
        CNewINIEditor::DlgProcImporter
    );

    if (m_hwndImporter)
    {
        ShowWindow(m_hwndImporter, SW_SHOW);
    }
    else
    {
        Logger::Error("Failed to create CNewINIEditorImporter.\n");
    }
}

inline static bool IsValidSectionLine(const FString& line)
{
    int lb = line.Find('[');
    int rb = line.Find(']');
    if (lb != 0 || rb <= lb)
        return false;

    int semicolon = line.Find(';');
    if (semicolon >= 0 && semicolon < rb)
        return false;

    return true;
}

inline static void TrimFrontSemicolon(FString& line)
{
    line.Trim();
    int semicolon = line.Find(';');
    if (semicolon == 0) {
        line = line.Mid(semicolon + 1);
        line.Trim();
    }
}

void CNewINIEditor::OnClickImporterOK(HWND& hWnd)
{
    MapObjects::IniBatch edit;
    FString text = ExtraWindow::GetScintillaText(hImporterText);

    FString currentSection;
    FString inlineComments;
    FString frontComments;

    std::vector<FString> touchedSections;
    std::vector<FString> imageChangedSections;

    std::istringstream iss(text);
    FString line;
    while (std::getline(iss, line))
    {
        if (!line.empty())
        {
            FString rawLine = line;
            line.Trim();

            const char* lb = strchr(line, '[');
            const char* rb = strchr(line, ']');
            const char* eq = strchr(line, '=');

            if (IsValidSectionLine(line))
            {
                FString::TrimSemicolon(line);
                line.Trim();

                currentSection = line.Mid(1, rb - lb - 1);
                touchedSections.push_back(currentSection);

                auto comment = FString::GetComment(rawLine);
                inlineComments += comment;
                inlineComments += "\n";

                inlineComments.Trim();
                if (ExtConfigs::SaveMap_KeepComments && !inlineComments.IsEmpty())
                {
                    CMapDataExt::MapInsectionComments[currentSection] = inlineComments;
                    inlineComments.clear();
                }
                frontComments.Trim();
                if (ExtConfigs::SaveMap_KeepComments && !frontComments.IsEmpty())
                {
                    CMapDataExt::MapFrontsectionComments[currentSection] = frontComments;
                    frontComments.clear();
                }

                inlineComments.clear();
                frontComments.clear();

                continue;
            }

            if (currentSection.IsEmpty())
            {
                TrimFrontSemicolon(rawLine);
                frontComments += rawLine;
                frontComments += "\n";
                continue;
            }

            if (!lb || !rb || rb < lb || (eq && eq < lb))
            {
                FString semanticLine = line;
                FString::TrimSemicolon(semanticLine);
                semanticLine.Trim();

                auto pair = FString::SplitKeyValue(semanticLine);

                if (!semanticLine.IsEmpty() && !pair.first.IsEmpty())
                {
                    auto comment = FString::GetComment(rawLine);
                    inlineComments += comment;
                    pair.first.Trim();
                    pair.second.Trim();
                    if (pair.first == "Image")
                    {
                        if (map.GetString(currentSection, "Image") != pair.second)
                        {
                            imageChangedSections.push_back(currentSection);
                        }
                    }

                    map.WriteString(currentSection, pair.first, pair.second);


                    inlineComments.Trim();
                    if (ExtConfigs::SaveMap_KeepComments && !inlineComments.IsEmpty())
                    {
                        CMapDataExt::MapInlineComments[currentSection][pair.first] = inlineComments;
                        inlineComments.clear();
                    }

                    frontComments.Trim();
                    if (ExtConfigs::SaveMap_KeepComments && !frontComments.IsEmpty())
                    {
                        CMapDataExt::MapFrontlineComments[currentSection][pair.first] = frontComments;
                        frontComments.clear();
                    }
                }
                else
                {
                    TrimFrontSemicolon(rawLine);
                    frontComments += rawLine;
                    frontComments += "\n";
                }
            }
            else
            {
                TrimFrontSemicolon(rawLine);
                frontComments += rawLine;
                frontComments += "\n";
            }
        }
        else if (!frontComments.IsEmpty())
            frontComments += "\n";
    }

    edit.Commit();
    for (auto& sec : touchedSections)
    {
        UpdateGameObject(sec);
        Variables::RulesMap.ClearMap(sec);
    }

    SendMessage(m_hwnd, 114514, 0, 0);
    SendMessage(m_hwndImporter, WM_CLOSE, 0, 0);

    for (auto& sec : imageChangedSections)
    {
        if (CLoadingExt::GetExtension()->ReLoadObjectOrOverlay(sec))
            CFinalSunDlg::Instance->MyViewFrame.pIsoView->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
}

void CNewINIEditor::OnClickNewSection()
{
    SendMessage(hSearchText, WM_SETTEXT, 0, (LPARAM)(LPCSTR)"");
    char section[512]{ 0 };
    GetWindowText(hNewSectionName, section, 511);
    if (strcmp(section, "") == 0) return;
    if (IsGameObject(section) || IsMapPack(section) || IsHouse(section)) return;
    if (ExtConfigs::INIEditor_IgnoreTeams && IsTeam(section)) return;

    if (map.SectionExists(section))
    {
        int idx = FindLBTextCaseSensitive(hSectionList, section);
        SendMessage(hSectionList, LB_SETCURSEL, idx, 0);
        OnSelchangeListbox();
        return;
    }

    map.AddSection(section);
    if (CMapDataExt::LightingBuildingTypes.contains(section))
        UpdateGameObject(section);
    Update(m_hwnd);

    int idx = FindLBTextCaseSensitive(hSectionList, section);
    SendMessage(hSectionList, LB_SETCURSEL, idx, 0);
    OnSelchangeListbox();
}

void CNewINIEditor::OnClickDelSection(HWND& hWnd)
{
    int idx = SendMessage(hSectionList, LB_GETCURSEL, NULL, NULL);
    char section[512]{ 0 };
    SendMessage(hSectionList, LB_GETTEXT, idx, (LPARAM)section);

    FString warn = "Are you sure you want to delete %section%? You should be really careful, you may not be able to use the map afterwards.";
    warn = Translations::TranslateOrDefault("INIEditorDelWarn", warn);
    warn.Replace("%section%", section);

    int result = MessageBox(hWnd,
        warn,
        Translations::TranslateOrDefault("INIEditorDelTitle", "Delete Section"), MB_YESNO);

    if (result == IDNO)
        return;

    bool reloadImage = map.KeyExists(section, "Image");
    map.DeleteSection(section);
    UpdateGameObject(section);
    Variables::RulesMap.ClearMap(section);

    if (reloadImage)
    {
        if (CLoadingExt::GetExtension()->ReLoadObjectOrOverlay(section))
            CFinalSunDlg::Instance->MyViewFrame.pIsoView->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }

    SendMessage(hSectionList, LB_DELETESTRING, idx, NULL);

    if (idx >= SendMessage(hSectionList, LB_GETCOUNT, NULL, NULL))
        idx--;
    if (idx < 0)
        idx = 0;
    SendMessage(hSectionList, LB_SETCURSEL, idx, NULL);

    std::erase_if(AllSections, [&section](const ppmfc::CString& text) { return text == section; });

    OnSelchangeListbox();
}

void CNewINIEditor::CommitPendingEdit()
{
    if (!m_changeDebounceTimer) return;
    KillTimer(m_hwnd, m_changeDebounceTimer);
    m_changeDebounceTimer = 0;
    OnEditchangeINIEdit();
}

void CNewINIEditor::OnSelchangeListbox(int index)
{
    CommitPendingEdit();
    TempValueHolder<bool> loading(autoEdit, true);
    if (index >= 0)
    {
        SendMessage(hSectionList, LB_SETCURSEL, index, NULL);
    }
    if (SendMessage(hSectionList, LB_GETCURSEL, NULL, NULL) < 0 || SendMessage(hSectionList, LB_GETCOUNT, NULL, NULL) <= 0)
    {
        SendMessage(hINIEdit, SCI_SETTEXT, 0, (LPARAM)(LPCSTR)"");
        ::SendMessage(hINIEdit, SCI_EMPTYUNDOBUFFER, 0, 0);
        CurrentSection.clear();
        displayedVersion = 0;
        return;
    }
    int idx = SendMessage(hSectionList, LB_GETCURSEL, 0, NULL);

    char section[512]{ 0 };
    SendMessage(hSectionList, LB_GETTEXT, idx, (LPARAM)section);
    CurrentSection = section;
    displayedVersion = SectionVersion(CurrentSection);
    FString text;
    if (auto pSection = map.GetSection(CurrentSection))
    {
        for (auto& pair : pSection->GetEntities())
        {
            if (ExtConfigs::SaveMap_KeepComments)
            {
                auto fkIt = CMapDataExt::MapFrontlineComments[CurrentSection].find(pair.first);
                if (fkIt != CMapDataExt::MapFrontlineComments[CurrentSection].end())
                {
                    std::istringstream iss(fkIt->second);
                    std::string line;
                    bool first = true;

                    while (std::getline(iss, line))
                    {
                        if (!line.empty())
                            text += "; " + line + "\r\n";
                        else
                            text += "\r\n";
                    }
                }
            }

            FString line;
            line.Format("%s=%s", pair.first, pair.second);
            text += line;
            if (ExtConfigs::SaveMap_KeepComments)
            {
                auto ikIt = CMapDataExt::MapInlineComments[section].find(pair.first);
                if (ikIt != CMapDataExt::MapInlineComments[section].end())
                {
                    text += " ; " + ikIt->second;
                }
            }
            text += "\r\n";
        }

        ExtraWindow::SetScintillaText(hINIEdit, text);
    }
    else
    {
        SendMessage(hINIEdit, SCI_SETTEXT, 0, (LPARAM)(LPCSTR)"");
        ::SendMessage(hINIEdit, SCI_EMPTYUNDOBUFFER, 0, 0);
    }

    int marginWidth = 35;
    int lineCount = ::SendMessage(hINIEdit, SCI_GETLINECOUNT, 0, 0);
    if (lineCount > 999) marginWidth = 45;
    if (lineCount > 9999) marginWidth = 55;
    ::SendMessage(hINIEdit, SCI_SETMARGINWIDTHN, 0, marginWidth);
}

void CNewINIEditor::SetupIniHighlight(HWND& hWnd)
{
    if (FA2sp::WinInfo.IsWindowsVistaOrGreater())
        SendMessage(hWnd, SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE, 0);
    // set locale
	WCHAR wLocale[LOCALE_NAME_MAX_LENGTH];
	GetUserDefaultLocaleName(wLocale, LOCALE_NAME_MAX_LENGTH);

	char locale[LOCALE_NAME_MAX_LENGTH];
	WideCharToMultiByte(CP_UTF8, 0, wLocale, -1, locale, sizeof(locale), nullptr, nullptr);
	SendMessage(hWnd, SCI_SETFONTLOCALE, 0, reinterpret_cast<LPARAM>(locale));

    ::SendMessage(hWnd, SCI_SETMULTIPLESELECTION, TRUE, 0);
    ::SendMessage(hWnd, SCI_SETADDITIONALSELECTIONTYPING, TRUE, 0);
    ::SendMessage(hWnd, SCI_SETMULTIPASTE, SC_MULTIPASTE_EACH, 0);
    ::SendMessage(hWnd, SCI_SETVIRTUALSPACEOPTIONS, SCVS_RECTANGULARSELECTION, 0);
    ::SendMessage(hWnd, SCI_SETCODEPAGE, SC_CP_UTF8, 0);
    ::SendMessage(hWnd, SCI_STYLESETFONT, STYLE_DEFAULT, (LPARAM)"Consolas");
    ::SendMessage(hWnd, SCI_STYLESETSIZE, STYLE_DEFAULT, 11);
    ::SendMessage(hWnd, SCI_SETTABWIDTH, 4, 0);

    ::SendMessage(hWnd, SCI_SETILEXER, 0, (LPARAM)CreateLexer("props"));
    ::SendMessage(hWnd, SCI_CLEARDOCUMENTSTYLE, 0, 0);

    bool isDark = ExtConfigs::EnableDarkMode;

    int marginWidth = 35;
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 0, marginWidth);
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINMASKN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINTYPEN, 1, SC_MARGIN_SYMBOL);
    ::SendMessage(hWnd, SCI_SETMARGINSENSITIVEN, 1, FALSE);
    ::SendMessage(hWnd, SCI_SETMARGINLEFT, 0, 4);

    ::SendMessage(hWnd, SCI_SETCARETFORE, isDark ? RGB(220, 220, 220) : RGB(0, 0, 0), 0);
    ::SendMessage(hWnd, SCI_SETCARETLINEVISIBLE, 1, 0);

    if (isDark)
    {
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_SETCARETLINEBACK, RGB(50, 70, 90), 0); 

        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(220, 220, 230));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 1, RGB(120, 160, 140));
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 1, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 1, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 2, RGB(220, 70, 70));
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 2, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 2, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 3, RGB(240, 120, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 3, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 4, RGB(160, 220, 160)); 
        ::SendMessage(hWnd, SCI_STYLESETBACK, 4, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 5, RGB(100, 180, 255)); 
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 5, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 5, RGB(32, 32, 32));


        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(60, 80, 120)); 
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(240, 240, 255)); 
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_LINENUMBER, RGB(140, 140, 160));
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_LINENUMBER, RGB(48, 48, 48));
    }
    else
    {
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_SETCARETLINEBACK, RGB(240, 245, 255), 0); 

        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(0, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 1, RGB(0, 128, 0)); 
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 1, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 1, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 2, RGB(220, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 2, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 2, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 3, RGB(160, 80, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 3, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 4, RGB(0, 120, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 4, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 5, RGB(0, 0, 220));
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 5, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 5, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(180, 210, 255));
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(0, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_LINENUMBER, RGB(120, 120, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_LINENUMBER, RGB(240, 240, 240));
    }

    ::SendMessage(hWnd, SCI_COLOURISE, 0, -1);
}

void CNewINIEditor::OnEditchangeINIEdit()
{
    if (autoEdit || CurrentSection.empty()) return;
    FString text = ExtraWindow::GetScintillaText(hINIEdit);

    FString oldImage = map.GetString(CurrentSection, "Image");
    FString inlineComments;
    FString frontComments;

    MapObjects::IniBatch edit;
    map.DeleteSection(CurrentSection);

    std::istringstream iss(text);
    FString line;
    while (std::getline(iss, line))
    {
        if (!line.empty())
        {
            auto rawLine = line;
            line.Trim();

            const char* lb = strchr(line, '[');
            const char* rb = strchr(line, ']');
            const char* eq = strchr(line, '=');

            if (!lb || !rb || rb < lb || (eq && eq < lb)) {
                FString::TrimSemicolon(line);
                line.Trim();

                auto pair = FString::SplitKeyValue(line);
                if (line != "" && pair.first != "")// && pair.second != "") // allow empty value
                {
                    auto comment = FString::GetComment(rawLine);
                    inlineComments += comment;

                    map.WriteString(CurrentSection, pair.first.Trim(), pair.second.Trim());

                    inlineComments.Trim();
                    if (ExtConfigs::SaveMap_KeepComments && !inlineComments.IsEmpty())
                    {
                        CMapDataExt::MapInlineComments[CurrentSection][pair.first] = inlineComments;
                        inlineComments.clear();
                    }
                    else if (ExtConfigs::SaveMap_KeepComments)
                    {
                        CMapDataExt::MapInlineComments[CurrentSection].erase(pair.first);
                    }
                    frontComments.Trim();
                    if (ExtConfigs::SaveMap_KeepComments && !frontComments.IsEmpty())
                    {
                        CMapDataExt::MapFrontlineComments[CurrentSection][pair.first] = frontComments;
                        frontComments.clear();
                    }
                    else if (ExtConfigs::SaveMap_KeepComments)
                    {
                        CMapDataExt::MapFrontlineComments[CurrentSection].erase(pair.first);
                    }
                }
                else
                {
                    TrimFrontSemicolon(rawLine);
                    frontComments += rawLine;
                    frontComments += "\n";
                }
            }
            else
            {
                TrimFrontSemicolon(rawLine);
                frontComments += rawLine;
                frontComments += "\n";
            }
        }
        else if (!frontComments.IsEmpty())
            frontComments += "\n";
    }

    edit.Commit();
    displayedVersion = SectionVersion(CurrentSection);
    UpdateGameObject(CurrentSection);
    Variables::RulesMap.ClearMap(CurrentSection);

    if (map.GetString(CurrentSection, "Image") != oldImage)
    {
        if (CLoadingExt::GetExtension()->ReLoadObjectOrOverlay(CurrentSection))
            CFinalSunDlg::Instance->MyViewFrame.pIsoView->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
}

void CNewINIEditor::OnEditchangeSearch()
{
    CommitPendingEdit();
    char keyword[512]{ 0 };
    GetWindowText(hSearchText, keyword, 511);

    bool empty = keyword[0] == '\0';
    LabelMatcher matcher(keyword);

    SendMessage(hSectionList, WM_SETREDRAW, FALSE, 0);
    SendMessage(hSectionList, LB_RESETCONTENT, 0, 0);
    SendMessage(hSectionList, LB_INITSTORAGE, AllSections.size(), 256);

    for (const auto& str : AllSections)
    {
        if (empty || matcher.Match(str))
        {
            SendMessage(hSectionList, LB_ADDSTRING, 0, str);
        }
    }

    SendMessage(hSectionList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hSectionList, NULL, TRUE);
}

int CNewINIEditor::FindLBTextCaseSensitive(HWND hwndCtl, const char* searchString)
{
    int count = (int)SendMessage(hwndCtl, LB_GETCOUNT, 0, 0);
    for (int i = 0; i < count; i++) {
        char itemText[512]{ 0 };
        SendMessage(hwndCtl, LB_GETTEXT, i, (LPARAM)itemText);

        if (strcmp(itemText, searchString) == 0) {
            return i; 
        }
    }
    return LB_ERR; 
}

void CNewINIEditor::UpdateGameObject(const char* lpSectionName)
{
    if (_stricmp(lpSectionName, "AudioVisual") == 0)
    {
        CMapDataExt::UpdateExtraLighting();
        CFinalSunDlg::Instance->MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE);
        return;
    }
    if (CFinalSunDlgExt::CurrentLighting != 31000 && CMapDataExt::LightingBuildingTypes.contains(lpSectionName))
    {
        LightingSourceTint::CalculateMapLamps();
        ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
        return;
    }
    if (CFinalSunDlgExt::CurrentLighting != 31000 && strcmp(lpSectionName, "Lighting") == 0) 
    {
        LightingStruct::GetCurrentLighting();
        for (int i = 0; i < CMapData::Instance->MapWidthPlusHeight; i++) {
            for (int j = 0; j < CMapData::Instance->MapWidthPlusHeight; j++) {
                CMapData::Instance->UpdateMapPreviewAt(i, j);
            }
        }
        LightingSourceTint::CalculateMapLamps();
        CFinalSunDlg::Instance()->MyViewFrame.Minimap.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        CFinalSunDlg::Instance()->MyViewFrame.pIsoView->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
		return;
	}

    if (!IsGameObject(lpSectionName) && !IsHouse(lpSectionName)) return;
    if (strcmp(lpSectionName, "Basic") == 0) {
        CMapDataExt::RedrawPlayerWaypoints();
    }
    else if (strcmp(lpSectionName, "Smudge") == 0) {
        CMapData::Instance->UpdateFieldSmudgeData(false);
    }
    else if (strcmp(lpSectionName, "Annotations") == 0) {
        CMapDataExt::UpdateAnnotation();
    }
    else if (strcmp(lpSectionName, "GeometricAnnotations") == 0) {
        CMapDataExt::UpdateGeometricAnnotation();
    }
    else if (strcmp(lpSectionName, "Countries") == 0) {
        CMapDataExt::UpdateMapSectionIndicies("Countries");
    }
    else if (IsHouse(lpSectionName)) {
        CMapData::Instance->UpdateFieldBasenodeData(false);
    }
    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.Minimap.m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
}

void CNewINIEditor::UpdateAllGameObject()
{
    // LoadINIExt already projects the changed rows, including removals and
    // newly occupied subcells. Keep all untouched slots and list rows intact.
    // A change to Basic can also change how starting locations are displayed.
    CMapDataExt::RedrawPlayerWaypoints();
    CMapData::Instance->UpdateFieldSmudgeData(false);
    CMapData::Instance->UpdateFieldBasenodeData(false);
    CMapDataExt::UpdateAnnotation();
    CMapDataExt::UpdateGeometricAnnotation();
    CMapDataExt::UpdateMapSectionIndicies("Countries");

    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.Minimap.m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
}

bool CNewINIEditor::IsGameObject(const char* lpSectionName)
{
    FString str(lpSectionName);

    if (str == "Terrain" || str == "Waypoints" || str == "Smudge" ||
        str == "Structures" || str == "Units" || str == "CellTags" ||
        str == "Aircraft" || str == "Infantry" || str == "Annotations"
        || str == "Countries" || str == "GeometricAnnotations")
        return true;

    return false;
}

bool CNewINIEditor::IsMapPack(const char* lpSectionName)
{
    FString str(lpSectionName);

    if (str == "IsoMapPack5" || str == "OverlayPack" || str == "OverlayDataPack" ||
        str == "Preview" || str == "PreviewPack" || str == "Map")
        return true;

    return false;
}

bool CNewINIEditor::IsHouse(const char* lpSectionName)
{
    FString str(lpSectionName);

    if (auto pSection = map.GetSection("Houses")) {
        for (auto& pair : pSection->GetEntities()) {
            if (pair.second == lpSectionName)
                return true;
        }
    }
    return false;
}

bool CNewINIEditor::IsTeam(const char* lpSectionName)
{
    const auto& store = Logic::Current();
    for (auto kind : {Logic::Kind::Team, Logic::Kind::Script, Logic::Kind::TaskForce})
        if (store.All(kind).contains(lpSectionName)) return true;
    return false;
}

bool CNewINIEditor::OnEnterKeyDown(HWND& hWnd)
{
    if (hWnd == hSearchText)
        OnEditchangeSearch();
    else
        return false;
    return true;
}

// The native selective import dialog filters out terrain and all four
// techno sections. Allow our sections only here, before the 4C8050 call
// argument is pushed. Leave the host's map/pack/preview restrictions alone.
DEFINE_HOOK(4514BB, CImportINI_ListMapObjectSections, 5)
{
    GET(const char*, name, EAX);
    return name && MapObjects::SectionKind(name) != MapObjects::Kind::Count ? 0x4514CA : 0;
}

DEFINE_HOOK(40B826, OnClickImportINI, 5)
{
    return 0x40B832;
}