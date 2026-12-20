#include <afxwin.h>
#include <CINI.h>
#include <charconv>
#include <cmath>
#include "Store.h"

namespace Logic
{
    namespace
    {
        using Values = std::vector<FString>;

        const FString& Read(const Source& source, const char* key)
        {
            static const FString empty;
            auto it = source.Fields.find(key);
            return it == source.Fields.end() ? empty : it->second;
        }

        bool Boolean(const FString& text)
        {
            return !text.empty() && (text[0] == '1' || text[0] == 'y' || text[0] == 'Y' ||
                text[0] == 'T' || text[0] == 't');
        }

        int Slot(const FString& key)
        {
            if (key.empty() || (key.size() > 1 && key[0] == '0')) return -1;
            int slot = -1;
            const auto last = key.data() + key.size();
            auto [end, ec] = std::from_chars(key.data(), last, slot);
            return ec == std::errc{} && end == last ? slot : -1;
        }

        template<class T, class F> void TeamFields(T& t, F fn)
        {
#define FIELD(key) fn(#key, t.key)
            FIELD(Name); FIELD(House); FIELD(Script); FIELD(TaskForce); FIELD(Tag); FIELD(ParaDropAircraft);
            FIELD(Waypoint); FIELD(TransportWaypoint); FIELD(VeteranLevel); FIELD(Priority);
            FIELD(Max); FIELD(TechLevel); FIELD(Group); FIELD(MindControlDecision); FIELD(SetRecruitableOnLiberate);
            FIELD(Loadable); FIELD(Full); FIELD(Annoyance); FIELD(GuardSlower); FIELD(Recruiter);
            FIELD(Autocreate); FIELD(Prebuild); FIELD(Reinforce); FIELD(Droppod); FIELD(Whiner);
            FIELD(LooseRecruit); FIELD(Aggressive); FIELD(Suicide); FIELD(OnTransOnly); FIELD(AvoidThreats);
            FIELD(IonImmune); FIELD(TransportsReturnOnUnload); FIELD(AreTeamMembersRecruitable);
            FIELD(IsBaseDefense); FIELD(OnlyTargetHouseEnemy); FIELD(UseTransportOrigin);
#undef FIELD
        }

        void Parse(const FString& s, FString& out) { out = s; }
        void Parse(const FString& s, bool& out) { out = Boolean(s); }
        void Parse(const FString& s, int& out) { out = atoi(s); }
        void Parse(const FString& s, std::optional<int>& out) { out = atoi(s); }

        FString Text(const FString& v) { return v; }
        FString Text(int v) { return std::to_string(v); }
        FString Text(bool v) { return v ? "yes" : "no"; }
        FString Text(double v)
        {
            char buf[384];
            auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed, 6);
            return ec == std::errc{} ? FString(buf, end) : FString("0.000000");
        }

        // Compare field values, not formatted strings. A rename must not
        // normalize another field's spelling, case or floating point precision.
        template<class T> void Write(Source& result, const char* key, const T& value, T fallback, bool fresh)
        {
            if (auto it = result.Fields.find(key); it != result.Fields.end()) Parse(it->second, fallback);
            if (!fresh && value == fallback) return;
            if constexpr (std::is_same_v<T, std::optional<int>>)
            {
                if (value) result.Fields[key] = Text(*value);
                else result.Fields.erase(key);
            }
            else if constexpr (std::is_same_v<T, FString>)
            {
                if (value.empty() && (strcmp(key, "Tag") == 0 || strcmp(key, "ParaDropAircraft") == 0 ||
                    strcmp(key, "TransportWaypoint") == 0)) result.Fields.erase(key);
                else result.Fields[key] = value;
            }
            else result.Fields[key] = Text(value);
        }

        struct Row
        {
            Values Fields;
            bool Fresh = false, Changed = false;
            Row(const Source& input, const char* key, bool fresh) :
                Fields(FString::SplitString(Read(input, key))), Fresh(fresh) {}
            void Set(size_t index, const FString& value, bool different)
            {
                if (!different && !Fresh) return;
                if (Fields.size() <= index) Fields.resize(index + 1);
                Fields[index] = value;
                Changed = true;
            }
            void Finish(Source& output, const char* key)
            {
                if (!Changed) return;
                auto& result = output.Fields[key];
                result.clear();
                for (size_t i = 0; i < Fields.size(); ++i)
                {
                    if (i) result += ',';
                    result += Fields[i];
                }
            }
        };

        void DecodeTrigger(Trigger& t, const Source& input)
        {
            const auto header = FString::SplitString(Read(input, "Triggers"), 7);
            t.House = header[0]; t.AttachedTrigger = header[1]; t.Name = header[2];
            t.Disabled = header[3] == "1"; t.EasyEnabled = header[4] == "1";
            t.MediumEnabled = header[5] == "1"; t.HardEnabled = header[6] == "1";
            t.Obsolete = header[7];

            const auto events = FString::SplitString(Read(input, "Events"));
            const auto actions = FString::SplitString(Read(input, "Actions"));
            // A corrupt count cannot force allocation beyond the actual input.
            size_t cursor = 1;
            const int eventCount = events.empty() ? 0 : atoi(events.front());
            for (int i = 0; i < eventCount && cursor < events.size(); ++i)
            {
                auto& e = t.Events.emplace_back();
                e.EventNum = events[cursor++];
                for (int p = 0; p < 2; ++p) e.Params[p] = cursor < events.size() ? events[cursor++] : FString("0");
                e.P3Enabled = atoi(e.Params[0]) == 2;
                if (e.P3Enabled) e.Params[2] = cursor < events.size() ? events[cursor++] : FString("0");
            }
            cursor = 1;
            const int actionCount = actions.empty() ? 0 : atoi(actions.front());
            for (int i = 0; i < actionCount && cursor < actions.size(); ++i)
            {
                auto& a = t.Actions.emplace_back();
                a.ActionNum = actions[cursor++];
                for (auto& p : a.Params) p = cursor < actions.size() ? actions[cursor++] : FString("0");
                a.Param7isWP = Trigger::IsParam7Waypoint(a.Params[0]);
            }
            t.EventCount = static_cast<int>(t.Events.size());
            t.ActionCount = static_cast<int>(t.Actions.size());
        }

        void DecodeAI(AITrigger& a, const Source& input)
        {
            const auto args = FString::SplitString(Read(input, "AITriggerTypes"), 17);
            a.Name = args[0]; a.Team1 = args[1]; a.House = args[2]; a.TechLevel = atoi(args[3]);
            a.ConditionType = atoi(args[4]); a.ComparisonObject = args[5];
            for (int i = 0; i < 8; ++i) a.Comparator[i] = ReadComparator(args[6], i);
            a.InitialWeight = atof(args[7]); a.MinWeight = atof(args[8]); a.MaxWeight = atof(args[9]);
            a.IsForSkirmish = args[10] != "0"; a.unused = args[11]; a.Side = atoi(args[12]);
            a.IsBaseDefense = args[13] != "0"; a.Team2 = args[14];
            a.EnabledInE = args[15] != "0"; a.EnabledInM = args[16] != "0"; a.EnabledInH = args[17] != "0";
            a.Enabled = Boolean(Read(input, "AITriggerTypesEnable"));
        }

        template<class T> void DecodeLines(T& value, const Source& input)
        {
            value.Name = Read(input, "Name");
            if constexpr (std::is_same_v<T, TaskForce>)
                if (input.Fields.contains("Group")) value.Group = atoi(Read(input, "Group"));
            for (const auto& [key, row] : input.Fields)
            {
                int slot = Slot(key);
                if (slot < 0) continue;
                auto parts = FString::SplitString(row, 1);
                if constexpr (std::is_same_v<T, Script>)
                    value.Lines.push_back({slot, atoi(parts[0]), parts[1], atoi(parts[1]), 0,
                        parts.size() > 2 ? std::optional<FString>(parts[2]) : std::nullopt, slot});
                else
                    value.Members.push_back({slot, atoi(parts[0]), parts[1], 0, slot});
            }
            auto bySlot = [](auto& a, auto& b) { return a.Slot < b.Slot; };
            if constexpr (std::is_same_v<T, Script>) std::sort(value.Lines.begin(), value.Lines.end(), bySlot);
            else std::sort(value.Members.begin(), value.Members.end(), bySlot);
        }

        template<class T> void EncodeLines(const std::vector<T>& entries, Source& output)
        {
            auto old = output.Fields;
            std::erase_if(output.Fields, [](const auto& p) { return Slot(p.first) >= 0; });
            for (const auto& entry : entries)
            {
                const FString key = std::to_string(entry.Slot);
                const auto it = entry.SourceSlot >= 0 ? old.find(std::to_string(entry.SourceSlot)) : old.end();
                if (it != old.end()) output.Fields[key] = it->second;
                Row row(output, key, it == old.end());
                int number = 0;
                FString text;
                if constexpr (std::is_same_v<T, Member>) { number = entry.Count; text = entry.Unit; }
                else { number = entry.Action; text = entry.Argument; }
                row.Set(0, Text(number), number != (row.Fields.empty() ? 0 : atoi(row.Fields[0])));
                row.Set(1, text, text != (row.Fields.size() > 1 ? row.Fields[1] : FString{}));
                if constexpr (std::is_same_v<T, ScriptLine>)
                {
                    if (entry.Extra)
                        row.Set(2, *entry.Extra, row.Fields.size() < 3 || row.Fields[2] != *entry.Extra);
                    else if (row.Fields.size() > 2)
                    {
                        row.Fields.resize(2);
                        row.Changed = true;
                    }
                }
                row.Finish(output, key);
            }
        }
    }

    int ReadComparator(const FString& text, int index)
    {
        if (text.size() != 64 || index < 0 || index >= 8) return 0;
        unsigned value = 0;
        for (int i = 0; i < 4; ++i)
        {
            const auto first = text.data() + index * 8 + i * 2;
            unsigned byte = 0;
            std::from_chars(first, first + 2, byte, 16);
            value |= byte << (i * 8);
        }
        return static_cast<int>(value);
    }

    FString WriteComparator(int n)
    {
        constexpr char digits[] = "0123456789abcdef";
        FString result;
        unsigned v = static_cast<unsigned>(n);
        for (int i = 0; i < 4; ++i, v >>= 8)
        {
            result += digits[(v >> 4) & 15];
            result += digits[v & 15];
        }
        return result;
    }

    Ptr Decode(Kind k, const FString& id, std::shared_ptr<const Source> input)
    {
        Ptr object;
        switch (k)
        {
        case Kind::Trigger:
            object = std::make_shared<Trigger>();
            DecodeTrigger(static_cast<Trigger&>(*object), *input);
            break;
        case Kind::AITrigger:
            object = std::make_shared<AITrigger>();
            DecodeAI(static_cast<AITrigger&>(*object), *input);
            break;
        case Kind::Tag:
        {
            auto t = std::make_shared<Tag>();
            auto row = FString::SplitString(Read(*input, "Tags"), 2);
            t->Repeat = atoi(row[0]); t->Name = row[1]; t->TriggerID = row[2];
            object = t;
            break;
        }
        case Kind::Team:
        {
            auto t = std::make_shared<Team>();
            TeamFields(*t, [&](const char* key, auto& value) {
                if (auto it = input->Fields.find(key); it != input->Fields.end()) Parse(it->second, value);
            });
            object = t;
            break;
        }
        case Kind::Script:
            object = std::make_shared<Script>();
            DecodeLines(static_cast<Script&>(*object), *input);
            break;
        case Kind::TaskForce:
            object = std::make_shared<TaskForce>();
            DecodeLines(static_cast<TaskForce&>(*object), *input);
            break;
        default: return {};
        }
        object->ID = id;
        object->Id.Type = k;
        object->Original = std::move(input);
        return object;
    }

    FString EncodeEvents(const Trigger& t)
    {
        FString row = std::to_string(t.Events.size());
        for (const auto& e : t.Events)
        {
            row += "," + e.EventNum + "," + e.Params[0] + "," + e.Params[1];
            if (e.P3Enabled) row += "," + e.Params[2];
        }
        return row;
    }

    FString EncodeActions(const Trigger& t)
    {
        FString row = std::to_string(t.Actions.size());
        for (const auto& a : t.Actions)
        {
            row += "," + a.ActionNum;
            for (const auto& p : a.Params) row += "," + p;
        }
        return row;
    }

    Source Encode(const Object& object)
    {
        const bool fresh = !object.Original;
        Source result = fresh ? Source{} : *object.Original;
        switch (object.Id.Type)
        {
        case Kind::Trigger:
        {
            const auto& t = static_cast<const Trigger&>(object);
            Trigger old;
            if (!fresh) DecodeTrigger(old, result);
            Row header(result, "Triggers", fresh);
            header.Set(0, t.House, t.House != old.House);
            header.Set(1, t.AttachedTrigger, t.AttachedTrigger != old.AttachedTrigger);
            header.Set(2, t.Name, t.Name != old.Name);
            header.Set(3, t.Disabled ? "1" : "0", t.Disabled != old.Disabled);
            header.Set(4, t.EasyEnabled ? "1" : "0", t.EasyEnabled != old.EasyEnabled);
            header.Set(5, t.MediumEnabled ? "1" : "0", t.MediumEnabled != old.MediumEnabled);
            header.Set(6, t.HardEnabled ? "1" : "0", t.HardEnabled != old.HardEnabled);
            header.Set(7, t.Obsolete, t.Obsolete != old.Obsolete);
            header.Finish(result, "Triggers");
            auto update = [&](const char* section, const FString& now, const FString& before, int fields) {
                if (!fresh && now == before) return;
                const auto& original = Read(result, section);
                size_t cursor = 0;
                for (int i = 0; i < fields && cursor != FString::npos; ++i)
                    cursor = original.find(',', cursor + (i ? 1 : 0));
                result.Fields[section] = cursor == FString::npos ? now : now + original.Mid(cursor);
            };
            int fields = 1;
            for (const auto& e : old.Events) fields += e.P3Enabled ? 4 : 3;
            update("Events", EncodeEvents(t), EncodeEvents(old), fields);
            update("Actions", EncodeActions(t), EncodeActions(old), 1 + old.ActionCount * 8);
            break;
        }
        case Kind::AITrigger:
        {
            const auto& a = static_cast<const AITrigger&>(object);
            AITrigger old;
            if (!fresh) DecodeAI(old, result);
            Row row(result, "AITriggerTypes", fresh);
            row.Set(0, a.Name, a.Name != old.Name);
            row.Set(1, a.Team1, a.Team1 != old.Team1);
            row.Set(2, a.House, a.House != old.House);
            row.Set(3, Text(a.TechLevel), a.TechLevel != old.TechLevel);
            row.Set(4, Text(a.ConditionType), a.ConditionType != old.ConditionType);
            row.Set(5, a.ComparisonObject, a.ComparisonObject != old.ComparisonObject);
            auto bytes = row.Fields.size() > 6 ? row.Fields[6] : FString();
            const bool valid = bytes.size() == 64;
            if (!valid) bytes.assign(64, '0');
            bool changed = false;
            for (int i = 0; i < 8; ++i)
            {
                if (a.Comparator[i] != old.Comparator[i]) changed = true;
                if (fresh || !valid || a.Comparator[i] != old.Comparator[i])
                    bytes.replace(8 * i, 8, WriteComparator(a.Comparator[i]));
            }
            row.Set(6, bytes, changed);
            row.Set(7, Text(a.InitialWeight), a.InitialWeight != old.InitialWeight);
            row.Set(8, Text(a.MinWeight), a.MinWeight != old.MinWeight);
            row.Set(9, Text(a.MaxWeight), a.MaxWeight != old.MaxWeight);
            row.Set(10, a.IsForSkirmish ? "1" : "0", a.IsForSkirmish != old.IsForSkirmish);
            row.Set(11, a.unused, a.unused != old.unused);
            row.Set(12, Text(a.Side), a.Side != old.Side);
            row.Set(13, a.IsBaseDefense ? "1" : "0", a.IsBaseDefense != old.IsBaseDefense);
            row.Set(14, a.Team2, a.Team2 != old.Team2);
            row.Set(15, a.EnabledInE ? "1" : "0", a.EnabledInE != old.EnabledInE);
            row.Set(16, a.EnabledInM ? "1" : "0", a.EnabledInM != old.EnabledInM);
            row.Set(17, a.EnabledInH ? "1" : "0", a.EnabledInH != old.EnabledInH);
            row.Finish(result, "AITriggerTypes");
            if (a.Enabled != old.Enabled)
            {
                if (a.Enabled) result.Fields["AITriggerTypesEnable"] = "yes";
                else result.Fields.erase("AITriggerTypesEnable");
            }
            break;
        }
        case Kind::Tag:
        {
            const auto& t = static_cast<const Tag&>(object);
            Row row(result, "Tags", fresh);
            row.Set(0, Text(t.Repeat), t.Repeat != atoi(Read(result, "Tags")));
            row.Set(1, t.Name, row.Fields.size() < 2 ? !t.Name.empty() : row.Fields[1] != t.Name);
            row.Set(2, t.TriggerID, row.Fields.size() < 3 ? !t.TriggerID.empty() : row.Fields[2] != t.TriggerID);
            row.Finish(result, "Tags");
            break;
        }
        case Kind::Team:
        {
            const auto& t = static_cast<const Team&>(object);
            Team defaults;
            TeamFields(t, [&](const char* key, const auto& value) {
                using T = std::decay_t<decltype(value)>;
                T fallback{};
                if constexpr (std::is_same_v<T, int>)
                {
                    if (!strcmp(key, "Group")) fallback = defaults.Group;
                    if (!strcmp(key, "Max")) fallback = defaults.Max;
                    if (!strcmp(key, "Priority")) fallback = defaults.Priority;
                    if (!strcmp(key, "VeteranLevel")) fallback = defaults.VeteranLevel;
                }
                Write(result, key, value, fallback, fresh);
            });
            break;
        }
        case Kind::Script:
            Write(result, "Name", object.Name, FString{}, fresh);
            EncodeLines(static_cast<const Script&>(object).Lines, result);
            break;
        case Kind::TaskForce:
        {
            const auto& t = static_cast<const TaskForce&>(object);
            Write(result, "Name", t.Name, FString{}, fresh);
            Write(result, "Group", t.Group, -1, fresh);
            EncodeLines(t.Members, result);
            break;
        }
        }
        return result;
    }
}

bool Trigger::IsParam7Waypoint(const FString& param0)
{
    static std::unordered_set<int> dontSave;
    if (dontSave.empty())
        if (auto* sec = CINI::FAData().GetSection("DontSaveAsWP"))
            for (const auto& [key, value] : sec->GetEntities()) dontSave.insert(atoi(value));
    return !dontSave.contains(-atoi(param0));
}
