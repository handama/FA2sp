#include "TestCommon.h"
#include <MapObjects/Host.h>
#include <Ext/CLoading/BuildingAnimation.h>
#include <MapObjects/CellLayers.h>
#include <Miscs/ClipboardRows.h>
#include <Miscs/ClipboardUnits.h>
#include <Miscs/Hooks.INI.h>
#include <Helpers/CINIOrderTracker.h>
#include <Helpers/MultimapHelper.h>

using namespace MapObjects;

namespace
{
    std::map<std::string, std::string> Drain(Pool& pool)
    {
        std::map<std::string, std::string> result;
        pool.Flush([&](const std::string& key, const std::optional<FString>& value) {
            result[key] = value ? std::string(*value) : "<deleted>";
        });
        return result;
    }
}

TEST(MapObjectStore, DeleteHeadIsLocalAndSlotsAreGenerationChecked)
{
    Pool units(Kind::Unit);
    Data data;
    data.TypeID = "MTNK";
    for (int i = 0; i < 10000; ++i)
    {
        data.X = i % 100;
        data.Y = i / 100;
        EXPECT_EQ(units.Add(data).Slot, i);
    }
    EXPECT_EQ(Drain(units).size(), 10000u);
    const auto first = units.At(0)->Id;
    const auto* last = units.At(9999);
    const auto revision = last->Revision;
    const auto before = units.Record();
    ASSERT_TRUE(units.Remove(first));
    EXPECT_EQ(units.Size(), 9999);
    EXPECT_EQ(units.Ordinal(9999), 9998);
    EXPECT_EQ(units.At(9999), last);
    EXPECT_EQ(last->Revision, revision);
    EXPECT_EQ(units.AtCell(99, 99), std::vector<int>({9999}));
    EXPECT_TRUE(units.AtCell(0, 0).empty());
    EXPECT_EQ(before->Before.size(), 1u);
    const auto delta = Drain(units);
    ASSERT_EQ(delta.size(), 1u);
    EXPECT_EQ(delta.at("0"), "<deleted>");
    const auto newId = units.Add(data);
    EXPECT_EQ(newId.Slot, first.Slot);
    EXPECT_NE(newId, first);
    EXPECT_FALSE(units.Remove(first));
    units.Restore(before);
    EXPECT_TRUE(units.Resolve(first));
    EXPECT_FALSE(units.Resolve(newId));
    EXPECT_EQ(units.At(9999), last);
}

TEST(MapObjectStore, AllSectionsRoundTripIncludingUnknownFields)
{
    Store store;
    const char* lines[] = {
        "Russia,BUILD,0256,005,021,127,Tag,1,0,1,2,3,ABC,DEF,None,0,1,mod,",
        "House,TANK,0123,005,021,+32,Guard,Tag,200,-1,0,-1,0,1,EXTRA",
        "House,PLANE,256,005,021,32,Move,Tag,0,-1,0,1",
        "House,E1,30,005,021,4,Guard,32,Tag,200,-1,1,0,1",
        "TREE", "0021005", "Tag"
    };
    for (auto& pool : store)
    {
        const auto k = pool.Type();
        ASSERT_EQ(SectionKind(Section(k)), k);
        const auto key = k == Kind::CellTag || k == Kind::Terrain ? "21005" : "098";
        const auto line = lines[Index(k)];
        pool.Import({{key, line}});
        ASSERT_NE(pool.At(0), nullptr);
        EXPECT_EQ(pool.At(0)->X, 21);
        EXPECT_EQ(pool.At(0)->Y, 5);
        EXPECT_EQ(pool.Value(0), line);
        EXPECT_FALSE(pool.Dirty());
    }
    auto& units = store[Kind::Unit];
    Data data = *units.At(0);
    data.Health = 54;
    ASSERT_TRUE(units.Edit(units.At(0)->Id, data));
    EXPECT_EQ(units.Value(0), "House,TANK,54,005,021,+32,Guard,Tag,200,-1,0,-1,0,1,EXTRA");
    const auto result = Drain(units);
    EXPECT_EQ(result.at("098"), std::string(units.Value(0)));
    EXPECT_TRUE(Drain(units).empty());
}

TEST(MapObjectStore, ReferencesFollowIdentitiesAndDoNotBindToReusedSlots)
{
    Pool units(Kind::Unit);
    units.Import({{"0", "H,A"}, {"9", "H,B"}, {"20", "H,C,1,2,3,0,Guard,None,0,-1,0,1,0,0"}});
    const auto target = units.Find("9")->Id;
    const auto follow = units.Find("20")->Id;
    EXPECT_EQ(units.Resolve(follow)->Follows, target);
    units.Remove(0);
    EXPECT_EQ(units.FollowIndex(*units.Resolve(follow)), 0);
    EXPECT_EQ(Drain(units).at("20"), "H,C,1,2,3,0,Guard,None,0,-1,0,0,0,0");
    units.Remove(target);
    units.Add({}, "9", target.Slot);
    EXPECT_EQ(units.FollowIndex(*units.Resolve(follow)), -1);
    EXPECT_EQ(Drain(units).at("20"), "H,C,1,2,3,0,Guard,None,0,-1,0,-1,0,0");
}

TEST(MapObjectStore, ScriptPropertyEditKeepsLayersAndBothDirectionsOfAConvoy)
{
    Pool units(Kind::Unit);
    units.Import({{"8", "H,A,256,55,44,0,Guard,None,0,-1,0,1,0,0,X"},
                  {"9", "H,B,256,55,44,0,Guard,None,0,-1,0,2,0,0,Y"},
                  {"43", "H,C,256,55,44,0,Guard,None,0,-1,0,-1,0,0,Z"}});
    const auto first = units.Find("8")->Id;
    const auto middle = units.Find("9")->Id;
    const auto last = units.Find("43")->Id;
    const auto stack = units.AtCell(44, 55);
    ASSERT_EQ(stack.size(), 3u);
    Pool::ScriptEdit script;
    auto row = script.Read(units, middle.Slot);
    ASSERT_TRUE(script.Remove(units, 1));
    EXPECT_FALSE(units.Resolve(middle));
    EXPECT_EQ(units.SlotAt(1), last.Slot);
    EXPECT_EQ(units.FollowIndex(*units.Resolve(first)), -1);
    Drain(units); // A GetIniKey between Delete and Add must be legal.
    EXPECT_EQ(script.Read(units, last.Slot), units.Value(last.Slot));
    row.replace(row.find("256"), 3, "135");
    ASSERT_TRUE(script.TryApply(units, row));
    ASSERT_NE(units.Resolve(middle), nullptr);
    EXPECT_EQ(units.AtCell(44, 55), stack);
    EXPECT_EQ(units.Resolve(middle)->Health, 135);
    EXPECT_EQ(units.Resolve(middle)->Follows, last);
    EXPECT_EQ(units.Resolve(first)->Follows, middle);
    EXPECT_EQ(units.FollowIndex(*units.Resolve(first)), 1);
    EXPECT_EQ(Drain(units).at("9"), std::string(row));
    EXPECT_FALSE(script.TryApply(units, row));
    EXPECT_EQ(units.Size(), 3);

    for (int target : {0, 1, 2, -1})
    {
        script.Read(units, middle.Slot);
        ASSERT_TRUE(script.Remove(units, 1));
        FString modified;
        modified.Format("H,B,135,55,44,0,Guard,None,0,-1,0,%d,0,0,New", target);
        ASSERT_TRUE(script.TryApply(units, modified));
        EXPECT_EQ(units.FollowIndex(*units.Resolve(middle)), target);
        EXPECT_EQ(units.Value(middle.Slot), modified);
    }
}

TEST(MapObjectStore, NativeBatchEditsRetainDenseOrderAndForwardReferences)
{
    Pool units(Kind::Unit);
    constexpr int count = 2048;
    std::vector<Handle> ids;
    Data data;
    data.TypeID = "MTNK";
    for (int i = 0; i < count; ++i)
    {
        data.Y = i % 200;
        data.X = 100 + i / 200;
        ids.push_back(units.Add(data, std::to_string(i * 3)));
    }
    for (int i = 0; i < count; ++i)
    {
        auto current = units.Editable(*units.Resolve(ids[i]));
        current.FollowsIndex = (i + 1) % count;
        ASSERT_TRUE(units.Edit(ids[i], current));
    }
    Pool::ScriptEdit script;
    for (int i = count - 1; i >= 0; --i)
    {
        auto row = script.Read(units, units.SlotAt(i));
        ASSERT_TRUE(script.Remove(units, i));
        row.replace(row.find("256"), 3, "121");
        ASSERT_TRUE(script.TryApply(units, row));
    }
    ASSERT_EQ(units.Size(), count);
    for (int i = 0; i < count; ++i)
    {
        ASSERT_EQ(units.SlotAt(i), ids[i].Slot);
        auto* unit = units.Resolve(ids[i]);
        ASSERT_NE(unit, nullptr);
        EXPECT_EQ(unit->Health, 121);
        EXPECT_EQ(unit->Follows, ids[(i + 1) % count]);
        EXPECT_EQ(units.FollowIndex(*unit), (i + 1) % count);
    }
}

TEST(MapObjectStore, ScriptPlacementCannotResumeAnUnrelatedDeletion)
{
    Pool infantry(Kind::Infantry);
    const FString row = "H,E1,250,55,44,4,Guard,32,None,0,-1,0,0,0,Extra";
    Pool::ScriptEdit edit;
    auto seed = [&]() {
        infantry.Import({{"9", row}, {"20", row}});
        const auto id = infantry.Find("9")->Id;
        edit.Read(infantry, id.Slot);
        return id;
    };
    auto id = seed();
    ASSERT_TRUE(edit.Remove(infantry, 0));
    ASSERT_TRUE(edit.TryApply(infantry, row));
    EXPECT_NE(infantry.Resolve(id), nullptr);
    EXPECT_EQ(infantry.AtCell(44, 55).back(), infantry.Find("20")->Id.Slot);
    for (const auto& change : {"H,E2,250,55,44,4,Guard,32,None,0,-1,0,0,0",
                               "H,E1,250,56,44,4,Guard,32,None,0,-1,0,0,0",
                               "H,E1,250,55,44,2,Guard,32,None,0,-1,0,0,0"})
    {
        id = seed();
        ASSERT_TRUE(edit.Remove(infantry, 0));
        EXPECT_FALSE(edit.TryApply(infantry, change));
        EXPECT_FALSE(edit.TryApply(infantry, row));
        EXPECT_FALSE(infantry.Resolve(id));
    }
    seed();
    ASSERT_TRUE(edit.Remove(infantry, 1)); // Same text, different lifetime.
    EXPECT_FALSE(edit.TryApply(infantry, row));
    seed();
    ASSERT_TRUE(edit.Remove(infantry, 0));
    ASSERT_TRUE(infantry.Add({}, "7"));
    EXPECT_FALSE(edit.TryApply(infantry, row));
    seed();
    ASSERT_TRUE(edit.Remove(infantry, 0));
    infantry.Reset();
    EXPECT_FALSE(edit.TryApply(infantry, row));
}

TEST(BuildingAnimationTest, IdentitySurvivesReorderMoveSlotReuseAndUndo)
{
    Pool buildings(Kind::Building);
    const char* first = "Russia,GAPOWR,256,10,20,0";
    const char* second = "Russia,GAPOWR,256,12,22,0";
    buildings.Import({ { "0", first }, { "1", second } });
    const auto id = buildings.Find("1")->Id;
    const auto phase = [](const Object& building) {
        return BuildingAnimation::Phase(building.Id.Generation, 12345);
    };
    const auto expected = phase(*buildings.Resolve(id));
    const auto placement = buildings.Resolve(id)->Placement;
    buildings.Import({ { "1", second }, { "0", first } });
    ASSERT_TRUE(buildings.Resolve(id));
    EXPECT_EQ(phase(*buildings.Resolve(id)), expected);

    const auto history = buildings.Record();
    auto moved = buildings.Editable(*buildings.Resolve(id));
    moved.X += 4;
    ASSERT_TRUE(buildings.Edit(id, moved));
    EXPECT_NE(buildings.Resolve(id)->Placement, placement);
    EXPECT_EQ(phase(*buildings.Resolve(id)), expected);

    ASSERT_TRUE(buildings.Remove(id));
    const auto replacement = buildings.Add(moved, "1", id.Slot);
    ASSERT_TRUE(buildings.Resolve(replacement));
    EXPECT_EQ(replacement.Slot, id.Slot);
    EXPECT_NE(phase(*buildings.Resolve(replacement)), expected);
    buildings.Restore(history);
    ASSERT_TRUE(buildings.Resolve(id));
    EXPECT_EQ(phase(*buildings.Resolve(id)), expected);
}

TEST(MapObjectStore, ExternalReorderAndMissingFields)
{
    Pool units(Kind::Unit);
    units.Import({{"20", "H,C"}, {"7", "H,B,unknown"}, {"0", "H,A,1,2,"}});
    const auto* c = units.Find("20");
    const auto* b = units.Find("7");
    const auto a = units.Find("0")->Id;
    EXPECT_EQ(units.Value(b->Id.Slot), "H,B,unknown");
    EXPECT_EQ(units.Value(c->Id.Slot), "H,C");
    EXPECT_EQ(units.Value(a.Slot), "H,A,1,2,");
    units.Import({{"7", "H,B,unknown"}, {"0", "H,A,9"}, {"20", "H,C"}});
    EXPECT_EQ(units.Find("20"), c);
    EXPECT_EQ(units.Find("7"), b);
    EXPECT_EQ(units.Resolve(a)->Health, 9);
    EXPECT_EQ(units.SlotAt(0), a.Slot);
    EXPECT_EQ(units.SlotAt(1), b->Id.Slot);
    EXPECT_EQ(units.SlotAt(2), c->Id.Slot);
    EXPECT_EQ(units.SlotAt(3), -1);
    EXPECT_EQ(units.SlotAt(-1), -1);
    EXPECT_FALSE(units.Dirty());
}

TEST(MapObjectStore, UndoRedoAndDocumentLifetime)
{
    Pool pool(Kind::CellTag);
    pool.Import({{"21005", "T1"}});
    auto original = pool.At(0)->Id;
    auto undo = pool.Record();
    Data data = *pool.At(0);
    data.X = 0;
    data.Y = 42;
    pool.Edit(original, data);
    data.Tag = "T2";
    pool.Edit(original, data);
    ASSERT_EQ(undo->Before.size(), 1u);
    auto delta = Drain(pool);
    EXPECT_EQ(delta.at("21005"), "<deleted>");
    EXPECT_EQ(delta.at("0042"), "T2");
    auto redo = pool.Record();
    pool.Restore(undo);
    EXPECT_EQ(pool.Find("21005")->Id, original);
    EXPECT_EQ(pool.Find("21005")->Tag, "T1");
    pool.Restore(redo);
    EXPECT_EQ(pool.Find("0042")->Id, original);
    pool.Reset();
    pool.Import({{"0042", "T3"}});
    pool.Restore(undo);
    EXPECT_EQ(pool.Find("0042")->Tag, "T3");
    EXPECT_FALSE(pool.Resolve(original));
}

TEST(MapObjectStore, OccupancyAndSubcells)
{
    EXPECT_EQ(InfantrySlot(4), 0);
    EXPECT_EQ(InfantrySlot(0), 0);
    EXPECT_EQ(InfantrySlot(1), 0);
    EXPECT_EQ(InfantrySlot(2), 1);
    EXPECT_EQ(InfantrySlot(3), 2);
    EXPECT_EQ(InfantrySlot(-1), -1);
    EXPECT_EQ(InfantrySlot(5), -1);
    Pool terrain(Kind::Terrain);
    Data tree;
    tree.X = 50;
    tree.Y = 9;
    tree.TypeID = "OAK";
    auto a = terrain.Add(tree);
    tree.TypeID = "PINE";
    auto b = terrain.Add(tree);
    EXPECT_EQ(terrain.AtCell(50, 9).size(), 2u);
    EXPECT_EQ(Drain(terrain).at("50009"), "PINE");
    terrain.Remove(b);
    EXPECT_EQ(Drain(terrain).at("50009"), "OAK");
    EXPECT_EQ(terrain.AtCell(50, 9), std::vector<int>({a.Slot}));
}

TEST(MapObjectStore, EditAndReloadPreserveTheAllocation)
{
    Pool tags(Kind::CellTag);
    tags.Import({{"41103", "First"}, {"42103", "Second"}});
    const auto* ptr = tags.Find("41103");
    const auto id = ptr->Id;
    const auto rev = ptr->Revision;
    tags.ImportRow("41103", "New");
    ASSERT_EQ(tags.Resolve(id), ptr);
    EXPECT_GT(ptr->Revision, rev);
    EXPECT_EQ(ptr->Tag, "New");
    auto data = tags.Editable(*ptr);
    data.X = 42;
    EXPECT_FALSE(tags.Edit(id, data));
    EXPECT_FALSE(tags.Dirty());
    data.X = 43;
    ASSERT_TRUE(tags.Edit(id, data));
    EXPECT_EQ(tags.Find("43103"), ptr);
    EXPECT_EQ(tags.Find("41103"), nullptr);
    EXPECT_EQ(tags.AtCell(43, 103), std::vector<int>({id.Slot}));
    EXPECT_TRUE(tags.AtCell(41, 103).empty());
    const auto next = ptr->Revision;
    ASSERT_TRUE(tags.Edit(id, data));
    EXPECT_EQ(ptr->Revision, next);
    EXPECT_EQ(Drain(tags).size(), 2u);
    tags.Import({{"43103", "New"}, {"42103", "Second"}});
    EXPECT_EQ(tags.Resolve(id), ptr);
    EXPECT_EQ(ptr->Revision, next);
}

TEST(MapObjectStore, ResizeDisplacesKeysCropsAndUndoesAllSections)
{
    Store store;
    for (auto& pool : store)
    {
        const auto kind = pool.Type();
        SCOPED_TRACE(Section(kind));
        const auto key = [kind](int x) -> FString {
            return kind == Kind::Terrain || kind == Kind::CellTag ? CellKey(x, 60) : std::to_string(x);
        };
        Data data;
        data.Y = 60;
        Handle ids[3];
        for (int i = 0; i < 3; ++i)
        {
            data.X = 40 + i;
            data.Tag = data.TypeID = std::to_string(i);
            ids[i] = pool.Add(data, key(data.X));
        }
        const auto original = Drain(pool);
        auto undo = pool.Record();
        pool.Translate(1, 0, [](int x, int y) { return x <= 42 && y == 60; });
        ASSERT_EQ(pool.Size(), 2);
        EXPECT_EQ(pool.Resolve(ids[0])->X, 41);
        EXPECT_EQ(pool.Resolve(ids[1])->X, 42);
        EXPECT_FALSE(pool.Resolve(ids[2]));
        EXPECT_EQ(pool.AtCell(42, 60), std::vector<int>({ids[1].Slot}));
        EXPECT_EQ(pool.Ordinal(ids[2].Slot), -1);
        EXPECT_EQ(pool.SlotAt(0), ids[0].Slot);
        EXPECT_EQ(pool.SlotAt(1), ids[1].Slot);
        const auto delta = Drain(pool);
        if (kind == Kind::Terrain || kind == Kind::CellTag)
        {
            EXPECT_EQ(delta.at("40060"), "<deleted>");
            EXPECT_EQ(delta.at("41060"), "0");
            EXPECT_EQ(delta.at("42060"), "1");
        }
        auto redo = pool.Record();
        pool.Restore(undo);
        ASSERT_EQ(pool.Size(), 3);
        EXPECT_EQ(Drain(pool), original);
        for (int i = 0; i < 3; ++i)
            EXPECT_EQ(pool.Resolve(ids[i])->X, i + 40);
        pool.Restore(redo);
        EXPECT_EQ(Drain(pool), delta);
    }
}

TEST(MapObjectStore, FollowTargetSurvivesFlushAndUndo)
{
    Pool pool(Kind::Unit);
    pool.Import({{"0", "H,A"}, {"1", "H,B"}, {"2", "H,C,1,2,3,0,Guard,None,0,-1,0,1,0,0"}});
    auto undo = pool.Record();
    auto followed = pool.At(1)->Id;
    auto follower = pool.At(2)->Id;
    pool.Remove(followed);
    Drain(pool);
    EXPECT_EQ(pool.Editable(*pool.Resolve(follower)).FollowsIndex, -1);
    auto redo = pool.Record();
    pool.Restore(undo);
    EXPECT_EQ(pool.Resolve(follower)->Follows, followed);
    EXPECT_EQ(pool.Editable(*pool.Resolve(follower)).FollowsIndex, 1);
    EXPECT_EQ(Drain(pool).at("2"), "H,C,1,2,3,0,Guard,None,0,-1,0,1,0,0");
    pool.Restore(redo);
    EXPECT_EQ(pool.Editable(*pool.Resolve(follower)).FollowsIndex, -1);
}

TEST(MapObjectStore, HostStringsAreOnlyAnAdapter)
{
    auto verify = []<class T>(Kind kind, const char* line, T& host) {
        SCOPED_TRACE(Section(kind));
        Object obj;
        static_cast<Data&>(obj) = Parse(kind, "0", line);
        ToHost(obj, host);
        EXPECT_FALSE(host.Flag);
        EXPECT_EQ(FromHost(host), static_cast<const Data&>(obj));
    };
    CUnitData unit{};
    CAircraftData aircraft{};
    CInfantryData infantry{};
    CBuildingData building{};
    verify(Kind::Unit, "H,MTNK,250,101,94,127,Guard,Tag,200,-1,1,-1,1,0", unit);
    verify(Kind::Aircraft, "H,ORCA,222,91,105,33,Guard,Tag,100,1,0,1", aircraft);
    verify(Kind::Infantry, "H,E1,33,12,88,4,Guard,224,Tag,50,3,1,1,0", infantry);
    verify(Kind::Building, "H,BLD,256,55,98,128,T,1,0,1,3,2,A,B,C,0,1", building);
}

namespace
{
    class MapObjectDocument : public testing::Test
    {
    protected:
        CINIExt& doc = CINIExt::CurrentDocument();
        CINI& raw = doc;
        bool initialized = false;

        void SetUp() override
        {
            // Runs before the editor creates a map. Never replace preexisting data.
            for (auto name : Sections) ASSERT_FALSE(raw.SectionExists(name)) << name;
            Current().Listen(nullptr);
            Current().Reset();
            for (auto& pool : Current()) ReadSection(raw, pool);
            initialized = true;
        }

        void TearDown() override
        {
            if (!initialized) return;
            Current().Reset();
            for (auto name : Sections) doc.DeleteSection(name);
            CINIOrderTracker::Clear(&doc);
        }
    };
}

TEST_F(MapObjectDocument, OnlyRequestedSectionsMaterialize)
{
    Data data;
    data.X = 70;
    data.Y = 5;
    data.TypeID = "OAK";
    auto& terrain = Objects(Kind::Terrain);
    auto& waypoints = Objects(Kind::Waypoint);
    auto oak = terrain.Add(data);
    auto first = waypoints.Add(data, "1");
    data.Y = 42;
    auto second = waypoints.Add(data, "17");
    ASSERT_TRUE(waypoints.Remove(first));
    EXPECT_EQ(waypoints.SlotAt(0), second.Slot);
    EXPECT_EQ(waypoints.At(second.Slot)->Key, "17");
    EXPECT_FALSE(raw.SectionExists("Waypoints"));
    EXPECT_FALSE(raw.SectionExists("Terrain"));
    CINIExt scratch;
    EXPECT_FALSE(scratch.SectionExists("Terrain"));
    EXPECT_TRUE(terrain.Dirty());
    EXPECT_EQ(doc.GetInteger("Waypoints", "17"), 70042);
    EXPECT_EQ(raw.GetKeyCount("Waypoints"), 1);
    EXPECT_FALSE(waypoints.Dirty());
    EXPECT_TRUE(terrain.Dirty());
    MultimapHelper lua{ &doc };
    EXPECT_STREQ(lua.GetString("Terrain", "70005"), "OAK");
    EXPECT_FALSE(terrain.Dirty());
    EXPECT_EQ(lua.ParseIndicies("Terrain").size(), 1u);
    terrain.Remove(oak);
    EXPECT_TRUE(raw.KeyExists("Terrain", "70005"));
    EXPECT_TRUE(lua.ParseIndicies("Terrain").empty());
    EXPECT_FALSE(raw.KeyExists("Terrain", "70005"));
    auto pine = terrain.Add(data);
    data.TypeID = "OTHER";
    data.Y = 25;
    terrain.Add(data);
    EXPECT_EQ(lua.ParseIndicies("Terrain").size(), 2u);
    terrain.Remove(pine);
    data.TypeID = "LAST";
    data.Y = 36;
    terrain.Add(data);
    const auto values = lua.ParseIndicies("Terrain", true);
    ASSERT_EQ(values.size(), 2u);
    EXPECT_STREQ(values[0], "OTHER");
    EXPECT_STREQ(values[1], "LAST");
}

TEST_F(MapObjectDocument, DirectWritesSectionPointersAndBatchReconciliation)
{
    auto& units = Objects(Kind::Unit);
    doc.WriteString("Units", "4", "H,FIRST");
    doc.WriteString("Units", "7", "H,SECOND");
    doc.WriteString("Units", "12", "H,THIRD");
    ASSERT_EQ(units.Size(), 3);
    const auto* second = units.Find("7");
    const auto third = units.Find("12")->Id;
    auto* section = doc.GetSection("Units");
    ASSERT_TRUE(section);
    doc.DeleteKey(section, "4");
    EXPECT_EQ(units.Size(), 2);
    EXPECT_EQ(units.Find("7"), second);
    EXPECT_EQ(units.SlotAt(0), second->Id.Slot);
    auto data = units.Editable(*second);
    data.Health = 22;
    units.Edit(second->Id, data);
    doc.WriteString(section, "12", "H,THIRD,100");
    EXPECT_STREQ(raw.GetString("Units", "7"), "H,SECOND,22");
    EXPECT_EQ(units.Resolve(third)->Health, 100);
    const auto rev = second->Revision;
    {
        IniBatch outer;
        ASSERT_TRUE(doc.DeleteSection("Units"));
        {
            IniBatch inner;
            doc.WriteString("Units", "12", "H,THIRD,50");
        }
        EXPECT_EQ(units.Resolve(third)->Health, 100);
        doc.WriteString("Units", "7", "H,SECOND,22");
    }
    EXPECT_EQ(units.Find("7"), second);
    EXPECT_EQ(second->Revision, rev);
    EXPECT_EQ(units.Resolve(third)->Health, 50);
    ASSERT_TRUE(doc.DeleteSection("Units"));
    EXPECT_EQ(units.Size(), 0);
    EXPECT_FALSE(units.Dirty());
}

TEST_F(MapObjectDocument, ImportMergesPendingChangesAndSaveReloadsEveryKind)
{
    Data data;
    data.X = 20;
    data.Y = 12;
    data.TypeID = "ID";
    data.Tag = "TAG";
    for (auto& pool : Current()) ASSERT_TRUE(pool.Add(data));
    std::string patch = "[Infantry]\r\n42=H,E1,100,10,15,2,Guard,64,T,0,-1,0,0,0\r\n[Terrain]\r\n20012=TREE02\r\n";
    doc.LoadINIExt(reinterpret_cast<uint8_t*>(patch.data()), patch.size(), nullptr, false, true, false);
    EXPECT_EQ(Objects(Kind::Infantry).Size(), 2);
    ASSERT_NE(Objects(Kind::Terrain).Find("20012"), nullptr);
    EXPECT_EQ(Objects(Kind::Terrain).Find("20012")->TypeID, "TREE02");
    Objects(Kind::Infantry).Remove(0);
    BeforeDocument(&raw);
    Store reloaded;
    for (auto& pool : reloaded)
    {
        ReadSection(raw, pool);
        const auto& source = Objects(pool.Type());
        EXPECT_FALSE(source.Dirty());
        ASSERT_EQ(pool.Size(), 1);
        EXPECT_EQ(pool.Value(0), source.Value(source.SlotAt(0)));
    }
}

TEST_F(MapObjectDocument, SelectedFileImportMergesOneSectionAndKeepsUnselectedObjects)
{
    Data data;
    data.X = 20;
    data.Y = 12;
    data.House = "British";
    data.TypeID = "MTNK";
    data.Tag = "OLD";
    std::array<Handle, KindCount> originals;
    for (auto& pool : Current())
        originals[Index(pool.Type())] = pool.Add(data);

    std::string patch =
        "[Units]\r\n1=French,APOC,256,12,20,32,Guard,None,0,-1,0,-1,0,0,EXTRA\r\n"
        "[Infantry]\r\n1=French,E1,256,12,20,4,Guard,64,None,0,-1,0,0,0\r\n"
        "[Aircraft]\r\n1=French,ORCA,256,12,20,64,Guard,None,0,-1,0,0\r\n"
        "[Structures]\r\n1=French,GAPILL,256,12,20,0,None,0,0,1,0,0,None,None,None,1,0\r\n"
        "[Terrain]\r\n20013=TREE09\r\n[Waypoints]\r\n1=20013\r\n[CellTags]\r\n20013=NEW\r\n";
    for (auto& selected : Current())
    {
        const auto kind = selected.Type();
        std::array<uint64_t, KindCount> versions;
        for (auto& pool : Current()) versions[Index(pool.Type())] = pool.Version();
        doc.LoadINIExt(reinterpret_cast<uint8_t*>(patch.data()), patch.size(), Section(kind), false, true, false);
        for (auto& pool : Current())
        {
            const auto index = Index(pool.Type());
            ASSERT_TRUE(pool.Resolve(originals[index])) << Section(pool.Type());
            if (pool.Type() != kind) EXPECT_EQ(pool.Version(), versions[index]);
        }
        ASSERT_EQ(selected.Size(), 2) << Section(kind);
        const auto& stack = selected.AtCell(20, 12);
        ASSERT_EQ(stack.size(), IsTechno(kind) ? 2u : 1u);
        EXPECT_EQ(stack.front(), originals[Index(kind)].Slot);
        if (IsTechno(kind)) EXPECT_EQ(selected.At(stack.back())->House, "French");
    }
    EXPECT_EQ(Objects(Kind::Unit).Value(1), "French,APOC,256,12,20,32,Guard,None,0,-1,0,-1,0,0,EXTRA");
}

TEST_F(MapObjectDocument, RetainedPointersObserveEditsWithoutFlushingOtherKinds)
{
    doc.WriteString("Waypoints", "0", "22023");
    auto* section = doc.GetSection("Waypoints");
    ASSERT_NE(section, nullptr);
    auto& pool = Objects(Kind::Waypoint);
    auto data = *pool.Find("0");
    data.Y = 51;
    pool.Edit(data.Id, data);
    Objects(Kind::Unit).Add({});
    EXPECT_EQ(raw.GetInteger(section, "0"), 22023);
    EXPECT_EQ(doc.GetInteger(section, "0"), 22051);
    EXPECT_TRUE(Objects(Kind::Unit).Dirty());
    ++data.Y;
    pool.Edit(data.Id, data);
    EXPECT_DOUBLE_EQ(doc.GetDouble("Waypoints", "0"), 22052);
    pool.Remove(data.Id);
    EXPECT_EQ(doc.TryGetString(section, "0"), nullptr);
    EXPECT_FALSE(pool.Dirty());
    EXPECT_TRUE(Objects(Kind::Unit).Dirty());
}

TEST(MapObjectStore, LayerOrderSurvivesEditRemovalRebuildAndUndo)
{
    Pool pool(Kind::Terrain);
    Data tree;
    tree.X = 110;
    tree.Y = 42;
    tree.TypeID = "OAK";
    auto lower = pool.Add(tree);
    tree.TypeID = "PINE";
    auto upper = pool.Add(tree);
    auto order = std::vector<int>{lower.Slot, upper.Slot};
    EXPECT_EQ(Drain(pool).at("110042"), "PINE");
    pool.Import({{"110042", "PINE"}});
    ASSERT_TRUE(pool.Resolve(lower));
    EXPECT_EQ(pool.AtCell(110, 42), order);
    const auto* oak = pool.Resolve(lower);
    auto edit = pool.Record();
    tree.TypeID = "BIRCH";
    pool.Edit(lower, tree);
    EXPECT_EQ(pool.Find("110042")->Id, upper);
    EXPECT_EQ(Drain(pool).at("110042"), "PINE");
    pool.Restore(edit);
    EXPECT_EQ(pool.Resolve(lower), oak);
    EXPECT_EQ(pool.AtCell(110, 42), order);
    auto remove = pool.Record();
    pool.Remove(lower);
    pool.Restore(remove);
    EXPECT_EQ(pool.AtCell(110, 42), order);
    EXPECT_EQ(pool.Find("110042")->Id, upper);
    pool.Remove(upper);
    EXPECT_EQ(Drain(pool).at("110042"), "OAK");
    pool.Add(tree);
    Drain(pool);
    pool.ImportRow("110042", nullptr);
    EXPECT_EQ(pool.Size(), 0);
    EXPECT_TRUE(pool.AtCell(110, 42).empty());
    EXPECT_FALSE(pool.Dirty());
}

TEST(MapObjectStore, SharedCellLookupSurvivesRehashMovesUndoAndSlotReuse)
{
    Pool pool(Kind::Unit);
    Data data;
    data.X = 35;
    data.Y = 100;
    const auto first = pool.Add(data);
    EXPECT_EQ(pool.StackAt(first.Slot), nullptr);
    const auto second = pool.Add(data);
    const auto third = pool.Add(data);
    auto verify = [&](int slot) {
        const auto* obj = pool.At(slot);
        ASSERT_TRUE(obj);
        const auto& stack = pool.AtCell(obj->X, obj->Y);
        EXPECT_EQ(pool.StackAt(slot), stack.size() > 1 ? &stack : nullptr);
    };
    Handle last;
    for (int i = 0; i < 4096; ++i)
    {
        data.X = i + 100;
        last = pool.Add(data);
        ASSERT_TRUE(last);
    }
    for (auto id : {first, second, third}) verify(id.Slot);

    const auto undo = pool.Record();
    ASSERT_TRUE(pool.Edit(second, data));
    verify(first.Slot);
    verify(second.Slot);
    verify(last.Slot);
    ASSERT_TRUE(pool.Remove(third));
    EXPECT_EQ(pool.StackAt(first.Slot), nullptr);
    EXPECT_EQ(pool.StackAt(third.Slot), nullptr);
    const auto reused = pool.Add(data);
    ASSERT_EQ(reused.Slot, third.Slot);
    verify(reused.Slot);

    pool.Restore(undo);
    for (auto id : {first, second, third})
    {
        ASSERT_TRUE(pool.Resolve(id));
        verify(id.Slot);
    }
    EXPECT_EQ(pool.StackAt(last.Slot), nullptr);
    EXPECT_EQ(pool.AtCell(35, 100), (std::vector<int>{first.Slot, second.Slot, third.Slot}));
    pool.Reset();
    EXPECT_EQ(pool.StackAt(first.Slot), nullptr);
}

TEST(MapObjectStore, MovingOntoOccupiedCellHasStableTop)
{
    Pool pool(Kind::Unit);
    pool.Import({{"0", "H,A,256,2,1"}, {"1", "H,B,256,2,2"}});
    auto first = pool.At(0);
    auto edit = pool.Editable(*first);
    edit.X = 2;
    pool.Edit(first->Id, edit);
    ASSERT_EQ(pool.AtCell(2, 2), std::vector<int>({1, 0}));
    auto remove = pool.Record();
    pool.Remove(1);
    pool.Restore(remove);
    EXPECT_EQ(pool.AtCell(2, 2), std::vector<int>({1, 0}));
    EXPECT_EQ(first, pool.At(0));
    EXPECT_EQ(pool.AtCell(2, 2).back(), first->Id.Slot);
}

TEST_F(MapObjectDocument, SnapshotRestoresSourceOrderAndHoles)
{
    doc.WriteString("Units", "5", "A,FIRST");
    doc.WriteString("Units", "1", "B,REMOVED");
    doc.WriteString("Units", "0", "C,SECOND");
    doc.DeleteKey("Units", "1");
    INISectionSnapshot snapshot;
    snapshot.Record(raw, "Units");
    doc.DeleteSection("Units");
    doc.WriteString("Units", "3", "D,OTHER");
    ASSERT_TRUE(snapshot.RestoreSection(raw, "Units"));
    snapshot.RestoreOrder(raw);
    ReadSection(raw, Objects(Kind::Unit));
    MultimapHelper map{ &doc };
    const auto values = map.ParseIndicies("Units", true);
    ASSERT_EQ(values.size(), 2u);
    EXPECT_STREQ(values[0], "A,FIRST");
    EXPECT_STREQ(values[1], "C,SECOND");
    doc.WriteString("Units", "9", "D,THIRD");
    const auto next = map.ParseIndicies("Units", true);
    ASSERT_EQ(next.size(), 3u);
    EXPECT_STREQ(next[2], "D,THIRD");
    EXPECT_EQ(Objects(Kind::Unit).Size(), 3);
}

namespace
{
    class MapObjectLayers : public testing::Test
    {
    protected:
        Store store;
        CellData cell;
        CellLayers::Buildings foundations;

        void SetUp() override
        {
            cell.Unit = cell.Aircraft = cell.Structure = -1;
            std::fill_n(cell.Infantry, 3, short(-1));
        }

        Handle Place(Kind kind, int sub = 4, int x = 100)
        {
            Data data;
            data.House = "First";
            data.TypeID = "Object";
            data.X = x;
            data.Y = 55;
            data.SubCell = sub;
            const auto id = store[kind].Add(data);
            switch (kind)
            {
            case Kind::Unit: cell.Unit = id.Slot; break;
            case Kind::Aircraft: cell.Aircraft = id.Slot; break;
            case Kind::Infantry: cell.Infantry[InfantrySlot(sub)] = id.Slot; break;
            case Kind::Building:
                foundations.emplace_back(id.Slot, 1);
                cell.Structure = id.Slot;
                break;
            default: break;
            }
            return id;
        }

        static int ChooseSubCell(const Pool& pool, int x, int y, int requested, bool gameDefault,
            int terrainBits = -1, int moving = -1)
        {
            InfantryPositions positions(terrainBits);
            positions.Include(pool, x, y, moving);
            return positions.Reserve(requested, gameDefault);
        }

        CellLayers View() { return {cell, &foundations, store}; }

        std::vector<int> Slots(Kind kind, Layers scope, int sub = -1)
        {
            std::vector<int> result;
            View().Visit(kind, scope, [&](int slot) { result.push_back(slot); }, sub);
            return result;
        }
    };
}

TEST_F(MapObjectLayers, AllFourKindsRenderBottomToTopButPointEditsOnlyAffectTheTop)
{
    for (Kind kind : {Kind::Building, Kind::Unit, Kind::Aircraft, Kind::Infantry})
    {
        EXPECT_TRUE(Slots(kind, Layers::All).empty());
        const Handle bottom = Place(kind);
        EXPECT_EQ(Slots(kind, Layers::All), std::vector<int>({0}));
        Place(kind);
        const Handle top = Place(kind);
        LayerSelection single(store);
        single.Add(View(), kind, BrushLayers(1, 1));
        single.Apply([&](Kind k, const MapObjects::Object& obj) {
            EXPECT_EQ(k, kind);
            EXPECT_EQ(obj.Id, top);
            auto edit = store[k].Editable(obj);
            edit.House = "Second";
            EXPECT_TRUE(store[k].Edit(obj.Id, edit));
        });
        EXPECT_EQ(store[kind].Resolve(bottom)->House, "First");
        EXPECT_EQ(store[kind].Resolve(top)->House, "Second");
        EXPECT_EQ(Slots(kind, Layers::Top), std::vector<int>({2}));
        EXPECT_EQ(Slots(kind, Layers::All), std::vector<int>({0, 1, 2}));
        LayerSelection area(store);
        area.Add(View(), kind, BrushLayers(1, 3));
        area.Apply([&](Kind k, const MapObjects::Object& obj) {
            auto edit = store[k].Editable(obj);
            edit.Health = 112;
            store[k].Edit(obj.Id, edit);
        });
        for (int slot : store[kind].Ordered()) EXPECT_EQ(store[kind].At(slot)->Health, 112);
    }
    EXPECT_EQ(BrushLayers(5, 1), Layers::All);
}

TEST_F(MapObjectLayers, PointToolsPickOneVisibleObjectInReverseDrawingOrder)
{
    for (auto kind : {Kind::Building, Kind::Aircraft, Kind::Infantry, Kind::Unit})
    {
        Place(kind);
        Place(kind);
    }
    Place(Kind::Infantry, 3);
    const auto cellView = View();
    auto visible = [](Kind, short) { return true; };
    const auto all = cellView.Pick(-1, 0, visible);
    EXPECT_EQ(all.Type, Kind::Infantry);
    EXPECT_EQ(all.Slot, 1);
    EXPECT_EQ(cellView.Pick(-1, 2, visible).Slot, 2);
    EXPECT_EQ(cellView.Pick(-1, 1, visible).Type, Kind::Aircraft);
    EXPECT_EQ(cellView.Pick(HistoryFlags[Index(Kind::Unit)], 0, visible).Type, Kind::Unit);
    auto filtered = cellView.Pick(-1, 0, [](Kind kind, short slot) {
        return kind == Kind::Building || (kind == Kind::Unit && slot == 0);
    });
    EXPECT_EQ(filtered.Type, Kind::Unit);
    EXPECT_EQ(filtered.Slot, 0);
    EXPECT_EQ(filtered.HostType(), 3);
    LayerSelection point(store);
    point.Add(filtered);
    point.Erase();
    EXPECT_EQ(store[Kind::Unit].Size(), 1);
    EXPECT_EQ(store[Kind::Building].Size(), 2);
    EXPECT_EQ(store[Kind::Infantry].Size(), 3);
    EXPECT_EQ(store[Kind::Aircraft].Size(), 2);
}

TEST(MapObjectBrush, OutlineAndTargetDimensionsIncludeEvenAndRectangularBrushes)
{
    for (int width : {1, 2, 3, 4, 5})
        for (int height : {1, 2, 3, 4, 5})
        {
            BrushBounds area(100, 120, width, height);
            EXPECT_EQ(area.Right - area.Left, width);
            EXPECT_EQ(area.Bottom - area.Top, height);
            EXPECT_TRUE(area.Left <= 100 && 100 < area.Right && area.Top <= 120 && 120 < area.Bottom);
            EXPECT_EQ(BrushLayers(width, height) == Layers::Top, width * height == 1);
        }
}

TEST_F(MapObjectLayers, SubcellsAreIndependentAndWholeCellEraseIsUndoable)
{
    for (int sub : {0, 2, 3, 1, 4, 3}) Place(Kind::Infantry, sub);
    EXPECT_EQ(Slots(Kind::Infantry, Layers::Top), std::vector<int>({4, 1, 5}));
    EXPECT_EQ(Slots(Kind::Infantry, Layers::All, 0), std::vector<int>({0, 3, 4}));
    EXPECT_EQ(Slots(Kind::Infantry, Layers::All, 2), std::vector<int>({2, 5}));
    auto& pool = store[Kind::Infantry];
    auto history = pool.Record();
    LayerSelection erase(store);
    erase.Add(View(), Kind::Infantry, Layers::All);
    erase.Erase();
    EXPECT_EQ(pool.Size(), 0);
    EXPECT_TRUE(pool.AtCell(100, 55).empty());
    pool.Restore(history);
    EXPECT_EQ(Slots(Kind::Infantry, Layers::All, 0), std::vector<int>({0, 3, 4}));
    EXPECT_EQ(pool.Size(), 6);
}

TEST_F(MapObjectLayers, RangeDeduplicatesFoundationsAndRejectsReusedHandles)
{
    const auto a = Place(Kind::Building, 4, 99);
    const auto b = Place(Kind::Building);
    const auto c = Place(Kind::Building);
    LayerSelection selection(store);
    selection.Add(View(), Kind::Building, Layers::All);
    selection.Add(View(), Kind::Building, Layers::All);
    auto& pool = store[Kind::Building];
    pool.Remove(b);
    const auto replacement = Place(Kind::Building);
    ASSERT_EQ(replacement.Slot, b.Slot);
    std::vector<int> visited;
    selection.Apply([&](Kind, const MapObjects::Object& obj) { visited.push_back(obj.Id.Slot); });
    EXPECT_EQ(visited, std::vector<int>({a.Slot, c.Slot}));
    selection.Erase();
    ASSERT_NE(pool.Resolve(replacement), nullptr);
    EXPECT_EQ(pool.Size(), 1);
}

TEST_F(MapObjectLayers, FilteredEraserAndMovedLowSlotRespectPlacement)
{
    auto& pool = store[Kind::Unit];
    const auto a = Place(Kind::Unit, 4, 99);
    const auto b = Place(Kind::Unit);
    const auto c = Place(Kind::Unit);
    auto moved = pool.Editable(*pool.Resolve(a));
    moved.X = 100;
    pool.Edit(a, moved);
    cell.Unit = a.Slot;
    EXPECT_EQ(Slots(Kind::Unit, Layers::All), std::vector<int>({b.Slot, c.Slot, a.Slot}));
    EXPECT_EQ(Slots(Kind::Unit, Layers::Top), std::vector<int>({a.Slot}));
    LayerSelection selection(store);
    selection.Add(View(), Kind::Unit, Layers::All, -1, [](Kind, short slot) { return slot != 2; });
    selection.Erase();
    EXPECT_EQ(pool.AtCell(100, 55), std::vector<int>({c.Slot}));
}

TEST_F(MapObjectLayers, BuildingPlacementExcludesOnlyTheMovingFoundationAndIgnoredTypes)
{
    const auto ignored = [](const FString& type) { return type == "Lamp"; };
    EXPECT_FALSE(View().HasBlockingBuilding(-1, ignored));
    const auto base = Place(Kind::Building);
    EXPECT_TRUE(View().HasBlockingBuilding(-1, ignored));
    EXPECT_FALSE(View().HasBlockingBuilding(base.Slot, ignored));

    const auto top = Place(Kind::Building);
    EXPECT_TRUE(View().HasBlockingBuilding(top.Slot, ignored));
    EXPECT_TRUE(View().HasBlockingBuilding(base.Slot, ignored));
    auto& buildings = store[Kind::Building];
    auto lamp = buildings.Editable(*buildings.Resolve(top));
    lamp.TypeID = "Lamp";
    ASSERT_TRUE(buildings.Edit(top, lamp));
    EXPECT_TRUE(View().HasBlockingBuilding(-1, ignored)); // Under the lamp.
    EXPECT_FALSE(View().HasBlockingBuilding(base.Slot, ignored));
}

TEST_F(MapObjectLayers, InfantryPlacementFillsVacanciesAndStopsWhenFull)
{
    const auto& pool = store[Kind::Infantry];
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, -1, true), 4);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, -1, false), 0);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 3, true), 3);
    const auto first = Place(Kind::Infantry, 4);
    for (int sub : {-1, 0, 1, 4})
        EXPECT_EQ(ChooseSubCell(pool, 100, 55, sub, true), 2);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 4, true, -1, first.Slot), 4);
    const auto upper = Place(Kind::Infantry, 1); // Imported, shares the first position.
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 4, true, -1, upper.Slot), 2);
    Place(Kind::Infantry, 2);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 2, true), 3);
    Place(Kind::Infantry, 3);
    for (int sub : {-1, 0, 1, 2, 3, 4})
        EXPECT_EQ(ChooseSubCell(pool, 100, 55, sub, true), -1);
}

TEST_F(MapObjectLayers, InfantryPasteReservesFreeSubcellsWithoutChangingTheMap)
{
    Place(Kind::Infantry, 1);
    Place(Kind::Infantry, 4);
    const auto& pool = store[Kind::Infantry];
    InfantryPositions append;
    append.Include(pool, 100, 55);
    EXPECT_EQ(append.Reserve(4, true), 2);
    EXPECT_EQ(append.Reserve(2, true), 3);
    EXPECT_EQ(append.Reserve(3, true), -1);
    InfantryPositions overwrite;
    EXPECT_EQ(overwrite.Reserve(4, true), 4);
    EXPECT_EQ(overwrite.Reserve(2, true), 2);
    EXPECT_EQ(overwrite.Reserve(3, true), 3);
    EXPECT_EQ(pool.Size(), 2);
}

TEST_F(MapObjectLayers, InfantryPlacementRespectsTerrainOccupationAndFallbackOrder)
{
    const auto& pool = store[Kind::Infantry];
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 1, false, 0), 2);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 2, true, 5), 3);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, -1, true, 3), 4);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 4, true, 7), -1);
    Place(Kind::Infantry, 1);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 4, true, 3), -1);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 2, true, 1), 3);
    Place(Kind::Infantry, 3);
    EXPECT_EQ(ChooseSubCell(pool, 100, 55, 2, true, 1), -1);
}

namespace
{
    class LayerPersistence : public testing::Test
    {
    protected:
        CINIExt ini;
        const char* meta = "FA2spVersionControl";

        void TearDown() override { CINIOrderTracker::Clear(&ini); }
    };
}

TEST_F(LayerPersistence, ReusedKeysAndMovedObjectsSurviveSaveWithoutRenumbering)
{
    for (const auto kind : {Kind::Unit, Kind::Aircraft, Kind::Infantry, Kind::Building})
    {
        SCOPED_TRACE(Section(kind));
        Pool pool(kind);
        Data data;
        data.X = 110;
        data.Y = 120;
        data.SubCell = 4;
        data.TypeID = "OLD";
        auto first = pool.Add(data);
        data.TypeID = "LOWER";
        pool.Add(data);
        ASSERT_TRUE(pool.Remove(first));
        data.TypeID = "UPPER";
        const auto top = pool.Add(data);
        ASSERT_EQ(pool.Resolve(top)->Key, "0");
        data.TypeID = "TAIL";
        data.X = 111;
        if (kind == Kind::Unit) data.FollowsIndex = 0;
        pool.Add(data);
        WriteSection(ini, pool);
        SaveLayerOrder(ini, pool);

        Pool reopened(kind);
        ReadSection(ini, reopened);
        ASSERT_EQ(reopened.Size(), 3);
        const auto& stack = reopened.AtCell(110, 120);
        ASSERT_EQ(stack.size(), 2u);
        EXPECT_EQ(reopened.At(stack.back())->Key, "0");
        EXPECT_EQ(reopened.At(stack.front())->Key, "1");
        for (int i = 0; i < 3; ++i)
            EXPECT_EQ(reopened.Value(reopened.SlotAt(i)), pool.Value(pool.SlotAt(i)));
        if (kind == Kind::Unit)
        {
            const auto* follower = reopened.Find("2");
            ASSERT_NE(follower, nullptr);
            EXPECT_EQ(reopened.Resolve(follower->Follows), reopened.Find("0"));
            EXPECT_EQ(reopened.FollowIndex(*follower), 0);
        }
        auto move = reopened.Editable(*reopened.Find("1"));
        move.X = 111;
        reopened.Edit(reopened.Find("1")->Id, move);
        WriteSection(ini, reopened);
        SaveLayerOrder(ini, reopened);
        Pool again(kind);
        ReadSection(ini, again);
        ASSERT_EQ(again.AtCell(111, 120).size(), 2u);
        EXPECT_EQ(again.At(again.AtCell(111, 120).back())->Key, "1");
        again.Remove(again.Find("1")->Id);
        SaveLayerOrder(ini, again);
        EXPECT_EQ(ini.GetKeyCount(meta), 0);
    }
}

TEST_F(LayerPersistence, FoundationEdgesPropagateEvenAcrossDifferentAnchors)
{
    Pool buildings(Kind::Building);
    Data data;
    data.TypeID = "GAPOWR";
    data.X = 111;
    auto bottom = buildings.Add(data, "2");
    data.X = 112;
    auto middle = buildings.Add(data, "0");
    data.X = 113;
    auto top = buildings.Add(data, "1");
    WriteSection(ini, buildings);
    const LayerEdges adjacent{{middle.Slot, top.Slot}, {bottom.Slot, middle.Slot}, {bottom.Slot, middle.Slot}};
    SaveLayerOrder(ini, buildings, adjacent);
    SaveLayerOrder(ini, buildings, adjacent);
    EXPECT_EQ(ini.GetKeyCount(meta), 2);
    Pool loaded(Kind::Building);
    ReadSection(ini, loaded);
    ASSERT_EQ(loaded.Size(), 3);
    EXPECT_LT(loaded.Find("2")->Placement, loaded.Find("0")->Placement);
    EXPECT_LT(loaded.Find("0")->Placement, loaded.Find("1")->Placement);
}

TEST_F(LayerPersistence, NoHintsForOrdinaryStacksOrIndependentSubcells)
{
    Pool infantry(Kind::Infantry);
    Data data;
    data.SubCell = 4;
    infantry.Add(data, "1");
    infantry.Add(data, "2");
    data.SubCell = 3;
    infantry.Add(data, "0");
    WriteSection(ini, infantry);
    SaveLayerOrder(ini, infantry);
    EXPECT_FALSE(ini.SectionExists(meta));
    ini.WriteString(meta, "Layer.Infantry.1", "1,1000");
    ini.WriteString(meta, "Layer.Infantry.0", "bad");
    ini.WriteString(meta, "Version", "3");
    Pool reopened(Kind::Infantry);
    ReadSection(ini, reopened);
    EXPECT_EQ(reopened.AtCell(0, 0), reopened.Ordered());
    SaveLayerOrder(ini, reopened);
    EXPECT_EQ(ini.GetKeyCount(meta), 1);
    EXPECT_EQ(ini.GetInteger(meta, "Version"), 3);
}

TEST(MapObjectClipboard, EachPastedConvoyResolvesItsOwnForwardAndStackedLinks)
{
    Pool units(Kind::Unit);
    units.Import({
        {"4",  "H,Tank,256,100,101,0,Guard,None,0,-1,0,2,0,0,extra,"},
        {"7",  "H,Tank,256,100,101,0,Guard,None,0,-1,0,0,0,0"},
        {"18", "H,Tank,256,100,101,0,Guard,None,0,-1,0,-1,0,0"}
    });
    ClipboardUnits::ExternalTargets outside;
    std::string rows;
    for (int slot : units.AtCell(101, 100))
    {
        const auto id = ClipboardUnits::SourceId(units, slot, outside, [](const Object&) { return true; });
        ClipboardRows::Append(rows, units.Value(slot), id);
    }
    EXPECT_TRUE(outside.empty());
    std::vector<char> bytes(16 + ClipboardRows::Bytes(rows));
    char* cursor = bytes.data() + 16;
    StringField field{};
    ClipboardRows::Write(bytes.data(), cursor, field, rows);
    ASSERT_TRUE(ClipboardRows::Valid(bytes, field, 16));

    auto paste = [&](int x) {
        ClipboardUnits::Batch batch;
        std::vector<Handle> ids;
        ClipboardRows::VisitWithMetadata(bytes.data(), field, [&](std::string_view row, uint64_t sourceId) {
            auto obj = Parse(Kind::Unit, {}, row);
            obj.X = x;
            ids.push_back(batch.Add(units, obj, row, sourceId));
        });
        ClipboardUnits::Links links;
        batch.Collect(links);
        links.Apply(units);
        return ids;
    };
    const auto leader = units.Find("18")->Id;
    const auto first = paste(105);
    ASSERT_EQ(first.size(), 3u);
    const auto undo = units.Record();
    const auto second = paste(110);
    ASSERT_EQ(second.size(), 3u);
    auto check = [&](const std::vector<Handle>& ids) {
        for (auto id : ids) ASSERT_NE(units.Resolve(id), nullptr);
        EXPECT_EQ(units.Resolve(ids[0])->Follows, ids[2]);
        EXPECT_EQ(units.Resolve(ids[1])->Follows, ids[0]);
        EXPECT_EQ(units.FollowIndex(*units.Resolve(ids[2])), -1);
        EXPECT_EQ(units.AtCell(units.Resolve(ids[0])->X, 100).back(), ids[2].Slot);
        EXPECT_TRUE(units.Value(ids[0].Slot).ends_with(",0,-1,0," +
            std::to_string(units.Ordinal(ids[2].Slot)) + ",0,0,extra,"));
    };
    check(first);
    check(second);
    EXPECT_EQ(units.Find("4")->Follows, leader);
    const auto redo = units.Record();
    units.Restore(undo);
    EXPECT_EQ(units.Resolve(second[0]), nullptr);
    check(first);
    units.Restore(redo);
    units.Remove(leader);
    Drain(units);
    check(first);
    check(second);
}

TEST(MapObjectClipboard, SkippedLeaderCannotBindToOriginalOrUnrelatedDestination)
{
    Pool source(Kind::Unit);
    source.Import({{"0", "H,Leader"}, {"1", "H,Follower,256,120,121,0,Guard,None,0,-1,0,0,0,0"}});
    ClipboardUnits::ExternalTargets outside;
    const auto selectBoth = [](const Object&) { return true; };
    const auto id = ClipboardUnits::SourceId(source, 1, outside, selectBoth);
    const auto row = source.Value(1);
    const auto leader = ClipboardUnits::SourceId(source, 0, outside, selectBoth);
    ASSERT_TRUE(outside.empty());
    ClipboardUnits::Batch clipped;
    auto follower = Parse(Kind::Unit, {}, row);
    const auto copy = clipped.Add(source, follower, row, id);
    ClipboardUnits::Links clippedLinks;
    clipped.Collect(clippedLinks, &outside);
    clippedLinks.Apply(source);
    EXPECT_EQ(source.FollowIndex(*source.Resolve(copy)), -1);

    Pool destination(Kind::Unit);
    destination.Import({{"0", "H,Other"}});
    ClipboardUnits::Batch batch;
    follower = Parse(Kind::Unit, {}, row);
    const auto newFollower = batch.Add(destination, follower, row, id);
    auto target = Parse(Kind::Unit, {}, "H,Leader");
    const auto newLeader = batch.Add(destination, target, "H,Leader", leader);
    ClipboardUnits::Links links;
    batch.Collect(links);
    links.Apply(destination);
    EXPECT_EQ(destination.Resolve(newFollower)->Follows, newLeader);
}

TEST(MapObjectClipboard, ExternalLeaderMustBeTheSameLiveObject)
{
    Pool units(Kind::Unit);
    units.Import({{"0", "H,Other"}, {"1", "H,Leader"},
        {"2", "H,Follower,256,120,121,0,Guard,None,0,-1,0,1,0,0"}});
    const auto leader = units.Find("1")->Id;
    ClipboardUnits::ExternalTargets outside;
    const auto id = ClipboardUnits::SourceId(units, units.Find("2")->Id.Slot, outside,
        [](const Object&) { return false; });
    const auto row = units.Value(units.Find("2")->Id.Slot);
    auto paste = [&](const ClipboardUnits::ExternalTargets* originals) {
        ClipboardUnits::Batch batch;
        auto data = Parse(Kind::Unit, {}, row);
        const auto copy = batch.Add(units, data, row, id);
        ClipboardUnits::Links links;
        batch.Collect(links, originals);
        links.Apply(units);
        return units.Resolve(copy)->Follows;
    };
    units.Remove(units.Find("0")->Id);
    units.Remove(units.Find("2")->Id);
    EXPECT_EQ(paste(&outside), leader);
    EXPECT_FALSE(paste(nullptr));
    units.Remove(leader);
    ASSERT_EQ(units.Add({}, "1", leader.Slot).Slot, leader.Slot);
    EXPECT_FALSE(paste(&outside));
    units.Reset();
    units.Import({{"0", "H,Different"}, {"1", "H,Different"}});
    EXPECT_FALSE(paste(&outside));
}

TEST(MapObjectClipboard, AreaRepeatsLinkOnlyWithinTheirOwnCopyAfterAllInsertions)
{
    Pool units(Kind::Unit);
    units.Import({{"0", "H,Other"}, {"3", "H,Other"}});
    ClipboardUnits::Links links;
    auto undo = units.Record();
    auto repeat = [&](int x, bool clipped) {
        ClipboardUnits::Batch copy;
        const char* row = "H,Follower,256,120,121,0,Guard,None,0,-1,0,0,0,0";
        auto data = Parse(Kind::Unit, {}, row);
        data.X = x;
        const auto follower = copy.Add(units, data, row, 2);
        Handle leader;
        if (!clipped)
        {
            auto target = Parse(Kind::Unit, {}, "H,Leader");
            target.X = x + 1;
            leader = copy.Add(units, target, "H,Leader", 1);
        }
        copy.Collect(links);
        return std::pair{follower, leader};
    };
    const auto first = repeat(120, false);
    const auto edge = repeat(122, true);
    const auto last = repeat(124, false);
    EXPECT_FALSE(units.Resolve(first.first)->Follows);
    links.Apply(units);
    EXPECT_EQ(units.Resolve(first.first)->Follows, first.second);
    EXPECT_EQ(units.Resolve(last.first)->Follows, last.second);
    EXPECT_EQ(units.FollowIndex(*units.Resolve(edge.first)), -1);
    EXPECT_EQ(undo->Before.size(), 5u);
    units.Restore(undo);
    EXPECT_EQ(units.Size(), 2);
}

TEST(MapObjectClipboard, UnmarkedVehicleRowsKeepLegacyFollowSemantics)
{
    Pool units(Kind::Unit);
    units.Import({{"0", "H,Leader"}});
    ClipboardUnits::ExternalTargets outside;
    EXPECT_EQ(ClipboardUnits::SourceId(units, 0, outside, [](const Object&) { return true; }), 0u);
    ClipboardUnits::Batch batch;
    const char* row = "H,Follower,256,120,121,0,Guard,None,0,-1,0,0,0,0";
    auto data = Parse(Kind::Unit, {}, row);
    const auto copy = batch.Add(units, data, row, 0);
    ClipboardUnits::Links links;
    batch.Collect(links);
    links.Apply(units);
    EXPECT_EQ(units.Resolve(copy)->Follows, units.Find("0")->Id);
}

TEST(MapObjectClipboard, BuildingPlacementSurvivesDifferentAnchorsAndRepeatedRows)
{
    const std::string first = "H,GACNST,256,160,150,0,None,0,0,1,0,0,None,None,None,1,0,Extra";
    const std::string second = "H,GAPILL,256,161,150,0,None,0,0,1,0,0,None,None,None,1,0";
    std::string rows;
    constexpr uint64_t large = (uint64_t{1} << 40) + 3;
    ClipboardRows::Append(rows, first, large);
    ClipboardRows::Append(rows, second, 2);
    ClipboardRows::Append(rows, first, large + 1);
    ClipboardRows::Append(rows, second);
    std::vector<char> bytes(32 + ClipboardRows::Bytes(rows));
    auto* cursor = bytes.data() + 32;
    StringField field{};
    ClipboardRows::Write(bytes.data(), cursor, field, rows);
    ASSERT_TRUE(ClipboardRows::Valid(bytes, field, 32));
    EXPECT_STREQ(bytes.data() + field.Offset, first.c_str());
    std::vector<std::string> values;
    std::vector<uint64_t> order;
    ClipboardRows::VisitWithMetadata(bytes.data(), field, [&](std::string_view row, uint64_t placement) {
        values.emplace_back(row);
        order.push_back(placement);
    });
    EXPECT_EQ(values, (std::vector<std::string>{first, second, first, second}));
    EXPECT_EQ(order, (std::vector<uint64_t>{large, 2, large + 1, 0}));

    auto partial = field;
    partial.Length = static_cast<uint16_t>(first.size() + 2 + sizeof(uint32_t));
    bytes[partial.Offset + partial.Length] = 0;
    EXPECT_FALSE(ClipboardRows::Valid(bytes, partial, 32));
}

TEST(MapObjectClipboard, RetainsStackOrderAndModFieldsAcrossLargeRows)
{
    for (int count : {1, 3, 5, 1500})
    {
        std::string rows;
        for (int i = 0; i < count; ++i)
            ClipboardRows::Append(rows, "H,T" + std::to_string(i) + ",256,100,101,64,Guard,None,0,-1,0,-1,0,0,extension,");
        StringField field{};
        std::vector<char> buffer(32 + ClipboardRows::Bytes(rows));
        auto* cursor = buffer.data() + 32;
        ClipboardRows::Write(buffer.data(), cursor, field, rows);
        ASSERT_EQ(cursor, buffer.data() + buffer.size());
        ASSERT_TRUE(ClipboardRows::Valid(buffer, field, 32));
        EXPECT_FALSE(ClipboardRows::Valid(std::span(buffer).first(buffer.size() - 1), field, 32));
        if (count == 1)
        {
            EXPECT_EQ(field.Offset, 32u);
            EXPECT_EQ(field.Length, rows.size());
            EXPECT_STREQ(buffer.data() + 32, rows.c_str());
        }
        Pool pool(Kind::Unit);
        ClipboardRows::Visit(buffer.data(), field, [&](std::string_view row) {
            auto obj = Parse(Kind::Unit, {}, row);
            obj.X = 200;
            pool.Add(obj, {}, -1, FString(row));
        });
        const auto& occupants = pool.AtCell(200, 100);
        ASSERT_EQ(occupants.size(), count);
        EXPECT_EQ(occupants.back(), count - 1);
        EXPECT_EQ(pool.Value(occupants.back()), "H,T" + std::to_string(count - 1)
            + ",256,100,200,64,Guard,None,0,-1,0,-1,0,0,extension,");
    }
}
