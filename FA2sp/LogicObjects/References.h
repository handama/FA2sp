#pragma once

#include "Store.h"
#include "../Helpers/ReferenceParameters.h"

namespace Logic
{
    // Bind once per document. Only the edited source is re-indexed. The key
    // of a reference is kept even when its target has not been created yet.
    inline Describe DescribeReferences(CINI& data, FString (*translate)(const char*))
    {
        return [params = std::make_shared<ReferenceParameters>(data, translate)]
            (const Object& object, std::vector<Target>& out) {
            using Param = ReferenceParameters::Kind;
            auto waypoint = [&](int number, Field field, int line = -1, int index = -1) {
                out.push_back({Kind::Waypoint, std::to_string(number), field, line, index});
            };
            auto add = [&](Param param, const FString& value, Field field, int line, int index) {
                if (value.empty() || value == "<none>") return;
                Kind kind;
                switch (param)
                {
                case Param::Trigger: kind = Kind::Trigger; break;
                case Param::Tag: kind = Kind::Tag; break;
                case Param::Team: kind = Kind::Team; break;
                case Param::TaskForce: kind = Kind::TaskForce; break;
                case Param::Script: kind = Kind::Script; break;
                case Param::AITrigger: kind = Kind::AITrigger; break;
                case Param::Waypoint: kind = Kind::Waypoint; break;
                default:
                    // A mod can put IDs in parameters without declaring a
                    // type. Preserve the reference search's literal fallback.
                    if (value == "0" || value == "-1") return;
                    kind = Kind::UnknownParameter;
                    break;
                }
                out.push_back({kind, value, field, line, index});
            };
            if (object.Id.Type == Kind::Trigger)
            {
                const auto& t = static_cast<const Trigger&>(object);
                int i = 0;
                for (const auto& e : t.Events)
                {
                    const auto& types = params->GetEvent(e.EventNum);
                    const bool pair = e.Params[0] == "2";
                    add(types[pair ? 0 : 1], e.Params[1], Field::Event, i, 1);
                    if (pair) add(types[1], e.Params[2], Field::Event, i, 2);
                    ++i;
                }
                i = 0;
                for (const auto& a : t.Actions)
                {
                    const auto& action = params->GetAction(a.ActionNum);
                    for (int n = 0; n < 6; ++n) add(action.params[n], a.Params[n], Field::Action, i, n);
                    if (action.waypoint7)
                        waypoint(ReferenceParameters::DecodeWaypoint(a.Params[6]), Field::Action, i, 6);
                    else if (a.Params[6] != "A")
                        add(Param::Other, a.Params[6], Field::Action, i, 6);
                    ++i;
                }
            }
            else if (object.Id.Type == Kind::Team)
            {
                const auto& t = static_cast<const Team&>(object);
                waypoint(ReferenceParameters::DecodeWaypoint(t.Waypoint), Field::Waypoint);
                if (t.UseTransportOrigin)
                    waypoint(ReferenceParameters::DecodeWaypoint(t.TransportWaypoint), Field::TransportWaypoint);
            }
            else if (object.Id.Type == Kind::Script)
            {
                for (const auto& line : static_cast<const Script&>(object).Lines)
                {
                    const auto& action = params->GetScript(std::to_string(line.Action));
                    if (action.first) waypoint(action.packed ? LOWORD(line.Number) : line.Number, Field::ScriptLine, line.Slot, 0);
                    if (action.second) waypoint(HIWORD(line.Number), Field::ScriptLine, line.Slot, 1);
                }
            }
        };
    }

    // Attached triggers form a graph with at most one outgoing edge per
    // vertex. Walk each path once without recursion. A lead-in to a cycle
    // is not itself part of that cycle.
    inline FSet AttachmentCycles(const Store& store)
    {
        FSet loops;
        std::unordered_set<uint64_t> done;
        std::vector<const Trigger*> path;
        for (const auto& [_, root] : store.Triggers())
        {
            path.clear();
            const auto* current = root.get();
            while (current && done.emplace(current->Id.Serial).second)
            {
                path.push_back(current);
                if (current->AttachedTrigger == "<none>") { current = nullptr; break; }
                current = store.Get<Trigger>(current->AttachedTrigger).get();
            }
            if (current)
                for (auto it = std::find(path.begin(), path.end(), current); it != path.end(); ++it)
                    loops.insert((*it)->ID);
        }
        return loops;
    }
}
