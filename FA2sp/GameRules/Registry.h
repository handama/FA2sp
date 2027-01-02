#pragma once
#include "GameIni.h"
#include <array>
#include <unordered_map>

namespace GameRules
{
    enum class Type
    {
        Countries, OverlayTypes, SuperWeaponTypes, Warheads, SmudgeTypes, TerrainTypes,
        BuildingTypes, VehicleTypes, AircraftTypes, InfantryTypes, Animations, VoxelAnims,
        Particles, ParticleSystems, Sides, WeaponTypes, Projectiles, Tiberiums,
        Colors, ColorAdd, Movies, SoundList, DialogList,
        Themes, Houses, TeamTypes, ScriptTypes, TaskForces,
        Triggers, Tags, AITriggerTypes, AITargetTypes, AIScriptsList,
        DigitalDisplayTypes, SelectBoxTypes, RadiationTypes, ShieldTypes, LaserTrailTypes,
        AttachEffectTypes, BannerTypes, InsigniaTypes, TeamTargetTechnoTypes, Count
    };

    struct Registration
    {
        std::string id, layer, section, key;
    };

    class Registry
    {
    public:
        using Observer = std::function<void(std::string_view, const Registry&)>;
        static constexpr size_t count = static_cast<size_t>(Type::Count);
        static std::string_view name(Type type);
        static std::optional<Type> typeOf(std::string_view section);
        const std::vector<Registration>& entries(Type type) const;
        std::optional<size_t> indexOf(Type type, std::string_view id) const;

        // Construct a fresh registry for Initialize, then apply mode and map in order.
        void apply(Ini& ini, Ini& art, std::string_view layer, const Observer& observe = {});
        void registerList(Ini& ini, Type type, std::string_view layer);
        void scenario(Ini& map, Ini* ai, bool multiplayer);
        void teams(Ini& ini, std::string_view layer);

    private:
        struct Table
        {
            std::vector<Registration> items;
            std::unordered_map<std::string,size_t> byName;
        };
        struct WeaponLayout
        {
            int turrets = 0, weapons = 0;
            bool clear = false;
        };
        std::array<std::unordered_map<std::string,WeaponLayout>,count> layouts_;
        std::array<Table,count> tables_;
        std::string layer_;
        void append(Type type, std::string_view id, std::string_view section, std::string_view key);
        void add(Type type, std::string_view id, std::string_view section, std::string_view key);
        void fields(Ini& ini, std::string_view section, Type type, std::string_view keys);
        void objects(Ini& ini, Ini& art);
        void techno(Ini& ini, Ini& art, Type type, const std::string& id);
        template<class F> void each(Type type, F visit)
        {
            // Read the live count and copy the current ID before a possible reallocation.
            const auto& items = entries(type);
            for (size_t i=0; i<items.size(); ++i) visit(std::string(items[i].id));
        }
    };
}
