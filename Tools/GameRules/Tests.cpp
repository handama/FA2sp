#include "Registry.h"
#include <iostream>
#include <stdexcept>

using namespace GameRules;
using namespace std;

void runTests()
{
    int checks=0;
    auto check=[&](bool ok, string_view label) {
        if (!ok) throw runtime_error("failed: "+string(label));
        ++checks;
    };
    for (int mask=0; mask<32; ++mask)
    {
        Session s{Engine::Vanilla,{}};
        s.features.aresIni = !!(mask&1);
        s.features.phobosNumbers = !!(mask&2);
        s.features.aresOrder = !!(mask&4);
        s.features.defaultProjectile = !!(mask&8);
        s.features.aresMix = !!(mask&16);
        Ini ini(s),art(s);
        const string cn="\xB5\xD8\xCD\xBC";
        ini.mergeBytes("[K]\nA=1\nB=3\nA=2\nX=$10\nY=0x10\n"+cn+"="+cn+"A"+cn+
            "\n[Tags]\nT=0,T,B"+cn+"\n[WeaponTypes]\n0=Gun\n");
        check(ini.get("K","A")==((mask&1)?"2":"1"),"duplicate lookup");
        check(ini.get("K",cn)==((mask&1)?"A":cn+"A"+cn),"signed byte trim");
        check(ini.getInt("K","X")==((mask&2)?10:16),"number preference");
        check(ini.getDouble("K","Y")==0,"decimal prefix");
        Registry reg;
        reg.apply(ini,art,"rules");
        check(reg.indexOf(Type::WeaponTypes,"Gun").has_value()==!!(mask&4),"order preference");
        check(reg.indexOf(Type::Projectiles,"<none>").has_value()==!!(mask&8),"master projectile");
        Ini map(s);
        map.mergeBytes("[VehicleTypes]\n0=Tank\n[Tank]\nPrimary=Gun\n[Gun]\nProjectile=MapBullet\n");
        reg.apply(map,art,"map");
        check(reg.indexOf(Type::Projectiles,"MapBullet")==size_t(!!(mask&8)),"map projectile index");
        reg.scenario(ini,nullptr,true);
        check(reg.indexOf(Type::Triggers,(mask&1)?"B":"B"+cn).has_value(),"tag reference");
    }
    // 29 cases from the original Do_BuildingTypes probe. These are key lookups
    // in physical enumeration order, before filtering none or reusing an ID.
    string h="[BuildingTypes]\n";
    auto native=[&](string first, string expected, string second="") {
        Session v{Engine::Vanilla,{}};
        Ini ini(v);
        ini.mergeBytes(first);
        if (!second.empty()) ini.mergeBytes(second);
        string actual;
        for (const auto& e : ini.enumerate("BuildingTypes"))
        {
            if (!actual.empty()) actual+=" ";
            actual+=e.value;
        }
        check(expected==actual,first+" expected "+expected+" got "+actual);
    };
    native(h+"1=A\n2=B\n1=C\n3=D\n4=E\n","C B C D E");
    native(h+"9=A\n1=B\n01=b\nx=none\ny=<none>\n","A B b none <none>");
    native("[buildingtypes]\nx=Wrong\n"+h+"K=A\nk=B\n","A B");
    native(h+"k=A\n"+h+"k=B\nx=C\n","A");
    native(h+"k=A\n"+h+"k=B\n"+h+"k=C\n","C");
    native(h+"1=A\n2=B\n1=C\n","A B A");
    native(h+"1=A\n2=B\n1=C\n0=D\n","A B A D");
    native(h+"1=A\n2=B\n","B C",h+"1=C");
    native(h+"1=A\n2=B\n","D E",h+"1=C\n"+h+"2=D\n1=E\n");
    native(h+"k=A\nk=B\n","B B",h+"k=C\n");
    native(h+"k=A\n"+h+"k=B\n","A C",h+"x=C\n");
    native(h+"x= \n"+h+"x=A\nx=;comment\n","A");
    native(h+"x=A\n","A",h+"x= \n");
    native(h+"x=A\ny=B","A");
    native(h+"x=\n","A",h+"x=A\ny=B");
    native(h+"$Inherits=P,Q\n[P]\n1=A\n","P,Q");
    native(h+"+=A\n+=B\n","A A");
    native(h+"0="+string(40,'x')+"\n",string(31,'x'));
    native("[ BuildingTypes ]\nx=A\n","");
    native(h+"a=\"A;B\"\nb=B=C\n","\"A B=C");
    for (int n=2;n<=10;++n)
    {
        string input=h,expected;
        for (int i=0;i<n;++i)
        {
            input+="k="+to_string(i)+"\n";
            if (i) expected+=" ";
            expected+="023344500"[n-2];
        }
        native(input,expected);
    }
    check(Ini::hash("$Inherits")==-1871638965,"game CRC");
    Session p{Engine::Phobos,{}};
    Ini radiation(p),extra(p);
    radiation.mergeBytes("[RadiationTypes]\n1=A\n2=B\n");
    extra.mergeBytes("[RadiationTypes]\n3=C\n");
    Registry types;
    types.registerList(radiation,Type::RadiationTypes,"rules");
    types.registerList(extra,Type::RadiationTypes,"map");
    check(types.indexOf(Type::RadiationTypes,"Radiation")==2u && types.indexOf(Type::RadiationTypes,"C")==3u,"default radiation follows rules");
    std::string colors="[ColorAdd]\n";
    for (int i=0;i<18;++i) colors+=std::to_string(i)+"=1,2,3\n";
    extra.mergeBytes(colors);
    types.registerList(extra,Type::ColorAdd,"map");
    check(types.entries(Type::ColorAdd).size()==16,"fixed color slots");
    Ini targets(p),artLists(p);
    targets.mergeBytes("[InfantryTypes]\n1=E1\n[VehicleTypes]\n2=MTNK\n"
        "[AITargetTypes]\n1=E1, MTNK,Missing\n2=Missing\n3=e1,MTNK\n[AIScriptsList]\n1=S1, S2\n");
    types.apply(targets,artLists,"rules");
    const auto& lists=types.entries(Type::AITargetTypes);
    check(lists.size()==3 && lists[0].id=="E1" && lists[1].id.empty() && lists[2].id=="E1,MTNK","Phobos target resolution");
    check(types.indexOf(Type::ScriptTypes," S2").has_value(),"Phobos comma delimiter");
    Ini inheritance(p);
    inheritance.mergeBytes("[C]\n$Inherits=P,Q\n[P]\nA=1\n[Q]\nB=2\n[Loop]\n$Inherits=Loop\n");
    check(inheritance.get("C","B")=="2","second parent");
    check(inheritance.get("C","B","DEF")=="DEF","nonempty default");
    check(!inheritance.exists("C","B"),"inherited key is not local");
    check(inheritance.get("Loop","K").empty() && !inheritance.warnings().empty(),"bounded cycles");
    for (auto profile : {Engine::Vanilla,Engine::Ares,Engine::Phobos})
    {
        Session s{profile,{}};
        Ini rules(s),art(s),map(s);
        rules.mergeBytes("[General]\nDropPodWeapon=Start\n[WeaponTypes]\n9=List\n"
            "[Animations]\n1=First\n[BuildingTypes]\n0=B\n[B]\nPrimary=Gun\n"
            "[AircraftTypes]\n0=A\n[A]\nPrimary=Air\n[VehicleTypes]\n0=V\n[V]\nPrimary=Tank\n"
            "[Test]\nHex=$10\nPercent=50%\nYes=true\n");
        art.mergeBytes("[First]\nNext=Second\n[Second]\nNext=First\n");
        map.mergeBytes("[Animations]\n1=FIRST\n2=MapAnim\n[B]\nPrimary=MapGun\n");
        Registry reg;
        reg.apply(rules,art,"rules");
        check(reg.indexOf(Type::WeaponTypes,"LIST").has_value()==(profile==Engine::Ares),"explicit weapons");
        check(reg.indexOf(Type::WeaponTypes,"Air")<reg.indexOf(Type::WeaponTypes,"Tank"),"aircraft first");
        check(reg.indexOf(Type::Animations,"second")==1u,"live iteration");
        auto baseline=reg;
        reg.apply(map,art,"map");
        check(reg.indexOf(Type::Animations,"mapanim")==2u && baseline.entries(Type::Animations).size()==2,"map reuse");
        check(reg.entries(Type::WeaponTypes).back().id=="MapGun","map weapon");
        check(rules.getInt("Test","Hex")== (profile==Engine::Phobos ? 10 : 16),"integer");
        check(rules.getDouble("Test","Percent")==0.5 && rules.getBool("Test","Yes"),"numeric fields");
    }
    cout << "PASS " << checks << " checks\n";
}
