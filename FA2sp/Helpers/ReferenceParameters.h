#pragma once

#include "FString.h"
#include <CINI.h>
#include <array>
#include <string_view>

// The descriptor cache belongs to one FAData configuration.
class ReferenceParameters
{
public:
    enum class Kind { Other, Waypoint, Team, Trigger, Tag, TaskForce, Script, AITrigger, Csf };

    ReferenceParameters(CINI& data, FString (*translate)(const char*))
        : events(data.GetSection(translate("EventsRA2"))),
          actions(data.GetSection(translate("ActionsRA2"))),
          types(data.GetSection(translate("ParamTypes"))),
          customTypes(data.GetSection("NewParamTypes")),
          scripts(data.GetSection(translate("ScriptsRA2"))),
          scriptTypes(data.GetSection(translate("ScriptParams")))
    {
        if (auto* excluded = data.GetSection("DontSaveAsWP"))
            for (const auto& [key, value] : excluded->GetEntities())
                excludedWaypoints.insert(atoi(value));
    }

    // The UI uses -1 for an absent letter and 0 for a malformed letter.
    static int DecodeWaypoint(const char* text)
    {
        if (!*text)
            return -1;
        unsigned value = 0;
        for (; *text; ++text)
        {
            int c = static_cast<unsigned char>(*text);
            if (c >= 'a' && c <= 'z')
                c -= 'a' - 'A';
            if (c < 'A' || c > 'Z')
                return 0;
            const unsigned digit = c - 'A' + 1;
            if (value > (static_cast<unsigned>(INT_MAX) + 1u - digit) / 26u)
                return 0;
            value = value * 26u + digit;
        }
        return static_cast<int>(value - 1u);
    }

    const std::array<Kind, 2>& GetEvent(const FString& number)
    {
        auto [it, inserted] = eventTypes.try_emplace(number);
        auto& params = it->second;
        if (inserted)
        {
            const auto fields = FString::SplitString(Read(events, number, "MISSING,0,0"), 2);
            params = { Resolve(fields[1]), Resolve(fields[2]) };
        }
        return params;
    }

    template<typename Predicate>
    bool MatchEvent(const FString& number, const FString (&values)[3], Kind kind, Predicate matches)
    {
        const auto& params = GetEvent(number);
        if (values[0] == "2")
            return (params[0] == kind && matches(values[1])) ||
                   (params[1] == kind && matches(values[2]));
        return params[1] == kind && matches(values[1]);
    }

    struct Action
    {
        std::array<Kind, 6> params{};
        bool waypoint7 = false;

        template<typename Predicate>
        bool Matches(const FString (&values)[7], Kind kind, Predicate matches) const
        {
            for (size_t i = 0; i < params.size(); ++i)
                if (params[i] == kind && matches(values[i]))
                    return true;
            return false;
        }
    };

    const Action& GetAction(const FString& number)
    {
        auto [it, inserted] = actionTypes.try_emplace(number);
        auto& action = it->second;
        if (inserted)
        {
            const auto fields = FString::SplitString(Read(actions, number, "MISSING,0,0,0,0,0,0,0"), 7);
            for (size_t i = 0; i < action.params.size(); ++i)
                action.params[i] = Resolve(fields[i + 1]);
            action.waypoint7 = atoi(fields[7]) > 0 && !excludedWaypoints.contains(-atoi(fields[1]));
        }
        return action;
    }

    struct ScriptAction
    {
        bool packed, first, second;
    };

    const ScriptAction& GetScript(const FString& opcode)
    {
        auto [it, inserted] = scriptActions.try_emplace(opcode);
        auto& info = it->second;
        if (inserted)
        {
            const auto param = Read(scripts, opcode).GetParam(1);
            const auto fields = FString::SplitString(Read(scriptTypes, param), 1);
            info.packed = fields.size() >= 4;
            info.first = fields[1] == "1";
            info.second = info.packed && fields[3] == "1";
        }
        return info;
    }

    bool ScriptUsesWaypoint(INISection& script, int waypoint)
    {
        return VisitScriptWaypoints(script, [waypoint](int value) { return value == waypoint; });
    }

    template<class Visit>
    bool VisitScriptWaypoints(INISection& script, Visit visit)
    {
        for (const auto& [key, value] : script.GetEntities())
        {
            // Equivalent to requesting keys "0" through "49", including gaps.
            if (!IsScriptSlot(ToSV(key)))
                continue;

            const auto line = ToSV(value);
            const auto comma = line.find(',');
            if (comma == line.npos || line.find(',', comma + 1) != line.npos)
                continue;
            const FString opcode(line.substr(0, comma));
            const auto& info = GetScript(opcode);
            if (!info.first && !info.second)
                continue;
            const int arg = atoi(value.GetString() + comma + 1);
            if ((info.first && visit(info.packed ? LOWORD(arg) : arg)) ||
                (info.second && visit(HIWORD(arg))))
                return true;
        }
        return false;
    }

private:
    static bool IsScriptSlot(std::string_view key)
    {
        return (key.size() == 1 && key[0] >= '0' && key[0] <= '9') ||
            (key.size() == 2 && key[0] >= '1' && key[0] <= '4' && key[1] >= '0' && key[1] <= '9');
    }

    static FString Read(INISection* section, const FString& key, const char* fallback = "")
    {
        if (section)
            if (auto* value = section->TryGetString(key))
                return *value;
        return fallback;
    }

    Kind Resolve(const FString& param)
    {
        auto [it, inserted] = parameterKinds.try_emplace(param, Kind::Other);
        if (inserted)
        {
            auto type = Read(types, param).GetParam(1);
            if (type == "1")
                it->second = Kind::Waypoint;
            else
            {
                if (atoi(type) >= 500)
                    type = Read(customTypes, type).GetParam(0);
                if (type == "15" || type == "TeamTypes")
                    it->second = Kind::Team;
                else if (type == "9" || type == "Triggers") it->second = Kind::Trigger;
                else if (type == "10") it->second = Kind::Csf;
                else if (type == "11" || type == "Tags") it->second = Kind::Tag;
                else if (type == "ScriptTypes") it->second = Kind::Script;
                else if (type == "TaskForces") it->second = Kind::TaskForce;
                else if (type == "AITriggerTypes") it->second = Kind::AITrigger;
            }
        }
        return it->second;
    }

    INISection *events, *actions, *types, *customTypes, *scripts, *scriptTypes;
    std::unordered_set<int> excludedWaypoints;
    FHashMap<Kind> parameterKinds;
    FHashMap<std::array<Kind, 2>> eventTypes;
    FHashMap<Action> actionTypes;
    FHashMap<ScriptAction> scriptActions;
};
