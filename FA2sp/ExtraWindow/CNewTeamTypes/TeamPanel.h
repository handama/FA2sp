#pragma once
#include "../../LogicObjects/TeamLinks.h"
#include "../../Helpers/Translations.h"
#include "../../Ext/CMapData/Body.h"
#include "CNewTeamTypes.h"

template<class T>
FString TeamReferenceCountText(const Logic::Store& store, const FString& id)
{
    auto text = Translations::TranslateOrDefault("CombinedTeam.Count", "Teams using this");
    text += ": " + std::to_string(Logic::TeamLink<T>::Count(store, id));
    return text;
}

// Child panels have no object selector. Rebind only when the reference or
// another view's data changes, never overwrite the editor that is typing.
template<class T>
bool BindTeamPanel(HWND panel, int label, int countLabel, HWND create,
    const Logic::Team* team, const Logic::Changes* changes, FString& current)
{
    using Link = Logic::TeamLink<T>;
    auto& store = Logic::Current();
    const auto item = team ? store.Related(team->Id, Link::Location) : nullptr;
    const FString id = item ? item->ID : FString{};
    const bool changed = changes && item && changes->contains({T::Type, id});
    const bool reload = !changes || current != id || (changed && panel != VirtualComboBoxEx::EditingWindow);
    if (!reload && !changed)
    {
        // Another team can change the reference count without changing the
        // current object. Unrelated edits do not require a panel update.
        auto it = changes->lower_bound({Logic::Kind::Team, {}});
        while (it != changes->end() && it->first.first == Logic::Kind::Team &&
            !it->second.Links && !it->second.Structure) ++it;
        if (it == changes->end() || it->first.first != Logic::Kind::Team) return false;
    }

    const auto title = item ? item->DisplayName : Translations::TranslateOrDefault("CombinedTeam.Empty", "Unassigned");
    const auto count = item ? TeamReferenceCountText<T>(store, id) : FString{};
    SetDlgItemText(panel, label, title);
    SetDlgItemText(panel, countLabel, count);
    if (reload)
    {
        current = id;
        for (HWND child = GetWindow(panel, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            EnableWindow(child, child == create ? team != nullptr : GetDlgCtrlID(child) == label || item != nullptr);
    }
    return reload;
}

enum class TeamPanelAction { Create, Clone, Delete };

template<class T>
void EditTeamLink(TeamPanelAction action)
{
    using Link = Logic::TeamLink<T>;
    auto& store = Logic::Current();
    auto& editor = CNewTeamTypes::Combined;
    const auto team = store.Get<Logic::Team>(editor.CurrentTeamID);
    if (!team) return;
    const auto item = store.Related(team->Id, Link::Location);
    if (!item && action != TeamPanelAction::Create) return;

    if (action == TeamPanelAction::Delete)
    {
        FString message = item->ID + "  " + item->Name + "\r\n";
        message += TeamReferenceCountText<T>(store, item->ID) + "\r\n\r\n";
        message += Translations::TranslateOrDefault("CombinedTeam.Delete", "Delete this object and clear all known references?");
        message += "\r\n\r\n";
        message += Translations::TranslateOrDefault("CombinedTeam.Yes", "Yes: delete the object.");
        message += "\r\n";
        message += Translations::TranslateOrDefault("CombinedTeam.No", "No: detach from this team only.");
        message += "\r\n";
        message += Translations::TranslateOrDefault("CombinedTeam.Cancel", "Cancel: keep unchanged.");
        int answer = MessageBox(editor.GetHandle(), message,
            Translations::TranslateOrDefault("CombinedTeam.Title", "Combined Team Editor"),
            MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON3);
        if (answer == IDYES || answer == IDNO)
            Link::Detach(store, team->Id, item->Id, answer == IDYES);
        return;
    }

    constexpr bool script = T::Type == Logic::Kind::Script;
    const auto id = CMapDataExt::GetAvailableIndex(script ? EIndexType::Script : EIndexType::TaskForce);
    FString name = script ? "New script" : "New task force";
    const bool clone = action == TeamPanelAction::Clone;
    if (clone) name = ExtraWindow::GetCloneName(item->Name);
    Link::Create(store, team->Id, id, name, clone);
}
