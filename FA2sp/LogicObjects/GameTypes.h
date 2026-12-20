#pragma once

#include "../Helpers/FString.h"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>

// Persistent IDs are strings in maps. A Handle identifies one lifetime of a
// record, even when a deleted ID is reused or another document is loaded.
namespace Logic
{
    enum class Kind : uint8_t { Trigger, Tag, Team, Script, TaskForce, AITrigger, Count,
        // Targets only. These have no pool of logic objects.
        Waypoint, UnknownParameter };
    constexpr size_t Index(Kind k) { return static_cast<size_t>(k); }
    constexpr size_t KindCount = Index(Kind::Count);
    constexpr const char* Sections[] = { "Triggers", "Tags", "TeamTypes", "ScriptTypes", "TaskForces", "AITriggerTypes" };
    constexpr const char* Section(Kind k) { return Sections[Index(k)]; }
    constexpr bool Listed(Kind k) { return k == Kind::Team || k == Kind::Script || k == Kind::TaskForce; }
    Kind SectionKind(std::string_view name);

    struct Handle
    {
        uint64_t Serial = 0;
        Kind Type = Kind::Count;
        explicit operator bool() const { return Serial != 0; }
        bool operator==(const Handle&) const = default;
    };

    // Immutable input shared with undo snapshots. The codec preserves unknown
    // keys, trailing tokens, missing rows and the spelling of unchanged values.
    struct Source;
    struct Object
    {
        Handle Id;
        FString ID, Name;
        FString DisplayName;
        COLORREF Color = CLR_INVALID;
        FString Annotation;
        uint64_t Revision = 0, DisplayVersion = 0;
        std::shared_ptr<const Source> Original;
        std::vector<FString> ListKeys; // Entries may be sparse or duplicated.
        bool operator==(const Object& b) const
        {
            return ID == b.ID && Name == b.Name && Color == b.Color &&
                Annotation == b.Annotation && ListKeys == b.ListKeys;
        }
    };

    struct Tag : Object
    {
        static constexpr Kind Type = Kind::Tag;
        FString TriggerID;
        int Repeat = 0;
        bool operator==(const Tag&) const = default;
    };

    struct ScriptLine
    {
        int Slot = 0, Action = 0;
        // String arguments are legal in mods. Packed arguments retain both words.
        FString Argument;
        int Number = 0;
        uint64_t Serial = 0;
        std::optional<FString> Extra;
        int SourceSlot = -1;
        bool operator==(const ScriptLine&) const = default;
    };

    struct Script : Object
    {
        static constexpr Kind Type = Kind::Script;
        std::vector<ScriptLine> Lines;
        bool operator==(const Script&) const = default;
    };

    struct Member
    {
        int Slot = 0, Count = 0;
        FString Unit;
        uint64_t Serial = 0;
        int SourceSlot = -1;
        bool operator==(const Member&) const = default;
    };

    struct TaskForce : Object
    {
        static constexpr Kind Type = Kind::TaskForce;
        int Group = -1;
        std::vector<Member> Members;
        bool operator==(const TaskForce&) const = default;
    };

    struct Team : Object
    {
        static constexpr Kind Type = Kind::Team;
        FString House, Script, TaskForce, Tag, ParaDropAircraft;
        FString Waypoint, TransportWaypoint;
        int VeteranLevel = 1, Priority = 5, Max = 5, TechLevel = 0, Group = -1, MindControlDecision = 0;
        std::optional<int> SetRecruitableOnLiberate;
        bool Loadable = false, Full = false, Annoyance = false, GuardSlower = false;
        bool Recruiter = false, Autocreate = false, Prebuild = false, Reinforce = false;
        bool Droppod = false, Whiner = false, LooseRecruit = false, Aggressive = false;
        bool Suicide = false, OnTransOnly = false, AvoidThreats = false, IonImmune = false;
        bool TransportsReturnOnUnload = false, AreTeamMembersRecruitable = false;
        bool IsBaseDefense = false, OnlyTargetHouseEnemy = false, UseTransportOrigin = false;
        bool operator==(const Team&) const = default;
    };
}

// Event and action arguments use the FAData descriptors, including textual
// IDs, packed numbers and the optional third event parameter.
struct EventParams
{
    FString EventNum;
    bool P3Enabled = false;
    FString Params[3];
    uint64_t Serial = 0;
    bool operator==(const EventParams&) const = default;
};

struct ActionParams
{
    FString ActionNum;
    FString Params[7];
    bool Param7isWP = false;
    uint64_t Serial = 0;
    bool operator==(const ActionParams&) const = default;
};

class Trigger : public Logic::Object
{
public:
    static constexpr Logic::Kind Type = Logic::Kind::Trigger;
    FString House, AttachedTrigger, Obsolete;
    bool Disabled = false, EasyEnabled = true, MediumEnabled = true, HardEnabled = true;
    std::vector<EventParams> Events;
    std::vector<ActionParams> Actions;
    int EventCount = 0, ActionCount = 0;

    // Legacy trigger editor exposes one primary tag. The document owns all
    // tags independently, including several tags pointing at the same trigger.
    FString Tag = "<none>", TagName, RepeatType = "-1";

    static bool IsParam7Waypoint(const FString& param0);
    void Save();
    bool operator==(const Trigger&) const = default;
};

class AITrigger : public Logic::Object
{
public:
    static constexpr Logic::Kind Type = Logic::Kind::AITrigger;
    FString Team1, House, ComparisonObject;
    int TechLevel = 0, ConditionType = -1, Side = 1;
    int Comparator[8]{};
    double InitialWeight = 0, MinWeight = 0, MaxWeight = 0;
    bool IsForSkirmish = false;
    FString unused;
    bool IsBaseDefense = false;
    FString Team2;
    bool EnabledInE = false, EnabledInM = false, EnabledInH = false, Enabled = false;
    void Save();
    bool operator==(const AITrigger&) const = default;
};
