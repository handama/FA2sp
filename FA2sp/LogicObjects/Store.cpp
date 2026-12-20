#include <afxwin.h>
#include "Store.h"
#include "../Miscs/Hooks.INI.h"
#include <charconv>

namespace Logic
{
    namespace
    {
        uint64_t Next()
        {
            static uint64_t serial = 0;
            return ++serial;
        }

        template<class Fn> decltype(auto) Visit(Kind kind, Fn fn)
        {
            switch (kind)
            {
            case Kind::Trigger: return fn.template operator()<Trigger>();
            case Kind::Tag: return fn.template operator()<Tag>();
            case Kind::Team: return fn.template operator()<Team>();
            case Kind::Script: return fn.template operator()<Script>();
            case Kind::TaskForce: return fn.template operator()<TaskForce>();
            case Kind::AITrigger: return fn.template operator()<AITrigger>();
            default: std::terminate();
            }
        }

        Ptr Copy(const Ptr& p)
        {
            if (!p) return {};
            return Visit(p->Id.Type, [&]<class T>() -> Ptr { return std::make_shared<T>(static_cast<const T&>(*p)); });
        }

        bool Same(const Ptr& a, const Ptr& b)
        {
            return a && b && a->Id == b->Id && Visit(a->Id.Type, [&]<class T>() {
                return static_cast<const T&>(*a) == static_cast<const T&>(*b);
            });
        }

        // A native move carries the row serial. A clone or paste receives
        // a fresh one. On text imports match unchanged rows first, then edits.
        template<class T> void Identify(std::vector<T>& rows, const std::vector<T>* old)
        {
            std::unordered_set<uint64_t> used;
            if (old)
            {
                auto equal = [](T a, T b) {
                    a.Serial = b.Serial = 0;
                    if constexpr (requires { a.Slot; }) a.Slot = b.Slot = a.SourceSlot = b.SourceSlot = 0;
                    return a == b;
                };
                for (size_t i = 0; i < rows.size(); ++i)
                {
                    auto& row = rows[i];
                    auto tryMatch = [&](const T& candidate) {
                        if (!used.contains(candidate.Serial) && equal(row, candidate))
                        {
                            row.Serial = candidate.Serial;
                            used.insert(row.Serial);
                            return true;
                        }
                        return false;
                    };
                    if (i < old->size() && tryMatch((*old)[i])) continue;
                    for (auto& other : *old) if (tryMatch(other)) break;
                }
                for (size_t i = 0; i < std::min(rows.size(), old->size()); ++i)
                    if (!rows[i].Serial && used.insert((*old)[i].Serial).second) rows[i].Serial = (*old)[i].Serial;
                used.clear();
            }
            for (auto& row : rows)
                if (!row.Serial || !used.insert(row.Serial).second) row.Serial = Next();
        }

        void Prepare(Object& item, const Object* old)
        {
            if (item.Id.Type == Kind::Trigger)
            {
                auto& t = static_cast<Trigger&>(item);
                auto* before = static_cast<const Trigger*>(old);
                Identify(t.Events, before ? &before->Events : nullptr);
                Identify(t.Actions, before ? &before->Actions : nullptr);
                t.EventCount = static_cast<int>(t.Events.size());
                t.ActionCount = static_cast<int>(t.Actions.size());
            }
            else if (item.Id.Type == Kind::Script)
            {
                auto& lines = static_cast<Script&>(item).Lines;
                for (auto& line : lines) line.Number = atoi(line.Argument);
                Identify(lines, old ? &static_cast<const Script*>(old)->Lines : nullptr);
            }
            else if (item.Id.Type == Kind::TaskForce)
                Identify(static_cast<TaskForce&>(item).Members, old ? &static_cast<const TaskForce*>(old)->Members : nullptr);
        }
    }

    uint64_t Store::NextRevision() { return Next(); }

    namespace
    {
        constexpr const char* Suffixes[] = { "-TR", "-TG", "-TM", "-SC", "-TF", "-AT", "" };
        constexpr int FirstID = 1000000;

        int IDNumber(std::string_view id, Kind scope)
        {
            const auto end = id.data() + id.size();
            int number = 0;
            auto [last, ec] = std::from_chars(id.data(), end, number);
            if (ec != std::errc{} || number < FirstID || number == INT_MAX ||
                std::string_view(last, end) != Suffixes[Index(scope)]) return 0;
            return number;
        }
    }

    Store::Reservation Store::ReserveID(const std::string& id)
    {
        if (id.empty()) return {};
        ++drafts_->Held[id];
        return Reservation(new std::string(id), [pool = drafts_](const std::string* key) {
            auto it = pool->Held.find(*key);
            if (--it->second == 0)
            {
                pool->Held.erase(it);
                for (size_t i = 0; i < pool->Candidates.size(); ++i)
                    if (const auto n = IDNumber(*key, static_cast<Kind>(i)))
                        pool->Candidates[i] = std::min(pool->Candidates[i], n);
            }
            delete key;
        });
    }

    Kind SectionKind(std::string_view name)
    {
        for (size_t i = 0; i < KindCount; ++i)
            if (name == Sections[i]) return static_cast<Kind>(i);
        if (name == "Events" || name == "Actions") return Kind::Trigger;
        if (name == "AITriggerTypesEnable") return Kind::AITrigger;
        return Kind::Count;
    }

    Ptr Store::Find(Kind k, const FString& id) const
    {
        if (Index(k) >= KindCount || id.empty()) return {};
        const auto& pool = All(k);
        auto it = pool.find(id);
        return it == pool.end() ? Ptr{} : it->second;
    }

    Ptr Store::ByID(const FString& id) const
    {
        for (auto& pool : pools_)
            if (auto it = pool.Objects.find(id); it != pool.Objects.end()) return it->second;
        return {};
    }

    Ptr Store::ByName(Kind kind, const FString& name) const
    {
        if (Index(kind) >= KindCount || name.empty()) return {};
        const auto& pool = pools_[Index(kind)];
        if (pool.NamesVersion != pool.ListVersion)
        {
            pool.ByName.clear();
            for (const auto& p : Sorted(kind))
            {
                if (p->Name.empty()) continue;
                auto [it, inserted] = pool.ByName.try_emplace(p->Name, p->Id);
                // Batch editing has always preferred the lowest numeric ID.
                if (!inserted && atoi(p->ID) < atoi(Resolve(it->second)->ID)) it->second = p->Id;
            }
            pool.NamesVersion = pool.ListVersion;
        }
        const auto it = pool.ByName.find(name);
        return it == pool.ByName.end() ? Ptr{} : Resolve(it->second);
    }

    Ptr Store::Resolve(Handle h) const
    {
        auto it = live_.find(h.Serial);
        return it != live_.end() && it->second->Id == h ? it->second : Ptr{};
    }

    const std::vector<Ptr>& Store::Sorted(Kind kind) const
    {
        const auto& pool = pools_[Index(kind)];
        if (pool.Reorder)
        {
            pool.Sorted.clear();
            pool.Listed.clear();
            pool.Sorted.reserve(pool.Objects.size());
            for (const auto& [id, object] : pool.Objects) pool.Sorted.push_back(object);
            std::sort(pool.Sorted.begin(), pool.Sorted.end(), [](auto& a, auto& b) { return a->ID < b->ID; });
            if (Listed(kind))
            {
                std::vector<const FMap<FString>::value_type*> rows;
                rows.reserve(pool.Entries.size());
                for (const auto& row : pool.Entries) rows.push_back(&row);
                std::stable_sort(rows.begin(), rows.end(), [](const auto* a, const auto* b) {
                    return a->first.size() < b->first.size();
                });
                for (auto* row : rows)
                    if (auto item = Find(kind, row->second)) pool.Listed.push_back(item);
            }
            else
            {
                // Native scripts and Lua enumerate INI keys by length, then
                // lexicographically. Keep the editor's alphabetic view separate.
                pool.Listed = pool.Sorted;
                std::stable_sort(pool.Listed.begin(), pool.Listed.end(), [](auto& a, auto& b) {
                    return a->ID.size() < b->ID.size();
                });
            }
            pool.Reorder = false;
        }
        return pool.Sorted;
    }

    const std::vector<Ptr>& Store::ListedRows(Kind kind) const
    {
        Sorted(kind);
        return pools_[Index(kind)].Listed;
    }

    Ptr Store::Open(Ptr item)
    {
        if (!item) return {};
        auto& weak = sessions_[item->Id.Serial];
        auto session = weak.lock();
        if (!session)
        {
            session = std::make_shared<Session>(Session{ item, Copy(item) });
            weak = session;
        }
        return Ptr(session, item.get());
    }

    Ptr Store::Before(const Ptr& item) const
    {
        if (item)
            if (auto it = sessions_.find(item->Id.Serial); it != sessions_.end())
                if (auto session = it->second.lock()) return session->Before;
        return item;
    }

    void Store::UpdateSession(const Ptr& item)
    {
        auto it = sessions_.find(item->Id.Serial);
        if (it == sessions_.end()) return;
        if (auto session = it->second.lock()) session->Before = Copy(item);
        else sessions_.erase(it);
    }

    void Store::Begin() { ++depth_; }

    void Store::End()
    {
        if (--depth_ == 0) Publish();
    }

    void Store::Publish()
    {
        Delta undo;
        Changes changes;
        std::swap(undo, undo_);
        std::swap(changes, changes_);
        if (!undo.Before.empty() && History) History(std::move(undo));
        if (!changes.empty() && Notify) Notify(changes);
    }

    bool Store::Commit(Kind type, Ptr value)
    {
        if (value->ID.empty() || (Listed(type) && !CanBeBody(value->ID))) return false;
        Batch batch(*this);
        const FString id = value->ID;
        auto current = Find(type, id);
        if (value->Id && (!current || current->Id != value->Id)) return false;
        if (current)
        {
            value->Id = current->Id;
            value->ListKeys = current->ListKeys;
            if (!value->Original) value->Original = current->Original;
        }
        else
        {
            value->Id = { Next(), type };
            if (Listed(type))
            {
                // An explicit Lua ID can adopt an existing unlisted body.
                // Preserve its extension keys. A pending deletion represents
                // the previous lifetime, so a replacement starts clean.
                if (!value->Original && !RemovedSection(id) && static_cast<CINI&>(*ini_).SectionExists(id))
                    value->Original = ReadBody(id);
                auto& pool = pools_[Index(type)];
                while (pool.Entries.contains(std::to_string(pool.NextKey))) ++pool.NextKey;
                value->ListKeys = { FString(std::to_string(pool.NextKey++)) };
            }
        }
        const auto old = Before(current);
        Prepare(*value, nullptr);
        if (Same(value, old)) return false;
        if (value->Original && value->Original->Missing) value->Original.reset();
        Apply(type, id, value, false);
        return true;
    }

    void Store::Apply(Kind kind, const FString& id, Ptr next, bool raw, bool restore)
    {
        auto& pool = pools_[Index(kind)];
        auto current = Find(kind, id);
        auto old = Before(current);
        if (!next && !old) return;
        if (raw && next)
        {
            next->Id = old ? old->Id : Handle{Next(), kind};
            Prepare(*next, old.get());
            if (kind == Kind::Trigger && old)
            {
                auto& t = static_cast<Trigger&>(*next);
                const auto& prior = static_cast<const Trigger&>(*old);
                t.Tag = prior.Tag; t.TagName = prior.TagName; t.RepeatType = prior.RepeatType;
            }
            if (Same(old, next) && old->Original && *old->Original == *next->Original) return;
        }
        if (!raw && !restore && History && !undo_.Before.contains({kind, id}))
        {
            undo_.Document = document_;
            undo_.Before.emplace(Key{kind, id}, Copy(old));
        }

        const bool structural = !next || !old || old->Id != next->Id || old->ListKeys != next->ListKeys;
        bool display = structural || old->Name != next->Name || old->Color != next->Color;
        if (!display && kind == Kind::Trigger)
        {
            const auto& a = static_cast<const Trigger&>(*old);
            const auto& b = static_cast<const Trigger&>(*next);
            display = a.Disabled != b.Disabled || a.EasyEnabled != b.EasyEnabled ||
                a.MediumEnabled != b.MediumEnabled || a.HardEnabled != b.HardEnabled;
        }
        bool links = structural;
        const bool tag = kind == Kind::Tag;
        const FString previous = tag && old ? static_cast<const Tag&>(*old).TriggerID : FString{};
        const FString following = tag && next ? static_cast<const Tag&>(*next).TriggerID : FString{};
        if (structural && Listed(kind) && !raw)
        {
            if (old)
                for (const auto& key : old->ListKeys)
                {
                    if (auto it = pool.Entries.find(key); it != pool.Entries.end() && it->second == id)
                        pool.Entries.erase(it);
                    pool.NextKey = std::min(pool.NextKey, std::max(0, atoi(key)));
                }
            if (next) for (const auto& key : next->ListKeys) pool.Entries[key] = id;
        }
        if (old && (!next || next->Id != old->Id))
        {
            Reindex(old->Id, nullptr);
            live_.erase(old->Id.Serial);
            sessions_.erase(old->Id.Serial);
            pool.Objects.erase(id);
            if (kind == Kind::Trigger) triggers_.erase(id);
            current.reset();
            drafts_->Candidates.fill(0);
            maxima_.fill(0);
        }
        Invalidate(kind, id, old, next, raw);
        pool.Version = Next();
        if (structural)
        {
            pool.Reorder = true;
            if (next && !loading_)
            {
                // An explicit ID (paste, script or undo) can jump beyond a
                // previously cached high-water mark.
                for (size_t i = 0; i < maxima_.size(); ++i)
                    if (maxima_[i]) maxima_[i] = std::max(maxima_[i], IDNumber(id, static_cast<Kind>(i)));
            }
        }
        if (display) pool.ListVersion = pool.Version;
        if (next)
        {
            // A live trigger dialog already edited this instance. Preserve
            // references to rows held by the caller across a Save().
            if (!raw && !restore && current && old != current && Same(current, next))
                next = current;
            next->Revision = pool.Version;
            next->DisplayVersion = display ? pool.Version : old->DisplayVersion;
            next->DisplayName = display ? id + " (" + next->Name + ")" : old->DisplayName;
            if (current && current != next)
            {
                Visit(kind, [&]<class T>() { static_cast<T&>(*current) = std::move(static_cast<T&>(*next)); });
                next = current;
            }
            else if (!current)
            {
                pool.Objects[id] = next;
                live_[next->Id.Serial] = next;
                if (kind == Kind::Trigger) triggers_[id] = std::static_pointer_cast<Trigger>(next);
            }
            links |= Reindex(next->Id, next.get());
            UpdateSession(next);
        }
        if (structural) Relink(kind, id, next ? next->Id : Handle{});
        if (!loading_)
        {
            auto& change = changes_[{kind, id}];
            change.Id = next ? next->Id : old->Id;
            change.Structure |= structural;
            change.Display |= display;
            change.Links |= links;
            if (tag)
            {
                SyncTag(previous);
                if (previous != following) SyncTag(following);
            }
            if (kind == Kind::Trigger && next) SyncTag(id);
        }
    }

    bool Store::Remove(Kind kind, const FString& id)
    {
        auto object = Find(kind, id);
        if (!object) return false;
        Batch batch(*this);
        Apply(kind, id, {}, false);
        return true;
    }

    bool Store::Remove(Handle id)
    {
        auto p = Resolve(id);
        return p && Remove(id.Type, p->ID);
    }

    bool Store::Clone(Kind kind, const FString& source, const FString& id, const FString& name)
    {
        auto next = Copy(Find(kind, source));
        if (!next || id.empty() || Find(kind, id)) return false;
        next->ID = id;
        next->Id = {};
        next->Name = name;
        next->Annotation.clear();
        if (kind == Kind::Script)
            for (auto& line : static_cast<Script&>(*next).Lines) line.Serial = 0;
        if (kind == Kind::TaskForce)
            for (auto& line : static_cast<TaskForce&>(*next).Members) line.Serial = 0;
        if (kind == Kind::Trigger)
        {
            auto& t = static_cast<Trigger&>(*next);
            for (auto& e : t.Events) e.Serial = 0;
            for (auto& a : t.Actions) a.Serial = 0;
        }
        return Commit(kind, next);
    }

    void Store::SetColor(const FString& id, COLORREF color)
    {
        if (auto next = Copy(ByID(id)))
        {
            next->Color = color;
            Commit(next->Id.Type, next);
        }
    }

    void Store::SetAnnotation(const FString& id, const FString& text)
    {
        if (auto next = Copy(ByID(id)))
        {
            next->Annotation = text;
            Commit(next->Id.Type, next);
        }
    }

    Delta Store::Restore(const Delta& delta)
    {
        Delta inverse;
        if (!document_ || document_ != delta.Document) return inverse;
        Batch batch(*this);
        inverse.Document = document_;
        for (const auto& [key, saved] : delta.Before)
            inverse.Before.emplace(key, Copy(Find(key.first, key.second)));
        for (const auto& [key, saved] : delta.Before)
            if (!saved) Apply(key.first, key.second, {}, false, true);
        for (const auto& [key, saved] : delta.Before)
            if (saved) Apply(key.first, key.second, Copy(saved), false, true);
        return inverse;
    }

    bool Store::Reindex(Handle source, const Object* object)
    {
        std::vector<Target> targets;
        auto add = [&](Kind type, const FString& id, Field field) {
            if (!id.empty() && id != "<none>" && id != "None") targets.push_back({type, id, field});
        };
        if (object) switch (source.Type)
        {
        case Kind::Trigger:
            add(Kind::Trigger, static_cast<const Trigger&>(*object).AttachedTrigger, Field::Attached);
            break;
        case Kind::Tag:
            add(Kind::Trigger, static_cast<const Tag&>(*object).TriggerID, Field::TagTrigger);
            break;
        case Kind::Team:
        {
            auto& t = static_cast<const Team&>(*object);
            add(Kind::Script, t.Script, Field::TeamScript);
            add(Kind::TaskForce, t.TaskForce, Field::TeamTaskForce);
            add(Kind::Tag, t.Tag, Field::TeamTag);
            break;
        }
        case Kind::AITrigger:
        {
            auto& a = static_cast<const AITrigger&>(*object);
            add(Kind::Team, a.Team1, Field::Team1);
            add(Kind::Team, a.Team2, Field::Team2);
            break;
        }
        }
        if (object && describe_) describe_(*object, targets);
        for (auto& edge : targets)
            if (const auto target = Find(edge.Type, edge.ID)) edge.To = target->Id;
        if (auto it = outgoing_.find(source.Serial); it != outgoing_.end())
        {
            if (targets == it->second) return false;
            for (const auto& ref : it->second)
            {
                auto found = incoming_.find({ ref.Type, ref.ID });
                if (found == incoming_.end()) continue;
                std::erase_if(found->second, [&](const Link& link) { return link.From == source; });
                if (found->second.empty()) incoming_.erase(found);
            }
            outgoing_.erase(it);
        }
        else if (targets.empty()) return false;
        if (!targets.empty())
        {
            size_t index = 0;
            for (const auto& x : targets)
                incoming_[{x.Type, x.ID}].push_back({source, x.Where, x.Line, x.Param, index++});
            outgoing_[source.Serial] = std::move(targets);
        }
        return true;
    }

    void Store::SetDescriptors(Describe describe)
    {
        describe_ = std::move(describe);
        incoming_.clear();
        outgoing_.clear();
        for (const auto& [serial, item] : live_) Reindex(item->Id, item.get());
    }

    const std::vector<Link>& Store::References(Kind kind, const FString& id) const
    {
        static const std::vector<Link> empty;
        auto it = incoming_.find({kind, id});
        return it == incoming_.end() ? empty : it->second;
    }

    // Keep unresolved strings for round-tripping, but resolve known edges to
    // stable handles. A deletion clears only incoming handles. An imported or
    // restored ID reconnects exactly those rows, even for circular references.
    void Store::Relink(Kind kind, const FString& id, Handle to)
    {
        for (const auto& ref : References(kind, id))
        {
            auto& edge = outgoing_.at(ref.From.Serial)[ref.TargetIndex];
            if (edge.To == to) continue;
            edge.To = to;
            if (!loading_)
                if (auto from = Resolve(ref.From))
                {
                    auto& changed = changes_[{from->Id.Type, from->ID}];
                    changed.Id = from->Id;
                    changed.Links = true;
                }
        }
    }

    Ptr Store::Related(Handle source, Field where, int line, int param) const
    {
        for (const auto& edge : Targets(source))
            if (edge.Where == where && edge.Line == line && edge.Param == param) return Resolve(edge.To);
        return {};
    }

    std::span<const Target> Store::Targets(Handle h) const
    {
        auto it = outgoing_.find(h.Serial);
        if (it != outgoing_.end() && Resolve(h)) return it->second;
        return {};
    }

    void Store::SyncTag(const FString& id)
    {
        if (id.empty()) return;
        auto t = Get<Trigger>(id);
        if (!t) return;
        std::shared_ptr<Object> primary;
        for (const auto& link : References(Kind::Trigger, id))
        {
            if (link.Where != Field::TagTrigger) continue;
            if (auto tag = Resolve(link.From))
                if (!primary || tag->ID.size() < primary->ID.size() ||
                    (tag->ID.size() == primary->ID.size() && tag->ID < primary->ID)) primary = tag;
        }
        const FString key = primary ? primary->ID : FString("<none>");
        const FString name = primary ? primary->Name : FString{};
        const FString repeat = primary ? FString(std::to_string(static_cast<Tag&>(*primary).Repeat)) : FString("-1");
        if (t->Tag == key && t->TagName == name && t->RepeatType == repeat) return;
        const bool display = t->RepeatType != repeat;
        t->Tag = key;
        t->TagName = name;
        t->RepeatType = repeat;
        t->Revision = pools_[Index(Kind::Trigger)].Version = Next();
        if (display) t->DisplayVersion = pools_[Index(Kind::Trigger)].ListVersion = t->Revision;
        UpdateSession(t);
        if (!loading_)
        {
            auto& change = changes_[{Kind::Trigger, id}];
            change.Id = t->Id;
            change.Display |= display;
        }
    }

    FString Store::AvailableID(Kind kind, bool sequential)
    {
        const auto suffix = Suffixes[Index(kind)];
        int& candidate = drafts_->Candidates[Index(kind)];
        int& maximum = maxima_[Index(kind)];
        if (!candidate) candidate = FirstID;
        auto pending = [&](const char* section, const FString& key) -> const Pending* {
            auto rows = dirty_.find(section);
            if (rows != dirty_.end())
                if (auto it = rows->second.find(key); it != rows->second.end()) return &it->second;
            return nullptr;
        };
        auto occupied = [&](const char* section, const FString& key) {
            if (const auto* row = pending(section, key)) return !row->Erase;
            return static_cast<CINI&>(*ini_).KeyExists(section, key);
        };
        if (sequential && !maximum)
        {
            maximum = FirstID - 1;
            for (const auto& [seq, p] : live_) maximum = std::max(maximum, IDNumber(p->ID, kind));
            for (const auto& name : {"Events", "Actions"})
                if (auto* sec = static_cast<CINI*>(ini_)->GetSection(name))
                    for (const auto& [k, v] : sec->GetEntities())
                    {
                        // A deleted object's rows may still be in the native
                        // dictionary until the next INI access or save.
                        if (const auto* row = pending(name, k); row && row->Erase) continue;
                        maximum = std::max(maximum, IDNumber(k.GetString(), kind));
                    }
        }
        int n = sequential ? maximum + 1 : candidate;
        if (sequential)
            for (const auto& [id, count] : drafts_->Held)
                n = std::max(n, IDNumber(id, kind) + 1);
        for (;;)
        {
            FString id;
            id.Format("%08d%s", n, suffix);
            auto& doc = static_cast<CINI&>(*ini_);
            if (!ByID(id) && (RemovedSection(id) || !doc.SectionExists(id)) &&
                !drafts_->Held.contains(id) &&
                !occupied("Events", id) && !occupied("Actions", id))
            {
                if (!sequential) candidate = n;
                return id;
            }
            if (n == INT_MAX) n = FirstID;
            else ++n;
        }
    }
}

void Trigger::Save()
{
    auto& store = Logic::Current();
    if (Id && !store.Resolve(Id)) return;
    Logic::Batch batch(store);
    const auto tag = Tag;
    const auto name = TagName;
    const int repeat = atoi(RepeatType);
    store.Put(*this);
    if (auto related = store.Get<Logic::Tag>(tag); related && related->TriggerID == ID &&
        (related->Name != name || related->Repeat != repeat))
        store.Modify<Logic::Tag>(tag, [&](auto& t) { t.Name = name; t.Repeat = repeat; });
}

void AITrigger::Save()
{
    Logic::Current().Put(*this);
}
