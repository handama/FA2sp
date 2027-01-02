#pragma once
#include "../GameRules/GameIni.h"
#include "CINIOrderTracker.h"
#include <CINI.h>
#include <unordered_map>
#include <unordered_set>

// Only remember differences between the editable dictionary and the map on disk.
struct MapIniSource
{
    struct Override
    {
        std::string loaded;
        std::optional<std::string> original;
    };
    struct Section
    {
        std::unordered_map<std::string, Override> overrides;
        std::unordered_set<std::string> appended;
    };
    std::unordered_map<std::string, Section> sections;
    std::unordered_map<std::string, std::string> files;

    void Record(const std::string& name, const std::vector<GameRules::Entry>& local,
        const std::vector<GameRules::Entry>& loaded)
    {
        Section section;
        std::unordered_map<std::string_view, const std::string*> values;
        for (const auto& e : local)
        {
            values.emplace(e.key, &e.value);
            if (e.appended) section.appended.insert(e.key);
        }
        for (const auto& e : loaded)
        {
            auto it = values.find(e.key);
            if (it == values.end())
                section.overrides.emplace(e.key, Override{ e.value, std::nullopt });
            else if (*it->second != e.value)
                section.overrides.emplace(e.key, Override{ e.value, *it->second });
        }
        if (!section.appended.empty() || !section.overrides.empty())
            sections.insert_or_assign(name, std::move(section));
    }

    template<class Visit>
    void VisitEntries(CINI* doc, const ppmfc::CString& name, INISection* section,
        bool adaptive, Visit visit, bool updateOrder) const
    {
        auto src = sections.find(name.GetString());
        if (src == sections.end())
            return CINIOrderTracker::VisitEntries(doc, name, section, adaptive, visit, updateOrder);

        const auto& info = src->second;
        CINIOrderTracker::VisitEntries(doc, name, section, adaptive,
            [&](const ppmfc::CString& key, const ppmfc::CString& value) {
                auto it = info.overrides.find(key.GetString());
                const bool unchanged = it != info.overrides.end() && it->second.loaded == value.GetString();
                if (unchanged && !it->second.original) return;
                // Keep += in the map so included lists don't reuse its generated var_N keys.
                const auto& outputKey = info.appended.contains(key.GetString()) ? ppmfc::CString("+") : key;
                if (unchanged) visit(outputKey, ppmfc::CString(it->second.original->c_str()));
                else visit(outputKey, value);
            }, updateOrder);
    }
};

inline MapIniSource currentMapSource;
