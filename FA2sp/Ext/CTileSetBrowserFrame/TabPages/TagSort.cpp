#include "TagSort.h"
#include "../../../Miscs/Hooks.INI.h"

#include "../../../FA2sp.h"
#include "../../../Helpers/STDHelpers.h"

#include <CFinalSunDlg.h>
#include "TeamSort.h"
#include "WaypointSort.h"
#include "../../CMapData/Body.h"
#include "../../../Helpers/Translations.h"
#include "../../../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "../../../ExtraWindow/CNewTag/CNewTag.h"
#include "../../../Miscs/StringtableLoader.h"
#include "../../../Miscs/DialogStyle.h"

TagSort TagSort::Instance;
FHashSet TagSort::attachedTriggers;
FHashMap<FString> TagSort::TagTriggers;
FHashMap<FString> TagSort::TriggerTags;
FHashMap<std::vector<FString>> TagSort::TriggerTagsParent;
bool TagSort::CreateFromTagSort = false;

enum FindType { Aircraft = 0, Infantry, Structure, Unit };
void TagSort::LoadAllTriggers()
{
    ExtConfigs::InitializeMap = false;
    this->Clear();
    TriggerTags.clear();
    TriggerTagsParent.clear();
    TagTriggers.clear();
    auto& store = Logic::Current();
    for (const auto& [id, trigger] : store.Triggers())
    {
        const auto& target = trigger->AttachedTrigger;
        if (target.empty() || target == "<none>") continue;
        TriggerTagsParent[target].push_back(id);
        if (store.Triggers().contains(target)) TriggerTags[id] = target;
    }
    SendMessage(this->GetHwnd(), WM_SETREDRAW, FALSE, 0);
    for (const auto& item : store.Sorted(Logic::Kind::Tag))
    {
        const auto& tag = static_cast<const Logic::Tag&>(*item);
        if (store.Triggers().contains(tag.TriggerID)) TagTriggers[tag.ID] = tag.TriggerID;
        this->AddTrigger(tag.ID);
    }
    SendMessage(this->GetHwnd(), WM_SETREDRAW, TRUE, 0);
    InvalidateRect(this->GetHwnd(), NULL, TRUE);
    ExtConfigs::InitializeMap = true;
}

void TagSort::Clear()
{
    TreeViewHelper::ClearTreeView(this->GetHwnd());
    this->IndexClear();
}

BOOL TagSort::OnNotify(LPNMTREEVIEW lpNmTreeView)
{
    switch (lpNmTreeView->hdr.code)
    {
    case TVN_SELCHANGED:
        if (auto data = TreeViewHelper::GetTreeItemData(this->GetHwnd(), lpNmTreeView->itemNew.hItem))
        {
            if (data->isParent) break;
            if (const auto it = m_objects.find(lpNmTreeView->itemNew.hItem);
                it != m_objects.end() && ExtConfigs::InitializeMap)
            {
                const auto& [kind, handle] = it->second;
                if (const auto* obj = MapObjects::Objects(kind).Resolve(handle))
                {
                    const int x = obj->X, y = obj->Y;
                    if (!CMapData::Instance->IsCoordInMap(x, y)) return FALSE;
                    auto& mark = CMapDataExt::CellDataExt_FindCell;
                    mark.X = x;
                    mark.Y = y;
                    mark.drawCell = true;
                    CIsoViewExt::MoveToMapCoord(x, y);
                    mark.drawCell = false;
                }
                return TRUE;
            }
            auto& pID = data->param;
            bool finished = false;
            if (strlen(pID) && ExtConfigs::InitializeMap)
            {
				if (IsWindowVisible(CNewTag::GetHandle()))
				{
					auto text = ExtraWindow::GetTagDisplayName(pID);
					auto idx = CNewTag::vcbSelectedTag.FindStringExact(text);
					if (idx != CB_ERR)
					{
                        CNewTag::vcbSelectedTag.SetCurSel(idx);
                        CNewTag::OnSelchangeTag();
                        finished = true;
                    }
				}
				if (IsWindowVisible(CNewTrigger::GetFirstValidInstance().GetHandle()))
                {
                    if (auto linked = Logic::Get<Trigger>(pID))
                    {
                        const auto& pStr = linked->DisplayName;
                        auto idx = SendMessage(CNewTrigger::GetFirstValidInstance().hSelectedTrigger, CB_FINDSTRINGEXACT, 0, (LPARAM)pStr);
                        if (idx != CB_ERR)
                        {
                            SendMessage(CNewTrigger::GetFirstValidInstance().hSelectedTrigger, CB_SETCURSEL, idx, NULL);
                            CNewTrigger::GetFirstValidInstance().OnSelchangeTrigger();
                            finished = true;
                        }
                    }
                }
                if (IsWindowVisible(CNewTeamTypes::GetHandle()))
                {
                    int idx = SendMessage(CNewTeamTypes::hSelectedTeam, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTeamDisplayName(pID));
                    if (idx != CB_ERR)
                    {
                        SendMessage(CNewTeamTypes::hSelectedTeam, CB_SETCURSEL, idx, NULL);
                        CNewTeamTypes::OnSelchangeTeamtypes();
                        finished = true;
                    }

                }

            }
            if (finished)
                return TRUE;
            else
                return FALSE;
        }
        break;
    default:
        break;
    }

    return FALSE;
}

BOOL TagSort::OnMessage(PMSG pMsg)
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

void TagSort::Create(HWND hParent)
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

void TagSort::OnSize() const
{
    RECT rect;
    ::GetClientRect(::GetParent(this->GetHwnd()), &rect);
    int tabPageheight = CTileSetBrowserFrameExt::GetTabPageHeight();
    ::MoveWindow(this->GetHwnd(), 2, tabPageheight, rect.right - rect.left - 6, rect.bottom - rect.top - 6 - tabPageheight, FALSE);
}

void TagSort::ShowWindow(bool bShow) const
{
    ::ShowWindow(this->GetHwnd(), bShow ? SW_SHOW : SW_HIDE);
}

void TagSort::ShowWindow() const
{
    this->ShowWindow(true);
}

void TagSort::HideWindow() const
{
    this->ShowWindow(false);
}

void TagSort::ShowMenu(POINT pt) const
{
    HMENU hPopupMenu = ::CreatePopupMenu();
    ::AppendMenu(hPopupMenu, MF_STRING, (UINT_PTR)MenuItem::AddTrigger,
        Translations::TranslateOrDefault("TagSortNewTag", "New Tag from this group"));
    ::AppendMenu(hPopupMenu, MF_STRING, (UINT_PTR)MenuItem::Refresh, Translations::TranslateOrDefault("Refresh", "Refresh"));
    ::TrackPopupMenu(hPopupMenu, TPM_VERTICAL | TPM_HORIZONTAL, pt.x, pt.y, NULL, this->GetHwnd(), nullptr);
}

bool TagSort::IsValid() const
{
    return this->GetHwnd() != NULL;
}

bool TagSort::IsVisible() const
{
    return this->IsValid() && ::IsWindowVisible(this->m_hWnd);
}

void TagSort::Menu_AddTrigger()
{
    HTREEITEM hItem = TreeView_GetSelection(this->GetHwnd());
    FString prefix = "";
    TreeViewHelper::TreeItemData* data = nullptr;
    if (hItem != NULL)
    {
        const char* pID = nullptr;
        while (true)
        {
            TVITEM tvi;
            tvi.hItem = hItem;
            TreeView_GetItem(this->GetHwnd(), &tvi);
            if (data = TreeViewHelper::GetTreeItemData(this->GetHwnd(), tvi.hItem))
            {
                pID = data->param.c_str();
                break;
            }
            hItem = TreeView_GetChild(this->GetHwnd(), hItem);
            if (hItem == NULL)
            {
                this->m_strPrefix = prefix;
                return;
            }
        }

        FString buffer;
        prefix += "[";
        if (data->isParent)
        {
            if (strlen(pID) > 0)
            {
                prefix += pID;
                prefix += "]";
            }
            else
            {
                prefix = "";
            }
        }
        else
        {
            for (auto& group : this->GetGroup(pID, buffer))
                prefix += group + ".";
            if (prefix[prefix.length() - 1] == '.')
            {
                prefix[prefix.length() - 1] = ']';
                if (prefix.length() == 2)
                    prefix = "";
            }
            else
                prefix = "";
        }
    }
    this->m_strPrefix = prefix;
}

const FString& TagSort::GetCurrentPrefix() const
{
    return this->m_strPrefix;
}

HWND TagSort::GetHwnd() const
{
    return this->m_hWnd;
}

TagSort::operator HWND() const
{
    return this->GetHwnd();
}

std::string TagSort::MakeLabelKey(HTREEITEM hParent, LPCSTR pszLabel)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%p:", hParent);
    return std::string(buf) + pszLabel;
}

void TagSort::IndexAdd(HTREEITEM hParent, LPCSTR pszLabel, HTREEITEM hItem) const
{
    if (hParent && pszLabel && pszLabel[0])
    {    
        m_labelIndex[MakeLabelKey(hParent, pszLabel)] = hItem;
	}
}

void TagSort::IndexRemove(HTREEITEM hParent, LPCSTR pszLabel) const
{
    if (hParent && pszLabel && pszLabel[0])
        m_labelIndex.erase(MakeLabelKey(hParent, pszLabel));
}

void TagSort::IndexClear() const
{
    m_labelIndex.clear();
    m_objects.clear();
}

HTREEITEM TagSort::FindLabel(HTREEITEM hItemParent, LPCSTR pszLabel) const
{
    auto key = MakeLabelKey(hItemParent, pszLabel);
    auto it = m_labelIndex.find(key);
    if (it != m_labelIndex.end())
        return it->second;

	return NULL;
}

std::vector<FString> TagSort::GetGroup(FString triggerId, FString& name) const
{
    const auto object = Logic::Current().Find(Logic::Kind::Tag, triggerId);
    FString pSrc = object ? object->Name : FString{};
    std::vector<FString> ret;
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

void TagSort::AddAttachedTrigger(HTREEITEM hParent, FString triggerID, FString parentName) const
{

    if (attachedTriggers.find(TriggerTags[triggerID]) != attachedTriggers.end())
    {
        if (HTREEITEM hNode = this->FindLabel(hParent, parentName))
        {
            FString pTrigger2 = Translations::TranslateOrDefault("Sort.DetectedLoopedTrigger", "Detected Looped Trigger!");
            hParent = hNode;
            auto hItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pTrigger2, pTrigger2, hParent);
            this->IndexAdd(hParent, pTrigger2, hItem);
            return;
        }  
    }
    
    if (TriggerTags[triggerID] != "")
        if (HTREEITEM hNode = this->FindLabel(hParent, parentName))
        {
            FString pTrigger2 = ExtraWindow::GetTriggerName(TriggerTags[triggerID]);
            pTrigger2 = FString(Translations::TranslateOrDefault("Sort.AttachedTrigger", "Attached Trigger:")) + " " + pTrigger2;
            hParent = hNode;
            pTrigger2 += " (" + TriggerTags[triggerID] + ")";
            auto hItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pTrigger2, TriggerTags[triggerID], hParent);
            this->IndexAdd(hParent, pTrigger2, hItem);
            attachedTriggers.insert(TriggerTags[triggerID]);
            AddAttachedTrigger(hParent, TriggerTags[triggerID], pTrigger2);
        }


}

void TagSort::AddAttachedTriggerReverse(HTREEITEM hParent, FString triggerID, FString parentName) const
{
    auto hParent2 = hParent;
    if (TriggerTagsParent[triggerID].size() > 0)
        for (auto& parentTrigger : TriggerTagsParent[triggerID])
        {
            if (HTREEITEM hNode = this->FindLabel(hParent2, parentName))
            {
                if (attachedTriggers.find(parentTrigger) != attachedTriggers.end())
                {
                    if (HTREEITEM hNode = this->FindLabel(hParent, parentName))
                    {
                        FString pTrigger2 = Translations::TranslateOrDefault("Sort.DetectedLoopedTrigger", "Detected Looped Trigger!");
                        hParent = hNode;
                        auto hItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pTrigger2, pTrigger2, hParent);
                        this->IndexAdd(hParent, pTrigger2, hItem);
                        return;
                    }
                }

                FString pTrigger2 = ExtraWindow::GetTriggerName(parentTrigger);

                pTrigger2 = FString(Translations::TranslateOrDefault("Sort.TriggerAttachedTo", "Trigger Attached To:")) + " " + pTrigger2;
                hParent = hNode;
                pTrigger2 += " (" + parentTrigger + ")";
                auto hItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pTrigger2, parentTrigger, hParent);
                this->IndexAdd(hParent, pTrigger2, hItem);
                attachedTriggers.insert(parentTrigger);
                AddAttachedTriggerReverse(hParent, parentTrigger, pTrigger2);
            }
        }
                

}

void TagSort::AddTrigger(std::vector<FString> group, FString name, FString id) const
{
    HTREEITEM hParent = TVI_ROOT;
    bool first = true;
    auto tagged = [&](MapObjects::Kind kind) -> const auto& { return MapObjects::Objects(kind).Tagged(id); };
    auto& store = Logic::Current();
    std::vector<FString> teams;
    for (const auto& link : store.References(Logic::Kind::Tag, id))
        if (link.Where == Logic::Field::TeamTag)
            if (auto team = store.Resolve(link.From)) teams.push_back(team->ID);
    const bool attached = !teams.empty() || !tagged(MapObjects::Kind::Aircraft).empty() ||
        !tagged(MapObjects::Kind::Unit).empty() || !tagged(MapObjects::Kind::Infantry).empty() ||
        !tagged(MapObjects::Kind::Building).empty() || !tagged(MapObjects::Kind::CellTag).empty();

    std::vector<FString> currentNodes;
    for (auto& node : group)
    {
        currentNodes.push_back(node);
        if (HTREEITEM hNode = this->FindLabel(hParent, node))
        {
            hParent = hNode;
            continue;
        }
        else
        {
            FString nodeCombo = FString::Join(currentNodes, ".");
            auto hOldParent = hParent;
            hParent = TreeViewHelper::InsertTreeItem(this->GetHwnd(), node, nodeCombo, hOldParent, true);
            this->IndexAdd(hOldParent, node, hParent);
        }
    }

    if (HTREEITEM hNode = this->FindLabel(hParent, name))
    {
        TVITEM item;
        item.hItem = hNode;
        if (TreeView_GetItem(this->GetHwnd(), &item))
        {
            auto* pOldData = TreeViewHelper::GetTreeItemData(this->GetHwnd(), item.hItem);
            if (pOldData)
                this->IndexRemove(hParent, pOldData->label);
            FString text = item.pszText;
            text += " (" + id + ")";
            if (attached)
            {
                text += " ";
                text += Translations::TranslateOrDefault("Sort.HasAttachedObject", "**Has Attached Object**");
            }
            TreeViewHelper::UpdateTreeItem(this->GetHwnd(), item.hItem, text, id);
            this->IndexAdd(hParent, text, item.hItem);
        }
    }
    else
    {
        FString text = name;
        text += " (" + id + ")";
        if (attached)
        {
            text += " ";
            text += Translations::TranslateOrDefault("Sort.HasAttachedObject", "**Has Attached Object**");
        }
        auto hTagItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), text, id, hParent);
        this->IndexAdd(hParent, text, hTagItem);

        if (auto tag = Logic::Get<Logic::Tag>(id))
        {
            const auto& triggerID = tag->TriggerID;
            auto trigger = Logic::Get<Trigger>(triggerID);
            if (!trigger) return;
            FString pSrc = trigger->Name;
            pSrc = FString(Translations::TranslateOrDefault("Sort.Trigger", "Trigger:")) + " " + pSrc;

            if (HTREEITEM hNode = this->FindLabel(hParent, text))
            {
                hParent = hNode;
                attachedTriggers.clear();
                if (TagTriggers[id] != "")
                {
                    pSrc += " (" + TagTriggers[id] + ")";
                    auto hTriggerItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), pSrc, TagTriggers[id], hParent);
                    this->IndexAdd(hParent, pSrc, hTriggerItem);
                    attachedTriggers.insert(triggerID);
                    AddAttachedTrigger(hParent, triggerID, pSrc);
                }

                hParent = hNode;
                attachedTriggers.clear();

                attachedTriggers.insert(triggerID);
                AddAttachedTriggerReverse(hParent, triggerID, pSrc);

                const auto addGroup = [&](MapObjects::Kind kind, const auto& handles, const char* key, const char* fallback) {
                    HTREEITEM group = nullptr;
                    for (auto handle : handles)
                    {
                        const auto* obj = MapObjects::Objects(kind).Resolve(handle);
                        if (!obj) continue;
                        if (!group)
                        {
                            const auto label = Translations::TranslateOrDefault(key, fallback);
                            group = TreeViewHelper::InsertTreeItem(this->GetHwnd(), label, label, hNode);
                            this->IndexAdd(hNode, label, group);
                        }
                        FString label;
                        if (kind == MapObjects::Kind::CellTag)
                            label.Format(Translations::TranslateOrDefault("Sort.CellTagCoord", "Coordinate: %d, %d"), obj->Y, obj->X);
                        else
                            label.Format("%s (%s), %s: %d, %d", CViewObjectsExt::QueryUIName(obj->TypeID), obj->TypeID,
                                Translations::TranslateOrDefault("Sort.Coord", "Coordinate"), obj->Y, obj->X);
                        const auto item = TreeViewHelper::InsertTreeItem(this->GetHwnd(), label, "", group);
                        m_objects[item] = {kind, handle};
                        this->IndexAdd(group, label, item);
                    }
                };
                addGroup(MapObjects::Kind::Aircraft, tagged(MapObjects::Kind::Aircraft), "Sort.Aircraft", "Aircraft");
                addGroup(MapObjects::Kind::Building, tagged(MapObjects::Kind::Building), "Sort.Structure", "Structure");
                addGroup(MapObjects::Kind::Infantry, tagged(MapObjects::Kind::Infantry), "Sort.Infantry", "Infantry");
                addGroup(MapObjects::Kind::Unit, tagged(MapObjects::Kind::Unit), "Sort.Vehicle", "Vehicle");

                first = true;
                FString objList = Translations::TranslateOrDefault("Sort.Team", "Team");
                HTREEITEM hParentTeam = hParent;

                if (teams.size() > 0)
                    for (auto& teamID : teams)
                    {
                        if (first)
                        {
                            hParentTeam = hNode;
                            hParent = hNode;
                            auto hCatItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), objList, objList, hParent);
                            this->IndexAdd(hParent, objList, hCatItem);
                            first = false;
                        }

                        if (HTREEITEM hNode = this->FindLabel(hParentTeam, objList))
                        {
                            auto team = Logic::Get<Logic::Team>(teamID);
                            if (!team) continue;
                            FString uiname = team->Name + " (" + teamID + ")";

                            hParent = hNode;
                            auto hObjItem = TreeViewHelper::InsertTreeItem(this->GetHwnd(), uiname, teamID, hParent);
                            this->IndexAdd(hParent, uiname, hObjItem);
                        }
                    }

                addGroup(MapObjects::Kind::CellTag, tagged(MapObjects::Kind::CellTag), "Sort.CellTag", "Cell Tag");
            }
        }
    }
}

void TagSort::AddTrigger(FString triggerId) const
{
    if (this->IsVisible())
    {
        FString name;
        auto group = this->GetGroup(triggerId, name);
        
        this->AddTrigger(group, name, triggerId);
    }
}
