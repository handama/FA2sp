#include <afxwin.h>
#include <FA2PP.h>
#include "ReferenceIndex.h"
#include "Translations.h"
#include "../ExtraWindow/CNewTrigger/CNewTrigger.h"
#include "../Ext/CMapData/Body.h"
#include "../Miscs/Hooks.INI.h"

MapReferences::Waypoints::Waypoints()
    : Waypoints(CINIExt::CurrentDocument(), CMapDataExt::Triggers, CINI::FAData(),
        ExtraWindow::GetTranslatedSectionName)
{
}

void MapReferences::Waypoints::VisitLabels(const FString& key, const LabelVisitor& visit) const
{
    auto& map = CINIExt::CurrentDocument();
    ForEach(key, [&](const Hit& hit) {
        const auto format = hit.kind == Kind::Event
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Event", "Event: %s (%s)")
            : hit.kind == Kind::Action
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Action", "Action: %s (%s)")
            : hit.kind == Kind::Script
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Script", "Script: %s (%s)")
            : Translations::TranslateOrDefault("ObjectInfo.Waypoint.Team", "Team: %s (%s)");
        FString text;
        text.Format(format, CurrentName(map, hit), hit.id);
        visit(text, hit.id);
    });
}
