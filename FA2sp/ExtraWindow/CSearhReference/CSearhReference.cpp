#include "CSearhReference.h"
#include "../CCsfEditor/CCsfEditor.h"
#include "../CNewINIEditor/CNewINIEditor.h"
#include "../CNewTeamTypes/CNewTeamTypes.h"
#include "../CNewTag/CNewTag.h"
#include "../CNewTrigger/CNewTrigger.h"
#include "../CNewAITrigger/CNewAITrigger.h"
#include "../Common.h"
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
#include "../../Ext/CMapData/Body.h"

namespace
{
    // Row data indexes this snapshot, independent of label text and subsequent CSF scans.
    std::vector<CCsfEditor::Reference> csfHits;
}

HWND CSearhReference::m_hwnd;
CFinalSunDlg* CSearhReference::m_parent;
CINIExt& CSearhReference::map = CINIExt::CurrentDocument;
MultimapHelper& CSearhReference::rules = Variables::RulesMap;

HWND CSearhReference::hListbox;
HWND CSearhReference::hRefresh;
HWND CSearhReference::hObjectText;
HWND CSearhReference::hFollowActiveWindow;
FString CSearhReference::SearchID = "";
int CSearhReference::origWndWidth;
int CSearhReference::origWndHeight;
int CSearhReference::minWndWidth;
int CSearhReference::minWndHeight;
bool CSearhReference::minSizeSet;
int CSearhReference::TriggerCaller;
bool CSearhReference::IsTeamType = false;
bool CSearhReference::IsTrigger = false;
bool CSearhReference::IsTag = false;
bool CSearhReference::bFollowActiveWindow = true;
bool CSearhReference::IsVariable = false;
std::map<int, ScriptParamPos> CSearhReference::LocalVariableScripts;
std::map<int, int> CSearhReference::LocalVariableEvents;
std::map<int, int> CSearhReference::LocalVariableActions;
std::map<int, std::map<int, FString>> CSearhReference::LocalVariableParamAffectedEvents;
std::map<int, std::map<int, FString>> CSearhReference::LocalVariableParamAffectedActions;
TransparencyHelper CSearhReference::m_transparency;

void CSearhReference::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(310),
        pWnd->GetSafeHwnd(),
        CSearhReference::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CSearhReference.\n");
        m_parent = NULL;
        return;
    }
}

void CSearhReference::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("SearchReferenceTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };
    
	Translate(1001, "SearchReferenceRefresh");
	Translate(1003, "SearchReferenceFollowActiveWindow");

    hListbox = GetDlgItem(hWnd, Controls::Listbox);
    hRefresh = GetDlgItem(hWnd, Controls::Refresh);
    hObjectText = GetDlgItem(hWnd, Controls::ObjectText);
    hFollowActiveWindow = GetDlgItem(hWnd, Controls::FollowActiveWindow);

    Update();
}

void CSearhReference::Close(HWND& hWnd)
{
    EndDialog(hWnd, NULL);

    CSearhReference::m_hwnd = NULL;
    CSearhReference::m_parent = NULL;
    CSearhReference::SearchID = "";
    csfHits.clear();

}

BOOL CALLBACK CSearhReference::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CSearhReference::Initialize(hWnd);
        m_transparency.Init(hWnd, "SearchReferenceOpacity");
        RECT rect;
        GetClientRect(hWnd, &rect);
        origWndWidth = rect.right - rect.left;
        origWndHeight = rect.bottom - rect.top;
        minSizeSet = false;
        return TRUE;
    }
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
        POINT topLeft;

        GetWindowRect(hListbox, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        int newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        int newHeight = rect.bottom - rect.top + newWndHeight - origWndHeight;
        MoveWindow(hListbox, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hRefresh, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hRefresh, topLeft.x + newWndWidth - origWndWidth, topLeft.y + newWndHeight - origWndHeight, newWidth, newHeight, TRUE);

        GetWindowRect(hFollowActiveWindow, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hFollowActiveWindow, topLeft.x + newWndWidth - origWndWidth, topLeft.y + newWndHeight - origWndHeight, newWidth, newHeight, TRUE);

        origWndWidth = newWndWidth;
        origWndHeight = newWndHeight;
        break;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "SearchReferenceOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::Listbox:
            ListBoxProc(hWnd, CODE, lParam);
            break;
        case Controls::Refresh:
            if (CODE == BN_CLICKED)
                Update();
            break;
        case Controls::FollowActiveWindow:
            if (CODE == BN_CLICKED)
            {
                bFollowActiveWindow = SendMessage(hFollowActiveWindow, BM_GETCHECK, 0, 0);
            }
            break;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
    {
        CSearhReference::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        Update();
        return TRUE;
    }
    case 114515: // used for update
    {
        Update(false);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "SearchReferenceOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

void CSearhReference::ListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam)
{
    if (SendMessage(hListbox, LB_GETCOUNT, NULL, NULL) <= 0)
        return;

    switch (nCode)
    {
    case LBN_SELCHANGE:
    case LBN_DBLCLK:
        OnSelchangeListbox(hWnd);
        break;
    default:
        break;
    }

}
void CSearhReference::JumpToTrigger(const FString& id, int eventIndex, int actionIndex)
{
    if (!CMapDataExt::Triggers().contains(id))
        return;
    const int caller = TriggerCaller >= 0 && TriggerCaller < TRIGGER_EDITOR_MAX_COUNT ? TriggerCaller : 0;
    auto& editor = CNewTrigger::Instance[caller];
    if (!editor.GetHandle())
        editor.Create(m_parent);
    if (!editor.GetHandle())
        return;
    auto combo = GetDlgItem(editor.GetHandle(), CNewTrigger::Controls::SelectedTrigger);
    auto index = SendMessage(combo, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTriggerDisplayName(id));
    if (index == CB_ERR)
        return;
    SendMessage(combo, CB_SETCURSEL, index, 0);
    editor.OnSelchangeTrigger(false, eventIndex, actionIndex);
    SetWindowPos(editor.GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CSearhReference::OnSelchangeListbox(HWND hWnd)
{
    if (SendMessage(hListbox, LB_GETCURSEL, NULL, NULL) < 0 || SendMessage(hListbox, LB_GETCOUNT, NULL, NULL) <= 0)
    {
        return;
    }

    int idx = SendMessage(hListbox, LB_GETCURSEL, 0, NULL);
    if (IsCsf)
    {
        const auto pos = SendMessage(hListbox, LB_GETITEMDATA, idx, 0);
        if (pos < 0 || pos >= csfHits.size())
            return;
        // Opening another editor can synchronously replace this list in follow mode.
        const auto hit = csfHits[pos];
        using Kind = CCsfEditor::Reference::Kind;
        if (hit.kind == Kind::Section)
            CNewINIEditor::JumpToSection(m_parent, hit.target.c_str());
        else
            JumpToTrigger(hit.target.c_str(), hit.kind == Kind::Event ? hit.line : 0,
                hit.kind == Kind::Action ? hit.line : 0);
        return;
    }
    const int length = SendMessage(hListbox, LB_GETTEXTLEN, idx, 0);
    if (length < 0) return;
    std::vector<char> buffer(length + 1);
    SendMessage(hListbox, LB_GETTEXT, idx, (LPARAM)buffer.data());
    FString ID = buffer.data();
    int prefix = ID.Find(": ");
    ID = ID.Mid(prefix + 2);
    FString::TrimIndex(ID);

    if (IsTeamType || IsTrigger || IsVariable || IsTag)
    {
        int data = SendMessage(hListbox, LB_GETITEMDATA, idx, 0);
        if (data >= 1000 && data < 3000)
        {
            JumpToTrigger(ID, data < 2000 ? data - 1000 : 0, data >= 2000 ? data - 2000 : 0);
        }
        else if (data == 2)
        {
            if (CNewAITrigger::GetHandle() == NULL)
                CNewAITrigger::Create(m_parent);

            auto dlg = GetDlgItem(CNewAITrigger::GetHandle(), CNewAITrigger::Controls::SelectedAITrigger);
            auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetAITriggerDisplayName(ID));
            if (idx == CB_ERR)
                return;
            SendMessage(dlg, CB_SETCURSEL, idx, NULL);
            CNewAITrigger::OnSelchangeAITrigger();
            SetWindowPos(CNewAITrigger::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        }
        else if (data == 3)
        {
            CNewTeamTypes::JumpToTeam(m_parent, ID);
        }
        else if (data == 4)
        {
            if (CNewTag::GetHandle() == NULL)
                CNewTag::Create(m_parent);

            auto dlg = GetDlgItem(CNewTag::GetHandle(), CNewTag::Controls::SelectedTag);
            auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTagDisplayName(ID));
            if (idx == CB_ERR)
                return;
            CNewTag::OnSelchangeTag(false, idx);
            SetWindowPos(CNewTag::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        }
        else if (data == 5)
        {
            CNewTeamTypes::JumpToTeam(m_parent, ID);
        }
        else if (data >= 5000 && data < 5050)
        {
            if (CNewScript::Instance.GetHandle() == NULL)
                CNewScript::Instance.Create(m_parent);

            auto dlg = GetDlgItem(CNewScript::Instance.GetHandle(), CNewScript::Controls::SelectedScript);
            auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTeamDisplayName(ID));
            if (idx == CB_ERR)
                return;
            SendMessage(dlg, CB_SETCURSEL, idx, NULL);
            CNewScript::Instance.OnSelchangeScript();
            CNewScript::Instance.SetListBoxSel(data - 5000);
            CNewScript::Instance.OnSelchangeActionListbox();
            SetWindowPos(CNewScript::Instance.GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        }
        else if (data >= 262144)
        {
			int pos = data - 262144;
			int X = pos % 512;
			int Y = pos / 512;
			CMapDataExt::CellDataExt_FindCell.X = X;
            CMapDataExt::CellDataExt_FindCell.Y = Y;
            CMapDataExt::CellDataExt_FindCell.drawCell = true;
            CIsoViewExt::MoveToMapCoord(X, Y);
            CMapDataExt::CellDataExt_FindCell.drawCell = false;
        }
    }
    else
    {
        CNewTeamTypes::JumpToTeam(m_parent, ID);
    }
}

void CSearhReference::Update(bool top)
{
    if (top)
    {
        ShowWindow(m_hwnd, SW_SHOW);
        SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    }

    SendMessage(hFollowActiveWindow, BM_SETCHECK, bFollowActiveWindow ? BST_CHECKED : BST_UNCHECKED, 0);

    auto& objects = Logic::Current();
    using K = Logic::Kind;
    using Field = Logic::Field;
    SendMessage(hListbox, LB_RESETCONTENT, 0, 0);
    int idx = 0;
    auto append = [&](const FString& text, int data) {
        const int row = SendMessage(hListbox, LB_INSERTSTRING, idx++, text);
        if (row >= 0) SendMessage(hListbox, LB_SETITEMDATA, row, data);
    };
    csfHits.clear();
    if (IsCsf)
    {
        SetWindowText(hObjectText, SearchID.c_str());
        csfHits = CCsfEditor::FindReferences(SearchID);
        for (int i = 0; i < csfHits.size(); ++i)
        {
            const auto& hit = csfHits[i];
            using Kind = CCsfEditor::Reference::Kind;
            if (hit.kind == Kind::Section)
                append(hit.location.c_str(), i);
            else
            {
                const char* label = hit.kind == Kind::Event ? "Event" : "Action";
                FString text;
                text.Format("%s%s %s[%d]", GetPrefix(1), ExtraWindow::GetTriggerDisplayName(hit.target.c_str()),
                    Translations::TranslateOrDefault(label, label), hit.line);
                append(text, i);
            }
        }
        return;
    }
    if (IsTeamType || IsTrigger || IsTag)
    {
        if (IsTeamType)
            SendMessage(hObjectText, WM_SETTEXT, 0, (LPARAM)ExtraWindow::GetTeamDisplayName(SearchID));
        else if (IsTrigger)
            SendMessage(hObjectText, WM_SETTEXT, 0, (LPARAM)ExtraWindow::GetTriggerDisplayName(SearchID));
        else if (IsTag)
            SendMessage(hObjectText, WM_SETTEXT, 0, (LPARAM)ExtraWindow::GetTagDisplayName(SearchID));

        const auto target = IsTeamType ? K::Team : IsTrigger ? K::Trigger : K::Tag;
        std::set<std::tuple<FString, Field, int>> hits;
        for (const auto kind : {target, K::UnknownParameter})
            for (const auto& link : objects.References(kind, SearchID))
                if (auto source = objects.Resolve(link.From))
                    hits.emplace(source->ID, link.Where == Field::Team2 ? Field::Team1 : link.Where, link.Line);
        for (const auto& [id, field, line] : hits)
        {
            FString text;
            if (field == Field::Event || field == Field::Action)
            {
                const bool event = field == Field::Event;
                const auto label = event ? "Event" : "Action";
                text.Format("%s%s %s[%d]", GetPrefix(1), ExtraWindow::GetTriggerDisplayName(id),
                    Translations::TranslateOrDefault(label, label), line);
                append(text, (event ? 1000 : 2000) + line);
            }
            else if (field == Field::Attached)
            {
                text.Format("%s%s %s", GetPrefix(1), ExtraWindow::GetTriggerDisplayName(id),
                    Translations::TranslateOrDefault("SearchReference.AttachedTrigger", "Attached"));
                append(text, 1000);
            }
            else if (field == Field::Team1) append(GetPrefix(4) + ExtraWindow::GetAITriggerDisplayName(id), 2);
            else if (field == Field::TeamTag) append(GetPrefix(0) + ExtraWindow::GetTeamDisplayName(id), 3);
            else if (field == Field::TagTrigger) append(GetPrefix(5) + ExtraWindow::GetTagDisplayName(id), 4);
        }
        if (IsTag)
        {
            for (auto kind : {MapObjects::Kind::Building, MapObjects::Kind::Aircraft, MapObjects::Kind::Unit,
                MapObjects::Kind::Infantry, MapObjects::Kind::CellTag})
            {
                const auto& pool = MapObjects::Objects(kind);
                for (auto handle : pool.Tagged(SearchID))
                {
                    const auto& obj = *pool.Resolve(handle);
                    FString text;
                    if (kind == MapObjects::Kind::CellTag)
                        text.Format("%s %d, %d", GetPrefix(9), obj.Y, obj.X);
                    else
                    {
                        const auto uiName = CViewObjectsExt::QueryUIName(obj.TypeID);
                        if (uiName != obj.TypeID && !uiName.IsEmpty())
                            text.Format("%s%s (%s) (%d, %d)", GetPrefix(8), uiName, obj.TypeID, obj.Y, obj.X);
                        else
                            text.Format("%s%s (%d, %d)", GetPrefix(8), obj.TypeID, obj.Y, obj.X);
                    }
                    SendMessage(hListbox, LB_SETITEMDATA,
                        SendMessage(hListbox, LB_INSERTSTRING, idx++, text), 262144 + obj.Y * 512 + obj.X);
                }
            }
        }
    }
    else if (IsVariable)
    {
        FString text;
        text.Format("%s - %s", SearchID, map.GetString("VariableNames", SearchID));
        SendMessage(hObjectText, WM_SETTEXT, 0, (LPARAM)text);

        if (LocalVariableScripts.empty())
        {
            if (auto pSection = CINI::FAData->GetSection(ExtraWindow::GetTranslatedSectionName("ScriptsRA2")))
            {
                for (const auto& [key, value] : pSection->GetEntities())
                {
                    auto atoms = FString::SplitString(value, 1);
                    auto scriptParams = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ScriptParams"), atoms[1]));
                    if (scriptParams.size() >= 2)
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", scriptParams[1]), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            LocalVariableScripts[atoi(key)] = scriptParams.size() == 4 ? ScriptParamPos::low : ScriptParamPos::normal;
                        }
                    }
                    if (scriptParams.size() >= 4)
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", scriptParams[3]), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            LocalVariableScripts[atoi(key)] = ScriptParamPos::high;
                        }
                    }
                }
            }
        }
        if (LocalVariableEvents.empty())
        {
            LocalVariableParamAffectedEvents.clear();
            if (auto pSection = CINI::FAData->GetSection(ExtraWindow::GetTranslatedSectionName("EventsRA2")))
            {
                for (const auto& [key, value] : pSection->GetEntities())
                {
                    auto eventInfos = FString::SplitString(value, 8);
                    FString paramType[2];
                    paramType[0] = eventInfos[1];
                    paramType[1] = eventInfos[2];
                    std::vector<FString> pParamTypes[2];
                    pParamTypes[0] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[0], "MISSING,0"), 1);
                    pParamTypes[1] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[1], "MISSING,0"), 1);
                    FString code = "0";
                    if (pParamTypes[0].size() == 3) code = pParamTypes[0][2];

                    if (CINI::FAData->KeyExists("NewParamTypes", pParamTypes[0][1]))
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", pParamTypes[0][1]), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            LocalVariableEvents[atoi(key)] = code == "2" ? 1 : 0;
                        }
                    }
                    if (CINI::FAData->KeyExists("NewParamTypes", pParamTypes[1][1]))
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", pParamTypes[1][1]), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            LocalVariableEvents[atoi(key)] = code == "2" ? 2 : 1;
                        }
                    }
                }
            }
            
            auto& params = CNewTrigger::EventParamAffectedParams;
            for (const auto& param : params)
            {
                for (const auto& [value, paramType] : param.ParamMap)
                {
                    FString type = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType, "MISSING,0"), 1)[1];
                    if (CINI::FAData->KeyExists("NewParamTypes", type))
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", type), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            FString eventKey;
                            eventKey.Format("%d", param.Index);
                            auto eventInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("EventsRA2"), eventKey), 8);
                            FString paramType[2];
                            paramType[0] = eventInfos[1];
                            paramType[1] = eventInfos[2];
                            std::vector<FString> pParamTypes[2];
                            pParamTypes[0] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[0], "MISSING,0"), 1);
                            pParamTypes[1] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[1], "MISSING,0"), 1);
                            FString code = "0";
                            if (pParamTypes[0].size() == 3) code = pParamTypes[0][2];

                            LocalVariableEvents[param.Index] = param.AffectedParam + 10 + (code == "2" ? 1 : 0);
                            LocalVariableParamAffectedEvents[param.Index][param.SourceParam + (code == "2" ? 1 : 0)] =  value;
                            break;
                        }
                    }         
                }
            }
        }
        if (LocalVariableActions.empty())
        {
            LocalVariableParamAffectedActions.clear();
            if (auto pSection = CINI::FAData->GetSection(ExtraWindow::GetTranslatedSectionName("ActionsRA2")))
            {
                for (const auto& [key, value] : pSection->GetEntities())
                {
                    auto actionInfos = FString::SplitString(value, 13);
                    FString paramType[7];
                    for (int i = 0; i < 7; i++)
                        paramType[i] = actionInfos[i + 1];

                    std::vector<FString> pParamTypes[7];
                    for (int i = 0; i < 7; i++)
                        pParamTypes[i] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[i], "MISSING,0"), 1);

                    for (int i = 0; i < 7; i++)
                    {
                        if (CINI::FAData->KeyExists("NewParamTypes", pParamTypes[i][1]))
                        {
                            auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", pParamTypes[i][1]), 4);
                            auto& sectionName = newParamTypes[0];
                            auto& loadFrom = newParamTypes[1];

                            if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                            {
                                LocalVariableActions[atoi(key)] = i;
                                break;
                            }
                        }
                    }
                }
            }

            auto& params = CNewTrigger::ActionParamAffectedParams;
            for (const auto& param : params)
            {
                for (const auto& [value, paramType] : param.ParamMap)
                {
                    FString type = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType, "MISSING,0"), 1)[1];
                    if (CINI::FAData->KeyExists("NewParamTypes", type))
                    {
                        auto newParamTypes = FString::SplitString(CINI::FAData->GetString("NewParamTypes", type), 4);
                        auto& sectionName = newParamTypes[0];
                        auto& loadFrom = newParamTypes[1];

                        if (sectionName == "VariableNames" && (loadFrom == "3" || loadFrom == "map"))
                        {
                            FString actionKey;
                            actionKey.Format("%d", param.Index);
                            auto actionInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ActionsRA2"), actionKey), 13);
                            FString paramType[7];
                            for (int i = 0; i < 7; i++)
                                paramType[i] = actionInfos[i + 1];

                            int paramIdx[7];
                            for (int i = 0; i < 7; i++)
                                paramIdx[i] = atoi(paramType[i]);

                            std::vector<int> affectedParamIndex2RealIndex;
                            for (int i = 0; i < 7; i++)
                            {
                                if (paramIdx[i] > 0)
                                {
                                    affectedParamIndex2RealIndex.push_back(i);
                                }
                            }
                            if (affectedParamIndex2RealIndex.size() > param.AffectedParam && affectedParamIndex2RealIndex.size() > param.SourceParam)
                            {
                                LocalVariableActions[param.Index] = affectedParamIndex2RealIndex[param.AffectedParam] + 10;
                                LocalVariableParamAffectedEvents[param.Index][affectedParamIndex2RealIndex[param.SourceParam]] = value;
                            }
                            break;
                        }
                    }
                }
            }
        }
        for (const auto& item : objects.Sorted(K::Script))
        {
            const auto& script = static_cast<const Logic::Script&>(*item);
            int row = -1;
            for (const auto& line : script.Lines)
            {
                ++row;
                auto pos = LocalVariableScripts.find(line.Action);
                if (pos == LocalVariableScripts.end()) continue;
                const int target = pos->second == ScriptParamPos::low ? LOWORD(line.Number) :
                    pos->second == ScriptParamPos::high ? HIWORD(line.Number) : line.Number;
                if (atoi(SearchID) != target) continue;
                FString description;
                description.Format("%s%s %s[%d]", GetPrefix(3), script.DisplayName,
                    Translations::TranslateOrDefault("SearchReferenceScriptLine", "Line"), line.Slot + 1);
                append(description, 5000 + row);
            }
        }

        for (const auto& [id, trigger] : CMapDataExt::Triggers())
        {
            int i = 0;
            for (const auto& eve : trigger->Events)
            {
                if (LocalVariableEvents.find(atoi(eve.EventNum)) != LocalVariableEvents.end())
                {
                    int pos = LocalVariableEvents[atoi(eve.EventNum)];
                    if (pos > 10)
                    {
                        const auto& sourceParams = LocalVariableParamAffectedEvents[atoi(eve.EventNum)];
                        for (const auto& [s, v] : sourceParams)
                        {
                            if (eve.Params[s] == v)
                            {
                                pos -= 10;
                                break;
                            }
                        }
                    }
                    if (pos < 0 || pos >= 3)
                    {
                        i++;
                        continue;
                    }
                    int value = atoi(eve.Params[pos]);
                    if (atoi(SearchID) == value)
                    {
                        FString text;
                        text.Format("%s%s %s[%d]", GetPrefix(1), ExtraWindow::GetTriggerDisplayName(id), Translations::TranslateOrDefault("Event", "Event"), i);

                        SendMessage(
                            hListbox,
                            LB_SETITEMDATA,
                            SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                            1000 + i
                        );
                    }
                }
                i++;
            }
            i = 0;
            for (const auto& act : trigger->Actions)
            {
                if (LocalVariableActions.find(atoi(act.ActionNum)) != LocalVariableActions.end())
                {
                    int pos = LocalVariableActions[atoi(act.ActionNum)];
                    if (pos > 10)
                    {
                        const auto& sourceParams = LocalVariableParamAffectedEvents[atoi(act.ActionNum)];
                        for (const auto& [s, v] : sourceParams)
                        {
                            if (act.Params[s] == v)
                            {
                                pos -= 10;
                                break;
                            }
                        }
                    }
                    if (pos < 0 || pos >= 7)
                    {
                        i++;
                        continue;
                    }
                    int value = atoi(act.Params[pos]);
                    if (atoi(SearchID) == value)
                    {
                        FString text;
                        text.Format("%s%s %s[%d]", GetPrefix(1), ExtraWindow::GetTriggerDisplayName(id), Translations::TranslateOrDefault("Action", "Action"), i);

                        SendMessage(
                            hListbox,
                            LB_SETITEMDATA,
                            SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                            2000 + i
                        );
                    }
                }
                i++;
            }
        }
    }   
    else
    {
        SendMessage(hObjectText, WM_SETTEXT, 0, (LPARAM)ExtraWindow::GetTeamDisplayName(SearchID));
        FSet teams;
        for (const auto kind : { K::TaskForce, K::Script })
            for (const auto& ref : objects.References(kind, SearchID))
                if (ref.From.Type == K::Team)
                    if (auto team = objects.Resolve(ref.From)) teams.insert(team->ID);
        for (const auto& id : teams) append(GetPrefix(0) + ExtraWindow::GetTeamDisplayName(id), 3);
    }

    if (IsTrigger)
    {
        if (auto trigger = objects.Get<Trigger>(SearchID))
        {
            FSet Triggers, Tags, Teamtypes;
            for (const auto& link : objects.Targets(trigger->Id))
            {
                if (link.Where != Field::Action && link.Where != Field::Event) continue;
                const auto& id = link.ID;
                auto refers = [&](K type) {
                    return (link.Type == type || link.Type == K::UnknownParameter) && objects.Find(type, id);
                };
                if (refers(K::Tag)) Tags.insert(id);
                if (refers(K::Team)) Teamtypes.insert(id);
                if (refers(K::Trigger)) Triggers.insert(id);
            }
            if (!trigger->AttachedTrigger.IsEmpty() && CMapDataExt::Triggers().contains(trigger->AttachedTrigger))
            {
                auto text = GetPrefix(10) + ExtraWindow::GetTriggerDisplayName(trigger->AttachedTrigger);
                SendMessage(
                    hListbox,
                    LB_SETITEMDATA,
                    SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                    1000
                );
            }

            for (auto& id : Triggers)
            {
				auto text = GetPrefix(7) + ExtraWindow::GetTriggerDisplayName(id);
                SendMessage(
                    hListbox,
                    LB_SETITEMDATA,
                    SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                    1000
                );
            }
            for (auto& id : Tags)
            {
                auto text = GetPrefix(5) + ExtraWindow::GetTagDisplayName(id);
                SendMessage(
                    hListbox,
                    LB_SETITEMDATA,
                    SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                    4
                );
                // 4 means tags
            }
            for (auto& id : Teamtypes)
            {
                auto text = GetPrefix(6) + ExtraWindow::GetTeamDisplayName(id);
                SendMessage(
                    hListbox,
                    LB_SETITEMDATA,
                    SendMessage(hListbox, LB_INSERTSTRING, idx++, text),
                    5
                );
                // 5 means teams
            }
        }
    }

    return;
}

FString CSearhReference::GetPrefix(int type)
{
    switch (type)
    {
    case 0:
        return FString(Translations::TranslateOrDefault("SearhReference.Team", "Team"))+ ": ";
    case 1:
        return FString(Translations::TranslateOrDefault("SearhReference.Trigger", "Trigger"))+ ": ";
    case 3:
        return FString(Translations::TranslateOrDefault("SearhReference.Script", "Script"))+ ": ";
    case 4:
        return FString(Translations::TranslateOrDefault("SearhReference.AITrigger", "AI Trigger"))+ ": ";
    case 5:
        return FString(Translations::TranslateOrDefault("SearhReference.TriggerParam.Tag", "Param - Tag"))+ ": ";
    case 6:
        return FString(Translations::TranslateOrDefault("SearhReference.TriggerParam.Team", "Param - Team"))+ ": ";
    case 7:
        return FString(Translations::TranslateOrDefault("SearhReference.TriggerParam.Trigger", "Param - Trigger"))+ ": ";
    case 8:
        return FString(Translations::TranslateOrDefault("SearhReference.TagObject", "Object"))+ ": ";
    case 9:
        return FString(Translations::TranslateOrDefault("SearhReference.TagTag", "Tag"))+ ": ";
    case 10:
        return FString(Translations::TranslateOrDefault("SearhReference.AttachedTrigger", "Attached Trigger"))+ ": ";
    default:
        break;
    }
    return {};
}
