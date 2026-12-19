#include "WaypointSort.h"
#include "../../../Helpers/ReferenceIndex.h"
#include "../../../Miscs/Hooks.INI.h"

#include "../../../FA2sp.h"
#include "../../../Helpers/STDHelpers.h"

#include <CFinalSunDlg.h>

#include "TaskForceSort.h"
#include "ScriptSort.h"
#include <CLoading.h>
#include "../../../ExtraWindow/CObjectSearch/CObjectSearch.h"
#include "../../../Helpers/Translations.h"
#include "../../CMapData/Body.h"
#include "../../../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "../../../ExtraWindow/CNewTaskforce/CNewTaskforce.h"
#include "../../../ExtraWindow/CNewScript/CNewScript.h"
#include "../../../Miscs/DialogStyle.h"

WaypointSort WaypointSort::Instance;

void WaypointSort::LoadAllTriggers()
{
    ExtConfigs::InitializeMap = false;
    this->Clear();

    auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints");
    if (!pSection)
    {
        ExtConfigs::InitializeMap = true;
        return;
    }

    const MapReferences::Waypoints references;
    HWND hWnd = this->GetHwnd();

    SendMessage(hWnd, WM_SETREDRAW, FALSE, 0);

    for (auto& pair : pSection->GetEntities())
    {
        auto second = atoi(pair.second);
        if (second < 0)
            continue;

        int x = second % 1000;
        int y = second / 1000;
        auto name2 = atoi(pair.first);

        FString pSrc;
        pSrc.Format("%03d (%d, %d)", name2, x, y);

        HTREEITEM hItem = TreeViewHelper::InsertTreeItem(hWnd, pSrc, pair.first, TVI_ROOT);

        this->IndexAdd(TVI_ROOT, pSrc, hItem);
        references.VisitLabels(pair.first, [&](const FString& text, const FString& id) {
            TreeViewHelper::InsertTreeItem(hWnd, text, id, hItem);
        });
    }

    SendMessage(hWnd, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hWnd, NULL, TRUE);

    ExtConfigs::InitializeMap = true;
}

void WaypointSort::Clear()
{
    TreeViewHelper::ClearTreeView(this->GetHwnd());
    this->IndexClear();
}

BOOL WaypointSort::OnNotify(LPNMTREEVIEW lpNmTreeView)
{
    switch (lpNmTreeView->hdr.code)
    {
    case TVN_SELCHANGED:
        if (auto data = TreeViewHelper::GetTreeItemData(this->GetHwnd(), lpNmTreeView->itemNew.hItem))
        {
            if (data->isParent) break;
            auto& pID = data->param;
            bool Success = false;
            if (strlen(pID) && ExtConfigs::InitializeMap)
            {
                if (auto pCord = CINIExt::CurrentDocument->TryGetString("Waypoints", pID))
                {
                    auto second = atoi(*pCord);
                    if (second > 0)
                    {
                        CObjectSearch::MoveToMapCoord(second / 1000, second % 1000);
                    }
                }
                if (IsWindowVisible(CNewTrigger::GetFirstValidInstance().GetHandle()))
                {
                    FString pStr = CINIExt::CurrentDocument->GetString("Triggers", pID);
                    auto results = FString::SplitString(pStr);
                    if (results.size() > 3)
                    {
                        pStr = results[2];
                        FString tmp = pStr;
                        pStr.Format("%s (%s)", pID, tmp);
                        auto idx = SendMessage(CNewTrigger::GetFirstValidInstance().hSelectedTrigger, CB_FINDSTRINGEXACT, 0, (LPARAM)pStr);
                        if (idx != CB_ERR)
                        {
                            SendMessage(CNewTrigger::GetFirstValidInstance().hSelectedTrigger, CB_SETCURSEL, idx, NULL);
                            CNewTrigger::GetFirstValidInstance().OnSelchangeTrigger();
                            Success = true;
                        }
                    }
                }
                if (IsWindowVisible(CNewScript::GetHandle()))
                {
                    FString pStr = CINIExt::CurrentDocument->GetString(pID, "Name");
                    FString space1 = " (";
                    FString space2 = ")";

                    int idx = SendMessage(CNewScript::hSelectedScript, CB_FINDSTRINGEXACT, 0, (LPARAM)(pID + space1 + pStr + space2));
                    if (idx != CB_ERR)
                    {
                        SendMessage(CNewScript::hSelectedScript, CB_SETCURSEL, idx, NULL);
                        CNewScript::OnSelchangeScript();
                        Success = true;
                    }
                }
                if (IsWindowVisible(CNewTeamTypes::GetHandle()))
                {
                    FString pStr = CINIExt::CurrentDocument->GetString(pID, "Name");
                    FString space1 = " (";
                    FString space2 = ")";

                    int idx = SendMessage(CNewTeamTypes::hSelectedTeam, CB_FINDSTRINGEXACT, 0, (LPARAM)(pID + space1 + pStr + space2));
                    if (idx != CB_ERR)
                    {
                        SendMessage(CNewTeamTypes::hSelectedTeam, CB_SETCURSEL, idx, NULL);
                        CNewTeamTypes::OnSelchangeTeamtypes();
                        Success = true;
                    }

                }

            }
            return Success;
        }
        break;
    default:
        break;
    }

    return FALSE;
}

BOOL WaypointSort::OnMessage(PMSG pMsg)
{
    switch (pMsg->message)
    {
    case WM_RBUTTONDOWN:
        this->ShowMenu(pMsg->pt);
        return TRUE;
    default:
        break;
    }

    return FALSE;
}

void WaypointSort::Create(HWND hParent)
{
    RECT rect;
    ::GetClientRect(hParent, &rect);

    this->m_hWnd = CreateWindowEx(NULL, "SysTreeView32", nullptr,
        WS_CHILD | WS_BORDER | WS_VISIBLE | WS_HSCROLL | WS_VSCROLL |
        TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS,
        rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, hParent,
        NULL, static_cast<HINSTANCE>(FA2sp::hInstance), nullptr);

    if (ExtConfigs::EnableDarkMode && this->m_hWnd)
    {
        ::SendMessage(this->m_hWnd, TVM_SETBKCOLOR, 0, RGB(32, 32, 32));
        ::SendMessage(this->m_hWnd, TVM_SETTEXTCOLOR, 0, RGB(220, 220, 220));
    }
}

void WaypointSort::OnSize() const
{
    RECT rect;
    ::GetClientRect(::GetParent(this->GetHwnd()), &rect);
    int tabPageheight = CTileSetBrowserFrameExt::GetTabPageHeight();
    ::MoveWindow(this->GetHwnd(), 2, tabPageheight, rect.right - rect.left - 6, rect.bottom - rect.top - 6 - tabPageheight, FALSE);
}

void WaypointSort::ShowWindow(bool bShow) const
{
    ::ShowWindow(this->GetHwnd(), bShow ? SW_SHOW : SW_HIDE);
}

void WaypointSort::ShowWindow() const
{
    this->ShowWindow(true);
}

void WaypointSort::HideWindow() const
{
    this->ShowWindow(false);
}

void WaypointSort::ShowMenu(POINT pt) const
{
    HMENU hPopupMenu = ::CreatePopupMenu();
    ::AppendMenu(hPopupMenu, MF_STRING, (UINT_PTR)MenuItem::Refresh, Translations::TranslateOrDefault("Refresh", "Refresh"));
    ::TrackPopupMenu(hPopupMenu, TPM_VERTICAL | TPM_HORIZONTAL, pt.x, pt.y, NULL, this->GetHwnd(), nullptr);
}

bool WaypointSort::IsValid() const
{
    return this->GetHwnd() != NULL;
}

bool WaypointSort::IsVisible() const
{
    return this->IsValid() && ::IsWindowVisible(this->m_hWnd);
}

const FString& WaypointSort::GetCurrentPrefix() const
{
    return this->m_strPrefix;
}

HWND WaypointSort::GetHwnd() const
{
    return this->m_hWnd;
}

WaypointSort::operator HWND() const
{
    return this->GetHwnd();
}

std::string WaypointSort::MakeLabelKey(HTREEITEM hParent, LPCSTR pszLabel)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%p:", hParent);
    return std::string(buf) + pszLabel;
}

void WaypointSort::IndexAdd(HTREEITEM hParent, LPCSTR pszLabel, HTREEITEM hItem) const
{
    if (hParent && pszLabel && pszLabel[0])
        m_labelIndex[MakeLabelKey(hParent, pszLabel)] = hItem;
}

void WaypointSort::IndexRemove(HTREEITEM hParent, LPCSTR pszLabel) const
{
    if (hParent && pszLabel && pszLabel[0])
        m_labelIndex.erase(MakeLabelKey(hParent, pszLabel));
}

void WaypointSort::IndexClear() const
{
    m_labelIndex.clear();
}

HTREEITEM WaypointSort::FindLabel(HTREEITEM hItemParent, LPCSTR pszLabel) const
{
    auto it = m_labelIndex.find(MakeLabelKey(hItemParent, pszLabel));
    if (it != m_labelIndex.end())
        return it->second;
    return NULL;
}

std::vector<FString> WaypointSort::GetGroup(FString triggerId, FString& name) const
{
    FString pSrc = CINIExt::CurrentDocument->GetString(triggerId, "Name", "");

    auto ret = std::vector<FString>{};
    int nStart = pSrc.Find('[');
    int nEnd = pSrc.Find(']');
    if (nStart < nEnd && nStart == 0)
    {
        name = pSrc.Mid(nEnd + 1);
        pSrc = pSrc.Mid(nStart + 1, nEnd - nStart - 1);
        ret = FString::SplitString(pSrc, ".");
        return ret;
    }
    else
        name = pSrc;
    
    ret.clear();
    return ret;
}

void WaypointSort::AddTrigger(FString triggerId, int x, int y) const
{
    if (this->IsVisible())
    {
        auto name2 = atoi(triggerId);
        FString pSrc;
        pSrc.Format("%03d (%d, %d)", name2, x, y);
        

        auto hParent = TVI_ROOT;
        auto hWpItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pSrc, triggerId, hParent);
        this->IndexAdd(hParent, pSrc, hWpItem);

        if (hWpItem)
            MapReferences::Waypoints{}.VisitLabels(triggerId, [&](const FString& text, const FString& id) {
                TreeViewHelper::InsertTreeItem(this->GetHwnd(), text, id, hWpItem);
            });
    }
}
