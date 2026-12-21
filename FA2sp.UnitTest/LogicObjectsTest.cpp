#include "TestCommon.h"
#include <LogicObjects/Store.h>
#include <ExtraWindow/Common.h>
#include <LogicObjects/References.h>
#include <LogicObjects/TeamLinks.h>
#include <MapObjects/ObjectIni.h>
#include <Miscs/Hooks.INI.h>
#include <Helpers/CINIOrderTracker.h>

namespace
{
    using namespace Logic;

    class LogicDocument : public testing::Test
    {
    protected:
        CINIExt& doc = CINIExt::CurrentDocument();
        CINI& raw = doc;
        Store& store = Active();
        CINIExt descriptors;
        inline static std::vector<Delta> history;
        inline static std::vector<Changes> notifications;
        std::vector<FString> names = {
            "Triggers", "Events", "Actions", "Tags", "TeamTypes", "ScriptTypes", "TaskForces",
            "AITriggerTypes", "AITriggerTypesEnable", "TriggerAnnotations", "FA2spColors",
            "S", "T", "F", "T2", "ST", "TT", "TT2", "Unrelated", "01000000-TM", "X"
        };
        bool ready = false;

        void SetUp() override
        {
            for (const auto& name : names) ASSERT_FALSE(raw.SectionExists(name)) << name.c_str();
            store.Reset();
            ready = true;
        }

        void Load()
        {
            store.Load(doc);
            history.clear();
            notifications.clear();
            store.History = [](Delta&& delta) { history.push_back(std::move(delta)); };
            store.Notify = [](const Changes& changes) { notifications.push_back(changes); };
        }

        void TearDown() override
        {
            if (!ready) return;
            store.History = nullptr;
            store.Notify = nullptr;
            store.Reset();
            store.SetDescriptors({});
            CINIOrderTracker::Clear(&descriptors);
            for (const auto& name : names) doc.DeleteSection(name);
            CINIOrderTracker::Clear(&doc);
            history.clear();
            notifications.clear();
        }

        void Seed()
        {
            doc.WriteString("TeamTypes", "77", "T");
            doc.WriteString("ScriptTypes", "0", "S");
            doc.WriteString("TaskForces", "3", "F");
            doc.WriteString("T", "Name", "Convoy");
            doc.WriteString("T", "Script", "S");
            doc.WriteString("T", "Tag", "G");
            doc.WriteString("T", "TaskForce", "F");
            doc.WriteString("T", "Priority", "007");
            doc.WriteString("T", "Full", "True");
            doc.WriteString("T", "Mod.F", "a,,");
            doc.WriteString("S", "Name", "Patrol");
            doc.WriteString("S", "1", "3,196610");
            doc.WriteString("S", "4", "201,foo,bar,mod");
            doc.WriteString("S", "12", "7,0");
            doc.WriteString("F", "0", "04,MTNK");
            doc.WriteString("F", "2", "3,E1");
            doc.WriteString("Tags", "G", "1,Gate,R");
            doc.WriteString("Tags", "G2", "0,Spare,R");
            doc.WriteString("Triggers", "R", "Neutral,<none>,Spawn,0,1,1,1,0,ext,");
            doc.WriteString("Events", "R", "2,1,2,3,4,13,0,5");
            doc.WriteString("Actions", "R", "1,4,1,T,0,0,0,0,A,custom");
            doc.WriteString("AITriggerTypes", "A", "Build,T,<all>,3,0,E1,01000000FFFFFFFF000000000000000000000000000000000000000000000000,012.123456789,0,12,1,0,1,0,T,1,0,1,tail");
            doc.WriteString("AITriggerTypesEnable", "A", "TRUE");
            Load();
        }
    };

    TEST_F(LogicDocument, CombinedEditorCloneOnlyRebindsCurrentTeamAndUndoesTogether)
    {
        Seed();
        ASSERT_TRUE(store.Clone(Kind::Team, "T", "T2", "Other"));
        auto owner = store.Get<Team>("T");
        auto other = store.Get<Team>("T2");
        ASSERT_EQ(TeamLink<Script>::Count(store, "S"), 2);
        history.clear();
        notifications.clear();
        ASSERT_TRUE(TeamLink<Script>::Create(store, owner->Id, "ST", "Copy", true));
        EXPECT_EQ(owner->Script, "ST");
        EXPECT_EQ(other->Script, "S");
        EXPECT_EQ(owner->TaskForce, "F");
        ASSERT_EQ(history.size(), 1u);
        ASSERT_EQ(notifications.size(), 1u);
        auto copy = store.Get<Script>("ST");
        ASSERT_TRUE(copy);
        ASSERT_EQ(copy->Lines.size(), 3u);
        EXPECT_EQ(copy->Lines[0].Argument, store.Get<Script>("S")->Lines[0].Argument);
        EXPECT_EQ(TeamLink<Script>::Count(store, "S"), 1);
        store.Restore(history.front());
        EXPECT_FALSE(store.Get<Script>("ST"));
        EXPECT_EQ(store.Get<Team>("T")->Script, "S");
        EXPECT_EQ(TeamLink<Script>::Count(store, "S"), 2);
    }

    TEST_F(LogicDocument, CombinedEditorDetachCreateAndRejectStaleTarget)
    {
        Seed();
        auto team = store.Get<Team>("T");
        auto original = store.Get<TaskForce>("F");
        ASSERT_TRUE(TeamLink<TaskForce>::Detach(store, team->Id, original->Id, false));
        EXPECT_TRUE(team->TaskForce.empty());
        EXPECT_EQ(store.Get<TaskForce>("F"), original);
        EXPECT_FALSE(TeamLink<TaskForce>::Create(store, team->Id, "X", "Copy", true));
        EXPECT_FALSE(store.Get<TaskForce>("X"));
        ASSERT_TRUE(TeamLink<TaskForce>::Create(store, team->Id, "X", "New", false));
        EXPECT_EQ(team->TaskForce, "X");
        EXPECT_EQ(team->Script, "S");
        EXPECT_TRUE(store.Get<TaskForce>("X")->Members.empty());
        EXPECT_FALSE(TeamLink<TaskForce>::Detach(store, team->Id, original->Id, true));
        EXPECT_TRUE(store.Get<TaskForce>("F"));
        EXPECT_EQ(team->TaskForce, "X");
        store.FlushAll();
        EXPECT_EQ(FString(raw.GetString("T", "TaskForce")), "X");
    }

    TEST_F(LogicDocument, CombinedEditorRepairsMissingTargetAndRejectsReusedHandles)
    {
        Seed();
        const auto owner = store.Get<Team>("T")->Id;
        const auto previous = store.Get<Script>("S")->Id;
        ASSERT_TRUE(store.Remove(previous));
        ASSERT_FALSE(store.Related(owner, Field::TeamScript));
        ASSERT_EQ(store.Get<Team>("T")->Script, "S");
        history.clear();
        EXPECT_FALSE(TeamLink<Script>::Create(store, owner, "F", "Taken", false));
        ASSERT_TRUE(TeamLink<Script>::Create(store, owner, "S", "Repaired", false));
        const auto repaired = store.Related(owner, Field::TeamScript);
        ASSERT_TRUE(repaired);
        EXPECT_EQ(repaired->Name, "Repaired");
        EXPECT_FALSE(TeamLink<Script>::Detach(store, owner, previous, true));
        EXPECT_EQ(store.Related(owner, Field::TeamScript), repaired);
        ASSERT_EQ(history.size(), 1u);
        store.Restore(history.front());
        EXPECT_FALSE(store.Related(owner, Field::TeamScript));
        EXPECT_EQ(store.Get<Team>("T")->Script, "S");
    }

    TEST_F(LogicDocument, CombinedEditorDeleteSharedObjectClearsAllKnownLinks)
    {
        Seed();
        ASSERT_TRUE(store.Clone(Kind::Team, "T", "T2", "Other"));
        auto owner = store.Get<Team>("T");
        auto target = store.Get<TaskForce>("F");
        ASSERT_EQ(TeamLink<TaskForce>::Count(store, "F"), 2);
        history.clear();
        ASSERT_TRUE(TeamLink<TaskForce>::Detach(store, owner->Id, target->Id, true));
        EXPECT_FALSE(store.Get<TaskForce>("F"));
        EXPECT_TRUE(owner->TaskForce.empty());
        EXPECT_TRUE(store.Get<Team>("T2")->TaskForce.empty());
        EXPECT_EQ(store.Get<Team>("T2")->Script, "S");
        ASSERT_EQ(history.size(), 1u);
        store.Restore(history.front());
        EXPECT_TRUE(store.Get<TaskForce>("F"));
        EXPECT_EQ(TeamLink<TaskForce>::Count(store, "F"), 2);
    }

    TEST_F(LogicDocument, CombinedEditorDeleteClearsTypedTriggerReferencesOnly)
    {
        Seed();
        descriptors.WriteString("ParamTypes", "S", "Script,501");
        descriptors.WriteString("NewParamTypes", "501", "ScriptTypes,map");
        descriptors.WriteString("EventsRA2", "1", "Event,S,0");
        descriptors.WriteString("ActionsRA2", "4", "Action,0,S,S,0,0,0,0");
        store.SetDescriptors(DescribeReferences(descriptors, [](const char* name) -> FString { return name; }));
        doc.WriteString("Events", "R", "2,1,2,S,S,13,0,5");
        doc.WriteString("Actions", "R", "1,4,1,S,S,S,0,0,A,custom");
        const auto owner = store.Get<Team>("T");
        const auto script = store.Get<Script>("S");
        ASSERT_EQ(store.References(Kind::Script, "S").size(), 4u);
        ASSERT_EQ(TeamLink<Script>::Count(store, "S"), 1);
        history.clear();
        notifications.clear();
        ASSERT_TRUE(TeamLink<Script>::Detach(store, owner->Id, script->Id, true));
        ASSERT_EQ(history.size(), 1u);
        ASSERT_EQ(notifications.size(), 1u);
        EXPECT_TRUE(owner->Script.empty());
        EXPECT_FALSE(store.Get<Script>("S"));
        const auto trigger = store.Get<Trigger>("R");
        ASSERT_EQ(trigger->Events.size(), 2u);
        ASSERT_EQ(trigger->Actions.size(), 1u);
        EXPECT_EQ(trigger->Events[0].Params[1], "<none>");
        EXPECT_EQ(trigger->Events[0].Params[2], "S");
        EXPECT_EQ(trigger->Actions[0].Params[1], "<none>");
        EXPECT_EQ(trigger->Actions[0].Params[2], "<none>");
        EXPECT_EQ(trigger->Actions[0].Params[3], "S");
        EXPECT_TRUE(store.References(Kind::Script, "S").empty());
        store.Restore(history.front());
        EXPECT_EQ(store.References(Kind::Script, "S").size(), 4u);
        EXPECT_EQ(store.Get<Team>("T")->Script, "S");
        EXPECT_EQ(store.Get<Trigger>("R")->Actions[0].Params[1], "S");
    }

    TEST_F(LogicDocument, SingleDocumentSharedIdentityAndSelectiveMaterialization)
    {
        Seed();
        auto t = store.Get<Team>("T");
        ASSERT_TRUE(t);
        ASSERT_EQ(t->Priority, 7);
        ASSERT_TRUE(t->Full);
        const auto serial = t->Id;
        const auto& rows = store.Sorted(Kind::Team);
        ASSERT_EQ(rows.size(), 1u);
        ASSERT_EQ(rows.front().get(), t.get());
        EXPECT_EQ(store.References(Kind::Team, "T").size(), 2u);
        EXPECT_EQ(store.References(Kind::Script, "S").size(), 1u);
        EXPECT_EQ(store.References(Kind::TaskForce, "F").size(), 1u);
        const auto listVersion = store.ListVersion(Kind::Team);
        const auto display = t->DisplayVersion;
        EXPECT_TRUE(store.Modify<Team>("T", [](auto& v) { v.Max = 30; }));
        EXPECT_EQ(store.ListVersion(Kind::Team), listVersion);
        EXPECT_EQ(t->DisplayVersion, display);
        EXPECT_TRUE(store.Modify<Team>("T", [](auto& v) { v.Name = "Guard"; }));
        EXPECT_NE(t->DisplayVersion, display);
        EXPECT_EQ(rows.front()->DisplayName, "T (Guard)");
        EXPECT_EQ(store.Resolve(serial).get(), t.get());
        EXPECT_STREQ(raw.GetString("T", "Name"), "Convoy");
        ASSERT_TRUE(store.Modify<Script>("S", [](auto& v) { v.Name = "Patrol2"; }));
        EXPECT_STREQ(doc.GetString("TeamTypes", "77"), "T");
        EXPECT_STREQ(raw.GetString("T", "Name"), "Convoy");
        EXPECT_STREQ(doc.GetString("T", "Name"), "Guard");
        EXPECT_STREQ(raw.GetString("S", "Name"), "Patrol");
        EXPECT_STREQ(raw.GetString("T", "Full"), "True");
        EXPECT_STREQ(raw.GetString("T", "Priority"), "007");
        EXPECT_STREQ(raw.GetString("T", "Mod.F"), "a,,");
        EXPECT_EQ(raw.GetInteger("T", "Max"), 30);
        MapObjects::BeforeDocument(&doc);
        EXPECT_STREQ(raw.GetString("S", "Name"), "Patrol2");
    }

    TEST_F(LogicDocument, TriggerMultiWindowMultipleTagsAndPartialExternalWrite)
    {
        Seed();
        auto first = store.Edit<Trigger>("R");
        auto other = store.Edit<Trigger>("R");
        ASSERT_TRUE(first);
        ASSERT_EQ(first.get(), other.get());
        ASSERT_EQ(first->Events.size(), 2u);
        EXPECT_TRUE(first->Events[0].P3Enabled);
        EXPECT_EQ(first->Events[0].Params[2], "4");
        ASSERT_EQ(first->Actions.size(), 1u);
        EXPECT_EQ(first->Tag, "G");
        EXPECT_EQ(store.References(Kind::Trigger, "R").size(), 2u);
        const auto event = first->Events.back().Serial;
        first->Events.insert(first->Events.begin(), {"2", false, {"0", "9"}});
        first->Name = "Joined";
        first->TagName = "Changed";
        first->Save();
        EXPECT_EQ(other->Name, "Joined");
        EXPECT_EQ(other->EventCount, 3);
        EXPECT_EQ(other->Events.back().Serial, event);
        EXPECT_EQ(store.Get<Tag>("G")->Name, "Changed");
        EXPECT_EQ(store.Get<Tag>("G2")->Name, "Spare");
        EXPECT_STREQ(raw.GetString("Events", "R"), "2,1,2,3,4,13,0,5");
        EXPECT_STREQ(doc.GetString("Triggers", "R"), "Neutral,<none>,Joined,0,1,1,1,0,ext,");
        EXPECT_STREQ(raw.GetString("Events", "R"), "2,1,2,3,4,13,0,5");
        auto previous = first->Id;
        doc.WriteString("Actions", "R", "1,53,2,Z,0,0,0,0,A");
        EXPECT_EQ(first->Id, previous);
        EXPECT_EQ(first->Events.size(), 3u);
        EXPECT_EQ(first->Events.back().Serial, event);
        EXPECT_EQ(first->Actions.front().Params[1], "Z");
        EXPECT_EQ(first->TagName, "Changed");
        store.Remove(Kind::Tag, "G");
        EXPECT_EQ(first->Tag, "G2");
        EXPECT_EQ(first->TagName, "Spare");
        EXPECT_TRUE(store.Remove(first->Id));
        first->Name = "stale";
        first->Save();
        EXPECT_FALSE(store.Get<Trigger>("R"));
        EXPECT_FALSE(doc.KeyExists("Triggers", "R"));
        EXPECT_FALSE(doc.KeyExists("Events", "R"));
        EXPECT_FALSE(doc.KeyExists("Actions", "R"));
    }

    TEST_F(LogicDocument, SparseScriptMoveCloneAndTypedTaskforce)
    {
        Seed();
        auto lines = store.Get<Script>("S");
        ASSERT_EQ(lines->Lines.size(), 3u);
        EXPECT_EQ(lines->Lines[1].Extra.value(), "bar");
        const auto first = lines->Lines[0].Serial;
        EXPECT_EQ(LOWORD(lines->Lines[0].Number), 2);
        EXPECT_EQ(HIWORD(lines->Lines[0].Number), 3);
        ASSERT_TRUE(store.Modify<Script>("S", [](auto& s) { s.Name = "Route"; }));
        EXPECT_STREQ(doc.GetString("S", "4"), "201,foo,bar,mod");
        EXPECT_FALSE(doc.KeyExists("S", "0"));
        ASSERT_TRUE(store.Modify<Script>("S", [](auto& s) {
            std::swap(s.Lines[0], s.Lines[1]);
            for (size_t i = 0; i < s.Lines.size(); ++i) s.Lines[i].Slot = i;
        }));
        EXPECT_EQ(lines->Lines[1].Serial, first);
        EXPECT_STREQ(doc.GetString("S", "0"), "201,foo,bar,mod");
        EXPECT_STREQ(doc.GetString("S", "1"), "3,196610");
        ASSERT_TRUE(store.Clone(Kind::Script, "S", "ST", "Copy"));
        EXPECT_NE(store.Get<Script>("ST")->Lines[1].Serial, first);
        EXPECT_STREQ(doc.GetString("ST", "0"), "201,foo,bar,mod");
        auto tf = store.Get<TaskForce>("F");
        ASSERT_EQ(tf->Members.size(), 2u);
        EXPECT_EQ(tf->Members[0].Count, 4);
        EXPECT_EQ(tf->Members[1].Slot, 2);
        store.Modify<TaskForce>("F", [](auto& v) { v.Members[1].Count = 25; });
        EXPECT_STREQ(doc.GetString("F", "0"), "04,MTNK");
        EXPECT_STREQ(doc.GetString("F", "2"), "25,E1");
    }

    TEST_F(LogicDocument, AIComparatorWeightAndEnableRoundTrip)
    {
        Seed();
        const auto ai = store.Edit<AITrigger>("A");
        ASSERT_TRUE(ai);
        EXPECT_TRUE(ai->Enabled);
        EXPECT_EQ(ai->Comparator[0], 1);
        EXPECT_EQ(ai->Comparator[1], -1);
        ai->Name = "Alias";
        ai->Comparator[0] = 513;
        ai->Enabled = false;
        ai->Save();
        EXPECT_TRUE(raw.KeyExists("AITriggerTypesEnable", "A"));
        EXPECT_FALSE(doc.KeyExists("AITriggerTypesEnable", "A"));
        EXPECT_STREQ(doc.GetString("AITriggerTypes", "A"), "Alias,T,<all>,3,0,E1,01020000FFFFFFFF000000000000000000000000000000000000000000000000,012.123456789,0,12,1,0,1,0,T,1,0,1,tail");
        auto id = ai->Id;
        Load();
        EXPECT_FALSE(store.Resolve(id));
        EXPECT_EQ(store.Get<AITrigger>("A")->Comparator[0], 513);
    }
}

namespace
{
    TEST_F(LogicDocument, DeleteReuseUndoRedoAndBatchNotifications)
    {
        Seed();
        auto t = store.Get<Team>("T");
        const auto s = store.Get<Script>("S")->Id;
        const auto line = store.Get<Script>("S")->Lines[0].Serial;
        {
            Batch batch;
            EXPECT_TRUE(store.Remove(s));
            EXPECT_TRUE(store.Modify<Team>("T", [](auto& team) { team.Script = "ST"; }));
            EXPECT_TRUE(store.Modify<Team>("T", [](auto& team) { team.Priority = 2; }));
            Script next;
            next.ID = "S";
            next.Name = "Replacement";
            EXPECT_TRUE(store.Put(next));
        }
        ASSERT_EQ(history.size(), 1u);
        EXPECT_EQ(history.front().Before.size(), 2u);
        EXPECT_EQ(notifications.size(), 1u);
        EXPECT_FALSE(store.Resolve(s));
        EXPECT_FALSE(store.Remove(s));
        EXPECT_TRUE(store.References(Kind::Script, "S").empty());
        EXPECT_EQ(store.References(Kind::Script, "ST").size(), 1u);
        auto other = store.Get<Script>("S")->Id;
        store.FlushAll();
        EXPECT_FALSE(raw.KeyExists("S", "1"));
        auto redo = store.Restore(history.front());
        EXPECT_TRUE(store.Resolve(s));
        EXPECT_FALSE(store.Resolve(other));
        EXPECT_EQ(t->Priority, 7);
        EXPECT_EQ(t->Script, "S");
        EXPECT_EQ(store.Get<Script>("S")->Lines[0].Serial, line);
        EXPECT_EQ(store.References(Kind::Script, "S").size(), 1u);
        EXPECT_STREQ(doc.GetString("S", "1"), "3,196610");
        store.Restore(redo);
        EXPECT_TRUE(store.Resolve(other));
        EXPECT_EQ(t->Priority, 2);
        EXPECT_EQ(t->Script, "ST");
        EXPECT_EQ(history.size(), 1u);
    }

    TEST_F(LogicDocument, ExternalBatchRebuildKeepsUnchangedObjectsAndDynamicSections)
    {
        Seed();
        auto team = store.Get<Team>("T");
        auto script = store.Get<Script>("S");
        auto line = script->Lines[1].Serial;
        auto version = team->Revision;
        {
            MapObjects::IniBatch edit;
            doc.DeleteSection("TeamTypes");
            doc.WriteString("TeamTypes", "77", "T");
            doc.WriteString("TT", "Name", "Forward");
            doc.WriteString("TeamTypes", "88", "TT");
            doc.WriteString("S", "0", "1,4");
        }
        EXPECT_EQ(team.get(), store.Get<Team>("T").get());
        EXPECT_EQ(version, team->Revision);
        ASSERT_EQ(script->Lines.size(), 4u);
        EXPECT_EQ(script->Lines[2].Serial, line);
        ASSERT_TRUE(store.Get<Team>("TT"));
        EXPECT_EQ(store.Get<Team>("TT")->Name, "Forward");
        EXPECT_TRUE(history.empty());
        auto section = raw.GetSection("T");
        ASSERT_TRUE(section);
        store.Modify<Team>("T", [](auto& t) { t.Max = 31; });
        EXPECT_EQ(doc.GetInteger(section, "Max"), 31);
        doc.WriteString(section, "Name", "New");
        EXPECT_EQ(team->Name, "New");
        doc.DeleteKey("TeamTypes", "77");
        EXPECT_FALSE(store.Resolve(team->Id));
        EXPECT_TRUE(raw.SectionExists("T"));
    }

    TEST_F(LogicDocument, ColorAndAnnotationAreSharedAndSurviveReload)
    {
        Seed();
        const auto ai = store.Get<AITrigger>("A");
        const auto id = ai->Id;
        store.SetColor("A", RGB(1, 127, 53));
        store.SetAnnotation("A", "annotation");
        EXPECT_EQ(ai->Color, RGB(1, 127, 53));
        EXPECT_FALSE(raw.SectionExists("FA2spColors"));
        EXPECT_STREQ(doc.GetString("FA2spColors", "A"), "1,127,53");
        EXPECT_STREQ(doc.GetString("TriggerAnnotations", "A"), "annotation");
        store.FlushAll();
        Load();
        EXPECT_FALSE(store.Resolve(id));
        EXPECT_EQ(store.Get<AITrigger>("A")->Color, RGB(1, 127, 53));
        EXPECT_EQ(store.Get<AITrigger>("A")->Annotation, "annotation");
        doc.WriteString("FA2spColors", "A", "7,0,0");
        EXPECT_EQ(store.Get<AITrigger>("A")->Color, RGB(7, 0, 0));
    }

    TEST_F(LogicDocument, NewListedRecordsAreVisibleBeforeWritingTheirIndex)
    {
        doc.WriteString("01000000-TM", "Name", "Unrelated");
        Load();
        auto reserved = store.ReserveID("01000001-TM");
        EXPECT_EQ(store.AvailableID(Kind::Team, false), "01000002-TM");
        Team t;
        t.ID = "TT";
        t.Name = "Unflushed";
        t.Waypoint = "A";
        t.SetRecruitableOnLiberate = -1;
        ASSERT_TRUE(store.Put(t));
        EXPECT_FALSE(raw.SectionExists("TeamTypes"));
        EXPECT_FALSE(raw.SectionExists("TT"));
        EXPECT_EQ(store.Sorted(Kind::Team).size(), 1u);
        EXPECT_STREQ(doc.GetString("TeamTypes", "0"), "TT");
        EXPECT_FALSE(raw.SectionExists("TT"));
        EXPECT_STREQ(doc.GetString("TT", "Name"), "Unflushed");
        EXPECT_STREQ(doc.GetString("TT", "SetRecruitableOnLiberate"), "-1");
        EXPECT_TRUE(store.Clone(Kind::Team, "TT", "TT2", "Next"));
        EXPECT_EQ(store.Get<Team>("TT2")->Priority, 5);
        EXPECT_STREQ(doc.GetString("TeamTypes", "1"), "TT2");
    }

    TEST_F(LogicDocument, InvalidCountsAndUnknownFieldsRemainBounded)
    {
        doc.WriteString("Triggers", "R", "A,<none>,Spawn,0,1,1,1,0");
        doc.WriteString("Events", "R", "2147483647,1,2,3,4");
        doc.WriteString("Actions", "R", "-3,bad");
        Load();
        auto trigger = store.Edit<Trigger>("R");
        ASSERT_TRUE(trigger);
        EXPECT_EQ(trigger->EventCount, 1);
        EXPECT_EQ(trigger->ActionCount, 0);
        trigger->Disabled = true;
        trigger->Save();
        store.FlushAll();
        EXPECT_STREQ(raw.GetString("Events", "R"), "2147483647,1,2,3,4");
        EXPECT_STREQ(raw.GetString("Actions", "R"), "-3,bad");
    }

    TEST_F(LogicDocument, BulkEditDoesNotRepublishUntouchedChoices)
    {
        Load();
        Batch batch;
        for (int i = 0; i < 10000; ++i)
        {
            Tag t;
            t.ID = std::to_string(i);
            t.TriggerID = "Target";
            ASSERT_TRUE(store.Put(t));
        }
        const auto last = store.Get<Tag>("9999");
        const auto previous = last->Revision;
        EXPECT_EQ(store.References(Kind::Trigger, "Target").size(), 10000u);
        EXPECT_TRUE(store.Remove(Kind::Tag, "0"));
        EXPECT_EQ(last->Revision, previous);
        EXPECT_EQ(last.get(), store.Get<Tag>("9999").get());
        EXPECT_EQ(store.References(Kind::Trigger, "Target").size(), 9999u);
        EXPECT_FALSE(raw.SectionExists("Tags"));
    }

    TEST_F(LogicDocument, DescriptorReferencesSurviveRenameMoveAndTargetRecreation)
    {
        Seed();
        descriptors.WriteString("ParamTypes", "G", "Tag,11");
        descriptors.WriteString("ParamTypes", "T", "Task,501");
        descriptors.WriteString("ParamTypes", "W", "Point,1");
        descriptors.WriteString("ParamTypes", "R", "Trigger,9");
        descriptors.WriteString("NewParamTypes", "501", "TeamTypes,map");
        descriptors.WriteString("EventsRA2", "1", "Event,G,W");
        descriptors.WriteString("EventsRA2", "13", "Event,0,R");
        descriptors.WriteString("ActionsRA2", "4", "Action,0,T,0,0,0,0,1");
        descriptors.WriteString("ScriptsRA2", "3", "Move,M");
        descriptors.WriteString("ScriptParams", "M", "Low,1,High,1");
        store.SetDescriptors(DescribeReferences(descriptors, [](const char* name) -> FString { return name; }));
        doc.WriteString("Events", "R", "2,1,2,G,002,13,0,Missing");
        auto source = store.Get<Trigger>("R");
        ASSERT_TRUE(source);
        EXPECT_EQ(store.References(Kind::Tag, "G").size(), 2u);
        EXPECT_EQ(store.References(Kind::Team, "T").size(), 3u);
        EXPECT_EQ(store.References(Kind::Trigger, "Missing").size(), 1u);
        auto& exact = store.References(Kind::Waypoint, "002");
        ASSERT_EQ(exact.size(), 1u);
        EXPECT_EQ(exact.front().Param, 2);
        EXPECT_EQ(exact.front().Where, Field::Event);
        EXPECT_EQ(store.Resolve(exact.front().From), source);
        ASSERT_EQ(store.References(Kind::Waypoint, "2").size(), 1u);
        EXPECT_EQ(store.References(Kind::Waypoint, "2").front().Where, Field::ScriptLine);
        ASSERT_EQ(store.References(Kind::Waypoint, "3").size(), 1u);
        EXPECT_EQ(store.References(Kind::Waypoint, "3").front().Param, 1);
        ASSERT_EQ(store.References(Kind::Waypoint, "0").size(), 1u);
        EXPECT_EQ(store.References(Kind::Waypoint, "0").front().Param, 6);
        const auto handle = source->Id;
        store.Modify<Trigger>("R", [](auto& t) { t.Name = "Name"; });
        EXPECT_FALSE(notifications.back().begin()->second.Links);
        EXPECT_EQ(store.Resolve(exact.front().From)->DisplayName, "R (Name)");
        store.Modify<Trigger>("R", [](auto& t) { std::swap(t.Events[0], t.Events[1]); });
        EXPECT_TRUE(notifications.back().begin()->second.Links);
        EXPECT_EQ(store.References(Kind::Trigger, "Missing").front().Line, 0);
        Trigger target;
        target.ID = "Missing";
        ASSERT_TRUE(store.Put(target));
        ASSERT_TRUE(store.Remove(Kind::Trigger, target.ID));
        ASSERT_TRUE(store.Put(target));
        EXPECT_EQ(store.References(Kind::Trigger, target.ID).front().From, handle);
        ASSERT_TRUE(store.Remove(handle));
        EXPECT_TRUE(store.References(Kind::Trigger, target.ID).empty());
        EXPECT_TRUE(store.References(Kind::Waypoint, "002").empty());
    }

    TEST_F(LogicDocument, NameChangeDoesNotDirtySiblingSectionsOrRecreateEditorRows)
    {
        Seed();
        auto editor = store.Edit<Trigger>("R");
        const auto* row = &editor->Actions[0];
        editor->Name = "Updated";
        editor->Save();
        EXPECT_EQ(&editor->Actions[0], row);
        EXPECT_TRUE(store.Dirty("Triggers"));
        EXPECT_FALSE(store.Dirty("Events"));
        EXPECT_FALSE(store.Dirty("Actions"));
        editor->Actions[0].Params[1] = "T2";
        editor->Save();
        EXPECT_TRUE(store.Dirty("Actions"));
        EXPECT_FALSE(store.Dirty("Events"));
        EXPECT_STREQ(doc.GetString("Actions", "R"), "1,4,1,T2,0,0,0,0,A,custom");
        EXPECT_TRUE(store.Dirty("Triggers"));
        EXPECT_EQ(history.size(), 2u);
    }

    TEST_F(LogicDocument, ExplicitPublicationWithinScriptAndRawListChangesKeepPendingBodies)
    {
        Seed();
        const auto t = store.Get<Team>("T");
        Batch script(store);
        store.Modify<Team>("T", [](auto& team) { team.Name = "Fresh"; });
        store.Modify<Script>("S", [](auto& script) { script.Name = "Script"; });
        EXPECT_TRUE(history.empty());
        store.Publish();
        ASSERT_EQ(history.size(), 1u);
        EXPECT_EQ(history.front().Before.size(), 2u);
        const auto version = t->Revision;
        doc.WriteString("TeamTypes", "0", "T2");
        EXPECT_EQ(t->Revision, version);
        EXPECT_STREQ(raw.GetString("T", "Name"), "Convoy");
        EXPECT_EQ(store.Get<Team>("T")->Name, "Fresh");
        EXPECT_TRUE(store.Dirty("T"));
        doc.WriteString("TeamTypes", "100", "T2");
        const auto& rows = store.ListedRows(Kind::Team);
        ASSERT_EQ(rows.size(), 3u);
        EXPECT_EQ(rows[0]->ID, "T2");
        EXPECT_EQ(rows[1]->ID, "T");
        EXPECT_EQ(rows[2]->ID, "T2");
        EXPECT_EQ(rows[0], rows[2]);
        store.Restore(history.front());
        EXPECT_EQ(t->Name, "Convoy");
    }

    TEST_F(LogicDocument, RawMembershipRemovalKeepsDirtyIndependentSectionAndExtensionKeys)
    {
        Seed();
        ASSERT_TRUE(store.Modify<Team>("T", [](auto& t) { t.Name = "Pending"; }));
        EXPECT_TRUE(store.Dirty("T"));
        doc.DeleteKey("TeamTypes", "77");
        EXPECT_FALSE(store.Get<Team>("T"));
        EXPECT_FALSE(store.RemovedSection("T"));
        EXPECT_STREQ(doc.GetString("T", "Name"), "Pending");
        EXPECT_STREQ(doc.GetString("T", "Mod.F"), "a,,");
        Team adopted;
        adopted.ID = "T";
        adopted.Name = "Adopted";
        ASSERT_TRUE(store.Put(adopted));
        EXPECT_STREQ(doc.GetString("T", "Name"), "Adopted");
        EXPECT_STREQ(doc.GetString("T", "Mod.F"), "a,,");
        auto version = store.SectionListVersion();
        ASSERT_TRUE(store.Remove(Kind::Team, "T"));
        EXPECT_TRUE(store.RemovedSection("T"));
        EXPECT_GT(store.SectionListVersion(), version);
        store.FlushAll();
        EXPECT_FALSE(raw.SectionExists("T"));
    }

    TEST_F(LogicDocument, ReservedSectionIsNeverConsumedByAMalformedList)
    {
        Seed();
        doc.WriteString("TeamTypes", "9", "Tags");
        ASSERT_TRUE(store.Get<Team>("Tags"));
        EXPECT_FALSE(store.Modify<Team>("Tags", [](auto& t) { t.Name = "Bad"; }));
        EXPECT_TRUE(store.Remove(Kind::Team, "Tags"));
        store.FlushAll();
        EXPECT_STREQ(raw.GetString("Tags", "G"), "1,Gate,R");
        EXPECT_FALSE(raw.KeyExists("TeamTypes", "9"));
        Team collision;
        collision.ID = "Units";
        EXPECT_FALSE(store.Put(collision));
        doc.WriteString("TeamTypes", "10", "TT");
        ASSERT_TRUE(store.Get<Team>("TT")->Original->Missing);
        ASSERT_TRUE(store.Modify<Team>("TT", [](auto& t) { t.Name = "Restored"; }));
        EXPECT_FALSE(store.Get<Team>("TT")->Original);
        EXPECT_STREQ(doc.GetString("TT", "Name"), "Restored");
    }

    TEST_F(LogicDocument, TextChangesAdvanceVersionEvenForEquivalentValuesAndOrphanRows)
    {
        Seed();
        auto version = store.SectionVersion("Events");
        doc.WriteString("Events", "R", "02,1,2,3,4,13,0,5");
        EXPECT_GT(store.SectionVersion("Events"), version);
        EXPECT_EQ(store.Get<Trigger>("R")->EventCount, 2);
        version = store.SectionVersion("Events");
        doc.WriteString("Events", "Missing", "0");
        EXPECT_GT(store.SectionVersion("Events"), version);
        EXPECT_FALSE(store.Get<Trigger>("Missing"));
    }

    TEST_F(LogicDocument, PendingBodyDeletionDoesNotInvalidateASectionInsideAPointerRead)
    {
        Seed();
        auto* section = doc.GetSection("T");
        ASSERT_NE(section, nullptr);
        ASSERT_TRUE(store.Remove(Kind::Team, "T"));
        EXPECT_EQ(doc.TryGetString(section, "Name"), nullptr);
        EXPECT_STREQ(doc.GetString(section, "Name", "missing"), "missing");
        EXPECT_EQ(doc.GetInteger(section, "Priority", -9), -9);
        EXPECT_FALSE(doc.GetBool(section, "Full", false));
        doc.WriteString(section, "Name", "Unlisted");
        EXPECT_STREQ(doc.GetString("T", "Name"), "Unlisted");
        EXPECT_FALSE(raw.KeyExists("T", "Mod.F"));
        EXPECT_FALSE(store.Get<Team>("T"));
    }

    TEST_F(LogicDocument, ReplacingINIRetainsIdentityAndDetectsOmittedBodies)
    {
        Seed();
        auto original = store.Get<Team>("T");
        ASSERT_TRUE(store.Modify<Team>("T", [](auto& t) { t.Name = "Unsaved"; }));
        auto script = store.Get<Script>("S");
        std::string text = "[TeamTypes]\r\n77=T\r\n[ScriptTypes]\r\n0=S\r\n[S]\r\nName=Replaced\r\n";
        doc.LoadINIExt(reinterpret_cast<uint8_t*>(text.data()), text.size(), nullptr, true, true, false);
        EXPECT_EQ(store.Get<Team>("T"), original);
        ASSERT_TRUE(original->Original && original->Original->Missing);
        EXPECT_TRUE(original->Name.empty());
        EXPECT_EQ(store.Get<Script>("S"), script);
        EXPECT_EQ(script->Name, "Replaced");
        EXPECT_TRUE(script->Lines.empty());
        EXPECT_FALSE(store.Get<TaskForce>("F"));
        EXPECT_TRUE(store.All(Kind::Tag).empty());
        EXPECT_FALSE(store.Dirty());
    }

    TEST_F(LogicDocument, ComboLabelsReadTheLiveObjectAndKeepExplicitText)
    {
        Seed();
        const auto team = store.Get<Team>("T");
        ASSERT_NE(team, nullptr);
        VCBItemEntry choice;
        choice.Bind(team, false);
        VCBItemEntry empty("<none>");
        EXPECT_EQ(choice.Text(), "T (Convoy)");
        EXPECT_EQ(&choice.Text(), &team->DisplayName);
        EXPECT_TRUE(store.Modify<Team>("T", [](auto& t) { t.Name = "Escort"; }));
        EXPECT_EQ(choice.Text(), "T (Escort)");
        EXPECT_EQ(empty.Text(), "<none>");
        choice.Bind(team, true);
        EXPECT_EQ(choice.Text(), "T - Escort");
        choice.Bind(team, false);
        EXPECT_EQ(choice.Text(), "T (Escort)");
    }

    TEST_F(LogicDocument, NativeChoicesShareNamesAndKeepINIOrdering)
    {
        doc.WriteString("Tags", "Z", "0,Gate,R");
        doc.WriteString("Tags", "AA", "1,Long,R");
        doc.WriteString("Tags", "A", "2,First,R");
        Load();
        const auto& rows = store.ListedRows(Kind::Tag);
        ASSERT_EQ(rows.size(), 3u);
        EXPECT_EQ(rows[0]->ID, "A");
        EXPECT_EQ(rows[1]->ID, "Z");
        EXPECT_EQ(rows[2]->ID, "AA");
        EXPECT_EQ(store.Sorted(Kind::Tag)[1]->ID, "AA");
        EXPECT_TRUE(store.Modify<Tag>("Z", [](auto& tag) { tag.Name = "Renamed"; }));
        EXPECT_EQ(rows[1]->DisplayName, "Z (Renamed)");
        EXPECT_STREQ(raw.GetString("Tags", "Z"), "0,Gate,R");
        EXPECT_TRUE(store.Remove(Kind::Tag, "Z"));
        ASSERT_EQ(store.ListedRows(Kind::Tag).size(), 2u);
        EXPECT_EQ(store.ListedRows(Kind::Tag)[1]->ID, "AA");
    }

    TEST_F(LogicDocument, AllocationAvoidsRawOrphansDraftsAndHighExplicitIDs)
    {
        Seed();
        doc.WriteString("Actions", "01000000-TR", "0");
        store.Modify<Trigger>("R", [](auto& t) { t.Actions.clear(); });
        auto reserved = store.ReserveID("01000001-TR");
        EXPECT_EQ(store.AvailableID(Kind::Trigger, false), "01000002-TR");
        reserved.reset();
        EXPECT_EQ(store.AvailableID(Kind::Trigger, false), "01000001-TR");
        EXPECT_EQ(store.AvailableID(Kind::Team, true), "01000000-TM");
        Team team;
        team.ID = "01002000-TM";
        ASSERT_TRUE(store.Put(team));
        EXPECT_EQ(store.AvailableID(Kind::Team, true), "01002001-TM");
    }

    TEST_F(LogicDocument, AvailableIDsDoNotDependOnFlushingDeletedBodiesOrTriggerParts)
    {
        doc.WriteString("TeamTypes", "2", "01000000-TM");
        doc.WriteString("01000000-TM", "Name", "Old");
        doc.WriteString("01000000-TM", "Mod.Old", "1");
        doc.WriteString("Triggers", "01000000-TR", "Neutral,<none>,Old,0,1,1,1,0");
        doc.WriteString("Events", "01000000-TR", "0");
        doc.WriteString("Actions", "01000000-TR", "0");
        Load();
        const auto previous = store.Get<Team>("01000000-TM")->Id;
        ASSERT_TRUE(store.Remove(previous));
        ASSERT_TRUE(store.Remove(Kind::Trigger, "01000000-TR"));
        for (bool sequential : {false, true})
        {
            EXPECT_EQ(store.AvailableID(Kind::Team, sequential), "01000000-TM");
            EXPECT_EQ(store.AvailableID(Kind::Trigger, sequential), "01000000-TR");
        }
        EXPECT_TRUE(raw.SectionExists("01000000-TM"));
        EXPECT_TRUE(raw.KeyExists("Actions", "01000000-TR"));
        Team replacement;
        replacement.ID = store.AvailableID(Kind::Team, false);
        replacement.Name = "Replacement";
        ASSERT_TRUE(store.Put(replacement));
        EXPECT_FALSE(store.Resolve(previous));
        store.FlushAll();
        EXPECT_STREQ(raw.GetString("01000000-TM", "Name"), "Replacement");
        EXPECT_FALSE(raw.KeyExists("01000000-TM", "Mod.Old"));
        EXPECT_EQ(store.AvailableID(Kind::Trigger, true), "01000000-TR");
    }

    TEST_F(LogicDocument, DraftsReleaseOnlyTheirOwnIDsAndCannotLeakAcrossMaps)
    {
        Load();
        auto original = store.ReserveID("01000000-TM");
        auto copy = original;
        auto another = store.ReserveID(*original);
        auto high = store.ReserveID("01000999-TM");
        EXPECT_EQ(store.AvailableID(Kind::Team, true), "01001000-TM");
        high.reset();
        original.reset();
        another.reset();
        EXPECT_EQ(store.AvailableID(Kind::Team, false), "01000001-TM");
        EXPECT_EQ(store.AvailableID(Kind::Team, true), "01000001-TM");
        copy.reset();
        EXPECT_EQ(store.AvailableID(Kind::Team, false), "01000000-TM");
        auto previous = store.ReserveID("01000000-TM");
        store.Load(doc);
        EXPECT_EQ(store.AvailableID(Kind::Team, false), "01000000-TM");
        auto next = store.ReserveID(*previous);
        previous.reset();
        EXPECT_EQ(store.AvailableID(Kind::Team, false), "01000001-TM");
    }

    TEST(LogicMapLinks, OverlappingTaggedObjectsAreIndexedByLifetimeAcrossUndo)
    {
        MapObjects::Pool units(MapObjects::Kind::Unit);
        MapObjects::Data row;
        row.TypeID = "MTNK";
        row.Tag = "Gate";
        const auto first = units.Add(row);
        const auto second = units.Add(row);
        ASSERT_EQ(units.Tagged(row.Tag).size(), 2u);
        auto before = units.Record();
        row.Tag = "Other";
        ASSERT_TRUE(units.Edit(second, row));
        ASSERT_TRUE(units.Remove(first));
        auto third = units.Add(row);
        EXPECT_FALSE(units.Resolve(first));
        EXPECT_TRUE(units.Tagged("Gate").empty());
        EXPECT_EQ(units.Tagged("Other").size(), 2u);
        units.Restore(before);
        EXPECT_FALSE(units.Resolve(third));
        EXPECT_TRUE(units.Tagged("Other").empty());
        EXPECT_EQ(units.Tagged("Gate"), (std::vector<MapObjects::Handle>{first, second}));
        units.Reset();
        EXPECT_TRUE(units.Tagged("Gate").empty());
    }

    TEST_F(LogicDocument, AttachmentCyclesIgnoreIncomingChainsAndDoNotRecurse)
    {
        Load();
        Batch batch(store);
        for (int i = 0; i < 4096; ++i)
        {
            Trigger item;
            item.ID = std::to_string(i);
            item.AttachedTrigger = std::to_string(i + 1);
            store.Put(item);
        }
        EXPECT_TRUE(AttachmentCycles(store).empty());
        store.Modify<Trigger>("4095", [](auto& t) { t.AttachedTrigger = "4094"; });
        store.Modify<Trigger>("3", [](auto& t) { t.AttachedTrigger = "3"; });
        EXPECT_EQ(AttachmentCycles(store), (FSet{"3", "4094", "4095"}));
        store.Remove(Kind::Trigger, "4094");
        EXPECT_EQ(AttachmentCycles(store), (FSet{"3"}));
    }

    TEST_F(LogicDocument, HandlesRelinkAfterDeletionAndBatchNamesStayCurrent)
    {
        Seed();
        auto owner = store.Get<AITrigger>("A");
        auto team = store.Get<Team>("T");
        auto script = store.Get<Script>("S");
        EXPECT_EQ(store.Related(owner->Id, Field::Team1), team);
        EXPECT_EQ(store.Related(owner->Id, Field::Team2), team);
        EXPECT_EQ(store.Related(team->Id, Field::TeamScript), script);
        EXPECT_EQ(store.Related(team->Id, Field::TeamTaskForce), store.Get<TaskForce>("F"));
        EXPECT_EQ(store.Related(team->Id, Field::TeamTag), store.Get<Tag>("G"));
        EXPECT_EQ(store.ByName(Kind::Team, "Convoy"), team);
        store.Modify<Team>("T", [](auto& t) { t.Name = "Escort"; });
        EXPECT_FALSE(store.ByName(Kind::Team, "Convoy"));
        EXPECT_EQ(store.ByName(Kind::Team, "Escort"), team);
        EXPECT_EQ(store.Related(owner->Id, Field::Team1)->DisplayName, "T (Escort)");
        ASSERT_TRUE(store.Remove(team->Id));
        EXPECT_FALSE(store.Related(owner->Id, Field::Team1));
        EXPECT_FALSE(store.Related(owner->Id, Field::Team2));
        EXPECT_FALSE(store.ByName(Kind::Team, "Escort"));
        EXPECT_EQ(owner->Team1, "T");
        Team replacement;
        replacement.ID = "T";
        replacement.Name = "New";
        ASSERT_TRUE(store.Put(replacement));
        EXPECT_NE(store.Related(owner->Id, Field::Team1), team);
        EXPECT_EQ(store.Related(owner->Id, Field::Team2), store.Get<Team>("T"));
        EXPECT_FALSE(store.Resolve(team->Id));
        EXPECT_TRUE(notifications.back().at({Kind::AITrigger, "A"}).Links);
        ASSERT_TRUE(store.Remove(Kind::Team, "T"));
        store.Restore(history[1]);
        EXPECT_EQ(store.Related(owner->Id, Field::Team1)->Id, team->Id);
        EXPECT_EQ(store.Related(owner->Id, Field::Team2)->Id, team->Id);
        EXPECT_EQ(store.ByName(Kind::Team, "Escort")->Id, team->Id);
    }
}
