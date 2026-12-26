#include <Helpers/Macro.h>
#include "../Ext/CMapData/Body.h"
#include "../Ext/CFinalSunDlg/Body.h"
#include "../Ext/CAITriggerTypesEnable/Body.h"
#include "../ExtraWindow/CBatchTrigger/CBatchTrigger.h"
#include "../ExtraWindow/CSearhReference/CSearhReference.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/TriggerSort.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/TagSort.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/TeamSort.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/ScriptSort.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/TaskForceSort.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/WaypointSort.h"
#include "../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "LogicHost.h"
#include "References.h"

namespace Logic
{
    namespace
    {
        struct Record final : HistoryRecord
        {
            Delta Logic;
            MapObjects::Checkpoint Cells;
        };

        MapObjects::Checkpoint pendingCells;
        bool recovering = false;

        void SaveHistory(Delta&& change)
        {
            auto cells = std::move(pendingCells);
            if (recovering || !ExtConfigs::UndoRedo_RecordObjects || CMapDataExt::IsLoadingMapFile ||
                CMapDataExt::RecordingPreviewHistory || !ExtConfigs::UndoRedoLimit) return;
            auto record = std::make_unique<Record>();
            record->Logic = std::move(change);
            record->Cells = std::move(cells);
            CMapDataExt::CommitHistory(std::move(record));
        }

        // Win32 tree nodes own a copy of their caption. Coalesce changes to
        // the visible derived view, never reload a hidden tab or a preview.
        enum View : unsigned { Triggers = 1, Tags = 2, Teams = 4, Scripts = 8, Forces = 16, Waypoints = 32, Search = 64, AIEnable = 128 };
        unsigned pendingViews = 0;
        UINT_PTR viewTimer = 0;

        template<class T> void RefreshTree(T& tree)
        {
            if (!tree.IsVisible()) return;
            const auto window = tree.GetHwnd();
            const auto selected = TreeView_GetSelection(window);
            FString selection;
            FSet expanded;
            auto visit = [&](auto&& self, HTREEITEM first, bool restore) -> void {
                for (auto it = first; it; it = TreeView_GetNextSibling(window, it))
                {
                    auto data = TreeViewHelper::GetTreeItemData(window, it);
                    if (!data || data->param.empty()) continue;
                    if (restore)
                    {
                        if (selection == data->param)
                        {
                            TreeView_SelectItem(window, it);
                            selection.clear();
                        }
                        if (!expanded.contains(data->param)) continue;
                        TreeView_Expand(window, it, TVE_EXPAND);
                    }
                    else
                    {
                        if (selected == it) selection = data->param;
                        if (!TreeView_GetItemState(window, it, TVIS_EXPANDED)) continue;
                        expanded.insert(data->param);
                    }
                    self(self, TreeView_GetChild(window, it), restore);
                }
            };
            visit(visit, TreeView_GetRoot(window), false);
            tree.LoadAllTriggers();
            TempValueHolder<bool> guard(ExtConfigs::InitializeMap, false);
            visit(visit, TreeView_GetRoot(window), true);
        }

        void CALLBACK RefreshViews(HWND, UINT, UINT_PTR id, DWORD)
        {
            if (viewTimer != id || CMapDataExt::PlaceStructure_Preview ||
                (CIsoViewExt::HistoryRecord_IsHoldingLButton && (GetAsyncKeyState(VK_LBUTTON) & 0x8000))) return;
            KillTimer(nullptr, id);
            viewTimer = 0;
            const auto views = std::exchange(pendingViews, 0);
            if (!Active().Loaded() || CMapDataExt::IsLoadingMapFile) return;
            if (views & AIEnable) CAITriggerTypesEnableExt::RefreshIfVisible();
            if (views & Triggers) RefreshTree(TriggerSort::Instance);
            if (views & Tags) RefreshTree(TagSort::Instance);
            if (views & Teams) RefreshTree(TeamSort::Instance);
            if (views & Scripts) RefreshTree(ScriptSort::Instance);
            if (views & Forces) RefreshTree(TaskforceSort::Instance);
            if (views & Waypoints) RefreshTree(WaypointSort::Instance);
            if ((views & Search) && IsWindowVisible(CSearhReference::GetHandle()))
                SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
        }

        void Schedule(unsigned views)
        {
            if (!views || CMapDataExt::IsLoadingMapFile) return;
            pendingViews |= views;
            if (!viewTimer) viewTimer = SetTimer(nullptr, 0, 75, RefreshViews);
        }

        void Changed(const Changes& changes)
        {
            VirtualComboBoxEx::LogicChanged(changes);
            CNewTeamTypes::RefreshPanels(&changes);
            unsigned views = 0;
            for (const auto& [key, change] : changes)
            {
                const auto kind = key.first;
                if (kind == Kind::AITrigger && ::IsWindowVisible(CFinalSunDlg::Instance->AITriggerTypesEnable.m_hWnd))
                    views |= AIEnable;
                if (!change.Display && !change.Links && !change.Structure) continue;
                if (IsWindowVisible(CSearhReference::GetHandle())) views |= Search;
                if ((kind == Kind::Trigger || kind == Kind::Team || kind == Kind::Tag) && TagSort::Instance.IsVisible())
                    views |= Tags;
                if ((kind == Kind::Trigger || kind == Kind::Team || kind == Kind::Script) && WaypointSort::Instance.IsVisible())
                    views |= Waypoints;
                if (kind == Kind::Trigger && TriggerSort::Instance.IsVisible()) views |= Triggers;
                if (change.Display && kind == Kind::Team && TeamSort::Instance.IsVisible()) views |= Teams;
                if (change.Display && kind == Kind::Script && ScriptSort::Instance.IsVisible()) views |= Scripts;
                if (change.Display && kind == Kind::TaskForce && TaskforceSort::Instance.IsVisible()) views |= Forces;
            }
            CBatchTrigger::ScheduleTriggerListRefresh(changes);
            Schedule(views);
        }
    }

    void MapLinkChanged(bool waypoint)
    {
        if (waypoint)
        {
            if (WaypointSort::Instance.IsVisible()) Schedule(Waypoints);
        }
        else
        {
            if (TagSort::Instance.IsVisible()) Schedule(Tags);
            if (CSearhReference::IsTag && IsWindowVisible(CSearhReference::GetHandle())) Schedule(Search);
        }
    }

    void ConnectEditors()
    {
        Active().Notify = Changed;
    }

    void Install()
    {
        if (viewTimer) KillTimer(nullptr, viewTimer);
        viewTimer = pendingViews = 0;
        pendingCells.reset();
        Active().SetDescriptors(DescribeReferences(CINI::FAData(), ExtraWindow::GetTranslatedSectionName));
        Active().History = SaveHistory;
        ConnectEditors();
    }

    void IncludeCellTags(const MapObjects::Checkpoint& cells)
    {
        // The pool holds only a weak recorder. Detach after the command so
        // subsequent unrelated placements cannot end up in this undo item.
        if (cells && !cells->Before.empty()) pendingCells = std::make_shared<MapObjects::Delta>(*cells);
    }

    void Recover(HistoryRecord* data, bool undo)
    {
        auto* record = dynamic_cast<Record*>(data);
        if (!record || record->Logic.Document != Active().Document()) return;
        TempValueHolder<bool> restoring(recovering, true);
        auto inverse = std::make_unique<Record>();
        if (record->Cells)
        {
            auto& pool = MapObjects::Objects(MapObjects::Kind::CellTag);
            auto before = pool.Record();
            pool.Restore(record->Cells);
            inverse->Cells = std::make_shared<MapObjects::Delta>(*before);
            ::InvalidateRect(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, nullptr, FALSE);
        }
        inverse->Logic = Current().Restore(record->Logic);
        if (undo)
            CMapDataExt::UndoRedoDatas.insert(CMapDataExt::UndoRedoDataIndex + 2, std::move(inverse));
    }
}

// The original parameter loaders serve classic property dialogs. They traverse CINI::Dict directly. Keep the
// original order, separators, optional first row and selection behavior.
DEFINE_HOOK_AGAIN(441A40, Logic_HostChoices, 6)
DEFINE_HOOK_AGAIN(443F70, Logic_HostChoices, 7)
DEFINE_HOOK_AGAIN(445B30, Logic_HostChoices, 7)
DEFINE_HOOK(446070, Logic_HostChoices, 7)
{
    GET_STACK(ppmfc::CComboBox*, combo, 4);
    if (!combo || !::IsWindow(combo->m_hWnd) || CMapDataExt::IsLoadingMapFile ||
        !CMapData::Instance->CellDatas) return 0;
    const auto address = R->Origin();
    const bool trigger = address == 0x441A40;
    const auto& waypoints = MapObjects::Objects(MapObjects::Kind::Waypoint);
    if (address == 0x446070 && !waypoints.Loaded()) return 0;
    const int selected = trigger ? CB_ERR : combo->GetCurSel();
    combo->ResetContent();
    if (address == 0x446070)
    {
        for (int slot : waypoints.Ordered())
            combo->AddString(waypoints.At(slot)->Key);
    }
    else
    {
        const bool tags = address == 0x443F70;
        const auto kind = trigger ? Logic::Kind::Trigger : tags ? Logic::Kind::Tag : Logic::Kind::Team;
        if (!trigger && R->Stack<BOOL>(8)) combo->AddString(tags ? "None" : "<none>");
        for (const auto& item : Logic::Current().ListedRows(kind))
        {
            if (trigger) combo->AddString(item->DisplayName);
            else combo->AddString(item->ID + " " + item->Name);
        }
    }
    if (selected >= 0) combo->SetCurSel(selected);
    switch (address)
    {
    case 0x441A40: return 0x441DF6;
    case 0x443F70: return 0x44434F;
    case 0x445B30: return 0x44606C;
    case 0x446070: return 0x4463B0;
    default: return 0;
    }
}
