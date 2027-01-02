#include <afxwin.h>
#include "CINIOrderTracker.h"
#include <CINI.h>
#include <unordered_set>
#include <algorithm>
#include <cctype>

static inline bool IsNumericKey(const ppmfc::CString& key)
{
    if (key.IsEmpty())
        return false;
    for (int i = 0; i < key.GetLength(); ++i)
    {
        if (!isdigit(static_cast<unsigned char>(key[i])))
            return false;
    }
    return true;
}

static inline bool NumericKeyLess(const ppmfc::CString& a, const ppmfc::CString& b)
{
    int lenA = a.GetLength();
    int lenB = b.GetLength();
    if (lenA != lenB)
        return lenA < lenB;
    return strcmp(a.GetString(), b.GetString()) < 0;
}

struct INIOrderData
{
    SequencedKeyList SectionOrder;
    std::unordered_map<ppmfc::CString, SequencedKeyList> KeyOrder;
};

static std::unordered_map<CINI*, INIOrderData> g_iniOrderMap;

void CINIOrderTracker::RecordSection(CINI* ini, const ppmfc::CString& section)
{
    if (ini && !section.IsEmpty())
    {
        g_iniOrderMap[ini].SectionOrder.Add(section);
    }
}

void CINIOrderTracker::RecordKey(CINI* ini, const ppmfc::CString& section, const ppmfc::CString& key)
{
    if (ini && !section.IsEmpty() && !key.IsEmpty())
    {
        auto& data = g_iniOrderMap[ini];
        data.SectionOrder.Add(section);
        data.KeyOrder[section].Add(key);
    }
}

void CINIOrderTracker::RemoveKey(CINI* ini, const ppmfc::CString& section, const ppmfc::CString& key)
{
    if (ini)
    {
        auto it = g_iniOrderMap.find(ini);
        if (it != g_iniOrderMap.end())
        {
            auto kIt = it->second.KeyOrder.find(section);
            if (kIt != it->second.KeyOrder.end())
            {
                kIt->second.Remove(key);
            }
        }
    }
}

void CINIOrderTracker::RemoveSection(CINI* ini, const ppmfc::CString& section)
{
    if (ini)
    {
        auto it = g_iniOrderMap.find(ini);
        if (it != g_iniOrderMap.end())
        {
            it->second.SectionOrder.Remove(section);
            it->second.KeyOrder.erase(section);
        }
    }
}

void CINIOrderTracker::Clear(CINI* ini)
{
    if (ini)
    {
        auto it = g_iniOrderMap.find(ini);
        if (it != g_iniOrderMap.end())
        {
            it->second.SectionOrder.Clear();
            it->second.KeyOrder.clear();
        }
    }
}

const SequencedKeyList* CINIOrderTracker::GetSectionOrder(CINI* ini)
{
    if (ini)
    {
        auto it = g_iniOrderMap.find(ini);
        if (it != g_iniOrderMap.end() && !it->second.SectionOrder.Empty())
        {
            return &it->second.SectionOrder;
        }
    }
    return nullptr;
}

const SequencedKeyList* CINIOrderTracker::GetKeyOrder(CINI* ini, const ppmfc::CString& section)
{
    if (ini)
    {
        auto it = g_iniOrderMap.find(ini);
        if (it != g_iniOrderMap.end())
        {
            auto kIt = it->second.KeyOrder.find(section);
            if (kIt != it->second.KeyOrder.end() && !kIt->second.Empty())
            {
                return &kIt->second;
            }
        }
    }
    return nullptr;
}

SequencedKeyList* CINIOrderTracker::GetOrCreateKeyOrder(CINI* ini, const ppmfc::CString& section)
{
    if (ini && !section.IsEmpty())
    {
        auto& data = g_iniOrderMap[ini];
        data.SectionOrder.Add(section);
        return &data.KeyOrder[section];
    }
    return nullptr;
}

std::vector<SectionItem> CINIOrderTracker::GetSections(CINI* ini, bool preserveOrder, bool updateOrder)
{
    std::vector<SectionItem> result;
    if (!ini)
        return result;

    result.reserve(ini->Dict.size());

    if (!preserveOrder)
    {
        for (auto& pair : ini->Dict)
        {
            result.push_back({ pair.first, &pair.second });
        }
        return result;
    }

    // The order list already has an exact membership index. Stale names
    // are harmless, so count live hits before looking for untracked nodes.
    const auto* order = GetSectionOrder(ini);
    if (order)
        for (const auto& name : *order)
        {
            auto it = ini->Dict.find(name);
            if (it != ini->Dict.end())
                result.push_back({it->first, &it->second});
        }

    if (result.size() != ini->Dict.size())
        for (auto& pair : ini->Dict)
            if (!order || !order->Contains(pair.first))
            {
                if (updateOrder) RecordSection(ini, pair.first);
                result.push_back({pair.first, &pair.second});
            }

    return result;
}

std::vector<ppmfc::CString> CINIOrderTracker::GetSectionNames(CINI* ini, bool preserveOrder)
{
    auto sections = GetSections(ini, preserveOrder);
    std::vector<ppmfc::CString> names;
    names.reserve(sections.size());
    for (auto& s : sections)
    {
        names.push_back(std::move(s.Name));
    }
    return names;
}

std::vector<KeyValueItem> CINIOrderTracker::GetEntries(CINI* ini, const ppmfc::CString& sectionName, INISection* section, bool adaptiveSorting, bool updateOrder)
{
    std::vector<KeyValueItem> result;
    if (!section)
    {
        if (!ini)
            return result;
        section = ini->GetSection(sectionName);
        if (!section)
            return result;
    }

    auto& entities = section->GetEntities();
    result.reserve(entities.size());

    if (!adaptiveSorting || !ini)
    {
        for (const auto& pair : entities)
        {
            result.push_back({ pair.first, pair.second });
        }
        return result;
    }

    const auto* order = GetKeyOrder(ini, sectionName);
    if (order)
        for (const auto& key : *order)
        {
            auto it = entities.find(key);
            if (it != entities.end())
                result.push_back({it->first, it->second});
        }

    if (result.size() != entities.size())
        for (const auto& pair : entities)
            if (!order || !order->Contains(pair.first))
            {
                if (updateOrder) RecordKey(ini, sectionName, pair.first);
                result.push_back({pair.first, pair.second});
            }

    // Most sections have no numeric keys or are already ordered. Allocate
    // sorting storage only after finding an actual inversion.
    const ppmfc::CString* previous = nullptr;
    for (const auto& item : result)
    {
        if (!IsNumericKey(item.Key))
            continue;
        if (previous && NumericKeyLess(item.Key, *previous))
        {
            std::vector<KeyValueItem> numeric;
            std::vector<size_t> positions;
            for (size_t i = 0; i < result.size(); ++i)
                if (IsNumericKey(result[i].Key))
                {
                    positions.push_back(i);
                    numeric.push_back(std::move(result[i]));
                }
            std::stable_sort(numeric.begin(), numeric.end(), [](const KeyValueItem& a, const KeyValueItem& b) {
                return NumericKeyLess(a.Key, b.Key);
            });
            for (size_t i = 0; i < positions.size(); ++i)
                result[positions[i]] = std::move(numeric[i]);
            if (auto* sorted = updateOrder ? GetOrCreateKeyOrder(ini, sectionName) : nullptr)
            {
                sorted->Clear();
                for (const auto& entry : result)
                    sorted->Add(entry.Key);
            }
            break;
        }
        previous = &item.Key;
    }

    return result;
}

std::vector<ppmfc::CString> CINIOrderTracker::GetKeyNames(CINI* ini, const ppmfc::CString& sectionName, INISection* section, bool adaptiveSorting)
{
    auto entries = GetEntries(ini, sectionName, section, adaptiveSorting);
    std::vector<ppmfc::CString> keys;
    keys.reserve(entries.size());
    for (auto& e : entries)
    {
        keys.push_back(std::move(e.Key));
    }
    return keys;
}

void INISectionSnapshot::Record(CINI& ini, const ppmfc::CString& name)
{
    if (sections_.empty())
        if (const auto* order = CINIOrderTracker::GetSectionOrder(&ini))
            sectionOrder_.assign(order->begin(), order->end());

    auto& saved = sections_[name];
    saved = {};
    if (auto* section = ini.GetSection(name))
    {
        saved.existed = true;
        saved.entries.reserve(section->GetEntities().size());
        for (const auto& [key, value] : section->GetEntities())
            saved.entries.push_back({key, value});
        saved.indices.reserve(section->GetIndices().size());
        for (const auto& [key, index] : section->GetIndices())
            saved.indices.emplace_back(key, static_cast<int>(index));
    }
    if (const auto* order = CINIOrderTracker::GetKeyOrder(&ini, name))
        saved.keyOrder.assign(order->begin(), order->end());
}

bool INISectionSnapshot::RestoreSection(CINI& ini, const ppmfc::CString& name) const
{
    const auto saved = sections_.find(name);
    if (saved == sections_.end())
        return false;

    ini.DeleteSection(name);
    if (saved->second.existed)
    {
        auto* section = ini.AddSection(name);
        for (const auto& entry : saved->second.entries)
            ini.WriteString(section, entry.Key, entry.Value);
        auto* indices = reinterpret_cast<FAINIIndicesMap*>(&section->GetIndices());
        for (auto item : saved->second.indices)
        {
            std::pair<INIIndiceDict::iterator, bool> result;
            indices->insert(&result, &item);
        }
    }
    return true;
}

void INISectionSnapshot::RestoreOrder(CINI& ini) const
{
    if (sections_.empty())
        return;

    auto& order = g_iniOrderMap[&ini];
    SequencedKeyList restored;
    for (const auto& name : sectionOrder_)
        restored.Add(name);
    for (const auto& name : order.SectionOrder)
        if (!sections_.contains(name))
            restored.Add(name);
    order.SectionOrder = std::move(restored);

    for (const auto& [name, saved] : sections_)
    {
        order.KeyOrder.erase(name);
        if (!saved.keyOrder.empty())
        {
            auto& keys = order.KeyOrder[name];
            for (const auto& key : saved.keyOrder)
                keys.Add(key);
        }
    }
}
