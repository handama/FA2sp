/*
* NOTICE
* Implement of this class could be really composite and
* hard to understand. Not only to other users, but for me
* as well, so why not just use it as it's easy to call 
* rather than understand how it works, isn't it?
* 
* UPDATE ON 3/31/2021
* "I cannot understand this one either now." - secsome
*/

#include "MultimapHelper.h"
#include "TriggerRegistry.h"
#include "STDHelpers.h"
#include "IndexedIniEntries.h"
#include "../MapObjects/ObjectIni.h"
#include "../LogicObjects/Store.h"

#include <set>

MultimapHelper::MultimapHelper(std::initializer_list<CINI*> list)
{
    for (auto pINI : list)
        data.push_back(pINI);
}

void MultimapHelper::AddINI(CINI* pINI)
{
    ClearMap();
    data.push_back(pINI);
}

void MultimapHelper::Clear()
{
    ClearMap();
    data.clear();
}

CINI* MultimapHelper::GetINIAt(int idx)
{
    return data.at(idx);
}
std::vector<CINI*>  MultimapHelper::GetINIData()
{
    return data;
}

ppmfc::CString* MultimapHelper::TryGetString(ppmfc::CString pSection, ppmfc::CString pKey)
{
    for (auto ritr = data.rbegin(); ritr != data.rend(); ++ritr)
    {
        MapObjects::BeforeAccess(*ritr, pSection);
        if (auto pRet = (*ritr)->TryGetString(pSection, pKey))
            if (!pRet->IsEmpty())
                return pRet;
    }
    return nullptr;
}

bool MultimapHelper::KeyExists(ppmfc::CString pSection, ppmfc::CString pKey)
{
    for (auto ritr = data.rbegin(); ritr != data.rend(); ++ritr)
    {
        MapObjects::BeforeAccess(*ritr, pSection);
        if ((*ritr)->KeyExists(pSection, pKey))
            return true;
    }
    return false;
}

namespace
{
    bool GameLayers(const std::vector<CINI*>& sources)
    {
        if (sources.empty()) return false;
        auto first = sources.front();
        return first == &CINI::Rules || first == &CINI::Art || first == &CINI::Ai ||
            first == &CINI::Sound || first == &CINI::Eva || first == &CINI::Theme ||
            first == &CINI::CurrentDocument;
    }
}

ppmfc::CString MultimapHelper::GetString(ppmfc::CString pSection, ppmfc::CString pKey, ppmfc::CString pDefault)
{
    auto const pResult = TryGetString(pSection, pKey);
    if (ExtConfigs::AresIniCompatibility && GameLayers(data))
    {
        auto bytes = GameRules::Ini::trimAres((pResult ? *pResult : pDefault).GetString());
        return ppmfc::CString(std::string(bytes).c_str());
    }
    return pResult ? *pResult : pDefault;
}

int MultimapHelper::GetInteger(ppmfc::CString pSection, ppmfc::CString pKey, int nDefault) {
    ppmfc::CString&& pStr = this->GetString(pSection, pKey, "");
    if (GameLayers(data)) return GameRules::Ini::parseInt(pStr.GetString(), nDefault, ExtConfigs::PhobosNumberParsing);
    int ret = 0;
    if (sscanf_s(pStr, "%d", &ret) == 1)
        return ret;
    return nDefault;
}

float MultimapHelper::GetSingle(ppmfc::CString pSection, ppmfc::CString pKey, float nDefault)
{
    ppmfc::CString&& pStr = this->GetString(pSection, pKey, "");
    if (GameLayers(data)) return static_cast<float>(GameRules::Ini::parseDouble(pStr.GetString(), nDefault, ExtConfigs::PhobosNumberParsing));
    float ret = 0.0f;
    if (sscanf_s(pStr, "%f", &ret) == 1)
    {
        if (strchr(pStr, '%%'))
            ret *= 0.01f;
        return ret;
    }
    return nDefault;
}

bool MultimapHelper::GetBool(ppmfc::CString pSection, ppmfc::CString pKey, bool nDefault) {
    ppmfc::CString&& pStr = this->GetString(pSection, pKey, "");
    if (GameLayers(data)) return GameRules::Ini::parseBool(pStr.GetString(), nDefault);
    switch (toupper(static_cast<unsigned char>(*pStr)))
    {
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
    case 'T':
    case 'Y':
        return true;
    case '0':
    case 'F':
    case 'N':
        return false;
    default:
        return nDefault;
    }
}

namespace
{
    // Map object sections can change between any two calls, including between
    // two Lua statements. Materialize them before reading through a base CINI*.
    bool PrepareSection(const std::vector<CINI*>& sources, const char* name)
    {
        if (MapObjects::SectionKind(name) == MapObjects::Kind::Count &&
            !Logic::Active().Manages(name) && !Logic::Active().SectionVersion(name)) return false;
        for (auto* ini : sources)
            if (ini == &CINI::CurrentDocument)
            {
                MapObjects::BeforeAccess(ini, name);
                return true;
            }
        return false;
    }
}

std::set<ppmfc::CString> MultimapHelper::GetUniqueValues(ppmfc::CString pSection)
{
    if (PrepareSection(data, pSection)) ClearMap(pSection);
    std::set<ppmfc::CString> ret;
    if (UniqueValuesMap.find(pSection) != UniqueValuesMap.end())
    {
        return UniqueValuesMap[pSection];
    }
    int index = 0;
    ppmfc::CString tmp;
    for (auto& pINI : data)
        if (pINI)
            if (auto section = pINI->GetSection(pSection))
            {
                for (auto& pair : section->GetEntities())
                {
                    ret.insert(pair.second);
                }
            }
    UniqueValuesMap[pSection] = ret;
    return ret;
}

std::vector<ppmfc::CString> MultimapHelper::ParseIndicies(ppmfc::CString pSection, bool bParseIntoValue)
{
    if (PrepareSection(data, pSection)) ClearMap(pSection);
    auto& cache = bParseIntoValue ? ValueIndiciesMap : KeyIndiciesMap;
    if (auto it = cache.find(pSection); it != cache.end())
        return it->second;

    // Both directions must use the same engine slots. Equal INI keys across layers
    // can name different IDs, and a repeated ID retains its first registered slot.
    if (pSection == "OverlayTypes" && !data.empty() && data.front() == &CINI::Rules &&
        (data.size() == 1 || (data.size() == 2 && data.back() == &CINI::CurrentDocument)))
    {
        constexpr auto type = GameRules::Type::OverlayTypes;
        if (auto* registry = TriggerRegistry::Current(type, data.size() == 1 ? "rules" : "rules+map"))
        {
            std::vector<ppmfc::CString> ids, keys;
            for (const auto& entry : registry->entries(type))
            {
                ids.emplace_back(entry.id.c_str());
                keys.emplace_back(entry.key.c_str());
            }
            ValueIndiciesMap[pSection] = std::move(ids);
            KeyIndiciesMap[pSection] = std::move(keys);
            return cache.at(pSection);
        }
    }
    auto result = CollectIniIndices(data, pSection, bParseIntoValue);
    cache.emplace(pSection, result);
    return result;
}

ppmfc::CString MultimapHelper::GetValueAt(ppmfc::CString section, int index, ppmfc::CString Default)
{
    if (PrepareSection(data, section)) ClearMap(section);
    if (index < 0)
        return Default;
    auto it = ValueIndiciesMap.find(section);
    if (it == ValueIndiciesMap.end())
    {
        ParseIndicies(section, true);
        it = ValueIndiciesMap.find(section);
    }
    return static_cast<size_t>(index) < it->second.size() ? it->second[index] : Default;
}

ppmfc::CString MultimapHelper::GetKeyAt(ppmfc::CString section, int index, ppmfc::CString Default)
{
    if (PrepareSection(data, section)) ClearMap(section);
    if (index < 0)
        return Default;
    auto it = KeyIndiciesMap.find(section);
    if (it == KeyIndiciesMap.end())
    {
        ParseIndicies(section, false);
        it = KeyIndiciesMap.find(section);
    }
    return static_cast<size_t>(index) < it->second.size() ? it->second[index] : Default;
}

void MultimapHelper::ClearMap(ppmfc::CString section)
{
    if (this == &Variables::RulesMap && (section.IsEmpty() || section == "OverlayTypes"))
        ++TriggerRegistry::overlayRevision;
    if (section == "")
    {
        KeyIndiciesMap.clear();
        ValueIndiciesMap.clear();
        UniqueValuesMap.clear();
    }
    else
    {
        KeyIndiciesMap.erase(section);
        ValueIndiciesMap.erase(section);
        UniqueValuesMap.erase(section);
    }
}

std::map<ppmfc::CString, ppmfc::CString, INISectionEntriesComparator> MultimapHelper::GetSection(ppmfc::CString pSection)
{
    PrepareSection(data, pSection);
    std::map<ppmfc::CString, ppmfc::CString, INISectionEntriesComparator> ret;
    int index = 0;
    ppmfc::CString tmp;
    for (auto& pINI : data)
        if (pINI)
            if (auto section = pINI->GetSection(pSection))
            {
                for (auto& pair : section->GetEntities())
                {
                    if (STDHelpers::IsNoneOrEmpty(pair.first) ||
                        STDHelpers::IsNoneOrEmpty(pair.second))
                    {
                        ++index;
                        continue;
                    }
                    tmp.Format("%d", index++);
                    ret[tmp] = pair.second;
                }
            }         
    return ret;
}

std::map<ppmfc::CString, ppmfc::CString, INISectionEntriesComparator> MultimapHelper::GetUnorderedUnionSection(ppmfc::CString pSection)
{
    PrepareSection(data, pSection);
    std::map<ppmfc::CString, ppmfc::CString, INISectionEntriesComparator> ret;
    for (auto& pINI : data)
        if (pINI)
            if (auto section = pINI->GetSection(pSection))
            {
                for (auto& pair : section->GetEntities())
                {
                    if (STDHelpers::IsNoneOrEmpty(pair.first) ||
                        STDHelpers::IsNoneOrEmpty(pair.second))
                    {
                        continue;
                    }
                    ret[pair.first] = pair.second;
                }
            }         
    return ret;
}

std::vector <std::pair<ppmfc::CString, ppmfc::CString>> MultimapHelper::GetUnorderedSection(ppmfc::CString pSection)
{
    PrepareSection(data, pSection);
    std::vector<std::pair<ppmfc::CString, ppmfc::CString>> ret;

    for (auto& pINI : data)
        if (pINI)
            if (auto section = pINI->GetSection(pSection))
            {
                auto& entry = section->GetEntities();
                for (std::pair<ppmfc::CString, ppmfc::CString> ol : entry)
                {
                    ret.push_back(ol);
                }
            }         
    return ret;
}

std::map<ppmfc::CString, std::vector<ppmfc::CString>, INISectionEntriesComparator> MultimapHelper::GetSectionSplitValues(ppmfc::CString pSection, const char* pSplit = ",")
{
    PrepareSection(data, pSection);
    std::map<ppmfc::CString, std::vector<ppmfc::CString>, INISectionEntriesComparator> ret;
    ppmfc::CString tmp;
    for (auto& pINI : data)
        if (pINI)
            if (auto section = pINI->GetSection(pSection))
                for (auto& pair : section->GetEntities())
                    if (!STDHelpers::IsNoneOrEmpty(pair.first) &&
                        !STDHelpers::IsNoneOrEmpty(pair.second) &&
                        pair.first != "Name")
                    {
	                    tmp.Format("%s", pair.first);
	                    ret[tmp] = STDHelpers::SplitStringTrimmed(pair.second, pSplit);
                    }
    return ret;
}
