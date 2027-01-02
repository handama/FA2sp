#include "Registry.h"
#include <algorithm>
#include <charconv>
#include <stdexcept>

namespace GameRules
{
    using namespace std;
    using enum Type;

    namespace
    {
        string folded(string_view s)
        {
            string key(s);
            for (char& c : key)
                if (c >= 'A' && c <= 'Z') c += 'a'-'A';
            return key;
        }

        int number(string_view s)
        {
            int value = 0;
            from_chars(s.data(), s.data()+s.size(), value);
            return value;
        }

        template<class F> void split(string_view s, char delimiter, F consume)
        {
            while (!s.empty())
            {
                auto end = s.find(delimiter);
                if (end) consume(s.substr(0,end));
                if (end == string_view::npos) break;
                s.remove_prefix(end+1);
            }
        }
    }

    string_view Registry::name(Type type)
    {
        static constexpr array<string_view,count> names{
            "Countries","OverlayTypes","SuperWeaponTypes","Warheads","SmudgeTypes","TerrainTypes",
            "BuildingTypes","VehicleTypes","AircraftTypes","InfantryTypes","Animations","VoxelAnims",
            "Particles","ParticleSystems","Sides","WeaponTypes","Projectiles","Tiberiums",
            "Colors", "ColorAdd", "Movies", "SoundList", "DialogList",
            "Themes", "Houses", "TeamTypes", "ScriptTypes", "TaskForces",
            "Triggers", "Tags", "AITriggerTypes", "AITargetTypes", "AIScriptsList",
            "DigitalDisplayTypes", "SelectBoxTypes", "RadiationTypes", "ShieldTypes", "LaserTrailTypes",
            "AttachEffectTypes", "BannerTypes", "InsigniaTypes", "TeamTargetTechnoTypes"
        };
        return names.at(static_cast<size_t>(type));
    }

    optional<Type> Registry::typeOf(string_view section)
    {
        static const auto types = [] {
            unordered_map<string, Type> result;
            for (size_t i = 0; i < count; ++i)
            {
                auto type = static_cast<Type>(i);
                result.emplace(folded(name(type)), type);
            }
            return result;
        }();
        auto found = types.find(folded(section));
        if (found == types.end()) return nullopt;
        return found->second;
    }

    const vector<Registration>& Registry::entries(Type type) const
    {
        return tables_.at(static_cast<size_t>(type)).items;
    }

    optional<size_t> Registry::indexOf(Type type, string_view id) const
    {
        auto& index = tables_.at(static_cast<size_t>(type)).byName;
        auto it = index.find(folded(id));
        if (it == index.end()) return nullopt;
        return it->second;
    }

    void Registry::add(Type type, string_view id, string_view section, string_view key)
    {
        auto& table = tables_.at(static_cast<size_t>(type));
        auto canonical = folded(id);
        if (type == Particles && canonical == "<none>") return;
        const bool findOrMake = type <= Tiberiums || (type >= TeamTypes && type <= AITriggerTypes);
        if (findOrMake && type != Particles && type != Countries &&
            (canonical == "none" || canonical == "<none>")) return;
        if (type != Particles && id.empty()) return;
        if (table.byName.contains(canonical)) return;
        append(type,id,section,key);
    }

    // Some lists allocate one slot per entry even if two entries resolve to the same ID.
    void Registry::append(Type type, string_view id, string_view section, string_view key)
    {
        auto& table = tables_.at(static_cast<size_t>(type));
        if (table.items.size() >= 100000) throw length_error("type registry limit");
        size_t limit = string_view::npos;
        if (type == Tiberiums) limit = 23;
        else if (type <= Projectiles) limit = 24;
        string stored(id.substr(0,limit));
        table.byName.emplace(folded(stored), table.items.size());
        table.items.push_back({std::move(stored), layer_, string(section), string(key)});
    }

    // A trailing '*' marks a comma-separated legacy type list. Ares replaces
    // some call sites by lookup-only parsers, which must not allocate IDs.
    void Registry::fields(Ini& ini, string_view section, Type type, string_view keys)
    {
        split(keys, ' ', [&](string_view key) {
            bool list = key.ends_with('*');
            if (list) key.remove_suffix(1);
            auto value = ini.get(section, key, {}, 128);
            if (value.empty()) return;
            auto create = [&](string_view id) { add(type,id,section,key); };
            if (list) split(value, ',', create);
            else create(value);
        });
    }

    void Registry::techno(Ini& ini, Ini& art, Type type, const string& id)
    {
        if (!ini.hasSection(id)) return;
        fields(ini,id,Animations,"Explosion* DestroyAnim*");
        fields(ini,id,WeaponTypes,"DeathWeapon");
        if (!ini.aresOrder())
        {
            fields(ini,id,VoxelAnims,"DebrisTypes*");
            fields(ini,id,Animations,"DebrisAnims*");
        }
        auto& layout = layouts_[static_cast<size_t>(type)][id];
        layout.turrets = ini.getInt(id,"TurretCount",layout.turrets);
        layout.weapons = ini.getInt(id,"WeaponCount",layout.weapons);
        layout.clear = ini.getBool(id,"ClearAllWeapons",layout.clear);
        if (layout.turrets > 0)
        {
            int n = min(256,layout.weapons);
            for (int i=1; i<=n; ++i)
                fields(ini,id,WeaponTypes,"Weapon"+to_string(i)+" EliteWeapon"+to_string(i));
        }
        else if (!layout.clear)
            fields(ini,id,WeaponTypes,"Primary Secondary ElitePrimary EliteSecondary");
        fields(ini,id,VehicleTypes,"PowersUnit");
        fields(ini,id,ParticleSystems,"NaturalParticleSystem RefinerySmokeParticleSystem");
        if (!ini.aresOrder())
        {
            fields(ini,id,BuildingTypes,"Dock*");
            fields(ini,id,ParticleSystems,"DamageParticleSystems* DestroyParticleSystems*");
        }
        fields(ini,id,AircraftTypes,"AirstrikeTeamType EliteAirstrikeTeamType");
        fields(ini,id,VehicleTypes,"UnloadingClass");
        fields(ini,id,Animations,"DeployingAnim");
        fields(ini,id,InfantryTypes,"Enslaves");
        fields(ini,id,AircraftTypes,"Spawns");
        if (type == BuildingTypes)
        {
            fields(ini,id,VehicleTypes,"FreeUnit SecretUnit");
            fields(ini,id,InfantryTypes,"SecretInfantry");
            fields(ini,id,BuildingTypes,"SecretBuilding");
            fields(art,ini.get(id,"Image",id),OverlayTypes,"ToOverlay");
        }
        if (type == InfantryTypes)
        {
            fields(ini,id,WeaponTypes,"OccupyWeapon EliteOccupyWeapon");
            fields(ini,id,Animations,"DeadBodies* DeathAnims*");
        }
    }

    void Registry::objects(Ini& ini, Ini& art)
    {
        bool ares = ini.aresOrder();
        if (ares) registerList(ini,WeaponTypes,layer_);
        each(SuperWeaponTypes,[&](const string& id) {
            fields(ini,id,WeaponTypes,"WeaponType");
            if (ares && folded(ini.get(id,"Type"))=="multimissile")
                add(WeaponTypes,"NukePayload",id,"Type");
        });
        each(Animations,[&](const string& id) {
            if (!art.hasSection(id)) return;
            fields(art,id,Animations,"Next Spawns BounceAnim ExpireAnim TrailerAnim");
            fields(art,id,Warheads,"Warhead");
            auto particle = art.get(id,"SpawnsParticle",{},32);
            if (!particle.empty()) add(Particles,particle,id,"SpawnsParticle");
        });
        for (auto t : {BuildingTypes,AircraftTypes,VehicleTypes,InfantryTypes})
            each(t,[&](const string& id) { techno(ini,art,t,id); });
        each(WeaponTypes,[&](const string& id) {
            if (!ini.hasSection(id)) return;
            if (!ares) fields(ini,id,Animations,"Anim*");
            fields(ini,id,Animations,"AssaultAnim OccupantAnim OpenToppedAnim");
            fields(ini,id,Warheads,"Warhead");
            fields(ini,id,Projectiles,"Projectile");
        });
        each(Projectiles,[&](const string& id) {
            auto image=ini.get(id,"Image");
            if (!image.empty()) fields(art,image,Animations,"Trailer");
            fields(ini,id,WeaponTypes,"AirburstWeapon ShrapnelWeapon");
        });
        if (!ares)
            each(Warheads,[&](const string& id) {
                fields(ini,id,Animations,"AnimList*");
                fields(ini,id,VoxelAnims,"DebrisTypes*");
            });
        each(Particles,[&](const string& id) { fields(ini,id,Warheads,"Warhead"); });
        each(ParticleSystems,[&](const string& id) {
            if (ini.hasSection(id)) add(Particles,ini.get(id,"HoldsWhat",{},64),id,"HoldsWhat");
        });
        each(VoxelAnims,[&](const string& id) {
            fields(ini,id,Animations,"BounceAnim ExpireAnim TrailerAnim");
            fields(ini,id,Warheads,"Warhead");
        });
    }


    void Registry::registerList(Ini& ini, Type type, string_view layer)
    {
        if (type==WeaponTypes && !ini.aresOrder()) return;
        if (type==Projectiles || type==Tiberiums) return;
        layer_ = layer;
        const size_t capacity = type == DialogList ? 200 : type == Houses ? 20 :
            type == ScriptTypes || type == TaskForces ? 24 : type >= AITargetTypes ? 512 : 32;
        size_t slot = 0;
        for (auto& e : ini.enumerate(name(type),capacity))
        {
            switch (type)
            {
            case Colors:
                // ColorScheme::Find_Or_Make distinguishes the two intensity levels.
                if (!indexOf(type,e.key))
                {
                    append(type,e.key,name(type),e.key);
                    append(type,e.key,name(type),e.key);
                }
                break;
            case ColorAdd:
            {
                auto& table = tables_[static_cast<size_t>(type)];
                if (slot >= 16) break;
                if (slot >= table.items.size()) append(type,e.key,name(type),e.key);
                else table.items[slot] = {e.key,layer_,string(name(type)),e.key};
                ++slot;
                break;
            }
            case Sides: case AITriggerTypes: case Triggers: case Tags:
                add(type,e.key,name(type),e.key);
                break;
            case AITargetTypes:
                if (ini.extensionLists())
                {
                    // Phobos splits on comma only and keeps the slot even if no target resolves.
                    string targets;
                    split(e.value, ',', [&](string_view id) {
                        for (auto kind : {BuildingTypes,VehicleTypes,AircraftTypes,InfantryTypes})
                            if (auto index = indexOf(kind,id))
                            {
                                if (!targets.empty()) targets += ',';
                                targets += entries(kind)[*index].id;
                                break;
                            }
                    });
                    append(type,targets,name(type),e.key);
                    break;
                }
                [[fallthrough]];
            case Houses: case AIScriptsList:
                append(type,e.value,name(type),e.key);
                if (type==AIScriptsList && ini.extensionLists())
                    split(e.value, ',', [&](string_view id) {
                        add(ScriptTypes,id,name(type),e.key);
                    });
                break;
            default:
                add(type,e.value,name(type),e.key);
                break;
            }
        }
        if (type == RadiationTypes && ini.extensionLists())
            add(type,"Radiation",name(type),"");
        if (type==ColorAdd && slot)
        {
            auto& table=tables_[static_cast<size_t>(type)];
            table.byName.clear();
            for (size_t i=0; i<table.items.size(); ++i) table.byName.emplace(folded(table.items[i].id),i);
        }
    }

    void Registry::apply(Ini& ini, Ini& art, string_view layer, const Observer& observe)
    {
        layer_ = layer;
        bool ares = ini.aresOrder();
        for (auto type : {Colors,ColorAdd,Countries,OverlayTypes,SuperWeaponTypes,Warheads,SmudgeTypes,TerrainTypes,
                          BuildingTypes,VehicleTypes,AircraftTypes,InfantryTypes,Animations,VoxelAnims,
                          Particles,ParticleSystems})
        {
            registerList(ini,type,layer);
            if (type==Animations && observe) observe("AfterAnimList",*this);
        }
        registerList(ini,Sides,layer);
        for (auto type : {AITargetTypes,AIScriptsList,DigitalDisplayTypes,SelectBoxTypes,RadiationTypes,
                          ShieldTypes,AttachEffectTypes,BannerTypes,InsigniaTypes,TeamTargetTechnoTypes})
            registerList(ini,type,layer);
        if (!ares)
            fields(ini,"AI",BuildingTypes,
                "BuildConst* BuildPower* BuildRefinery* BuildBarracks* BuildTech* BuildWeapons* "
                "BuildDefense* BuildPDefense* BuildAA* BuildHelipad* BuildRadar* BuildNavalYard*");
        fields(ini,"General",Animations,
            "DamageFireTypes* OreTwinkle BarrelExplode NukeTakeOff Wake DropPod* DeadBodies* MetallicDebris*");
        if (!ares) fields(ini,"General",Animations,"BridgeExplosions*");
        fields(ini,"General",Animations,"IonBlast IonBeam");
        if (!ares) fields(ini,"General",Animations,"WeatherConClouds* WeatherConBolts*");
        fields(ini,"General",Animations,
            "WeatherConBoltExplosion DominatorFirstAnim DominatorSecondAnim ChronoPlacement ChronoBeam "
            "ChronoBlast ChronoBlastDest WarpIn WarpOut WarpAway IronCurtainInvokeAnim ForceShieldInvokeAnim "
            "WeaponNullifyAnim ChronoSparkle1 InfantryExplode FlamingInfantry InfantryHeadPop InfantryNuked "
            "InfantryVirus InfantryBrute InfantryMutate Behind MoveFlash Parachute BombParachute DropZoneAnim EMPulseSparkles");
        fields(ini,"General",VehicleTypes,"LargeVisceroid SmallVisceroid");
        fields(ini,"General",Warheads,"DominatorWarhead LightningWarhead");
        fields(ini,"General",WeaponTypes,"DropPodWeapon");
        fields(ini,"General",BuildingTypes,
            "GDIGateOne GDIGateTwo NodGateOne NodGateTwo WallTower GDIPowerPlant NodRegularPower "
            "NodAdvancedPower ThirdPowerPlant PrismType");
        if (!ares)
        {
            fields(ini,"General",BuildingTypes,"RepairBay* Shipyard* SecretBuildings*");
            fields(ini,"General",InfantryTypes,"SecretInfantry*");
            fields(ini,"General",VehicleTypes,"SecretUnits*");
        }
        objects(ini,art);
        if (observe) observe("AfterObjects",*this);
        fields(ini,"CombatDamage",Warheads,
            "FlameDamage FlameDamage2 C4Warhead CrushWarhead V3Warhead DMislWarhead CMislWarhead "
            "CMislEliteWarhead IvanWarhead IonCannonWarhead");
        fields(ini,"CombatDamage",WeaponTypes,"DeathWeapon");
        if (!ares) fields(ini,"CombatDamage",Animations,"SplashList*");
        fields(ini,"CombatDamage",Animations,"DrainAnimationType ControlledAnimationType PermaControlledAnimationType");
        fields(ini,"Radiation",Warheads,"RadSiteWarhead");
        fields(ini,"AudioVisual",Animations,"TreeFire* OnFire* Smoke SmallFire LargeFire");
        fields(ini,"SpecialWeapons",Projectiles,"NukeProjectile NukeDown EMPulseProjectile");
        fields(ini,"SpecialWeapons",Warheads,
            "NukeWarhead MutateWarhead MutateExplosionWarhead EMPulseWarhead");
        for (auto& e : ini.enumerate("Tiberiums"))
        {
            size_t pos = static_cast<size_t>(max(0,number(e.key)));
            const auto& items = entries(Tiberiums);
            if (pos >= items.size()) add(Tiberiums,e.value,"Tiberiums",e.key);
            fields(ini,pos < items.size() ? items[pos].id : e.value,Animations,"Debris*");
        }
        // Phobos B48 creates MasterDetonationBullet after the initial rules pass.
        // Ordinary FindOrMake skips the sentinel name, so this allocation is explicit.
        if (layer=="rules" && ini.defaultProjectile() && !indexOf(Projectiles,"<none>"))
            append(Projectiles,"<none>","MasterDetonationBullet","");
    }

    void Registry::scenario(Ini& map, Ini* ai, bool multiplayer)
    {
        // ScenarioClass loads both TeamTypes layers before either ScriptTypes list.
        // Team fields can therefore allocate later types ahead of their explicit entries.
        if (!multiplayer)
        {
            registerList(map,Houses,"map");
            if (entries(Houses).empty())
                for (const auto& country : entries(Countries))
                    append(Houses,country.id,"Countries",country.key);
        }
        if (ai) teams(*ai,"ai");
        teams(map,"map");
        for (auto type : {ScriptTypes,TaskForces})
        {
            if (ai) registerList(*ai,type,"ai");
            registerList(map,type,"map");
        }
        for (const auto& e : map.enumerate("Triggers",512))
        {
            add(Triggers,e.key,"Triggers",e.key);
            const auto comma = e.value.find(',');
            if (comma != string::npos)
            {
                auto tail = string_view(e.value).substr(comma+1);
                add(Triggers,tail.substr(0,tail.find(',')),"Triggers",e.key);
            }
            auto actions = map.get("Actions",e.key,{},512);
            vector<string_view> fields;
            split(actions,',',[&](string_view field) { fields.push_back(field); });
            if (fields.empty()) continue;
            const int n = number(fields.front());
            for (int i=0; i<n && 8u*i+8<fields.size(); ++i)
            {
                const int code = number(fields[8*i+2]);
                const auto text = fields[8*i+3];
                if (text.size()<3 || number(text)==-1) continue;
                if (code==1 || code==5) add(TeamTypes,text,"Actions",e.key);
                if (code==2) add(Triggers,text,"Actions",e.key);
                if (code==3) add(Tags,text,"Actions",e.key);
            }
        }
        for (const auto& e : map.enumerate("Tags",128))
        {
            if (e.value.empty()) continue;
            add(Tags,e.key,"Tags",e.key);
            size_t i=0;
            split(e.value,',',[&](string_view field) {
                if (i++==2) add(Triggers,field,"Tags",e.key);
            });
        }
        if (ai) registerList(*ai,AITriggerTypes,"ai");
        registerList(map,AITriggerTypes,"map");
    }

    void Registry::teams(Ini& ini, string_view layer)
    {
        layer_ = layer;
        for (auto& e : ini.enumerate("TeamTypes"))
        {
            add(TeamTypes,e.value,"TeamTypes",e.key);
            if (!ini.hasSection(e.value)) continue;
            add(Tags,ini.get(e.value,"Tag",{},128),e.value,"Tag");
            add(ScriptTypes,ini.get(e.value,"Script",{},128),e.value,"Script");
            add(TaskForces,ini.get(e.value,"TaskForce",{},128),e.value,"TaskForce");
            auto house = ini.get(e.value,"House");
            auto key = folded(house);
            if (key=="<random>" || (key.size()==11 && key.starts_with("<playerat") &&
                key[9]>='a' && key[9]<='h' && key.back()=='>')) continue;
            add(Countries,house,e.value,"House");
        }
    }
}

