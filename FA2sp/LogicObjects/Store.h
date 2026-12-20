#pragma once

#include "GameTypes.h"
#include <functional>
#include <span>

class CINI;
class CINIExt;
class INISection;

namespace Logic
{
    struct Source
    {
        // Listed objects use field names. Other objects use the owning
        // section name (for instance Events and Actions) as the field name.
        FMap<FString> Fields;
        bool Missing = false;
        bool operator==(const Source&) const = default;
    };

    using Ptr = std::shared_ptr<Object>;
    using Table = FHashMap<Ptr>;
    using TriggerTable = FHashMap<std::shared_ptr<Trigger>>;
    using Key = std::pair<Kind, FString>;
    struct Delta
    {
        uint64_t Document = 0;
        std::map<Key, Ptr> Before;
    };
    struct Change
    {
        Handle Id;
        bool Structure = false, Display = false, Links = false;
    };
    using Changes = std::map<Key, Change>;

    // Locations are also indexed for unresolved IDs, so the creation of a
    // missing target does not require scanning every source again.
    enum class Field { Attached, TagTrigger, TeamScript, TeamTaskForce, TeamTag,
        Team1, Team2, Event, Action, ScriptLine, Waypoint, TransportWaypoint };
    struct Link
    {
        Handle From;
        Field Where;
        int Line = -1, Param = -1;
        size_t TargetIndex = 0;
    };
    struct Target
    {
        Kind Type;
        FString ID;
        Field Where;
        int Line = -1, Param = -1;
        Handle To;
        bool operator==(const Target&) const = default;
    };
    using Describe = std::function<void(const Object&, std::vector<Target>&)>;

    class Store
    {
    public:
        void Reset();
        void Load(CINIExt& document);
        bool Loaded() const { return ini_ != nullptr; }
        uint64_t Document() const { return document_; }
        const Table& All(Kind k) const { return pools_[Index(k)].Objects; }
        const TriggerTable& Triggers() const { return triggers_; }
        const std::vector<Ptr>& Sorted(Kind k) const;
        const std::vector<Ptr>& ListedRows(Kind k) const;
        uint64_t Version(Kind k) const { return pools_[Index(k)].Version; }
        uint64_t ListVersion(Kind k) const { return pools_[Index(k)].ListVersion; }
        uint64_t SectionVersion(const char* name) const;
        Ptr Find(Kind k, const FString& id) const;
        Ptr Resolve(Handle h) const;
        template<class T> std::shared_ptr<T> Get(const FString& id) const
        {
            return std::static_pointer_cast<T>(Find(T::Type, id));
        }
        // The trigger dialogs mutate the same live instance before calling
        // Save. Keep one before-image only while an editor is attached.
        template<class T> std::shared_ptr<T> Edit(const FString& id)
        {
            return std::static_pointer_cast<T>(Open(Find(T::Type, id)));
        }

        template<class T> bool Put(const T& value)
        {
            return Commit(T::Type, std::make_shared<T>(value));
        }
        template<class T, class Fn> bool Modify(const FString& id, Fn fn)
        {
            auto current = Get<T>(id);
            if (!current) return false;
            T next = *current;
            fn(next);
            return Put(next);
        }
        bool Remove(Kind kind, const FString& id);
        bool Remove(Handle id);
        bool Clone(Kind kind, const FString& source, const FString& id, const FString& name);
        void SetColor(const FString& id, COLORREF color);
        void SetAnnotation(const FString& id, const FString& text);
        Ptr ByID(const FString& id) const;
        Ptr ByName(Kind kind, const FString& name) const;
        // Lua drafts may be copied by the VM. Reserve until their last copy
        // is released, independently from the lifetime of a loaded map.
        using Reservation = std::shared_ptr<const std::string>;
        Reservation ReserveID(const std::string& id);
        FString AvailableID(Kind kind, bool sequential);
        std::vector<FString> Names() const;
        bool RemovedSection(const char* section) const;
        uint64_t SectionListVersion() const { return sectionListVersion_; }
        bool Manages(const char* section) const;
        bool Dirty() const { return !dirty_.empty(); }
        bool Dirty(const char* section) const { return dirty_.contains(section); }
        void Flush(const char* section);
        bool Flush(INISection* section);
        void FlushAll();
        void Import(const char* section, const char* key);
        void ImportAll();
        void BeginImport();
        void EndImport();
        void Reload();
        void Begin();
        void End();
        void Publish();
        Delta Restore(const Delta& delta);

        const std::vector<Link>& References(Kind kind, const FString& id) const;
        std::span<const Target> Targets(Handle h) const;
        Ptr Related(Handle source, Field where, int line = -1, int param = -1) const;
        void SetDescriptors(Describe describe);
        bool Writing() const { return writing_; }

        // Hooks are installed by the host. A scratch store has no UI or undo
        // side effects and uses the same codec and reconciliation paths.
        void (*Notify)(const Changes&) = nullptr;
        void (*History)(Delta&&) = nullptr;
    private:
        struct Pool
        {
            Table Objects;
            mutable std::vector<Ptr> Sorted, Listed;
            mutable bool Reorder = true;
            mutable uint64_t NamesVersion = 0;
            mutable FHashMap<Handle> ByName;
            uint64_t Version = 0, ListVersion = 0;
            FMap<FString> Entries;
            int NextKey = 0;
        };
        struct Session { Ptr Instance, Before; };
        struct Pending
        {
            Kind Type = Kind::Count;
            FString ID;
            bool Erase = false, Body = false;
        };
        Ptr Open(Ptr item);
        Ptr Before(const Ptr& item) const;
        void UpdateSession(const Ptr& item);
        bool Commit(Kind kind, Ptr next);
        void Apply(Kind kind, const FString& id, Ptr next, bool raw, bool restore = false);
        static bool CanBeBody(const FString& id);
        std::shared_ptr<Source> ReadBody(const FString& id) const;
        void Read(Kind kind, const FString& id, std::vector<FString> keys = {});
        void ReadList(Kind kind, bool refreshAll = false);
        static uint64_t NextRevision();
        void Reconcile(const FString& name, const FString& key);
        void Invalidate(Kind kind, const FString& id, const Ptr& old, const Ptr& next, bool raw);
        bool Reindex(Handle source, const Object* object);
        void Relink(Kind kind, const FString& id, Handle to);
        void SyncTag(const FString& id);
        void Queue(const FString& section, const FString& key, Pending row);
        void SyncImports();
        CINIExt* ini_ = nullptr;
        uint64_t document_ = 0, sectionListVersion_ = 0;
        std::array<Pool, KindCount> pools_;
        TriggerTable triggers_;
        std::unordered_map<uint64_t, Ptr> live_;
        std::unordered_map<uint64_t, std::weak_ptr<Session>> sessions_;
        std::map<Key, std::vector<Link>> incoming_;
        std::unordered_map<uint64_t, std::vector<Target>> outgoing_;
        Describe describe_ = nullptr;
        FHashMap<FMap<Pending>> dirty_;
        FHashMap<uint64_t> versions_;
        struct Drafts
        {
            std::unordered_map<std::string, size_t> Held;
            std::array<int, KindCount + 1> Candidates{};
        };
        std::shared_ptr<Drafts> drafts_ = std::make_shared<Drafts>();
        std::array<int, KindCount + 1> maxima_{};
        int depth_ = 0, importDepth_ = 0;
        bool writing_ = false, loading_ = false, replaceAll_ = false;
        FMap<FSet> imports_;
        Delta undo_;
        Changes changes_;
    };

    Store& Active();
    Store& Current();
    struct Batch
    {
        explicit Batch(Store& store = Current()) : Data(store) { Data.Begin(); }
        Batch(const Batch&) = delete;
        ~Batch() { Data.End(); }
        Store& Data;
    };

    template<class T> std::shared_ptr<T> Get(const FString& id) { return Current().Get<T>(id); }
    template<class T, class Fn> bool Modify(const FString& id, Fn fn) { return Current().Modify<T>(id, fn); }

    Ptr Decode(Kind k, const FString& id, std::shared_ptr<const Source> input);
    Source Encode(const Object& object);
    FString EncodeEvents(const Trigger& trigger);
    FString EncodeActions(const Trigger& trigger);
    int ReadComparator(const FString& text, int index);
    FString WriteComparator(int value);
    void ResetDocument();
    void BeforeAccess(CINI* ini, const char* name);
    bool BeforeAccess(CINI* ini, INISection* section);
    void AfterAccess(CINI* ini, const char* name, const char* key);
}
