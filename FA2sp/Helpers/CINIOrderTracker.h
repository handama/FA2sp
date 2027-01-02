#pragma once

#include <MFC/ppmfc_cstring.h>
#include <unordered_map>
#include <vector>
#include "SequencedKeyList.h"

class CINI;
class INISection;

struct SectionItem
{
    ppmfc::CString Name;
    INISection* Section{ nullptr };

    operator const ppmfc::CString&() const { return Name; }
    operator const char*() const { return Name.GetString(); }
};

struct KeyValueItem
{
    ppmfc::CString Key;
    ppmfc::CString Value;
};

class CINIOrderTracker
{
public:
    static void RecordSection(CINI* ini, const ppmfc::CString& section);
    static void RecordKey(CINI* ini, const ppmfc::CString& section, const ppmfc::CString& key);
    static void RemoveKey(CINI* ini, const ppmfc::CString& section, const ppmfc::CString& key);
    static void RemoveSection(CINI* ini, const ppmfc::CString& section);
    static void Clear(CINI* ini);
    static const SequencedKeyList* GetSectionOrder(CINI* ini);
    static const SequencedKeyList* GetKeyOrder(CINI* ini, const ppmfc::CString& section);
    static SequencedKeyList* GetOrCreateKeyOrder(CINI* ini, const ppmfc::CString& section);

    // Range / iteration helpers: returns items in preserved queue order (or map dictionary order if preserveOrder is false)
    static std::vector<SectionItem> GetSections(CINI* ini, bool preserveOrder = true, bool updateOrder = true);
    static std::vector<ppmfc::CString> GetSectionNames(CINI* ini, bool preserveOrder = true);
    static std::vector<KeyValueItem> GetEntries(CINI* ini, const ppmfc::CString& sectionName, INISection* section = nullptr, bool adaptiveSorting = true, bool updateOrder = true);
    // Read-only visitors avoid copying every CString when dictionary order
    // is requested. Writers which mutate the dictionary must use a snapshot.
    template<class Ini, class Visit>
    static void VisitSections(Ini* ini, bool preserveOrder, Visit visit, bool updateOrder = true)
    {
        if (!ini)
            return;
        if (!preserveOrder)
        {
            for (auto& [name, section] : ini->Dict)
                visit(name, &section);
            return;
        }
        for (const auto& [name, section] : GetSections(ini, true, updateOrder))
            visit(name, section);
    }

    template<class Section, class Visit>
    static void VisitEntries(CINI* ini, const ppmfc::CString& name, Section* section, bool adaptiveSorting, Visit visit, bool updateOrder = true)
    {
        if (section && (!adaptiveSorting || !ini))
        {
            for (const auto& [key, value] : section->GetEntities())
                visit(key, value);
            return;
        }
        for (const auto& [key, value] : GetEntries(ini, name, section, adaptiveSorting, updateOrder))
            visit(key, value);
    }

    static std::vector<ppmfc::CString> GetKeyNames(CINI* ini, const ppmfc::CString& sectionName, INISection* section = nullptr, bool adaptiveSorting = true);
};

class INISectionSnapshot
{
public:
    void Record(CINI& ini, const ppmfc::CString& name);
    bool RestoreSection(CINI& ini, const ppmfc::CString& name) const;
    void RestoreOrder(CINI& ini) const;

private:
    struct Section
    {
        bool existed = false;
        std::vector<KeyValueItem> entries;
        // Host source indices (used by get_ordered_values) are independent
        // of adaptive save order and may include holes after deletions.
        std::vector<std::pair<ppmfc::CString, int>> indices;
        std::vector<ppmfc::CString> keyOrder;
    };

    std::unordered_map<ppmfc::CString, Section> sections_;
    std::vector<ppmfc::CString> sectionOrder_;
};
