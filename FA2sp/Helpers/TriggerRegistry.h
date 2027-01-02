#pragma once
#include "../GameRules/TriggerTables.h"
#include "CINIOrderTracker.h"
#include <CINI.h>
#include "../FA2sp.h"

namespace TriggerRegistry
{
    inline unsigned generation = 0;
    inline unsigned overlayRevision = 0;

    inline GameRules::Features Settings()
    {
        using GameRules::Engine;
        auto select = [](bool enabled, bool phobos) {
            return !enabled ? Engine::Vanilla : phobos ? Engine::Phobos : Engine::Ares;
        };
        GameRules::Features settings{select(ExtConfigs::AllowIncludes, ExtConfigs::IncludeType),
            select(ExtConfigs::AllowInherits, ExtConfigs::InheritType), ExtConfigs::AllowPlusEqual};
        settings.aresIni = ExtConfigs::AresIniCompatibility;
        settings.phobosNumbers = ExtConfigs::PhobosNumberParsing;
        settings.aresOrder = ExtConfigs::AresRegistryOrder;
        settings.defaultProjectile = ExtConfigs::PhobosDefaultProjectile;
        settings.aresMix = ExtConfigs::AresMixOrder;
        settings.automaticLists = true;
        return settings;
    }

    // Inherited Phobos values are visible to host CINI consumers, but should not
    // become explicit local overrides when the map is saved or replayed.
    inline std::unordered_map<std::string,std::unordered_map<std::string,std::string>> inheritedMap;
    inline bool IsInherited(const char* section, const char* key, const char* value)
    {
        if (inheritedMap.empty()) return false;
        auto it = inheritedMap.find(section);
        if (it == inheritedMap.end()) return false;
        auto item = it->second.find(key);
        return item != it->second.end() && item->second == value;
    }

    // Build the same logical entries as a manual save, without modifying the document.
    inline std::string Snapshot(CINI& doc, CINI* included, bool preserve, bool adaptive)
    {
        std::string bytes;
        CINIOrderTracker::VisitSections(&doc, preserve, [&](const ppmfc::CString& name, INISection* section) {
            // Packed map data cannot supply type references.
            if (name.IsEmpty() || name == "Digest" || name == "PreviewPack" || name == "IsoMapPack5" ||
                name == "OverlayPack" || name == "OverlayDataPack") return;
            auto* inherited = included ? included->GetSection(name) : nullptr;
            bool header = false;
            CINIOrderTracker::VisitEntries(&doc, name, section, adaptive,
                [&](const ppmfc::CString& key, const ppmfc::CString& value) {
                    if (&doc == &CINI::CurrentDocument && IsInherited(name,key,value)) return;
                    if (inherited)
                        if (auto* other = inherited->TryGetString(key); other && *other == value) return;
                    if (!header)
                    {
                        bytes.append("[").append(name.GetString()).append("]\r\n");
                        header = true;
                    }
                    bytes.append(key.GetString()).append("=").append(value.GetString()).append("\r\n");
                }, false);
        }, false);
        return bytes;
    }

    const GameRules::Registry* Current(GameRules::Type type, std::string_view loadFrom);
}
