#include "TestCommon.h"
#include <Miscs/Hooks.INI.h>
#include <Helpers/CINIOrderTracker.h>
#include <Helpers/MapLabelLookup.h>
#include <Helpers/IndexedIniEntries.h>
#include <Helpers/MultimapHelper.h>
#include <Helpers/ReferenceIndex.h>
#include <Helpers/IniOutput.h>
#include <Ext/CIsoView/BaseTilePixels.h>
#include <Ext/CMapData/MinimapObjects.h>
#include <Ext/CLoading/AssetLookup.h>

extern std::unordered_map<std::string, std::string> TestIncludeFiles;

namespace
{
    FString SectionName(const char* name) { return name; }

    struct ReferenceTest : testing::Test
    {
        CINIExt data;
        void TearDown() override { CINIOrderTracker::Clear(&data); }
    };

    struct IncludeTest : testing::Test
    {
        bool allowIncludes = ExtConfigs::AllowIncludes;
        bool includeType = ExtConfigs::IncludeType;
        bool allowInherits = ExtConfigs::AllowInherits;
        bool inheritType = ExtConfigs::InheritType;
        bool allowPlusEqual = ExtConfigs::AllowPlusEqual;
        bool orderKeys = CINIExt::GetAdaptiveSorting();
        bool orderSections = CINIExt::GetKeepSectionSorting();
        CINIExt data;

        void SetUp() override
        {
            ExtConfigs::AllowIncludes = true;
            ExtConfigs::IncludeType = false;
        }

        void TearDown() override
        {
            ExtConfigs::AllowIncludes = allowIncludes;
            ExtConfigs::IncludeType = includeType;
            ExtConfigs::AllowInherits = allowInherits;
            ExtConfigs::InheritType = inheritType;
            ExtConfigs::AllowPlusEqual = allowPlusEqual;
            CINIExt::SetAdaptiveSorting(orderKeys);
            CINIExt::SetKeepSectionSorting(orderSections);
            TestIncludeFiles.clear();
            CINIOrderTracker::Clear(&data);
        }

        void Load(std::string text)
        {
            data.LoadINIExt(reinterpret_cast<uint8_t*>(text.data()), text.size(), nullptr, true, true, true);
        }

        std::vector<std::string> Keys()
        {
            std::vector<std::string> keys;
            for (const auto& [index, key] : data.ParseIndiciesData("Types"))
                keys.emplace_back(key.GetString());
            return keys;
        }
    };
}

TEST(MapLabelLookupTest, UsesExactIDAndKeepsFirstDuplicateAndNoneOffset)
{
    const char* labels[] = { "None", "01 (A)", "010 (B)", "10 (C)", "10 (D)", "AA (E)" };
    int visits = 0;
    auto lookup = [&](const char* id) {
        return FindSortedMapLabel(id, 6, true, [&](int i) { ++visits; return labels[i]; });
    };
    EXPECT_EQ(lookup(""), -1);
    EXPECT_EQ(visits, 0);
    EXPECT_EQ(lookup("None"), 0);
    EXPECT_EQ(lookup("01"), 1);
    EXPECT_EQ(lookup("010"), 2);
    EXPECT_EQ(lookup("10"), 3);
    EXPECT_EQ(lookup("AA"), 5);
    EXPECT_EQ(lookup("aa"), -1);
    EXPECT_EQ(lookup("0"), -1);
    EXPECT_EQ(lookup("missing"), -1);
    EXPECT_EQ(FindSortedMapLabel("01", 5, false, [&](int i) { return labels[i + 1]; }), 0);
    EXPECT_EQ(FindSortedMapLabel("01", 0, true, [&](int i) { return labels[i]; }), -1);
}

TEST(MapLabelLookupTest, BoundsProbesForLargeLists)
{
    std::vector<std::string> labels;
    for (int i = 10000; i < 14096; ++i)
        labels.push_back(std::to_string(i) + " (name)");
    for (int i = 0; i < 4096; ++i)
    {
        int probes = 0;
        int row = FindSortedMapLabel(std::to_string(10000 + i), 4096, false,
            [&](int j) { ++probes; return labels[j].c_str(); });
        ASSERT_EQ(row, i);
        ASSERT_LE(probes, 14);
    }
}

TEST_F(ReferenceTest, MatchesOneAndTwoArgumentEventsAndCustomTeams)
{
    using Kind = ReferenceParameters::Kind;
    data.WriteString("EventsRA2", "3", "Event,T,W");
    data.WriteString("ParamTypes", "W", "Waypoint,1");
    data.WriteString("ParamTypes", "T", "Team,500");
    data.WriteString("NewParamTypes", "500", "TeamTypes,extra");
    ReferenceParameters types(data, SectionName);
    const FString one[] = { "1", "4", "" };
    const FString two[] = { "2", "0123", "4" };
    const auto isTeam = [](const FString& id) { return id == "0123"; };
    const auto isPoint = [](const FString& id) { return id == "4"; };
    EXPECT_TRUE(types.MatchEvent("3", one, Kind::Waypoint, isPoint));
    EXPECT_FALSE(types.MatchEvent("3", one, Kind::Team, isPoint));
    EXPECT_TRUE(types.MatchEvent("3", two, Kind::Team, isTeam));
    EXPECT_TRUE(types.MatchEvent("3", two, Kind::Waypoint, isPoint));
    EXPECT_FALSE(types.MatchEvent("absent", two, Kind::Waypoint, isPoint));
}

TEST_F(ReferenceTest, HonorsSeventhParameterExclusionAndRefreshesBetweenPasses)
{
    using Kind = ReferenceParameters::Kind;
    data.WriteString("ActionsRA2", "1", "Action,-7,0,0,0,0,T,1");
    data.WriteString("ActionsRA2", "2", "Action,0,0,0,0,0,T,1");
    data.WriteString("ParamTypes", "T", "Team,15");
    data.WriteString("DontSaveAsWP", "0", "7");
    const FString args[] = { "0", "0", "0", "0", "0", "ABC", "Z" };
    const auto matches = [](const FString& id) { return id == "ABC"; };
    ReferenceParameters pass(data, SectionName);
    EXPECT_TRUE(pass.GetAction("1").Matches(args, Kind::Team, matches));
    EXPECT_FALSE(pass.GetAction("1").waypoint7);
    EXPECT_TRUE(pass.GetAction("2").waypoint7);
    EXPECT_FALSE(pass.GetAction("missing").waypoint7);

    data.WriteString("ParamTypes", "T", "Waypoint,1");
    ReferenceParameters next(data, SectionName);
    EXPECT_TRUE(next.GetAction("1").Matches(args, Kind::Waypoint, matches));
    EXPECT_FALSE(next.GetAction("1").Matches(args, Kind::Team, matches));
}

TEST_F(ReferenceTest, HandlesSparseScriptsPackedFieldsAndCanonicalKeysOnly)
{
    data.WriteString("ScriptsRA2", "1", "Single,W");
    data.WriteString("ScriptsRA2", "2", "Both,P");
    data.WriteString("ScriptParams", "W", "Waypoint,1");
    data.WriteString("ScriptParams", "P", "Low,1,High,1");
    data.WriteString("Script", "0", "1,8");
    data.WriteString("Script", "49", "2,327683");
    data.WriteString("Script", "50", "1,9");
    data.WriteString("Script", "01", "1,9");
    data.WriteString("Script", "Name", "1,9");
    data.WriteString("Script", "15", "1,9,more");
    data.WriteString("Script", "17", "bad,9");
    auto* script = data.GetSection("Script");
    ASSERT_NE(script, nullptr);
    ReferenceParameters pass(data, SectionName);
    EXPECT_TRUE(pass.ScriptUsesWaypoint(*script, 8));
    EXPECT_TRUE(pass.ScriptUsesWaypoint(*script, 3));
    EXPECT_TRUE(pass.ScriptUsesWaypoint(*script, 5));
    EXPECT_FALSE(pass.ScriptUsesWaypoint(*script, 9));
    EXPECT_FALSE(pass.ScriptUsesWaypoint(*script, 327683));
}

TEST_F(IncludeTest, PreservesUntouchedOrderAndAppendsOverridesInSourceOrder)
{
    TestIncludeFiles["first.ini"] = "[Types]\nC=new\nZ=1\nA=override\n";
    Load("[#include]\n1=first.ini\n[Types]\nA=1\nB=2\nC=3\na=4\n");
    EXPECT_EQ(Keys(), (std::vector<std::string>{ "B", "a", "C", "Z", "A" }));
    EXPECT_STREQ(data.GetString("Types", "C"), "new");
    EXPECT_STREQ(data.GetString("Types", "A"), "override");
    EXPECT_STREQ(data.GetString("Types", "a"), "4");
}

TEST_F(IncludeTest, StartsWithEmptyTargetAndProcessesNestedFilesOnlyOnce)
{
    TestIncludeFiles["first.ini"] = "[Types]\nX=1\nY=2\nZ=3\n[#include]\n2=next.ini\n";
    TestIncludeFiles["next.ini"] = "[Types]\nY=changed\nA=added\n[#include]\n3=first.ini\n";
    Load("[#include]\n1=first.ini\n");
    EXPECT_EQ(Keys(), (std::vector<std::string>{ "X", "Z", "Y", "A" }));
    EXPECT_STREQ(data.GetString("Types", "Y"), "changed");
}

TEST(BaseTilePixelsTest, MatchesTwoPassExpansionWithClippedAndEmptyRows)
{
    Palette palette;
    for (int i = 0; i < 256; ++i)
        palette.Data[i] = BGRStruct(static_cast<BYTE>(255 - i), static_cast<BYTE>(i ^ 123), static_cast<BYTE>(i));
    bool mask[1800]{};
    for (int i = 0; i < 1800; ++i)
        mask[i] = (i % 7 != 0);

    CTileBlockClass tile{};
    tile.BlockWidth = 83;
    tile.BlockHeight = 52;
    std::vector<unsigned char> source(tile.BlockWidth * tile.BlockHeight);
    for (size_t i = 0; i < source.size(); ++i)
        source[i] = static_cast<unsigned char>(i);
    std::vector<CTileBlockClass::ValidRangeData> ranges(tile.BlockHeight);
    for (int y = 0; y < tile.BlockHeight; ++y)
        ranges[y] = y % 5 == 0 ? CTileBlockClass::ValidRangeData{ 82, 0 } :
            CTileBlockClass::ValidRangeData{ static_cast<short>(y - 10), static_cast<short>(90 - y) };
    tile.ImageData = source.data();
    tile.pPixelValidRanges = ranges.data();
    BaseTilePixels::Pixels output;
    for (int dx : { -85, -23, 0, 4, 60 })
    for (int dy : { -55, -20, 0, 5, 31 })
    {
        tile.XMinusExX = static_cast<short>(dx);
        tile.YMinusExY = static_cast<short>(dy);
        unsigned char indices[1800]{};
        for (int y = 0; y < tile.BlockHeight; ++y)
        for (int x = 0; x < tile.BlockWidth; ++x)
        {
            if (x < ranges[y].First || x > ranges[y].Last || x + dx < 0 || x + dx >= 60 ||
                y + dy < 0 || y + dy >= 30)
                continue;
            int pos = (y + dy) * 60 + x + dx;
            if (mask[pos])
                indices[pos] = source[y * tile.BlockWidth + x];
        }
        BaseTilePixels::Expand(tile, palette, mask, output);
        for (int pos = 0; pos < 1800; ++pos)
        {
            const auto& color = palette.Data[indices[pos]];
            const uint32_t expected = RGB(color.R, color.G, color.B) | (indices[pos] ? 0xff000000u : 0);
            ASSERT_EQ(output[pos], expected) << dx << ", " << dy << " at " << pos;
        }
    }
}

TEST(AssetLookupTest, PrioritiesAndMixNumbersStayDistinct)
{
    using namespace AssetLookup;
    std::vector<Source> attempts;
    const auto result = Resolve(false, 2, [&](Location loc) -> Location {
        attempts.push_back(loc.source);
        if (loc.source == Source::Extra)
            EXPECT_EQ(loc.index, static_cast<int>(attempts.size()) - 2);
        if (loc.source == Source::OriginalMix)
            return {loc.source, 1};
        return {};
    });
    EXPECT_EQ(attempts, (std::vector<Source>{Source::High, Source::Extra, Source::Extra,
        Source::Game, Source::Pack, Source::ExtendedMix, Source::OriginalMix}));
    EXPECT_EQ(1, result.MixResult());
    EXPECT_EQ(0, (Location{Source::ExtendedMix, 0}).MixResult());
    EXPECT_EQ(-1, (Location{Source::Extra, 1}).MixResult());
    EXPECT_EQ(-2, Location{}.MixResult());
    attempts.clear();
    auto editor = Resolve(true, 4, [&](Location loc) { attempts.push_back(loc.source); return loc; });
    EXPECT_EQ(attempts, (std::vector<Source>{Source::Editor}));
    EXPECT_EQ(Source::Editor, editor.source);
    EXPECT_EQ(Source::Low, Resolve(false, 2, [](Location loc) {
        return loc.source == Source::Low ? loc : Location{};
    }).source);
}

TEST(AssetLookupTest, FullPathAndEditorAreIndependentOfVirtualBasename)
{
    using namespace AssetLookup;
    ByteCache cache;
    const uint8_t first[]{11}, second[]{22}, editor[]{33};
    cache.Store("one\\tank.shp", false, first, 5);
    cache.Store("two/tank.shp", false, second, 6);
    cache.Store("one\\tank.shp", true, editor, 7);
    EXPECT_STREQ("tank.shp", BaseName("one\\tank.shp"));
    EXPECT_STREQ("tank.shp", BaseName("two/tank.shp"));
    EXPECT_EQ(11, cache.Find("one\\tank.shp", false, 8).front());
    EXPECT_EQ(22, cache.Find("two/tank.shp", false, 8).front());
    EXPECT_EQ(33, cache.Find("one\\tank.shp", true, 8).front());
    EXPECT_TRUE(cache.Find("tank.shp", false, 8).empty());
    cache.Clear();
    EXPECT_EQ(0u, cache.Size());
    EXPECT_TRUE(cache.Find("two/tank.shp", false, 9).empty());
}

TEST(AssetLookupTest, ExpiryPrecedesCopyAndHitsDoNotPinOldContent)
{
    using namespace AssetLookup;
    ByteCache cache;
    const uint8_t data[]{1, 2, 3};
    cache.Store("a", false, data, 10);
    cache.Store("a", true, data, 10);
    EXPECT_EQ(3u, cache.Find("a", false, 510).size());
    EXPECT_TRUE(cache.Find("a", false, 511).empty());
    EXPECT_EQ(3u, cache.Size());
    cache.Store("b", false, data, 1100);
    EXPECT_EQ(3u, cache.Size());
    cache.Store("b", false, std::span(data).first(1), 1200);
    EXPECT_EQ(1u, cache.Size());
    std::vector<uint8_t> big(ByteCache::MaxBytes + 1);
    cache.Store("large", false, big, 1200);
    EXPECT_TRUE(cache.Find("large", false, 1201).empty());
    cache.Store("full", false, std::span(big).first(ByteCache::MaxBytes), 1202);
    EXPECT_LE(cache.Size(), ByteCache::MaxBytes);
    EXPECT_EQ(ByteCache::MaxBytes, cache.Find("full", false, 1203).size());
}

namespace
{
    struct SampleEvent { FString EventNum, Params[3]; };
    struct SampleAction { FString ActionNum, Params[7]; };
    struct SampleTrigger
    {
        std::vector<SampleEvent> Events;
        std::vector<SampleAction> Actions;
    };
    using SampleTriggers = FMap<std::shared_ptr<SampleTrigger>>;
}

TEST_F(ReferenceTest, WaypointsKeepSourceOrderAndRefreshNamesDirectlyFromIni)
{
    using namespace MapReferences;
    data.WriteString("ParamTypes", "P", "Waypoint,1");
    data.WriteString("EventsRA2", "1", "Event,P,P");
    data.WriteString("ActionsRA2", "2", "Action,P,0,0,0,0,0,1");
    data.WriteString("ScriptsRA2", "1", "Both,W");
    data.WriteString("ScriptParams", "W", "Low,1,High,1");
    data.WriteString("Triggers", "TR", "USA,<none>,Old name,0,1,1,1,0");
    data.WriteString("ScriptTypes", "0", "SC");
    data.WriteString("SC", "49", "1,327683"); // low=3, high=5
    data.WriteString("SC", "1", "1,327683");
    data.WriteString("TeamTypes", "0", "TT");
    data.WriteString("TT", "Name", "First");
    data.WriteString("TT", "Waypoint", "D");
    data.WriteString("TT", "TransportWaypoint", "F");
    data.WriteString("TT", "UseTransportOrigin", "no");
    SampleTriggers triggers;
    auto t = triggers["TR"] = std::make_shared<SampleTrigger>();
    t->Events.push_back({"1", {"2", "3", "3"}});
    t->Events.push_back({"1", {"1", "3", ""}});
    t->Actions.push_back({"2", {"03", "", "", "", "", "", "D"}});
    auto query = [&](const char* id) {
        const Waypoints references(data, triggers, data, SectionName);
        Hits result;
        references.ForEach(id, [&](const Hit& hit) { result.push_back(hit); });
        return result;
    };
    const auto hits = query("3");
    ASSERT_EQ(hits.size(), 4u);
    EXPECT_EQ(hits[0].kind, Kind::Event);
    EXPECT_EQ(hits[1].kind, Kind::Action);
    EXPECT_EQ(hits[2].kind, Kind::Script);
    EXPECT_EQ(hits[3].kind, Kind::Team);
    ASSERT_EQ(query("03").size(), 3u);
    EXPECT_EQ(query("03")[0].kind, Kind::Action);
    ASSERT_EQ(query("5").size(), 1u);
    EXPECT_EQ(query("5")[0].kind, Kind::Script);
    EXPECT_TRUE(CurrentName(data, hits[0]) == "Old name");
    EXPECT_TRUE(CurrentName(data, hits[3]) == "First");
    *data.TryGetString("Triggers", "TR") = "USA,<none>,New name,0,1,1,1,0";
    *data.TryGetString("TT", "Name") = "Second";
    EXPECT_TRUE(CurrentName(data, hits[0]) == "New name");
    EXPECT_TRUE(CurrentName(data, hits[3]) == "Second");
    *data.TryGetString("TT", "UseTransportOrigin") = "yes";
    EXPECT_EQ(query("5").size(), 2u);
    *data.TryGetString("TT", "TransportWaypoint") = "D";
    EXPECT_EQ(query("3").size(), 4u);
    EXPECT_EQ(query("5").size(), 1u);
}

TEST_F(ReferenceTest, DecodedSeventhParameterDoesNotMatchPaddedKeyOrExcludedOpcode)
{
    using namespace MapReferences;
    data.WriteString("ActionsRA2", "1", "Action,-7,0,0,0,0,0,1");
    SampleTriggers triggers;
    auto t = triggers["T"] = std::make_shared<SampleTrigger>();
    t->Actions.push_back({"1", {"", "", "", "", "", "", "aa"}});
    const Waypoints first(data, triggers, data, SectionName);
    int hits = 0;
    const auto count = [&](const Hit&) { ++hits; };
    first.ForEach("026", count);
    EXPECT_EQ(hits, 0);
    first.ForEach("26", count);
    EXPECT_EQ(hits, 1);
    data.WriteString("DontSaveAsWP", "0", "7");
    Waypoints(data, triggers, data, SectionName).ForEach("26", count);
    EXPECT_EQ(hits, 1);
    EXPECT_EQ(ReferenceParameters::DecodeWaypoint(""), -1);
    EXPECT_EQ(ReferenceParameters::DecodeWaypoint("0"), 0);
}

TEST_F(ReferenceTest, NewLookupSeesDirectIniEditsAndReplacedSections)
{
    using namespace MapReferences;
    data.WriteString("TeamTypes", "0", "TT");
    data.WriteString("TT", "Waypoint", "A");
    data.WriteString("ScriptTypes", "0", "SC");
    data.WriteString("ScriptsRA2", "1", "Single,W");
    data.WriteString("ScriptParams", "W", "Waypoint,1");
    data.WriteString("SC", "0", "1,0");
    const SampleTriggers triggers;
    const auto count = [&](const char* id) {
        size_t result = 0;
        Waypoints(data, triggers, data, SectionName).ForEach(id, [&](const Hit&) { ++result; });
        return result;
    };
    EXPECT_EQ(count("0"), 2u);

    // Host dictionary writes and section deletion bypass CINIExt completely.
    *data.TryGetString("TT", "Waypoint") = "B";
    *data.TryGetString("SC", "0") = "1,1";
    EXPECT_EQ(count("0"), 0u);
    EXPECT_EQ(count("1"), 2u);
    ASSERT_TRUE(data.CINI::DeleteSection("TT"));
    EXPECT_EQ(count("1"), 1u);
    data.CINI::WriteString("TT", "Waypoint", "C");
    EXPECT_EQ(count("2"), 1u);
    EXPECT_EQ(count("1"), 1u);
}

TEST_F(ReferenceTest, NewLookupUsesCurrentTriggerParametersAndDefinitions)
{
    using namespace MapReferences;
    data.WriteString("EventsRA2", "1", "Event,0,P");
    data.WriteString("ParamTypes", "P", "Waypoint,1");
    SampleTriggers triggers;
    auto trigger = triggers["TR"] = std::make_shared<SampleTrigger>();
    trigger->Events.push_back({"1", {"1", "3", ""}});
    const auto count = [&](const char* id) {
        size_t result = 0;
        Waypoints(data, triggers, data, SectionName).ForEach(id, [&](const Hit&) { ++result; });
        return result;
    };
    EXPECT_EQ(count("3"), 1u);
    trigger->Events[0].Params[1] = "5";
    EXPECT_EQ(count("3"), 0u);
    EXPECT_EQ(count("5"), 1u);
    *data.TryGetString("ParamTypes", "P") = "Team,15";
    EXPECT_EQ(count("5"), 0u);
    *data.TryGetString("ParamTypes", "P") = "Waypoint,1";
    EXPECT_EQ(count("5"), 1u);
    triggers.clear();
    EXPECT_EQ(count("5"), 0u);
}

TEST_F(ReferenceTest, ReadOnlySaveVisitorsMatchSnapshotInAllOrderingModes)
{
    data.WriteString("Z", "10", "ten");
    data.WriteString("Z", "Label", "a");
    data.WriteString("Z", "2", "two");
    data.WriteString("A", "001", "");
    data.WriteString("A", "1", "one");
    CINIOrderTracker::RecordKey(&data, "Z", "stale");
    data.CINI::WriteString("Z", "Untracked", "raw");
    data.CINI::WriteString("UntrackedSection", "Key", "Value");
    for (bool sections : {false, true})
    for (bool keys : {false, true})
    {
        std::ostringstream snapshot, visitor;
        for (const auto& [name, section] : CINIOrderTracker::GetSections(&data, sections))
        {
            snapshot << '[' << name.GetString() << "]\n";
            for (const auto& [k, v] : CINIOrderTracker::GetEntries(&data, name, section, keys))
                snapshot << k.GetString() << '=' << v.GetString() << '\n';
        }
        CINIOrderTracker::VisitSections(&data, sections, [&](const auto& name, auto* section) {
            visitor << '[' << name.GetString() << "]\n";
            CINIOrderTracker::VisitEntries(&data, name, section, keys, [&](const auto& key, const auto& value) {
                visitor << key.GetString() << '=' << value.GetString() << '\n';
            });
        });
        EXPECT_EQ(snapshot.str(), visitor.str());
        const auto out = IniOutput::Take(visitor, false);
        EXPECT_EQ(std::string(out), snapshot.str());
        EXPECT_NE(out.find("Untracked=raw"), FString::npos);
    }
}

TEST_F(ReferenceTest, PointerWritesKeepExistingFlagAndRevalidateSectionName)
{
    EXPECT_FALSE(data.WriteString("A", "Name", "original"));
    EXPECT_TRUE(data.WriteString("A", "Name", "original"));
    auto* first = data.GetSection("A");
    EXPECT_TRUE(data.WriteString(first, "Name", "changed"));
    EXPECT_FALSE(data.WriteString(first, "Key", "one"));
    EXPECT_TRUE(data.DeleteKey(first, "Key"));
    EXPECT_FALSE(data.DeleteKey(first, "Key"));
    EXPECT_TRUE(data.DeleteSection("A"));
    auto* second = data.AddSection("B");
    ASSERT_TRUE(second);
    EXPECT_FALSE(data.WriteString(second, "Key", "two"));
    ASSERT_NE(CINIOrderTracker::GetKeyOrder(&data, "B"), nullptr);
    EXPECT_TRUE(CINIOrderTracker::GetKeyOrder(&data, "B")->Contains("Key"));
    EXPECT_EQ(CINIOrderTracker::GetKeyOrder(&data, "A"), nullptr);
}

TEST(IniOutputTest, MovedStreamKeepsExactBytesAndEncodingForPackLifetime)
{
    const std::string text = "[Preview]\nSize=0,0,1,1\n[PreviewPack]\n1=" + std::string(70000, 'A') +
        "\n[Map]\nTheater=SNOW\n; \xD6\xD0\xCE\xC4\n";
    for (bool utf8 : {false, true})
    {
        FString expected(text);
        if (utf8)
            expected.toUTF8();
        std::ostringstream stream;
        stream << text;
        auto output = IniOutput::Take(stream, utf8);
        auto* payload = output.data();
        auto size = output.size();
        stream << "other bytes";
        EXPECT_EQ(std::string(payload, size), std::string(expected));
    }
}

TEST(MinimapObjectsTest, MatchesSeparatePassesForEverySlotAndCombinationOfObjectTypes)
{
    struct Cell
    {
        short Structure, Unit, Aircraft, Infantry[3];
    };
    auto occupied = [](int flags, int bit) -> short { return (flags & bit) ? 0 : -1; };
    auto cell = [&](int flags) {
        return Cell{ occupied(flags, 1), occupied(flags, 2), occupied(flags, 4),
            { occupied(flags, 8), occupied(flags, 16), occupied(flags, 32) } };
    };
    std::vector<Cell> oldCells, newCells;
    for (int from = 0; from < 64; ++from)
        for (int to = 0; to < 64; ++to)
        {
            oldCells.push_back(cell(from));
            newCells.push_back(cell(to));
        }

    for (unsigned types = 0; types <= MinimapObjects::All; ++types)
    {
        std::vector<int> expected, actual;
        int occupiedCount = 0;
        for (int i = 0; i < 4096; ++i)
        {
            const int selection = (types & 7) | ((types & 8) ? 56 : 0);
            const int oldSlots = (i >> 6) & selection;
            if (oldSlots) ++occupiedCount;
            if (oldSlots & ~(i & 63))
                expected.push_back(i);
        }
        const auto before = MinimapObjects::Capture(oldCells.data(), 4096, types);
        EXPECT_EQ(before.size(), occupiedCount);
        MinimapObjects::RedrawVacated(newCells.data(), 4096, before, [&](int i) { actual.push_back(i); });
        EXPECT_EQ(actual, expected);
    }
}

TEST_F(IncludeTest, ParsedSectionHandlesMixedLineEndingsAndDuplicates)
{
    ExtConfigs::AllowPlusEqual = true;
    for (bool keys : {false, true})
        for (bool sections : {false, true})
        {
            CINIExt::SetAdaptiveSorting(keys);
            CINIExt::SetKeepSectionSorting(sections);
            Load("\xEF\xBB\xBF; UTF8\r\n[Types]\r\n Z = old  ;ignored\nA=one=two\nZ = changed\n"
                 "Empty=\r\n+=new\n[Types]\nExtra=no\n[Other]\nName=last");
            EXPECT_EQ(Keys(), (std::vector<std::string>{"Z", "A", "Empty", "FA2sp0"}));
            EXPECT_STREQ(data.GetString("Types", "Z"), "changed");
            EXPECT_STREQ(data.GetString("Types", "A"), "one=two");
            EXPECT_STREQ(data.GetString("Other", "Name"), "last");
            EXPECT_FALSE(data.KeyExists("Types", "Extra"));
            EXPECT_EQ(CINIOrderTracker::GetKeyOrder(&data, "Types") != nullptr, keys);
            EXPECT_EQ(CINIOrderTracker::GetSectionOrder(&data) != nullptr, sections || keys);
        }
}

TEST_F(IncludeTest, InheritancePreservesLocalValuesAndOnlyAddsMissingKeys)
{
    ExtConfigs::AllowInherits = true;
    ExtConfigs::InheritType = false;
    Load("[Parent]\nX=1\nY=base\n[Types]:[Parent]\nY=local\n");
    EXPECT_STREQ(data.GetString("Types", "X"), "1");
    EXPECT_STREQ(data.GetString("Types", "Y"), "local");
    ExtConfigs::InheritType = true;
    Load("[Parent]\nX=2\nY=base\n[Middle]\n$Inherits=Parent\nZ=3\n[Types]\n$Inherits=Middle\nY=local\n");
    EXPECT_STREQ(data.GetString("Types", "X"), "2");
    EXPECT_STREQ(data.GetString("Types", "Y"), "local");
    EXPECT_STREQ(data.GetString("Types", "Z"), "3");
}

TEST_F(ReferenceTest, NewSectionsOwnTheirDictionariesAfterInsertionAndReuse)
{
    for (int i = 0; i < 128; ++i)
    {
        const auto key = std::to_string(i);
        auto* section = data.AddSection(key.c_str());
        ASSERT_NE(section, nullptr);
        EXPECT_EQ(data.AddSection(key.c_str()), nullptr);
        EXPECT_EQ(data.AddOrGetSection(key.c_str()), section);
        EXPECT_FALSE(data.WriteString(section, "K", key.c_str()));
    }
    for (int i = 0; i < 128; ++i)
    {
        const auto key = std::to_string(i);
        EXPECT_STREQ(data.GetString(key.c_str(), "K"), key.c_str());
        EXPECT_TRUE(data.DeleteSection(key.c_str()));
    }
}

TEST_F(IncludeTest, IndexedVisitorMatchesHostWithMissingSparseAndDuplicateIndices)
{
    Load("[Types]\nD=one\nC=two\nB=three\nA=four\nAA=five\nxyz=six\n1=seven\n");
    auto* section = data.GetSection("Types");
    ASSERT_NE(section, nullptr);
    auto check = [&] {
        using Pairs = std::vector<std::pair<std::string, std::string>>;
        Pairs expected, actual;
        for (const auto& [_, key] : data.ParseIndiciesData("Types"))
            expected.emplace_back(key.GetString(), data.GetString(section, key).GetString());
        VisitIndexedIniEntries(*section, [&](const auto& key, const auto& value) {
            actual.emplace_back(key.GetString(), value.GetString());
        });
        EXPECT_EQ(actual, expected);
    };
    check();
    section->GetIndices().find("A")->second = 0;
    section->GetIndices().find("xyz")->second = 0xffffffff;
    section->GetIndices().find("B")->second = 900;
    check();
    data.DeleteKey("Types", "AA");
    data.DeleteKey("Types", "C");
    data.WriteString("Types", "Missing", "no index");
    check();
}

TEST_F(IncludeTest, MultiIniPreservesFirstPositionLastKeyAndClearsOnSourceChange)
{
    Load("[Types]\n9=B\nX=A\nEmpty=\nOther=B\n");
    CINIExt overlay;
    std::string text = "[Types]\n4=A\n5=C\n6=B\n";
    overlay.LoadINIExt(reinterpret_cast<uint8_t*>(text.data()), text.size(), nullptr, true, true, true);
    MultimapHelper rules{&data};
    EXPECT_STREQ(rules.GetKeyAt("Types", 0), "Other");
    EXPECT_STREQ(rules.GetValueAt("Types", 0), "B");
    EXPECT_STREQ(rules.GetValueAt("Types", 1), "A");
    EXPECT_STREQ(rules.GetValueAt("Types", 2, "fallback"), "fallback");
    EXPECT_STREQ(rules.GetKeyAt("Types", 2), "Empty");
    rules.AddINI(&overlay);
    EXPECT_STREQ(rules.GetKeyAt("Types", 0), "6");
    EXPECT_STREQ(rules.GetKeyAt("Types", 1), "4");
    EXPECT_STREQ(rules.GetKeyAt("Types", 2), "Empty");
    EXPECT_STREQ(rules.GetKeyAt("Types", 3), "5");
    EXPECT_STREQ(rules.GetValueAt("Types", 2), "C");
    EXPECT_STREQ(rules.GetKeyAt("Types", -1, "fallback"), "fallback");
    rules.Clear();
    EXPECT_TRUE(rules.ParseIndicies("Types", true).empty());
    EXPECT_TRUE(rules.ParseIndicies("Types", false).empty());
    CINIOrderTracker::Clear(&overlay);
}

TEST(AssetLookupTest, ExplicitRereadRetiresOnlyTheMatchingSource)
{
    AssetLookup::ByteCache cache;
    const uint8_t bytes[]{1, 2};
    cache.Store("rules.ini", true, bytes, 1);
    cache.Store("rules.ini", false, bytes, 1);
    cache.Forget("rules.ini", false);
    EXPECT_TRUE(cache.Find("rules.ini", false, 2).empty());
    EXPECT_EQ(cache.Find("rules.ini", true, 2).size(), 2u);
    EXPECT_EQ(cache.Size(), 2u);
}
