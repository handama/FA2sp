#include <afxwin.h>
#include "../Miscs/Hooks.INI.h"
#include "ObjectIni.h"

namespace MapObjects
{
    namespace
    {
        // Writes go through CINIExt so CINIOrderTracker sees the same changes
        // as a user edit. Do not recursively materialize the section it looks up.
        thread_local int writing = 0;
        thread_local int batchDepth = 0;
        thread_local std::array<bool, KindCount> touched{};
        struct Writing
        {
            Writing() { ++writing; }
            ~Writing() { --writing; }
        };
    }

    void ReadSection(CINI& ini, Pool& pool)
    {
        Rows rows;
        if (auto* section = ini.GetSection(Section(pool.Type())))
        {
            rows.reserve(section->GetEntities().size());
            for (const auto& [key, value] : section->GetEntities())
                rows.emplace_back(key.GetString(), value.GetString());
        }
        pool.Import(rows);
    }

    void WriteSection(CINIExt& ini, Pool& pool)
    {
        if (writing || !pool.Dirty()) return;
        Writing guard;
        const char* section = Section(pool.Type());
        pool.Flush([&](const std::string& key, const std::optional<FString>& value) {
            if (value) ini.WriteString(section, key.c_str(), value->c_str());
            else ini.DeleteKey(section, key.c_str());
        });
    }

    void Flush(Kind kind)
    {
        if (kind != Kind::Count) WriteSection(CINIExt::CurrentDocument(), Objects(kind));
    }

    void FlushAll()
    {
        for (auto& pool : Current()) WriteSection(CINIExt::CurrentDocument(), pool);
    }

    void BeforeAccess(CINI* ini, const char* section)
    {
        if (!writing && ini == &CINIExt::CurrentDocument && section)
            Flush(SectionKind(section));
    }

    void BeforeAccess(CINI* ini, INISection* section)
    {
        if (writing || ini != &CINIExt::CurrentDocument || !section) return;
        // A caller may keep an existing section pointer between object edits.
        // Only compare against dirty pools, without scanning the document.
        for (auto& pool : Current())
            if (pool.Dirty() && ini->GetSection(Section(pool.Type())) == section)
            {
                Flush(pool.Type());
                return;
            }
    }

    void BeforeDocument(CINI* ini)
    {
        if (!writing && ini == &CINIExt::CurrentDocument) FlushAll();
    }

    void AfterAccess(CINI* ini, const char* section, const char* key, const char* value)
    {
        if (writing || ini != &CINIExt::CurrentDocument || !section) return;
        const auto kind = SectionKind(section);
        if (kind == Kind::Count || !Objects(kind).Loaded()) return;
        if (batchDepth) touched[Index(kind)] = true;
        else if (key) Objects(kind).ImportRow(key, value);
        else ReadSection(*ini, Objects(kind));
    }

    IniBatch::IniBatch() { ++batchDepth; }

    void IniBatch::Commit()
    {
        if (!active_) return;
        active_ = false;
        if (--batchDepth) return;
        const auto changes = touched;
        touched.fill(false);
        for (auto& pool : Current())
            if (changes[Index(pool.Type())]) ReadSection(CINIExt::CurrentDocument(), pool);
    }
}
