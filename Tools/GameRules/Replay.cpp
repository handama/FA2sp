#include "TriggerTables.h"
#include "AnimationFile.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace GameRules;
using namespace std;
namespace fs = std::filesystem;

static optional<string> loose(string_view name)
{
    fs::path path(name);
    if (path.has_root_path()) return nullopt;
    for (auto& part : path) if (part == "..") return nullopt;
    ifstream f(path, ios::binary);
    if (!f) return nullopt;
    return string(istreambuf_iterator<char>(f), {});
}

static void inspect(Session& session, bool map)
{
    Ini ini(session);
    bool ok = ini.load(fs::exists("rules.flag") ? "rulesmd.ini" : "probe.ini",map);
    if (fs::exists("second.flag") && !ini.load("second.ini")) throw runtime_error("second load");
    for (auto& file : ini.files()) cout << "file\t" << file << '\n';
    cout << "load\t" << ok << '\n';
    if (!ok) return;
    for (const auto& s : ini.physical())
    {
        cout << "section\t" << s.name << '\n';
        for (const auto& e : s.entries) cout << "raw\t" << e.key << '\t' << e.value << '\n';
    }
    size_t i = 0;
    string buffer;
    for (auto& e : ini.enumerate("Animations"))
    {
        buffer = e.value;
        cout << "enum\t" << i++ << '\t' << e.key << '\t' << buffer << '\n';
    }
    ifstream queries("queries.tsv");
    string line;
    while (getline(queries,line))
    {
        istringstream row(line);
        string section, key, def;
        getline(row,section,'\t');
        getline(row,key,'\t');
        getline(row,def);
        ini.readInto(buffer,section,key,def);
        cout << "query\t" << section << '\t' << key << '\t' << def << '\t' << buffer << '\t' << buffer.size() << '\n';
    }
    Registry reg;
    reg.registerList(ini,Type::Animations,"explicit");
    i=0;
    for (const auto& item : reg.entries(Type::Animations))
        cout << "id\t" << i++ << '\t' << item.id << '\n';
    for (auto& warning : ini.warnings()) cout << "warning\t" << warning << '\n';
}

static void dump(string_view stage, const Registry& reg)
{
    cout << "stage\t" << stage << '\n';
    for (size_t i=0; i<Registry::count; ++i)
    {
        auto type=static_cast<Type>(i);
        auto& items=reg.entries(type);
        cout << "table\t" << Registry::name(type) << '\t' << items.size() << '\n';
        size_t j=0;
        for (auto& r : items)
            cout << "id\t" << j++ << '\t' << r.id << '\t' << r.layer << '\t' << r.section << '\t' << r.key << '\n';
    }
}

static void tables(Session& session, int argc, char** argv)
{
    if (argc<5) throw runtime_error("tables RULES ART [MODE|-] [MAP|-] [AI|-]");
    auto load=[](Ini& ini, const char* path, bool map=false) {
        if (!ini.load(path,map)) throw runtime_error(string("cannot load ")+path);
        for (auto& w : ini.warnings()) cerr << w << '\n';
    };
    Ini rules(session), art(session), mode(session), map(session), ai(session);
    load(rules,argv[3]);
    load(art,argv[4]);
    Registry reg;
    reg.registerList(art,Type::Movies,"art");
    reg.registerList(art,Type::LaserTrailTypes,"art");
    reg.apply(rules,art,"rules",dump);
    if (argc>5 && string(argv[5])!="-")
    {
        load(mode,argv[5]);
        reg.apply(mode,art,"mode",dump);
    }
    dump("AfterInitialize",reg);
    if (argc>6 && string(argv[6])!="-")
    {
        load(map,argv[6],true);
        reg.apply(map,art,"map",dump);
        dump("AfterMap",reg);
        if (argc>7 && string(argv[7])!="-") load(ai,argv[7]);
        reg.scenario(map,ai.files().empty() ? nullptr : &ai,map.getBool("Basic","MultiplayerOnly"));
    }
    dump("ScenarioEnd",reg);
}

void runTests();

int main(int argc, char** argv) try
{
    if (argc==3 && string(argv[1])=="animations")
    {
        ifstream input(argv[2]);
        string row;
        getline(input,row);
        size_t count=0, differences=0;
        auto flag=[](const string& v)->optional<bool> {
            if (v.empty()) return nullopt;
            return v=="yes";
        };
        while (getline(input,row))
        {
            istringstream in(row);
            array<string,15> v;
            for (auto& field:v) if (!getline(in,field,'\t')) throw runtime_error("animation fixture");
            const bool ares=v[0]=="A";
            const string& id=v[1];
            const string& image=v[2];
            auto mask=v[6]=="split" ? string("ATG") : v[6];
            if (v[3]=="S" && !ares) mask.clear();
            auto file=AnimationFile(id,image,v[9]=="True",".TEM",flag(v[4]),flag(v[8]),'T',ares,
                [&](const string& name) {
                    if (name==id+".TEM") return mask.find('S')!=string::npos;
                    if (id!=image && name==id+".SHP") return mask.find('I')!=string::npos;
                    return name.ends_with(".SHP") && mask.find(name[1])!=string::npos;
                });
            if ((file.empty()?"-":file)!=v[14]) {
                if (++differences<=10) cerr<<id<<" expected "<<v[14]<<" got "<<file<<"\n";
            }
            ++count;
        }
        cout<<count<<" animation filenames, "<<differences<<" differences\n";
        return !count || differences;
    }
    if (argc==2 && string(argv[1])=="test") { runTests(); return 0; }
    if (argc < 3) throw runtime_error("Replay V|A|P|P48 inspect [plus-counter]");
    string mode(argv[1]);
    const bool b48=mode=="P48";
    if (b48) mode="P";
    if (mode!="V" && mode!="A" && mode!="P") throw runtime_error("unknown engine");
    Session session{mode=="A" ? Engine::Ares : mode=="P" ? Engine::Phobos : Engine::Vanilla, loose};
    session.features.defaultProjectile=b48;
    if (string(argv[2])=="inspect")
    {
        if (argc>3) session.nextPlus=stoul(argv[3]);
        inspect(session,argc>4);
        cout << "counter\t" << session.nextPlus << '\n';
    }
    else if ((string(argv[2])=="trigger" || string(argv[2])=="source") && argc>=5)
    {
        TriggerRegistry::Profile profile{session.engine, "", argv[3], argv[4],
            argc>5 && string(argv[5])!="-" ? argv[5] : "", 0, false,
            argc>7 && string(argv[7])!="-" ? argv[7] : "",
            "soundmd.ini", "evamd.ini", "thememd.ini"};
        profile.features=session.features;
        if (string(argv[2])=="source")
        {
            profile.input=TriggerRegistry::ParseSource(argc>5 ? argv[5] : "rules");
            if (!profile.input) throw runtime_error("invalid LoadFrom");
            profile.mode.clear();
        }
        TriggerRegistry::Tables tables(profile,loose);
        if (!tables.Initialize()) throw runtime_error("trigger profile");
        dump("AfterInitialize",tables.ForMap(""));
        if (argc>6 && string(argv[6])!="-")
        {
            auto bytes=loose(argv[6]);
            if (!bytes) throw runtime_error("trigger map");
            dump("ScenarioEnd",tables.ForMap(*bytes));
        }
    }
    else if (string(argv[2])=="tables") tables(session,argc,argv);
    else throw runtime_error("unknown action");
    return 0;
}
catch (const exception& e)
{
    cerr << e.what() << '\n';
    return 1;
}
