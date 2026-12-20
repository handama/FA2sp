#include <afxwin.h>
#include <FA2PP.h>
#include "ReferenceIndex.h"
#include "Translations.h"
#include "../LogicObjects/Store.h"

MapReferences::Waypoints::Waypoints()
{
    lookup = [](const FString& key) {
        const auto& store = Logic::Current();
        Hits hits;
        std::set<std::pair<Kind, uint64_t>> seen;
        auto collect = [&](const FString& value, bool numbers) {
            for (const auto& ref : store.References(Logic::Kind::Waypoint, value))
            {
                // Trigger arguments match literally, while script/team
                // references use the numeric value (e.g. "02" and "2").
                if ((ref.From.Type != Logic::Kind::Trigger) != numbers) continue;
                const auto kind = ref.Where == Logic::Field::Event ? Kind::Event :
                    ref.Where == Logic::Field::Action ? Kind::Action :
                    ref.Where == Logic::Field::ScriptLine ? Kind::Script : Kind::Team;
                if (seen.emplace(kind, ref.From.Serial).second)
                    if (auto source = store.Resolve(ref.From)) hits.push_back({kind, source->ID});
            }
        };
        collect(key, false);
        collect(std::to_string(atoi(key)), true);
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            return a.kind != b.kind ? a.kind < b.kind : a.id < b.id;
        });
        return hits;
    };
}

void MapReferences::Waypoints::VisitLabels(const FString& key, const LabelVisitor& visit) const
{
    const auto& store = Logic::Current();
    ForEach(key, [&](const Hit& hit) {
        const auto format = hit.kind == Kind::Event
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Event", "Event: %s (%s)")
            : hit.kind == Kind::Action
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Action", "Action: %s (%s)")
            : hit.kind == Kind::Script
            ? Translations::TranslateOrDefault("ObjectInfo.Waypoint.Script", "Script: %s (%s)")
            : Translations::TranslateOrDefault("ObjectInfo.Waypoint.Team", "Team: %s (%s)");
        FString text;
        const auto source = store.Find(hit.kind == Kind::Script ? Logic::Kind::Script :
            hit.kind == Kind::Team ? Logic::Kind::Team : Logic::Kind::Trigger, hit.id);
        if (!source) return;
        text.Format(format, source->Name, hit.id);
        visit(text, hit.id);
    });
}
