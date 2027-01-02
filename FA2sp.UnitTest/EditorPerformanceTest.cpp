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
#include <Miscs/CsfStorage.h>
#include <ExtraWindow/CCsfEditor/CsfTriggerTarget.h>
#include <ExtraWindow/CCsfEditor/CsfListOrder.h>
#include <ExtraWindow/CCsfEditor/CsfFileState.h>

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
        bool aresIni = ExtConfigs::AresIniCompatibility;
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
            ExtConfigs::AresIniCompatibility = aresIni;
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

TEST_F(ReferenceTest, CsfReferencesFollowActionAndEventMetadata)
{
    using Kind = ReferenceParameters::Kind;
    data.WriteString("ActionsRA2", "11", "Text,0,T,0,0,0,0,0");
    data.WriteString("EventsRA2", "4", "Event,0,T");
    data.WriteString("ParamTypes", "T", "Label,10");
    ReferenceParameters types(data, SectionName);
    const FString args[] = {"0", "MiSSion:01", "", "", "", "", ""};
    auto label = [](const FString& value) { return Csf::Key(value) == "mission:01"; };
    EXPECT_TRUE(types.GetAction("11").Matches(args, Kind::Csf, label));
    EXPECT_FALSE(types.GetAction("12").Matches(args, Kind::Csf, label));
    const FString event[] = {"1", "MISSION:01", ""};
    EXPECT_TRUE(types.MatchEvent("4", event, Kind::Csf, label));
}

TEST(CsfEditor, NewDocumentInheritsOnlyMainLanguage)
{
    struct Source { std::string name; Csf::Document data; };
    std::vector<Source> sources{{"stringtable00.csf"}, {"Ra2MD.CSF"}};
    sources[0].data.language = 5;
    auto& main = sources[1].data;
    main.language = 9;
    main.entries.push_back({"NAME:UNIT"});
    auto doc = Csf::NewDocument(sources);
    EXPECT_EQ(doc.language, 9u);
    EXPECT_TRUE(doc.entries.empty());
    main.entries.push_back({"CSFLANG", {{L"old"}}});
    main.entries.push_back({"csflang", {{L"Chinese", true, "extra"}}});
    ASSERT_TRUE(doc.Parse(Csf::NewDocument(sources).Encode()));
    ASSERT_EQ(doc.entries.size(), 1u);
    EXPECT_EQ(doc.entries.front().label, "csflang");
    EXPECT_EQ(doc.entries.front().Text(), L"Chinese");
    ASSERT_FALSE(doc.entries.front().values.empty());
    EXPECT_EQ(doc.entries.front().values.front().extra, "extra");
    sources.pop_back();
    EXPECT_EQ(Csf::NewDocument(sources).language, 0u);
}

TEST(CsfEditor, RevertingAllEditsClearsPendingState)
{
    Csf::Document doc;
    doc.entries = {{"one", {{L"a"}}}, {"two", {{L"b"}}}};
    Csf::EditState edits;
    EXPECT_FALSE(edits.Changed(doc));
    auto& rows = edits.Edit(doc);
    rows[0].SetText(L"new");
    EXPECT_TRUE(edits.Changed(doc, 0));
    edits.Edit(doc)[1].label = "renamed";
    rows[0].SetText(L"a");
    EXPECT_TRUE(edits.Changed(doc, 0));
    rows[1].label = "two";
    EXPECT_FALSE(edits.Changed(doc));
    rows.push_back({"added"});
    EXPECT_TRUE(edits.Changed(doc));
    rows.pop_back();
    EXPECT_FALSE(edits.Changed(doc));
}

TEST(CsfListOrder, AllHeadersToggleAndKeepSelectionWithoutChangingFileOrder)
{
    struct File { std::string name; Csf::Document data; };
    File files[] = {{"Z.csf"}, {"a.llf"}};
    files[0].data.entries = {{"A", {{L"Beta"}}}, {"B", {{L"alpha"}}}};
    files[1].data.entries = {{"C", {{L"Alpha"}}}};
    std::vector<Csf::ListRow> rows = {{0, 0, "a"}, {0, 1, "b"}, {1, 0, "c"}, {-1, -1, "d"}};
    Csf::ListOrder order;
    int selected = 1;
    auto click = [&](int column, const char* expected) {
        order.Click(column);
        selected = order.Apply(rows, files, selected, [](const std::string& key) {
            return key == "b" ? 12 : key == "a" ? 2 : 0;
        });
        ASSERT_GE(selected, 0);
        EXPECT_EQ(rows[selected].key, "b");
        std::string labels;
        for (const auto& row : rows) labels += row.key;
        EXPECT_EQ(labels, expected);
    };
    click(Csf::ListOrder::Label, "dcba");
    click(Csf::ListOrder::Label, "abcd");
    click(Csf::ListOrder::Text, "bcad");
    click(Csf::ListOrder::Text, "abcd");
    click(Csf::ListOrder::Source, "cabd");
    click(Csf::ListOrder::Source, "abcd");
    click(Csf::ListOrder::References, "bacd");
    click(Csf::ListOrder::References, "cdab");
    EXPECT_EQ(files[0].data.entries[0].label, "A");
}

TEST(CsfListOrder, DistinguishesDuplicateAndMissingLabels)
{
    struct File { std::string name; Csf::Document data; };
    File files[] = {{"a.csf"}};
    files[0].data.entries = {{"A", {{L"z"}}}, {"a", {{L"a"}}}};
    std::vector<Csf::ListRow> rows = {{0, 0, "a"}, {0, 1, "a"}, {-1, -1, "c"}, {-1, -1, "b"}};
    Csf::ListOrder order;
    order.Click(Csf::ListOrder::Text);
    auto count = [](const std::string&) { return 0; };
    EXPECT_EQ(order.Apply(rows, files, 0, count), 1);
    order.Click(Csf::ListOrder::Label);
    order.Click(Csf::ListOrder::Label);
    EXPECT_EQ(order.Apply(rows, files, 2, count), 1);
    EXPECT_EQ(rows[1].key, "b");
}

TEST(CsfApply, ResolvesNewTriggerWithoutOpeningTheParameterDropdown)
{
    std::vector<Csf::TriggerTarget> targets;
    EXPECT_EQ(Csf::ChooseTarget(targets, -1, nullptr), nullptr);
    auto action = reinterpret_cast<HWND>(1);
    targets.push_back({2, false, 3, action});
    EXPECT_EQ(Csf::ChooseTarget(targets, 2, nullptr), &targets[0]);
    EXPECT_EQ(Csf::ChooseTarget(targets, -1, nullptr), &targets[0]);
    EXPECT_EQ(Csf::ChooseTarget(targets, 2, reinterpret_cast<HWND>(9)), &targets[0]);
    EXPECT_EQ(Csf::ChooseTarget(targets, 0, nullptr), nullptr);
}

TEST(CsfApply, UsesFocusedParameterAndNeverWritesToAnotherVisibleEditor)
{
    auto action = reinterpret_cast<HWND>(1);
    auto event = reinterpret_cast<HWND>(2);
    auto other = reinterpret_cast<HWND>(3);
    const Csf::TriggerTarget targets[] = {{1, false, 2, action}, {1, true, 0, event}, {3, false, 1, other}};
    EXPECT_EQ(Csf::ChooseTarget(targets, 1, nullptr), nullptr);
    EXPECT_EQ(Csf::ChooseTarget(targets, 1, other), nullptr);
    EXPECT_EQ(Csf::ChooseTarget(targets, 1, action), &targets[0]);
    EXPECT_EQ(Csf::ChooseTarget(targets, 1, event), &targets[1]);
    EXPECT_EQ(Csf::ChooseTarget(targets, 3, action), &targets[2]);
}

TEST(StringTables, PriorityMatchesOverrideOrderAndExcludesHelpersByStem)
{
    struct File { std::string name; bool detached = false; };
    const std::vector<File> files = {{"RA2MD.CSF"}, {"stringtable00.csf"}, {"stringtable01.llf"},
        {"Chinese-fa2extra.csf"}, {"English-fa2civilian.ECS"}, {"export.ini", true}};
    auto order = Csf::Priority(files);
    EXPECT_EQ(order, (std::vector<int>{4, 3, 2, 1, 0, 5}));
    EXPECT_EQ(Csf::DefaultTarget(files, [](auto&) { return true; }), 2);
    EXPECT_EQ(Csf::DefaultTarget(files, [](auto& f) { return !f.name.ends_with(".llf"); }), 1);
    EXPECT_EQ(Csf::DefaultTarget(files, [](auto&) { return false; }), -1);
    EXPECT_TRUE(Csf::Auxiliary("FA2EXTRA.ini"));
    EXPECT_TRUE(Csf::Auxiliary("fa2civilian.llf"));
    EXPECT_FALSE(Csf::Auxiliary("fa2extra2.csf"));
}

TEST(StringTables, EditsMultilineTextWithoutRewritingUnrelatedRecords)
{
    using F = Csf::Format;
    for (auto type : {F::Llf, F::Ecs, F::Ini})
    {
        SCOPED_TRACE(static_cast<int>(type));
        std::string first, untouched;
        if (type == F::Llf)
        {
            first = "# header\nMission:1: >-\n  old\n  text # keep\n";
            untouched = "NAME:TANK: vehicle\n";
        }
        else if (type == F::Ecs)
        {
            first = "# header\nMission:1>>\n  old\n  text\n# keep\n";
            untouched = "NAME:TANK> vehicle\n";
        }
        else
        {
            first = "; header\n[Mission:1]\nValue = old\nValueLine2=text ; keep\nMeta=1\n";
            untouched = "[NAME:TANK]\nValue=vehicle\n";
        }
        std::string original = "\xef\xbb\xbf" + first + untouched;
        Csf::Document doc;
        ASSERT_TRUE(Csf::TextTable::Parse(type, original, doc));
        ASSERT_EQ(doc.entries.size(), 2u);
        EXPECT_EQ(doc.entries[0].label, "Mission:1");
        EXPECT_EQ(doc.entries[0].Text(), L"old\ntext");
        std::string bytes;
        ASSERT_TRUE(Csf::TextTable(type).Encode(doc, original, bytes));
        EXPECT_EQ(bytes, original);
        doc.entries.front().label = "Mission:2";
        doc.entries.front().SetText(L"\u4e2d\u6587\n\ntext: 2\n");
        doc.entries.push_back({"NEW", {{L"\U0001f30f"}}});
        ASSERT_TRUE(Csf::TextTable(type).Encode(doc, original, bytes));
        EXPECT_TRUE(bytes.starts_with("\xef\xbb\xbf"));
        EXPECT_NE(bytes.find(untouched), std::string::npos);
        EXPECT_NE(bytes.find("keep"), std::string::npos);
        EXPECT_EQ(bytes.find('\r'), std::string::npos);
        if (type == F::Ini) EXPECT_NE(bytes.find("Meta=1\n"), std::string::npos);
        ASSERT_TRUE(Csf::TextTable::Parse(type, bytes, doc));
        ASSERT_EQ(doc.entries.size(), 3u);
        EXPECT_EQ(doc.entries[0].Text(), L"\u4e2d\u6587\n\ntext: 2\n");
        EXPECT_EQ(doc.entries[2].Text(), L"\U0001f30f");
        doc.entries.erase(doc.entries.begin() + 1);
        std::string removed;
        ASSERT_TRUE(Csf::TextTable(type).Encode(doc, bytes, removed));
        EXPECT_EQ(removed.find("NAME:TANK"), std::string::npos);
    }
}

TEST(StringTables, IniDeletionDoesNotMoveMetadataToThePreviousSection)
{
    const std::string input = "[First]\r\nValue=one\r\n[Second]\r\nValue=two\r\nMeta=keep\r\n";
    Csf::Document doc;
    ASSERT_TRUE(Csf::TextTable::Parse(Csf::Format::Ini, input, doc));
    ASSERT_EQ(doc.entries.size(), 2u);
    doc.entries.pop_back();
    std::string bytes;
    ASSERT_TRUE(Csf::TextTable(Csf::Format::Ini).Encode(doc, input, bytes));
    EXPECT_EQ(bytes, "[First]\r\nValue=one\r\n[Second]\r\nMeta=keep\r\n");
}

TEST(StringTables, NewTextTablesRoundTripAndRejectLossySyntax)
{
    using F = Csf::Format;
    for (auto type : {F::Llf, F::Ecs, F::Ini})
    {
        Csf::Document doc;
        std::string bytes;
        ASSERT_TRUE(Csf::TextTable(type).Encode(doc, {}, bytes));
        EXPECT_FALSE(bytes.empty());
        doc.entries = {{"A", {{L"one\ntwo"}}}, {"B", {{L""}}}};
        ASSERT_TRUE(Csf::TextTable(type).Encode(doc, {}, bytes));
        EXPECT_NE(bytes.find("\r\n"), std::string::npos);
        ASSERT_TRUE(Csf::TextTable::Parse(type, bytes, doc));
        ASSERT_EQ(doc.entries.size(), 2u);
        EXPECT_EQ(doc.entries[0].Text(), L"one\ntwo");
        EXPECT_EQ(doc.entries[1].Text(), L"");
    }
    Csf::Document invalid;
    invalid.entries = {{"A", {{L"text # ambiguous"}}}};
    std::string bytes;
    EXPECT_FALSE(Csf::TextTable(F::Llf).Encode(invalid, {}, bytes));
    invalid.entries[0].SetText(L"text; comment");
    EXPECT_FALSE(Csf::TextTable(F::Ini).Encode(invalid, {}, bytes));
}

TEST(CsfDocument, PreservesExtendedValuesAndUnrelatedEntries)
{
    Csf::Document doc;
    doc.language = 9;
    doc.reserved = 123;
    doc.entries = {{"Name:One", {{L"\u4e2d\n\u6587", true, std::string("a\0b", 3)}, {L"alternate"}}},
        {"Empty", {}}, {"Other", {{L"unchanged"}}}};
    doc.trailer = "tail";
    auto bytes = doc.Encode();
    EXPECT_EQ(bytes.substr(0, 4), " FSC");
    EXPECT_EQ(bytes.substr(44, 4), "WRTS");
    Csf::Document parsed;
    ASSERT_TRUE(parsed.Parse(bytes));
    EXPECT_EQ(parsed.Encode(), bytes);
    parsed.entries[0].SetText(L"\U0001f30f");
    Csf::Document saved;
    ASSERT_TRUE(saved.Parse(parsed.Encode()));
    EXPECT_EQ(saved.entries[0].Text(), L"\U0001f30f");
    EXPECT_EQ(saved.entries[0].values[0].extra, std::string("a\0b", 3));
    EXPECT_EQ(saved.entries[0].values[1].text, L"alternate");
    EXPECT_EQ(saved.entries[2].Text(), L"unchanged");
    EXPECT_EQ(saved.language, 9u);
}

TEST(CsfDocument, BundledStringTablesRoundTripByteForByte)
{
    for (auto folder : {"Resources/HighPriority/", "MentalOmega/Resources/HighPriority/"})
        for (auto name : {"chinese-fa2extra.csf", "chinese-fa2civilian.csf",
            "english-fa2extra.csf", "english-fa2civilian.csf"})
        {
            std::string path = std::string(folder) + name;
            SCOPED_TRACE(path);
            std::ifstream input(path, std::ios::binary);
            ASSERT_TRUE(input);
            std::string bytes(std::istreambuf_iterator<char>(input), {});
            Csf::Document doc;
            ASSERT_TRUE(doc.Parse(bytes));
            ASSERT_FALSE(doc.entries.empty());
            EXPECT_EQ(doc.Encode(), bytes);
        }
}

TEST(CsfDocument, RejectsTruncationWithoutChangingDocument)
{
    Csf::Document doc;
    doc.entries = {{"X", {{L"test", true, "extra"}}}};
    auto bytes = doc.Encode();
    for (size_t n = 0; n < bytes.size(); ++n)
        ASSERT_FALSE(doc.Parse(std::string_view(bytes).substr(0, n)));
    EXPECT_EQ(doc.Encode(), bytes);
    bytes.replace(32, 4, 4, '\xff');
    EXPECT_FALSE(doc.Parse(bytes));
}

TEST(CsfDocument, ReplacesOnlyValidatedFilesAndDetectsExternalChanges)
{
    char dir[MAX_PATH], path[MAX_PATH];
    ASSERT_TRUE(GetTempPathA(MAX_PATH, dir));
    ASSERT_TRUE(GetTempFileNameA(dir, "csf", 0, path));
    Csf::Document doc;
    auto before = doc.Encode();
    EXPECT_TRUE(Csf::Write(path, before, true));
    doc.entries = {{"MSG:1", {{L"new"}}}};
    EXPECT_FALSE(Csf::Write(path, doc.Encode(), false));
    EXPECT_FALSE(Csf::Write(path, "broken", true));
    EXPECT_TRUE(Csf::Matches(path, before));
    EXPECT_TRUE(Csf::Write(path, doc.Encode(), true));
    EXPECT_FALSE(Csf::Matches(path, before));
    EXPECT_TRUE(Csf::Matches(path, doc.Encode()));
    EXPECT_TRUE(DeleteFileA(path));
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
    ExtConfigs::AresIniCompatibility = true;
    ExtConfigs::AllowPlusEqual = true;
    for (bool keys : {false, true})
        for (bool sections : {false, true})
        {
            CINIExt::SetAdaptiveSorting(keys);
            CINIExt::SetKeepSectionSorting(sections);
            Load("\xEF\xBB\xBF; UTF8\r\n[Types]\r\n Z = old  ;ignored\nA=one=two\nZ = changed\n"
                 "Empty=\r\n+=new\n[Other]\nName=last");
            EXPECT_EQ(Keys(), (std::vector<std::string>{"A", "Z", "Empty", "var_0"}));
            EXPECT_STREQ(data.GetString("Types", "Z"), "changed");
            EXPECT_STREQ(data.GetString("Types", "A"), "one=two");
            EXPECT_STREQ(data.GetString("Other", "Name"), "last");
            EXPECT_EQ(data.GetString("Types", "var_0"), "new");
            EXPECT_EQ(CINIOrderTracker::GetKeyOrder(&data, "Types") != nullptr, keys);
            EXPECT_EQ(CINIOrderTracker::GetSectionOrder(&data) != nullptr, sections || keys);
        }
}

TEST_F(IncludeTest, IncludeSyntaxDoesNotSelectDuplicateLookup)
{
    for (bool enabled : {false,true})
        for (bool phobos : {false,true})
            for (bool ares : {false,true})
            {
                ExtConfigs::AllowIncludes = enabled;
                ExtConfigs::IncludeType = phobos;
                ExtConfigs::AresIniCompatibility = ares;
                Load("[Types]\nA=first\nB=middle\nA=last\n");
                EXPECT_STREQ(data.GetString("Types","A"), ares ? "last" : "first");
            }
}

TEST_F(IncludeTest, DuplicateSectionUsesAresLookupWinner)
{
    ExtConfigs::AresIniCompatibility = true;
    Load("[Types]\nZ=old\nA=test\n[Types]\nExtra=visible\n[Other]\nName=last\n");
    EXPECT_EQ(Keys(), (std::vector<std::string>{"Extra"}));
    EXPECT_STREQ(data.GetString("Types","Extra"),"visible");
    EXPECT_FALSE(data.KeyExists("Types","Z"));
}

TEST_F(IncludeTest, IncludeAndInheritanceSwitchesAreIndependent)
{
    TestIncludeFiles["a.ini"]="[First]\nKey=1\n[Types]:[Parent]\nLocal=yes\n";
    TestIncludeFiles["p.ini"]="[Nested]\nKey=1\n[$Include]\n2=next.ini\n";
    TestIncludeFiles["next.ini"]="[Added]\nKey=2\n";
    const std::string text="[Parent]\nBase=yes\n[#include]\n1=a.ini\n[$Include]\n1=p.ini\n"
        "[Child]\n$Inherits=Parent\n";
    for (bool allowInclude : {false,true})
        for (bool allowInherit : {false,true})
            for (bool phobos : {false,true})
            {
                ExtConfigs::AllowIncludes=allowInclude;
                ExtConfigs::AllowInherits=allowInherit;
                ExtConfigs::IncludeType=ExtConfigs::InheritType=phobos;
                Load(text);
                EXPECT_EQ(!!data.KeyExists("First","Key"),allowInclude && !phobos);
                EXPECT_EQ(!!data.KeyExists("Nested","Key"),allowInclude && phobos);
                EXPECT_EQ(!!data.KeyExists("Added","Key"),allowInclude && phobos);
                EXPECT_EQ(!!data.KeyExists("Child","Base"),allowInherit && phobos);
                EXPECT_EQ(!!data.KeyExists("Types","Base"),allowInclude && allowInherit && !phobos);
            }
}

TEST_F(IncludeTest, AresMainCopyAndPhobosLookupHaveDifferentVisibility)
{
    ExtConfigs::AllowInherits = true;
    ExtConfigs::InheritType = false;
    Load("[Parent]\nX=1\nY=base\n[Types]:[Parent]\nY=local\n");
    // The copied Ares section and local section coexist. This lookup hits the local one.
    EXPECT_FALSE(data.KeyExists("Types", "X"));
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
