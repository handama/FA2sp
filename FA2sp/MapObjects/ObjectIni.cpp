#include <afxwin.h>
#include <charconv>
#include <algorithm>
#include "../Miscs/Hooks.INI.h"
#include "ObjectIni.h"
#include "../LogicObjects/Store.h"

namespace MapObjects
{
    namespace
    {
        // Writes go through CINIExt so CINIOrderTracker sees the same changes
        // as a user edit. Do not recursively materialize the section it looks up.
        thread_local int writing = 0;
        thread_local int batchDepth = 0;
        thread_local std::array<bool, KindCount> touched{};
        constexpr const char* VersionSection = "FA2spVersionControl";
        std::string LayerPrefix(Kind kind) { return std::string("Layer.") + Section(kind) + "."; }

        // The host sorts the keys when loading. Replay only those placements that
        // cannot be reconstructed from that order. Keep the actual keys, follower
        // ordinals and the ordering of all game data intact.
        void RestoreLayers(CINI& ini, Kind kind, Rows& rows)
        {
            auto* meta = ini.GetSection(VersionSection);
            if (!meta || rows.size() < 2) return;
            const auto prefix = LayerPrefix(kind);
            std::unordered_map<std::string_view, std::string_view> hints;
            for (const auto& [key, value] : meta->GetEntities())
            {
                const std::string_view name(key.GetString());
                if (name.starts_with(prefix)) hints.emplace(name.substr(prefix.size()), value.GetString());
            }
            if (hints.empty()) return;

            std::vector<std::pair<int, Rows::value_type>> raised;
            const auto end = rows.begin() + std::min<size_t>(rows.size(), SHRT_MAX + 1);
            auto tail = std::remove_if(rows.begin(), end, [&](const auto& row) {
                auto it = hints.find(row.first);
                if (it == hints.end()) return false;
                const auto hint = it->second;
                const auto last = hint.data() + hint.size();
                int index = 0;
                const auto [ptr, error] = std::from_chars(hint.data(), last, index);
                if (error != std::errc{} || index < 0 || ptr == last || *ptr != ',') return false;
                // Ignore stale hints after an external coordinate edit or key reuse.
                if (std::string_view(ptr + 1, last) != std::to_string(Parse(kind, row.first, row.second).PackedCell()))
                    return false;
                raised.emplace_back(index, row);
                return true;
            });
            std::stable_sort(raised.begin(), raised.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& [index, row] : raised) *tail++ = row;
        }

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
        if (!pool.Loaded() && IsTechno(pool.Type())) RestoreLayers(ini, pool.Type(), rows);
        pool.Import(rows);
    }

    void SaveLayerOrder(CINIExt& ini, const Pool& pool, LayerEdges adjacent)
    {
        const auto kind = pool.Type();
        if (!pool.Loaded() || !IsTechno(kind)) return;
        std::erase_if(adjacent, [&](const auto& edge) {
            return !pool.At(edge.first) || !pool.At(edge.second) || edge.first == edge.second;
        });
        // Buildings also supply edges for intersections away from their anchors.
        // For infantry only objects in the same physical subcell compete.
        for (const int slot : pool.Ordered())
        {
            const auto* object = pool.At(slot);
            const auto& stack = pool.AtCell(object->X, object->Y);
            if (stack.size() < 2 || stack.back() != slot) continue;
            int below[3] = {-1, -1, -1};
            for (const int current : stack)
            {
                if (current > SHRT_MAX) continue;
                const int sub = kind == Kind::Infantry ? InfantrySlot(pool.At(current)->SubCell) : 0;
                if (sub < 0) continue;
                if (below[sub] >= 0) adjacent.emplace_back(below[sub], current);
                below[sub] = current;
            }
        }

        const auto prefix = LayerPrefix(kind);
        std::map<std::string, std::string> hints;
        auto inverted = [&](const auto& edge) { return pool.Ordinal(edge.first) > pool.Ordinal(edge.second); };
        if (std::any_of(adjacent.begin(), adjacent.end(), inverted))
        {
            // Propagate to the layers above each inversion, including chains
            // of intersecting foundations. Placement is the topological order.
            std::sort(adjacent.begin(), adjacent.end(), [&](const auto& a, const auto& b) {
                return pool.At(a.second)->Placement < pool.At(b.second)->Placement;
            });
            std::vector<bool> raised(pool.Capacity());
            for (const auto& edge : adjacent)
            {
                if (raised[edge.second] || (!raised[edge.first] && !inverted(edge))) continue;
                raised[edge.second] = true;
                const auto* object = pool.At(edge.second);
                hints.emplace(prefix + object->Key.c_str(),
                    std::to_string(hints.size()) + "," + std::to_string(object->PackedCell()));
            }
        }
        // Remove obsolete entries on the next save. Leave other editor data alone.
        if (auto* meta = ini.GetSection(VersionSection))
        {
            std::vector<ppmfc::CString> stale;
            for (const auto& [key, value] : meta->GetEntities())
            {
                if (!std::string_view(key.GetString()).starts_with(prefix)) continue;
                auto it = hints.find(key.GetString());
                if (it == hints.end()) stale.push_back(key);
                else if (it->second == value.GetString()) hints.erase(it);
            }
            for (const auto& key : stale) ini.DeleteKey(VersionSection, key);
        }
        for (const auto& [key, value] : hints) ini.WriteString(VersionSection, key.c_str(), value.c_str());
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
        Logic::Active().FlushAll();
        for (auto& pool : Current()) WriteSection(CINIExt::CurrentDocument(), pool);
    }

    void BeforeAccess(CINI* ini, const char* section)
    {
        Logic::BeforeAccess(ini, section);
        if (!writing && ini == &CINIExt::CurrentDocument && section)
            Flush(SectionKind(section));
    }

    bool BeforeAccess(CINI* ini, INISection* section)
    {
        if (!section) return false;
        if (writing || ini != &CINIExt::CurrentDocument) return true;
        if (!Logic::BeforeAccess(ini, section)) return false;
        // A caller may keep an existing section pointer between object edits.
        // Only compare against dirty pools, without scanning the document.
        for (auto& pool : Current())
            if (pool.Dirty() && ini->GetSection(Section(pool.Type())) == section)
            {
                Flush(pool.Type());
                break;
            }
        return true;
    }

    void BeforeDocument(CINI* ini)
    {
        if (!writing && ini == &CINIExt::CurrentDocument) FlushAll();
    }

    void AfterAccess(CINI* ini, const char* section, const char* key, const char* value)
    {
        if (writing || ini != &CINIExt::CurrentDocument || !section) return;
        Logic::AfterAccess(ini, section, key);
        const auto kind = SectionKind(section);
        if (kind == Kind::Count || !Objects(kind).Loaded()) return;
        if (batchDepth) touched[Index(kind)] = true;
        else if (key) Objects(kind).ImportRow(key, value);
        else ReadSection(*ini, Objects(kind));
    }

    IniBatch::IniBatch() { ++batchDepth; Logic::Active().BeginImport(); }

    void IniBatch::Commit()
    {
        if (!active_) return;
        active_ = false;
        Logic::Active().EndImport();
        if (--batchDepth) return;
        const auto changes = touched;
        touched.fill(false);
        for (auto& pool : Current())
            if (changes[Index(pool.Type())]) ReadSection(CINIExt::CurrentDocument(), pool);
    }
}
