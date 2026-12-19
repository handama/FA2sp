#pragma once

#include <CINI.h>
#include <algorithm>
#include <map>
#include <vector>

// Both host dictionaries use INISectionEntriesComparator. Walk them together
// to match ParseIndiciesData without constructing two ordered maps or doing
// another key lookup for each value. The visitor must not modify the section.
template<class Visitor>
void VisitIndexedIniEntries(INISection& section, Visitor visit)
{
    auto& entries = section.GetEntities();
    auto& indices = section.GetIndices();
    if (entries.size() == 0 || indices.size() == 0)
        return;

    struct Row
    {
        const ppmfc::CString* key = nullptr;
        const ppmfc::CString* value = nullptr;
    };
    std::vector<Row> rows(entries.size());
    // Deleted rows leave holes. Never size an array from a source index.
    std::map<unsigned int, Row> overflow;
    const INISectionEntriesComparator less{};
    auto index = indices.begin();
    const auto end = indices.end();
    for (const auto& [key, value] : entries)
    {
        while (index != end && less(index->first, key))
            ++index;
        if (index == end)
            break;
        if (less(key, index->first))
            continue;
        // A duplicate index resolves to the last entry in dictionary order.
        auto& row = index->second < rows.size() ? rows[index->second] : overflow[index->second];
        row = { &index->first, &value };
        ++index;
    }
    for (const auto& row : rows)
        if (row.key)
            visit(*row.key, *row.value);
    for (const auto& [_, row] : overflow)
        visit(*row.key, *row.value);
}

inline std::vector<ppmfc::CString> CollectIniIndices(const std::vector<CINI*>& sources,
    const ppmfc::CString& sectionName, bool intoValues)
{
    // The first occurrence of a value sets its position. For a key lookup
    // the most recent section containing that value supplies the key.
    std::vector<ppmfc::CString> result;
    std::map<ppmfc::CString, size_t> positions;
    auto add = [&](const auto& key, const auto& value) {
        auto [it, inserted] = positions.try_emplace(value, result.size());
        if (inserted)
            result.push_back(intoValues ? value : key);
        else if (!intoValues)
            result[it->second] = key;
    };
    for (auto* ini : sources)
    {
        auto* section = ini ? ini->GetSection(sectionName) : nullptr;
        if (!section)
            continue;
        result.reserve(result.size() + section->GetEntities().size());
        VisitIndexedIniEntries(*section, add);
    }
    std::erase_if(result, [](const auto& item) { return item.IsEmpty(); });
    return result;
}
