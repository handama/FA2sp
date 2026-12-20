#pragma once

#include "../Helpers/FString.h"
#include <array>
#include <cstdint>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace MapObjects
{
    enum class Kind : unsigned char { Building, Unit, Aircraft, Infantry, Terrain, Waypoint, CellTag, Count };
    inline constexpr size_t KindCount = static_cast<size_t>(Kind::Count);
    inline constexpr const char* Sections[] = {
        "Structures", "Units", "Aircraft", "Infantry", "Terrain", "Waypoints", "CellTags"
    };
    inline constexpr int HistoryFlags[] = { 1, 2, 4, 8, 16, 256, 512 };
    constexpr size_t Index(Kind k) { return static_cast<size_t>(k); }
    constexpr const char* Section(Kind k) { return Sections[Index(k)]; }
    Kind SectionKind(std::string_view section);
    constexpr bool IsTechno(Kind k) { return k <= Kind::Infantry; }
    constexpr int InfantrySlot(int subCell)
    {
        return subCell == 0 || subCell == 1 || subCell == 4 ? 0 :
            subCell == 2 || subCell == 3 ? subCell - 1 : -1;
    }

    // A slot fits in CellData. A durable reference also needs the generation.
    // Restoring an undo record restores its identity, never the allocation counter.
    struct Handle
    {
        int Slot = -1;
        uint64_t Generation = 0;
        explicit operator bool() const { return Slot >= 0; }
        bool operator==(const Handle&) const = default;
    };

    struct Data
    {
        FString House, TypeID, Status, Tag;
        int X = 0, Y = 0, Health = 256, Facing = 0, VeterancyPercentage = 0;
        int Group = -1, SubCell = 0, FollowsIndex = -1;
        bool IsAboveGround = false, AutoNORecruitType = false, AutoYESRecruitType = false;
        bool AISellable = false, AIRebuildable = false, PoweredOn = true;
        bool AIRepairable = false, Nominal = false;
        int Upgrades = 0, SpotLight = 0;
        FString Upgrade1, Upgrade2, Upgrade3;

        bool operator==(const Data&) const = default;
        int PackedCell() const
        {
            const int64_t value = int64_t(X) * 1000 + Y;
            return value >= 0 && value <= INT_MAX ? static_cast<int>(value) : -1;
        }
    };

    // Editor-only appearance. Never encoded in a map or copied into clipboard rows.
    uint32_t NewBuildingSeed();

    struct Object : Data
    {
        uint32_t BuildingSeed = 0;
        Handle Id;
        Handle Follows;
        uint64_t Revision = 0;
        // The topmost occupant is the last one placed or moved here. This
        // ordering must survive a property edit, a field rebuild and undo.
        uint64_t Placement = 0;
        FString Key;
        int KeyNumber = -1; // e.g. the public waypoint number, independent of slot and ordinal
        // Keep a single copy of the input row for lossless round trips. No view
        // into the INI tree survives a mutation, a reload or an undo.
        std::optional<FString> Original;
    };

    Data Parse(Kind kind, std::string_view key, std::string_view value);
    FString Encode(Kind kind, const Object& object, int followsIndex);
    FString CellKey(int x, int y);

    struct KeyLess
    {
        bool operator()(const std::string& a, const std::string& b) const
        {
            // Same ordering as INISectionEntriesComparator in FA2pp.
            return a.size() != b.size() ? a.size() < b.size() : a < b;
        }
    };

    using Rows = std::vector<std::pair<std::string_view, std::string_view>>;
    using ChangeListener = void (*)(Kind, int, const Object*, const Object*);
    struct Delta
    {
        std::map<int, std::optional<Object>> Before;
        uint64_t Document = 0;
    };
    using Checkpoint = std::shared_ptr<Delta>;

    class Pool
    {
    public:
        explicit Pool(Kind kind) : kind_(kind) {}
        Pool(const Pool&) = delete;
        Pool& operator=(const Pool&) = delete;
        void Reset();
        void Listen(ChangeListener listener) { listener_ = listener; }
        Kind Type() const { return kind_; }
        bool Loaded() const { return loaded_; }
        bool Dirty() const { return !pending_.empty(); }
        int Size() const { return size_; }
        int Capacity() const { return static_cast<int>(slots_.size()); }
        uint64_t Version() const { return version_; }
        const Object* At(int slot) const
        {
            return static_cast<size_t>(slot) < slots_.size() ? slots_[slot].Value.get() : nullptr;
        }
        const Object* Resolve(Handle id) const
        {
            const auto* obj = At(id.Slot);
            return obj && obj->Id == id ? obj : nullptr;
        }
        const Object* Find(const std::string& key) const;
        const std::vector<int>& AtCell(int x, int y) const;
        // A host cell already supplies one of the slots. A null pointer means
        // the slot is empty or alone. Do not retain the view across an edit.
        const std::vector<int>* StackAt(int slot) const
        {
            return static_cast<size_t>(slot) < slots_.size() ? slots_[slot].Stack : nullptr;
        }
        const std::vector<int>& Ordered() const;
        const std::vector<Handle>& Tagged(const FString& tag) const;
        int SlotAt(int ordinal) const;
        int Ordinal(int slot) const;
        bool HasFollowers() const { return !followers_.empty(); }
        int FollowIndex(const Object& object) const;
        FString Value(int slot) const;
        FString AvailableKey(int first = 0) const;

        // Reconcile by Key. A reordered section does not replace unchanged objects.
        void Import(const Rows& rows);
        void ImportRow(std::string_view key, const char* value);
        // FA2's tool scripts edit a row with Get, Delete, SetParam, Add.
        // Delete is immediately observable. Only a matching property edit
        // in the same script may resume the original instance.
        class ScriptEdit
        {
        public:
            FString Read(const Pool& pool, int slot);
            bool Remove(Pool& pool, int ordinal);
            bool TryApply(Pool& pool, const FString& row);
        private:
            const Pool* owner_ = nullptr;
            Handle read_;
            uint64_t readVersion_ = 0, removedVersion_ = 0;
            int ordinal_ = -1;
            bool hadOrder_ = false;
            std::unique_ptr<Object> removed_;
        };

        Data Editable(const Object& obj) const;
        Handle Add(const Data& data, FString key = {}, int suggestedSlot = -1,
            std::optional<FString> original = {}, uint32_t buildingSeed = 0);
        bool Edit(Handle id, const Data& data);
        bool Remove(Handle id);
        bool Remove(int slot);
        void Translate(int dx, int dy, const std::function<bool(int, int)>& inBounds);
        Checkpoint Record();
        void Restore(const Checkpoint& checkpoint);

        // Show outstanding writes to the document adapter. An absent value is a deletion.
        template<class Writer>
        void Flush(Writer write)
        {
            if (!Dirty()) return;
            if (kind_ == Kind::Unit && orderChanged_)
            {
                // Invalidated ordinals matter only for vehicles with references.
                for (int slot : followers_)
                {
                    auto& object = *slots_[slot].Value;
                    const int index = FollowIndex(object);
                    if (object.FollowsIndex != index)
                    {
                        object.FollowsIndex = index;
                        pending_.insert(object.Key);
                    }
                }
            }
            for (const auto& key : pending_)
            {
                const Object* obj = Find(key);
                if (obj)
                {
                    auto& row = slots_[obj->Id.Slot].Value->Original;
                    row = Encode(kind_, *obj, FollowIndex(*obj));
                    write(key, row);
                }
                else
                    write(key, std::optional<FString>());
            }
            pending_.clear();
            orderChanged_ = false;
        }

    private:
        Kind kind_;
        ChangeListener listener_ = nullptr;
        uint64_t version_ = 0, generation_ = 0, document_ = 1;
        mutable bool tagsDirty_ = true;
        mutable FHashMap<std::vector<Handle>> tagged_;
        int size_ = 0;
        bool loaded_ = false, orderChanged_ = false;
        struct Slot
        {
            std::unique_ptr<Object> Value;
            // Points to the vector in positions_ only for shared positions.
            // Rehash preserves its address. Undo stores no pointers.
            const std::vector<int>* Stack = nullptr;
        };
        std::vector<Slot> slots_;
        std::set<int> free_;
        std::map<std::string, std::vector<int>, KeyLess> keys_;
        std::unordered_map<uint64_t, std::vector<int>> positions_;
        std::set<int> followers_;
        std::set<std::string, KeyLess> pending_;
        mutable int firstFree_ = 0;
        mutable bool orderValid_ = false;
        mutable std::vector<int> order_, ranks_;
        std::weak_ptr<Delta> history_;

        int Allocate(int suggested = -1);
        void Remember(int slot);
        void Detach(const Object& obj);
        void Attach(const Object& obj);
        void EnterCell(const Object& obj);
        void LeaveCell(const Object& obj);
        void InsertOccupant(std::vector<int>& occupants, const Object& obj);
        void Replace(int slot, std::unique_ptr<Object> object, bool fromIni);
        void Link(Object& obj, int index);
        bool LoadRow(std::string_view key, std::string_view value);
        void LinkImportedUnits();
    };

    class Store
    {
    public:
        Pool& operator[](Kind k) { return pools_[Index(k)]; }
        void Reset() { for (auto& pool : pools_) pool.Reset(); }
        void Listen(ChangeListener listener) { for (auto& pool : pools_) pool.Listen(listener); }
        auto begin() { return pools_.begin(); }
        auto end() { return pools_.end(); }
    private:
        std::array<Pool, KindCount> pools_ = {
            Pool(Kind::Building), Pool(Kind::Unit), Pool(Kind::Aircraft), Pool(Kind::Infantry),
            Pool(Kind::Terrain), Pool(Kind::Waypoint), Pool(Kind::CellTag)
        };
    };

    Store& Current();
    inline Pool& Objects(Kind kind) { return Current()[kind]; }
}
