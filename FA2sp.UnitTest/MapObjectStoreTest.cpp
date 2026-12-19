#include "TestCommon.h"
#include <MapObjects/Host.h>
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
