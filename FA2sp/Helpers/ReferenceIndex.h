#pragma once

#include "ReferenceParameters.h"
#include <functional>

// The live document uses its persistent reverse index. Detached INIs can
// build a temporary index with the same parameter rules.
namespace MapReferences
{
    enum class Kind { Event, Action, Script, Team };
    struct Hit
    {
        Kind kind;
        FString id;
        int index = 0;
    };
    using Hits = std::vector<Hit>;

    class Waypoints
    {
    public:
        Waypoints();

        template<class Triggers>
        Waypoints(CINI& map, const Triggers& triggers, CINI& data, FString (*translate)(const char*))
        {
            ReferenceParameters parameters(data, translate);
            for (const auto& [id, trigger] : triggers)
            {
                // Keep one hit per source and kind, in trigger iteration order.
                auto record = [&](const FString& value, Kind kind) {
                    auto& hits = exact[value];
                    if (hits.empty() || hits.back().id != id || hits.back().kind != kind)
                        hits.push_back({kind, id});
                    return false; // enumerate both event parameters
                };
                for (const auto& event : trigger->Events)
                    parameters.MatchEvent(event.EventNum, event.Params,
                        ReferenceParameters::Kind::Waypoint, [&](const FString& value) {
                            return record(value, Kind::Event);
                        });
                for (const auto& action : trigger->Actions)
                {
                    const auto& descriptor = parameters.GetAction(action.ActionNum);
                    descriptor.Matches(action.Params, ReferenceParameters::Kind::Waypoint,
                        [&](const FString& value) { return record(value, Kind::Action); });
                    if (descriptor.waypoint7)
                        record(std::to_string(ReferenceParameters::DecodeWaypoint(action.Params[6])), Kind::Action);
                }
            }

            // Script and team waypoints compare numerically. Ordinary trigger
            // arguments and decoded seventh arguments use exact decimal keys.
            if (auto* list = map.GetSection("ScriptTypes"))
            {
                int row = 0;
                for (const auto& [key, id] : list->GetEntities())
                {
                    ++row;
                    if (auto* script = map.GetSection(id))
                        parameters.VisitScriptWaypoints(*script, [&](int waypoint) {
                            auto& hits = numeric[waypoint];
                            if (hits.empty() || hits.back().index != row)
                                hits.push_back({Kind::Script, id, row});
                            return false;
                        });
                }
            }
            if (auto* list = map.GetSection("TeamTypes"))
            {
                for (const auto& [key, id] : list->GetEntities())
                {
                    auto* team = map.GetSection(id);
                    if (!team)
                        continue;
                    const int waypoint = ReferenceParameters::DecodeWaypoint(team->GetString("Waypoint"));
                    numeric[waypoint].push_back({Kind::Team, id});
                    if (map.GetBool(team, "UseTransportOrigin"))
                    {
                        const int transport = ReferenceParameters::DecodeWaypoint(team->GetString("TransportWaypoint"));
                        if (transport != waypoint)
                            numeric[transport].push_back({Kind::Team, id});
                    }
                }
            }
        }

        template<class Visit>
        void ForEach(const FString& key, Visit visit) const
        {
            if (lookup)
            {
                for (const auto& hit : lookup(key)) visit(hit);
                return;
            }
            if (const auto it = exact.find(key); it != exact.end())
                for (const auto& hit : it->second)
                    visit(hit);
            if (const auto it = numeric.find(atoi(key)); it != numeric.end())
                for (const auto& hit : it->second)
                    visit(hit);
        }

        using LabelVisitor = std::function<void(const FString& text, const FString& id)>;
        void VisitLabels(const FString& key, const LabelVisitor& visit) const;

    private:
        Hits (*lookup)(const FString&) = nullptr;
        FHashMap<Hits> exact;
        std::unordered_map<int, Hits> numeric;
    };

    // Resolve display names directly from the INI.
    inline FString CurrentName(CINI& map, const Hit& hit)
    {
        if (hit.kind == Kind::Event || hit.kind == Kind::Action)
            return FString::GetParam(map.GetString("Triggers", hit.id), 2);
        return map.GetString(hit.id, "Name");
    }
}
