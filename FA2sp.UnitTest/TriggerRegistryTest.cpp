#include "TestCommon.h"
#include <Miscs/Hooks.INI.h>
#include <Helpers/TriggerRegistry.h>

using namespace TriggerRegistry;
using GameRules::Engine;
using GameRules::Type;

namespace
{
    std::optional<std::string> Read(std::string_view file)
    {
        if (file == "rules") return "[Animations]\n7=First\n2=Second\n[WeaponTypes]\n1=Explicit\n[InfantryTypes]\n1=Unit\n[Unit]\nPrimary=Implicit\n";
        if (file == "art") return "[Unit]\nImage=Unit\n";
        if (file == "mode") return "[Animations]\n1=ModeAnim\n";
        if (file == "more.ini") return "[Animations]\n1=Included\n";
        return std::nullopt;
    }
}

TEST(TriggerRegistryTest, VanillaMapChangesKeepBaseAndModeIndices)
{
    Tables tables({Engine::Vanilla, "", "rules", "art", "mode", 0}, Read);
    ASSERT_TRUE(tables.Initialize());
    CINIExt doc;
    doc.WriteString("Animations", "8", "MapAnim");
    doc.WriteString("Animations", "2", "Another");
    doc.WriteString("Unit", "Primary", "MapWeapon");
    CINIOrderTracker::RecordKey(&doc, "Animations", "8");
    CINIOrderTracker::RecordKey(&doc, "Animations", "2");
    auto current = [&]() -> const GameRules::Registry& {
        return tables.ForMap(Snapshot(doc, true, true));
    };
    EXPECT_EQ(current().indexOf(Type::Animations, "First"), 0u);
    EXPECT_EQ(current().indexOf(Type::Animations, "Second"), 1u);
    EXPECT_EQ(current().indexOf(Type::Animations, "ModeAnim"), 2u);
    EXPECT_EQ(current().indexOf(Type::Animations, "MapAnim"), 4u);
    EXPECT_EQ(current().indexOf(Type::Animations, "Another"), 3u);
    EXPECT_FALSE(current().indexOf(Type::WeaponTypes, "Explicit"));
    EXPECT_EQ(current().indexOf(Type::WeaponTypes, "Implicit"), 0u);
    EXPECT_EQ(current().indexOf(Type::WeaponTypes, "MapWeapon"), 1u);
    // Adaptive saving orders numeric keys, but preview must not reorder the editor's queue.
    auto* order = CINIOrderTracker::GetKeyOrder(&doc, "Animations");
    ASSERT_NE(order, nullptr);
    ASSERT_NE(order->begin(), order->end());
    EXPECT_STREQ((*order->begin()).GetString(), "8");
    doc.WriteString("Animations", "8", "Changed");
    EXPECT_FALSE(current().indexOf(Type::Animations, "MapAnim"));
    EXPECT_EQ(current().indexOf(Type::Animations, "Changed"), 4u);
    EXPECT_FALSE(tables.ForMap("").indexOf(Type::WeaponTypes, "MapWeapon"));
    CINIOrderTracker::Clear(&doc);
}

TEST(TriggerRegistryTest, OnlyRootIncludeDirectivesBelongToTheMap)
{
    for (auto engine : {Engine::Ares, Engine::Phobos})
    {
        const std::string header = engine == Engine::Phobos ? "[$Include]\n" : "[#include]\n";
        GameRules::Session session{engine, [&](std::string_view file) -> std::optional<std::string> {
            if (file == "map") return header + "1=outer.ini\n";
            if (file == "outer.ini") return header + "2=more.ini\n";
            return Read(file);
        }};
        GameRules::Ini ini(session);
        std::optional<GameRules::Ini> root;
        ASSERT_TRUE(ini.load("map", true, &root));
        ASSERT_TRUE(root);
        const auto directives = root->effective(engine == Engine::Phobos ? "$Include" : "#include");
        ASSERT_EQ(directives.size(), 1u);
        EXPECT_EQ(directives.front().value, "outer.ini");
        EXPECT_EQ(ini.get("Animations", "1"), "Included");
    }
}

TEST(TriggerRegistryTest, MapSavePreservesLocalValuesAndPlusKeys)
{
    for (auto engine : {Engine::Ares, Engine::Phobos})
    {
        const std::string directive = engine == Engine::Phobos ? "$Include" : "#include";
        const auto header = "[" + directive + "]\n";
        const std::string original = header + "8=one.ini\n2=two.ini\n[Shared]\nSame=x\nKey=map\n+=local\n";
        int reads = 0;
        GameRules::Session session{engine, [&](std::string_view file) -> std::optional<std::string> {
            if (file == "map") return original;
            ++reads;
            if (file == "one.ini") return "[Shared]\nSame=x\nKey=one\n+=external\n[Only]\nKey=secret\n";
            if (file == "two.ini") return "[Shared]\nKey=two\n";
            return std::nullopt;
        }};
        session.features.plus = true;
        GameRules::Ini ini(session);
        std::optional<GameRules::Ini> root;
        ASSERT_TRUE(ini.load("map", true, &root));
        ASSERT_TRUE(root);
        ASSERT_EQ(reads, 2);
        MapIniSource source;
        CINIExt doc;
        for (const auto& section : ini.physical())
        {
            const auto& name = section.name;
            auto local = root->effective(name, false);
            auto loaded = name == directive ? local : ini.effective(name);
            source.Record(name, local, loaded);
            for (const auto& entry : loaded)
                doc.WriteString(name.c_str(), entry.key.c_str(), entry.value.c_str());
        }
        for (bool sorted : {false, true})
        {
            const auto saved = Snapshot(doc, sorted, sorted, source);
            EXPECT_NE(saved.find("8=one.ini"), std::string::npos);
            EXPECT_NE(saved.find("2=two.ini"), std::string::npos);
            EXPECT_NE(saved.find("+=local"), std::string::npos);
            EXPECT_NE(saved.find("Key=map"), std::string::npos);
            EXPECT_NE(saved.find("Same=x"), std::string::npos);
            EXPECT_EQ(saved.find("external"), std::string::npos);
            EXPECT_EQ(saved.find("[Only]"), std::string::npos);
        }
        doc.WriteString("Only", "Key", "edited");
        doc.WriteString("Shared", "Key", "changed");
        const auto edited = Snapshot(doc, true, true, source);
        EXPECT_NE(edited.find("Key=edited"), std::string::npos);
        EXPECT_NE(edited.find("Key=changed"), std::string::npos);
        EXPECT_EQ(reads, 2);
        CINIOrderTracker::Clear(&doc);
    }
}

TEST(TriggerRegistryTest, ExtensionsAndIncludedMapEntries)
{
    CINIExt doc;
    MapIniSource source;
    doc.WriteString("#include", "1", "more.ini");
    doc.WriteString("Animations", "1", "Included");
    source.Record("Animations", {}, {{"1", "Included"}});
    const auto snapshot = Snapshot(doc, true, true, source);
    EXPECT_NE(snapshot.find("[#include]\r\n1=more.ini"), std::string::npos);
    EXPECT_EQ(snapshot.find("1=Included"), std::string::npos);
    EXPECT_EQ(snapshot.find("[Animations]"), std::string::npos);
    doc.WriteString("Animations", "1", "Edited");
    EXPECT_NE(Snapshot(doc, true, true, source).find("1=Edited"), std::string::npos);
    Tables ares({Engine::Ares, "", "rules", "art", "", 0}, Read);
    ASSERT_TRUE(ares.Initialize());
    const auto& a = ares.ForMap(snapshot);
    EXPECT_EQ(a.indexOf(Type::WeaponTypes, "Explicit"), 0u);
    EXPECT_EQ(a.indexOf(Type::WeaponTypes, "Implicit"), 1u);
    EXPECT_EQ(a.indexOf(Type::Animations, "Included"), 2u);
    Tables phobos({Engine::Phobos, "", "rules", "art", "", 0}, Read);
    ASSERT_TRUE(phobos.Initialize());
    EXPECT_EQ(phobos.ForMap("[$Include]\n1=more.ini\n").indexOf(Type::Animations, "Included"), 2u);
    CINIOrderTracker::Clear(&doc);
}

TEST(TriggerRegistryTest, ResolveEveryEngineSectionIncludingCustomParameters)
{
    using GameRules::Registry;
    for (size_t i = 0; i < Registry::count; ++i)
    {
        auto type = static_cast<Type>(i);
        EXPECT_EQ(Registry::typeOf(Registry::name(type)), type);
    }
    EXPECT_EQ(Registry::typeOf("vehicLeTypes"), Type::VehicleTypes);
    EXPECT_EQ(Registry::typeOf("TeamTargetTechnoTypes"), Type::TeamTargetTechnoTypes);
    EXPECT_FALSE(Registry::typeOf("TalkBubble"));
    EXPECT_FALSE(Registry::typeOf(""));
}

TEST(TriggerRegistryTest, RulesMapAndMediaSources)
{
    Tables tables({Engine::Vanilla, "", "rules", "art", "", 0, false, "", "sound", "eva", "theme"},
        [](std::string_view file) -> std::optional<std::string> {
            if (file=="rules") return "[VehicleTypes]\n7=Tank\n2=Jeep\n3=TANK\n[BuildingTypes]\n1=Yard\n"
                "[AircraftTypes]\n1=Plane\n[InfantryTypes]\n1=GI\n[SuperWeaponTypes]\n1=Nuke\n"
                "[ParticleSystems]\n1=SmokeSys\n[VoxelAnims]\n1=Debris\n[Countries]\n1=Allies\n";
            if (file=="art") return "[Movies]\n9=INTRO\n0=END\n";
            if (file=="sound") return "[SoundList]\n7=Move\n2=MOVE\n1=Attack\n";
            if (file=="eva") return "[DialogList]\n1=Speech\n";
            if (file=="theme") return "[Themes]\n1=Music\n";
            return std::nullopt;
        });
    ASSERT_TRUE(tables.Initialize());
    const auto& reg = tables.ForMap("[VehicleTypes]\n1=jeep\n2=APC\n[BuildingTypes]\n1=Power\n"
        "[AircraftTypes]\n1=Jet\n[InfantryTypes]\n1=Spy\n[SuperWeaponTypes]\n1=Storm\n"
        "[ParticleSystems]\n1=FireSys\n[VoxelAnims]\n1=Chunk\n[Countries]\n1=Soviet\n");
    EXPECT_EQ(reg.indexOf(Type::VehicleTypes,"APC"), 2u);
    EXPECT_EQ(reg.indexOf(Type::BuildingTypes,"Power"), 1u);
    EXPECT_EQ(reg.indexOf(Type::InfantryTypes,"Spy"), 1u);
    EXPECT_EQ(reg.indexOf(Type::AircraftTypes,"Jet"), 1u);
    EXPECT_EQ(reg.indexOf(Type::SuperWeaponTypes,"Storm"), 1u);
    EXPECT_EQ(reg.indexOf(Type::ParticleSystems,"FireSys"), 1u);
    EXPECT_EQ(reg.indexOf(Type::VoxelAnims,"Chunk"), 1u);
    EXPECT_EQ(reg.indexOf(Type::Countries,"Soviet"), 1u);
    EXPECT_EQ(reg.indexOf(Type::Movies,"END"), 1u);
    EXPECT_EQ(reg.indexOf(Type::SoundList,"Attack"), 1u);
    EXPECT_EQ(reg.indexOf(Type::DialogList,"Speech"), 0u);
    EXPECT_EQ(reg.indexOf(Type::Themes,"Music"), 0u);
}

TEST(TriggerRegistryTest, TeamReferencesPrecedeExplicitScriptAndTaskForceLists)
{
    Tables tables({Engine::Phobos, "", "rules", "art", "", 0, false, "ai"},
        [](std::string_view file) -> std::optional<std::string> {
            if (file=="rules") return "[Countries]\n1=Allies\n[AITargetTypes]\n1=A,B\n2=A,B\n[AIScriptsList]\n1=Early\n";
            if (file=="ai") return "[TeamTypes]\n1=Global\n[Global]\nScript=Implicit\nTaskForce=Force\n"
                "House=Other\n[ScriptTypes]\n1=Explicit\n[TaskForces]\n1=Extra\n[AITriggerTypes]\nAI01=Test\n";
            return Read(file);
        });
    ASSERT_TRUE(tables.Initialize());
    auto& reg=tables.ForMap("[Houses]\n1=Alpha\n2=Beta\n[TeamTypes]\n1=Local\n[Local]\nScript=MapScript\n"
        "[ScriptTypes]\n1=Explicit\n2=Last\n[Triggers]\nTr1=Alpha,Tr2,Name\n[Actions]\nTr1=1,4,1,NewTeam,0,0,0,0,A\n"
        "[Tags]\nTag1=0,Tag,Tr1\n[AITriggerTypes]\nAI02=Test\n");
    EXPECT_EQ(reg.indexOf(Type::Houses,"Beta"), 1u);
    EXPECT_EQ(reg.indexOf(Type::Countries,"Other"), 1u);
    EXPECT_EQ(reg.indexOf(Type::TeamTypes,"Local"), 1u);
    EXPECT_EQ(reg.indexOf(Type::TeamTypes,"NewTeam"), 2u);
    EXPECT_EQ(reg.indexOf(Type::ScriptTypes,"Early"), 0u);
    EXPECT_EQ(reg.indexOf(Type::ScriptTypes,"Implicit"), 1u);
    EXPECT_EQ(reg.indexOf(Type::ScriptTypes,"MapScript"), 2u);
    EXPECT_EQ(reg.indexOf(Type::ScriptTypes,"Explicit"), 3u);
    EXPECT_EQ(reg.indexOf(Type::ScriptTypes,"Last"), 4u);
    EXPECT_EQ(reg.indexOf(Type::TaskForces,"Extra"), 1u);
    EXPECT_EQ(reg.indexOf(Type::Triggers,"Tr2"), 1u);
    EXPECT_EQ(reg.indexOf(Type::Tags,"Tag1"), 0u);
    EXPECT_EQ(reg.indexOf(Type::AITriggerTypes,"AI02"), 1u);
    EXPECT_EQ(reg.entries(Type::AITargetTypes).size(), 2u);
}

TEST(TriggerRegistryTest, LoadFromIsolatesBaseAndMapLayers)
{
    const std::string map = "[VehicleTypes]\n0=Local\n[TeamTypes]\n1=LocalTeam\n[SoundList]\n1=LocalSound\n";
    auto read = [](std::string_view file) -> std::optional<std::string> {
        if (file=="rules") return "[VehicleTypes]\n1=Base\n";
        if (file=="mode") return "[VehicleTypes]\n1=Mode\n";
        if (file=="ai") return "[TeamTypes]\n1=GlobalTeam\n";
        if (file=="sound") return "[SoundList]\n1=BaseSound\n";
        return Read(file);
    };
    for (auto name : {"1","rules","2","rules+map","3","map","7","ai+map","10","ai","5","sound+map"})
    {
        SCOPED_TRACE(name);
        Profile p{Engine::Vanilla, "", "rules","art","mode",0,false,"ai","sound"};
        p.input = ParseSource(name);
        ASSERT_TRUE(p.input);
        Tables tables(p,read);
        ASSERT_TRUE(tables.Initialize());
        auto& r=tables.ForMap(map);
        const bool rules=p.input->source==Source::Rules;
        const bool ai=p.input->source==Source::Ai;
        const bool sound=p.input->source==Source::Sound;
        EXPECT_FALSE(r.indexOf(Type::VehicleTypes,"Mode"));
        EXPECT_EQ(r.indexOf(Type::VehicleTypes,"Base").has_value(),rules);
        EXPECT_EQ(r.indexOf(Type::VehicleTypes,"Local").has_value(),p.input->map && !ai && !sound);
        EXPECT_EQ(r.indexOf(Type::TeamTypes,"GlobalTeam").has_value(),ai);
        EXPECT_EQ(r.indexOf(Type::TeamTypes,"LocalTeam").has_value(),p.input->map && !sound);
        EXPECT_EQ(r.indexOf(Type::SoundList,"BaseSound").has_value(),sound);
        EXPECT_EQ(r.indexOf(Type::SoundList,"LocalSound").has_value(),sound && p.input->map);
    }
    EXPECT_EQ(ParseSource("1"), ParseSource("rules"));
    EXPECT_EQ(ParseSource("2"), ParseSource("rules+map"));
    EXPECT_EQ(ParseSource("7"), ParseSource("ai+map"));
    EXPECT_FALSE(ParseSource("fadata"));
}

extern const GameRules::Registry* TestOverlayRules;
extern const GameRules::Registry* TestOverlayMap;

TEST(TriggerRegistryTest, OverlayLookupKeepsFirstIdAndBothLayersWithSameKey)
{
    Tables tables({Engine::Vanilla,"","rules","art","",0},
        [](std::string_view file) -> std::optional<std::string> {
            if (file=="rules") return "[OverlayTypes]\n9=Wall\n2=Ore\n8=WALL\n";
            return Read(file);
        });
    ASSERT_TRUE(tables.Initialize());
    TestOverlayRules=&tables.ForMap("");
    TestOverlayMap=&tables.ForMap("[OverlayTypes]\n9=Bridge\n1=ore\n");
    MultimapHelper base{&CINI::Rules};
    MultimapHelper combined{&CINI::Rules,&CINI::CurrentDocument};
    EXPECT_EQ(base.ParseIndicies("OverlayTypes",true).size(),2u);
    EXPECT_STREQ(combined.GetValueAt("OverlayTypes",0),"Wall");
    EXPECT_STREQ(combined.GetValueAt("OverlayTypes",1),"Ore");
    EXPECT_STREQ(combined.GetValueAt("OverlayTypes",2),"Bridge");
    EXPECT_STREQ(combined.GetKeyAt("OverlayTypes",2),"9");
    EXPECT_STREQ(combined.GetValueAt("OverlayTypes",3,"invalid"),"invalid");
    TestOverlayMap=&tables.ForMap("[OverlayTypes]\n9=Fence\n");
    combined.ClearMap("OverlayTypes");
    EXPECT_STREQ(combined.GetValueAt("OverlayTypes",2),"Fence");
    TestOverlayRules=TestOverlayMap=nullptr;
}

TEST(TriggerRegistryTest, GameLayersReadRawValuesWithoutChangingTheirKeys)
{
    const bool savedAres = ExtConfigs::AresIniCompatibility;
    const bool savedPhobos = ExtConfigs::PhobosNumberParsing;
    CINIExt local;
    const char* key = "\xB5\xD8\xCD\xBC";
    local.WriteString("FA2Test", key, "0,T,B\xB5\xD8\xCD\xBC");
    local.WriteString("FA2Test", "Hex", "$10");
    local.WriteString("FA2Test", "Float", "0x10");
    MultimapHelper game{&CINI::Rules,&local};
    MultimapHelper editor{&local};
    for (bool ares : {false,true})
        for (bool phobos : {false,true})
        {
            ExtConfigs::AresIniCompatibility = ares;
            ExtConfigs::PhobosNumberParsing = phobos;
            EXPECT_STREQ(game.GetString("FA2Test",key),ares ? "0,T,B" : "0,T,B\xB5\xD8\xCD\xBC");
            EXPECT_STREQ(editor.GetString("FA2Test",key),"0,T,B\xB5\xD8\xCD\xBC");
            EXPECT_EQ(game.GetInteger("FA2Test","Hex"),phobos ? 10 : 16);
            EXPECT_EQ(game.GetSingle("FA2Test","Float"),0.0f);
        }
    ExtConfigs::AresIniCompatibility = savedAres;
    ExtConfigs::PhobosNumberParsing = savedPhobos;
    CINIOrderTracker::Clear(&local);
}
