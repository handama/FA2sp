#include <afxwin.h>
#include "../Miscs/Hooks.INI.h"
#include "Store.h"
#include "../MapObjects/ObjectStore.h"

namespace Logic
{
    namespace
    {
        constexpr const char* Colors = "FA2spColors";
        constexpr const char* Notes = "TriggerAnnotations";
        bool Metadata(std::string_view name) { return name == Colors || name == Notes; }
        const char* const TriggerRows[] = { "Triggers", "Events", "Actions" };
        const char* const AIRows[] = { "AITriggerTypes", "AITriggerTypesEnable" };

        std::span<const char* const> Parts(Kind kind)
        {
            if (kind == Kind::Trigger) return TriggerRows;
            if (kind == Kind::AITrigger) return AIRows;
            return std::span(Sections).subspan(Index(kind), 1);
        }

        void Write(CINIExt& ini, const FString& section, const FString& key, const FString* value)
        {
            auto original = static_cast<CINI&>(ini).TryGetString(section, key);
            if (value)
            {
                if (!original || *value != *original) ini.WriteString(section, key, *value);
            }
            else if (original) ini.DeleteKey(section, key);
        }
    }

    Store& Active()
    {
        static Store store;
        return store;
    }

    Store& Current()
    {
        auto& store = Active();
        if (!store.Loaded()) store.Load(CINIExt::CurrentDocument());
        return store;
    }

    void Store::Reset()
    {
        auto notify = Notify;
        auto history = History;
        auto describe = describe_;
        auto depth = depth_;
        auto imports = importDepth_;
        *this = Store{};
        Notify = notify;
        History = history;
        describe_ = describe;
        depth_ = depth;
        importDepth_ = imports;
    }

    void ResetDocument() { Active().Reset(); }

    void Store::Load(CINIExt& document)
    {
        static uint64_t documents = 0;
        Reset();
        ini_ = &document;
        document_ = ++documents;
        loading_ = true;
        Reload();
        for (const auto& [id, item] : triggers_) SyncTag(id);
        loading_ = false;
    }

    void Store::Reload()
    {
        if (!ini_) return;
        Batch batch(*this);
        FlushAll();
        for (size_t i = 0; i < KindCount; ++i)
        {
            auto kind = static_cast<Kind>(i);
            if (Listed(kind)) ReadList(kind, true);
            else Reconcile(Sections[i], {});
        }
    }

    // A broken [TeamTypes] entry must never give a list item ownership of
    // the whole [Triggers] or [Units] section, even when it is removed.
    bool Store::CanBeBody(const FString& id)
    {
        return !id.empty() && SectionKind(id) == Kind::Count && !Metadata(id) &&
            MapObjects::SectionKind(id) == MapObjects::Kind::Count &&
            id != "Basic" && id != "Map" && id != "Houses" && id != "Countries" &&
            id != "IsoMapPack5" && id != "OverlayPack" && id != "OverlayDataPack";
    }

    std::shared_ptr<Source> Store::ReadBody(const FString& id) const
    {
        auto input = std::make_shared<Source>();
        auto* section = CanBeBody(id) ? static_cast<CINI&>(*ini_).GetSection(id) : nullptr;
        if (section)
            for (const auto& [key, value] : section->GetEntities()) input->Fields.emplace(key, value);
        else input->Missing = true;
        return input;
    }

    void Store::Read(Kind k, const FString& id, std::vector<FString> keys)
    {
        if (id.empty()) return;
        auto& doc = static_cast<CINI&>(*ini_);
        std::shared_ptr<Source> input;
        if (Listed(k))
        {
            if (keys.empty())
            {
                auto existing = Find(k, id);
                if (!existing) return;
                keys = existing->ListKeys;
            }
            input = ReadBody(id);
        }
        else
        {
            input = std::make_shared<Source>();
            for (auto name : Parts(k))
                if (auto* value = doc.TryGetString(name, id)) input->Fields.emplace(name, *value);
            if (!input->Fields.contains(Section(k)))
            {
                if (!loading_) Apply(k, id, {}, true);
                return;
            }
        }
        const auto annotation = doc.GetString(Notes, id);
        const auto color = doc.GetColor(Colors, id, CLR_INVALID);
        auto object = Decode(k, id, input);
        object->ListKeys = std::move(keys);
        object->Annotation = annotation;
        object->Color = color;
        Apply(k, id, object, true);
    }

    void Store::ReadList(Kind kind, bool refreshAll)
    {
        auto& pool = pools_[Index(kind)];
        auto& doc = static_cast<CINI&>(*ini_);
        FHashMap<std::vector<FString>> keys;
        pool.Entries.clear();
        pool.NextKey = 0;
        if (auto* section = doc.GetSection(Section(kind)))
            for (const auto& [key, value] : section->GetEntities())
            {
                pool.Entries.emplace(key, value);
                keys[value].emplace_back(key);
            }
        std::vector<FString> removed;
        for (auto& [id, obj] : pool.Objects)
            if (!keys.contains(id)) removed.push_back(id);
        for (auto& id : removed)
        {
            // Editing just the index removes membership, not the independent
            // section. Preserve pending edits while the body still has an owner.
            Flush(id);
            Apply(kind, id, {}, true);
        }
        for (auto& [id, list] : keys)
        {
            auto existing = Find(kind, id);
            // A list change never changes the contents of another [ID].
            // Explicit [ID] writes are reconciled separately in SyncImports.
            if (!refreshAll && existing && existing->ListKeys == list) continue;
            if (Dirty(id)) Flush(id);
            Read(kind, id, std::move(list));
        }
    }

    void Store::Queue(const FString& section, const FString& key, Pending row)
    {
        dirty_[section][key] = std::move(row);
    }

    void Store::Invalidate(Kind kind, const FString& id, const Ptr& old, const Ptr& next, bool raw)
    {
        if (!old || !next) ++sectionListVersion_;
        auto touch = [&](const FString& section, const FString& key, bool erase, bool body = false) {
            ++versions_[section];
            if (!raw)
            {
                if (!erase && old && !Dirty(section) && !static_cast<CINI&>(*ini_).SectionExists(section))
                    ++sectionListVersion_;
                Queue(section, key, {kind, id, erase, body});
            }
        };
        if (Listed(kind))
        {
            if (!old || !next || old->ListKeys != next->ListKeys)
            {
                if (old) for (const auto& key : old->ListKeys) touch(Section(kind), key, true);
                if (next) for (const auto& key : next->ListKeys) touch(Section(kind), key, false);
            }
            if (CanBeBody(id))
            {
                const bool shared = !next &&
                    ((kind != Kind::Team && Find(Kind::Team, id)) ||
                     (kind != Kind::Script && Find(Kind::Script, id)) ||
                     (kind != Kind::TaskForce && Find(Kind::TaskForce, id)));
                if (!shared) touch(id, "", !next, true);
            }
        }
        else
        {
            for (const auto* name : Parts(kind))
            {
                if (old && next && old->Id == next->Id)
                {
                    if (kind == Kind::Trigger)
                    {
                        const auto& a = static_cast<const Trigger&>(*old);
                        const auto& b = static_cast<const Trigger&>(*next);
                        if (name == TriggerRows[1] && a.Events == b.Events) continue;
                        if (name == TriggerRows[2] && a.Actions == b.Actions) continue;
                        if (name == TriggerRows[0] && a.Name == b.Name && a.House == b.House &&
                            a.AttachedTrigger == b.AttachedTrigger && a.Disabled == b.Disabled &&
                            a.EasyEnabled == b.EasyEnabled && a.MediumEnabled == b.MediumEnabled &&
                            a.HardEnabled == b.HardEnabled && a.Obsolete == b.Obsolete) continue;
                    }
                    if (kind == Kind::AITrigger && name == AIRows[1] &&
                        static_cast<const AITrigger&>(*old).Enabled == static_cast<const AITrigger&>(*next).Enabled)
                        continue;
                }
                touch(name, id, !next);
            }
        }
        if ((old ? old->Color : CLR_INVALID) != (next ? next->Color : CLR_INVALID))
            touch(Colors, id, !next || next->Color == CLR_INVALID);
        if ((old ? old->Annotation : FString{}) != (next ? next->Annotation : FString{}))
            touch(Notes, id, !next || next->Annotation.empty());
    }

    uint64_t Store::SectionVersion(const char* name) const
    {
        auto it = versions_.find(name);
        return it == versions_.end() ? 0 : it->second;
    }

    bool Store::Manages(const char* name) const
    {
        if (!ini_ || !name) return false;
        if (SectionKind(name) != Kind::Count || Metadata(name)) return true;
        for (auto k : {Kind::Team, Kind::Script, Kind::TaskForce})
            if (All(k).contains(name)) return true;
        return Dirty(name);
    }

    std::vector<FString> Store::Names() const
    {
        std::vector<FString> result;
        for (const auto& [name, rows] : dirty_)
            if (std::any_of(rows.begin(), rows.end(), [](const auto& row) { return !row.second.Erase; }))
                result.push_back(name);
        return result;
    }

    bool Store::RemovedSection(const char* name) const
    {
        auto it = dirty_.find(name);
        if (it == dirty_.end()) return false;
        auto row = it->second.find("");
        return row != it->second.end() && row->second.Body && row->second.Erase;
    }

    void Store::Flush(const char* name)
    {
        if (writing_ || !ini_ || dirty_.empty() || !name) return;
        auto it = dirty_.find(name);
        if (it == dirty_.end()) return;
        writing_ = true;
        const auto& section = it->first;
        auto& raw = static_cast<CINI&>(*ini_);
        for (const auto& [key, row] : it->second)
        {
            auto item = Find(row.Type, row.ID);
            if (row.Body)
            {
                // Independent [ID] sections. Never discard mod-specific keys.
                if (row.Erase || !item)
                {
                    if (raw.SectionExists(section)) ini_->DeleteSection(section);
                    continue;
                }
                auto out = Encode(*item);
                std::vector<FString> stale;
                if (auto* original = raw.GetSection(section))
                    for (auto& [field, value] : original->GetEntities())
                        if (!out.Fields.contains(field)) stale.emplace_back(field);
                for (auto& field : stale) ini_->DeleteKey(section, field);
                for (auto& [field, value] : out.Fields) Write(*ini_, section, field, &value);
            }
            else if (row.Erase || !item) Write(*ini_, section, key, nullptr);
            else if (section == Colors)
            {
                FString color;
                color.Format("%d,%d,%d", GetRValue(item->Color), GetGValue(item->Color), GetBValue(item->Color));
                Write(*ini_, section, key, &color);
            }
            else if (section == Notes) Write(*ini_, section, key, &item->Annotation);
            else if (Listed(row.Type)) Write(*ini_, section, key, &item->ID);
            else
            {
                auto out = Encode(*item);
                auto field = out.Fields.find(section);
                Write(*ini_, section, key, field == out.Fields.end() ? nullptr : &field->second);
            }
        }
        dirty_.erase(it);
        writing_ = false;
    }

    bool Store::Flush(INISection* section)
    {
        if (!section) return false;
        if (!ini_ || writing_) return true;
        for (const auto& [name, rows] : dirty_)
            if (static_cast<CINI&>(*ini_).GetSection(name) == section)
            {
                // A caller is still holding this native section pointer.
                // Report a deleted body as absent without invalidating the
                // pointer underneath the read. Named access will erase it.
                if (RemovedSection(name)) return false;
                Flush(name);
                break;
            }
        return true;
    }

    void Store::FlushAll()
    {
        if (writing_) return;
        while (!dirty_.empty()) Flush(dirty_.begin()->first);
    }

    void Store::Reconcile(const FString& name, const FString& key)
    {
        auto& doc = static_cast<CINI&>(*ini_);
        const auto kind = SectionKind(name);
        if (kind == Kind::Count)
        {
            if (Metadata(name))
            {
                for (auto& pool : pools_)
                {
                    auto reload = [&](Ptr p) {
                        if (!p) return;
                        // The other fields may still be dirty. Reload only
                        // this metadata without parsing input rows again.
                        const auto previous = Before(p);
                        auto color = name == Colors ? doc.GetColor(Colors, p->ID, CLR_INVALID) : previous->Color;
                        auto note = name == Notes ? FString(doc.GetString(Notes, p->ID)) : previous->Annotation;
                        if (previous->Color == color && previous->Annotation == note) return;
                        p->Color = color;
                        p->Annotation = note;
                        UpdateSession(p);
                        p->Revision = pool.Version = NextRevision();
                        if (name == Colors) p->DisplayVersion = pool.ListVersion = pool.Version;
                        auto& change = changes_[{p->Id.Type, p->ID}];
                        change.Id = p->Id;
                        change.Display |= name == Colors;
                    };
                    if (key.empty()) for (const auto& [id, p] : pool.Objects) reload(p);
                    else if (auto it = pool.Objects.find(key); it != pool.Objects.end()) reload(it->second);
                }
                ++versions_[name];
            }
            else
            {
                for (auto k : {Kind::Team, Kind::Script, Kind::TaskForce})
                    if (All(k).contains(name)) Read(k, name);
            }
            return;
        }
        if (Listed(kind)) { ReadList(kind); return; }

        if (!key.empty()) { Read(kind, key); return; }
        std::vector<FString> ids;
        if (auto* section = doc.GetSection(Section(kind)))
            for (const auto& [id, value] : section->GetEntities()) ids.emplace_back(id);
        std::vector<FString> deleted;
        for (auto& [id, object] : All(kind))
            if (!doc.KeyExists(Section(kind), id)) deleted.push_back(id);
        for (auto& id : deleted) Apply(kind, id, {}, true);
        for (auto& id : ids) Read(kind, id);
    }

    void Store::Import(const char* section, const char* key)
    {
        if (writing_ || !Manages(section)) return;
        // A text change can be semantically equal (e.g. 1 -> 01), or
        // refer to an orphan Events row. An open INI editor still needs it.
        ++versions_[section];
        if (replaceAll_) return;
        const auto kind = SectionKind(section);
        // A trigger's three rows and both AI rows form one logical record.
        // Decode it once even if a paste or script changed every part.
        auto& keys = imports_[kind == Kind::Count ? section : Section(kind)];
        if (!key || Listed(kind) || (kind == Kind::Count && !Metadata(section)))
        {
            keys.clear();
            keys.emplace("");
        }
        else if (!keys.contains("")) keys.emplace(key);
        if (!importDepth_) SyncImports();
    }

    void Store::ImportAll()
    {
        if (writing_ || !ini_) return;
        imports_.clear();
        replaceAll_ = true;
        if (!importDepth_) SyncImports();
    }

    void Store::BeginImport() { ++importDepth_; }
    void Store::EndImport() { if (!--importDepth_) SyncImports(); }

    void Store::SyncImports()
    {
        if (std::exchange(replaceAll_, false))
        {
            // An omitted [ID] body is significant even if the same list
            // entry still exists. No per-key callback fires for omitted rows.
            drafts_->Candidates.fill(0);
            maxima_.fill(0);
            ++sectionListVersion_;
            Reload();
            return;
        }
        if (imports_.empty() || !ini_) return;
        Batch batch(*this);
        // BeforeAccess has synchronized the overwritten section. Materialize
        // siblings before reading an aggregate that spans several sections.
        for (const auto& [name, keys] : imports_)
        {
            const auto kind = SectionKind(name);
            if (kind != Kind::Count && !Listed(kind))
                for (const auto* part : Parts(kind)) Flush(part);
        }
        Flush(Colors);
        Flush(Notes);
        for (const auto& [name, keys] : imports_)
            for (const auto& key : keys) Reconcile(name, key);
        imports_.clear();
        drafts_->Candidates.fill(0);
        maxima_.fill(0);
    }

    void BeforeAccess(CINI* ini, const char* name)
    {
        if (ini == &CINIExt::CurrentDocument && Active().Dirty()) Active().Flush(name);
    }
    bool BeforeAccess(CINI* ini, INISection* section)
    {
        return ini != &CINIExt::CurrentDocument || !Active().Dirty() || Active().Flush(section);
    }
    void AfterAccess(CINI* ini, const char* name, const char* key)
    {
        if (ini == &CINIExt::CurrentDocument && Active().Loaded()) Active().Import(name, key);
    }
}
