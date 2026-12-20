#include <afxwin.h>
#include "ObjectStore.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <random>
#include <type_traits>

namespace MapObjects
{
    uint32_t NewBuildingSeed()
    {
        static thread_local uint32_t next = std::random_device{}();
        if (!++next) ++next; // zero requests a fresh seed
        return next;
    }

    namespace
    {
        // Map rows use Y,X. Packed cell keys use X * 1000 + Y.
        template<class T, class Visitor>
        void Fields(Kind kind, T& data, Visitor visit)
        {
            visit(data.House);
            visit(data.TypeID);
            visit(data.Health);
            visit(data.Y);
            visit(data.X);
            if (kind == Kind::Building)
            {
                visit(data.Facing);
                visit(data.Tag);
                visit(data.AISellable);
                visit(data.AIRebuildable);
                visit(data.PoweredOn);
                visit(data.Upgrades);
                visit(data.SpotLight);
                visit(data.Upgrade1);
                visit(data.Upgrade2);
                visit(data.Upgrade3);
                visit(data.AIRepairable);
                visit(data.Nominal);
                return;
            }
            if (kind == Kind::Infantry)
            {
                visit(data.SubCell);
                visit(data.Status);
                visit(data.Facing);
            }
            else
            {
                visit(data.Facing);
                visit(data.Status);
            }
            visit(data.Tag);
            visit(data.VeterancyPercentage);
            visit(data.Group);
            if (kind != Kind::Aircraft) visit(data.IsAboveGround);
            if (kind == Kind::Unit) visit(data.FollowsIndex);
            visit(data.AutoNORecruitType);
            visit(data.AutoYESRecruitType);
        }

        int Number(std::string_view token)
        {
            const auto start = token.find_first_not_of(" \r\n\t");
            if (start == std::string_view::npos) return 0;
            token.remove_prefix(start);
            if (token.front() == '+') token.remove_prefix(1);
            int value = 0;
            std::from_chars(token.data(), token.data() + token.size(), value);
            return value;
        }

        std::string_view Take(std::string_view& row)
        {
            const size_t comma = row.find(',');
            auto field = row.substr(0, comma);
            if (comma != std::string_view::npos) row.remove_prefix(comma + 1);
            else row = {};
            return field;
        }

        uint64_t Position(int x, int y)
        {
            return static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32 | static_cast<uint32_t>(y);
        }

        template<class Map, class Key>
        typename Map::mapped_type* EraseIndex(Map& map, const Key& key, int slot)
        {
            auto it = map.find(key);
            if (it == map.end()) return nullptr;
            if (!it->second.empty() && it->second.back() == slot) it->second.pop_back();
            else std::erase(it->second, slot);
            if (!it->second.empty()) return &it->second;
            map.erase(it);
            return nullptr;
        }
    }

    Store& Current()
    {
        static Store store;
        return store;
    }

    Kind SectionKind(std::string_view section)
    {
        for (size_t i = 0; i < KindCount; ++i)
            if (section == Sections[i]) return static_cast<Kind>(i);
        return Kind::Count;
    }

    FString CellKey(int x, int y)
    {
        FString key;
        key.Format("%d%03d", x, y);
        return key;
    }

    Data Parse(Kind kind, std::string_view key, std::string_view value)
    {
        Data result;
        if (!IsTechno(kind))
        {
            const int packed = Number(kind == Kind::Waypoint ? value : key);
            result.X = packed / 1000;
            result.Y = packed % 1000;
            if (kind == Kind::CellTag) result.Tag = value;
            if (kind == Kind::Terrain) result.TypeID = value;
            return result;
        }
        Fields(kind, result, [&](auto& field) {
            if (!value.data()) return;
            const auto token = Take(value);
            using T = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<T, FString>) field.assign(token);
            else if constexpr (std::is_same_v<T, bool>) field = Number(token) != 0;
            else field = Number(token);
        });
        return result;
    }

    FString Encode(Kind kind, const Object& obj, int followsIndex)
    {
        if (kind == Kind::CellTag) return obj.Tag;
        if (kind == Kind::Terrain) return obj.TypeID;
        if (kind == Kind::Waypoint)
        {
            if (obj.Original && Number(*obj.Original) == obj.PackedCell()) return *obj.Original;
            return CellKey(obj.X, obj.Y);
        }
        // Retain uncommon spelling (e.g. 001, +2), absent trailing fields and
        // arbitrary mod extensions. Only edited fields need a canonical spelling.
        FString result;
        result.reserve(obj.Original ? obj.Original->size() : 80);
        std::string_view raw = obj.Original ? std::string_view(*obj.Original) : std::string_view{};
        size_t count = 0, keep = 0;
        const Data defaults;
        std::array<int, 17> missing{};
        if (obj.Original)
        {
            size_t i = 0;
            Fields(kind, defaults, [&](const auto& field) {
                if constexpr (std::is_integral_v<std::decay_t<decltype(field)>>) missing[i] = field;
                ++i;
            });
        }
        Fields(kind, obj, [&](const auto& field) {
            if (count) result.push_back(',');
            const bool present = raw.data() != nullptr;
            const auto token = Take(raw);
            bool changed;
            using T = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<T, FString>)
            {
                changed = std::string_view(field) != token;
                result.append(field);
            }
            else
            {
                int number = field;
                if (kind == Kind::Unit && count == 11) number = followsIndex;
                const int old = present ? Number(token) : missing[count];
                changed = (std::is_same_v<T, bool> ? int(old != 0) : old) != number;
                if (present && !changed) result.append(token);
                else result.append(std::to_string(number));
            }
            if (!obj.Original || present || changed) keep = result.size();
            ++count;
        });
        result.resize(keep);
        if (raw.data())
        {
            result.push_back(',');
            result.append(raw);
        }
        return result;
    }

    void Pool::Reset()
    {
        ++document_;
        ++version_;
        tagsDirty_ = true;
        tagged_.clear();
        loaded_ = false;
        size_ = firstFree_ = 0;
        slots_.clear();
        free_.clear();
        keys_.clear();
        positions_.clear();
        followers_.clear();
        pending_.clear();
        order_.clear();
        ranks_.clear();
        history_.reset();
        orderChanged_ = orderValid_ = false;
    }

    const Object* Pool::Find(const std::string& key) const
    {
        auto it = keys_.find(key);
        return it == keys_.end() ? nullptr : At(it->second.back());
    }

    const std::vector<int>& Pool::AtCell(int x, int y) const
    {
        static const std::vector<int> empty;
        auto it = positions_.find(Position(x, y));
        return it == positions_.end() ? empty : it->second;
    }

    const std::vector<Handle>& Pool::Tagged(const FString& tag) const
    {
        // Built only for the tag browser and reference search. Strokes and
        // pointer previews need no extra allocation or per-object scan.
        if (tagsDirty_)
        {
            tagged_.clear();
            for (int slot : Ordered())
            {
                const auto& obj = *At(slot);
                if (!obj.Tag.empty() && obj.Tag != "<none>" && obj.Tag != "None")
                    tagged_[obj.Tag].push_back(obj.Id);
            }
            tagsDirty_ = false;
        }
        static const std::vector<Handle> empty;
        const auto found = tagged_.find(tag);
        return found != tagged_.end() ? found->second : empty;
    }

    const std::vector<int>& Pool::Ordered() const
    {
        if (!orderValid_)
        {
            order_.clear();
            order_.reserve(size_);
            ranks_.assign(slots_.size(), -1);
            for (const auto& [key, indices] : keys_)
                for (int slot : indices)
                {
                    ranks_[slot] = static_cast<int>(order_.size());
                    order_.push_back(slot);
                }
            orderValid_ = true;
        }
        return order_;
    }

    int Pool::SlotAt(int ordinal) const
    {
        if (ordinal < 0 || ordinal >= size_) return -1;
        if (!orderValid_)
        {
            // Repeatedly deleting the first or last object never needs the
            // complete table of public indices.
            if (!ordinal) return keys_.begin()->second.front();
            if (ordinal == size_ - 1) return keys_.rbegin()->second.back();
        }
        return Ordered()[ordinal];
    }

    int Pool::Ordinal(int slot) const
    {
        if (!At(slot)) return -1;
        Ordered();
        return ranks_[slot];
    }

    int Pool::FollowIndex(const Object& obj) const
    {
        if (!obj.Follows) return obj.FollowsIndex;
        return Resolve(obj.Follows) ? Ordinal(obj.Follows.Slot) : -1;
    }

    FString Pool::Value(int slot) const
    {
        const auto* obj = At(slot);
        return obj ? Encode(kind_, *obj, FollowIndex(*obj)) : FString{};
    }

    FString Pool::AvailableKey(int first) const
    {
        int index = std::max(first, firstFree_);
        while (keys_.contains(std::to_string(index))) ++index;
        if (first <= firstFree_) firstFree_ = index;
        return std::to_string(index);
    }

    int Pool::Allocate(int suggested)
    {
        if (!free_.empty())
        {
            auto it = free_.find(suggested);
            if (it == free_.end()) it = free_.begin();
            const int slot = *it;
            free_.erase(it);
            return slot;
        }
        slots_.emplace_back();
        return Capacity() - 1;
    }

    void Pool::Remember(int slot)
    {
        if (auto history = history_.lock())
        {
            auto [it, fresh] = history->Before.try_emplace(slot);
            if (fresh && At(slot)) it->second = *At(slot);
        }
    }

    void Pool::Detach(const Object& obj)
    {
        const int slot = obj.Id.Slot;
        EraseIndex(keys_, obj.Key, slot);
        LeaveCell(obj);
        followers_.erase(slot);
        const int number = obj.KeyNumber;
        if (number >= 0 && number < firstFree_) firstFree_ = number;
        --size_;
    }

    void Pool::InsertOccupant(std::vector<int>& occupants, const Object& obj)
    {
        auto it = occupants.end();
        while (it != occupants.begin() && At(it[-1])->Placement > obj.Placement) --it;
        occupants.insert(it, obj.Id.Slot);
    }

    void Pool::EnterCell(const Object& obj)
    {
        auto& occupants = positions_[Position(obj.X, obj.Y)];
        InsertOccupant(occupants, obj);
        if (occupants.size() == 2)
        {
            // A second occupant can enter above or below the original one.
            for (int slot : occupants) slots_[slot].Stack = &occupants;
        }
        else if (occupants.size() > 2)
            slots_[obj.Id.Slot].Stack = &occupants;
    }

    void Pool::LeaveCell(const Object& obj)
    {
        slots_[obj.Id.Slot].Stack = nullptr;
        const auto* remaining = EraseIndex(positions_, Position(obj.X, obj.Y), obj.Id.Slot);
        if (remaining && remaining->size() == 1)
            slots_[remaining->front()].Stack = nullptr;
    }

    void Pool::Attach(const Object& obj)
    {
        InsertOccupant(keys_[obj.Key], obj);
        EnterCell(obj);
        if (kind_ == Kind::Unit && (obj.Follows || obj.FollowsIndex >= 0)) followers_.insert(obj.Id.Slot);
        ++size_;
    }

    void Pool::Replace(int slot, std::unique_ptr<Object> object, bool fromIni)
    {
        Remember(slot);
        auto& current = slots_[slot].Value;
        if (object)
        {
            if (!object->Placement) object->Placement = version_ + 1;
            object->KeyNumber = current && current->Key == object->Key ? current->KeyNumber : Number(object->Key);
        }
        if (current && object && current->Id == object->Id && current->Key == object->Key)
        {
            if (current->X != object->X || current->Y != object->Y || current->Placement != object->Placement)
            {
                LeaveCell(*current);
                EnterCell(*object);
            }
            if (kind_ == Kind::Unit)
            {
                if (object->Follows || object->FollowsIndex >= 0) followers_.insert(slot);
                else followers_.erase(slot);
            }
        }
        else
        {
            if (current)
            {
                if (!fromIni) pending_.insert(current->Key);
                Detach(*current);
            }
            orderValid_ = false;
            orderChanged_ = true;
            if (object)
            {
                free_.erase(slot);
                Attach(*object);
            }
            else free_.insert(slot);
        }
        ++version_;
        if (object)
        {
            object->Revision = version_;
            if (!fromIni) pending_.insert(object->Key);
        }
        if (!current || !object || current->Id != object->Id || current->Tag != object->Tag || current->Key != object->Key)
            tagsDirty_ = true;
        // Keep the allocation stable across edits (including a packed-key
        // move). The other allocation holds the before-image for the listener.
        if (current && object && current->Id == object->Id)
            std::swap(*current, *object);
        else
            current.swap(object);
        if (listener_) listener_(kind_, slot, object.get(), current.get());
    }

    void Pool::Link(Object& obj, int index)
    {
        obj.Follows = {};
        if (kind_ != Kind::Unit || index < 0) return;
        if (const auto* target = At(SlotAt(index))) obj.Follows = target->Id;
    }

    bool Pool::LoadRow(std::string_view key, std::string_view value)
    {
        const auto* existing = Find(std::string(key));
        if (existing && existing->Original && std::string_view(*existing->Original) == value &&
            !pending_.contains(existing->Key)) return false;
        const int slot = existing ? existing->Id.Slot : Allocate();
        auto object = std::make_unique<Object>();
        static_cast<Data&>(*object) = Parse(kind_, key, value);
        object->Key.assign(key);
        object->Original.emplace(value);
        if (kind_ == Kind::Building)
            object->BuildingSeed = existing ? existing->BuildingSeed : NewBuildingSeed();
        object->Id = existing ? existing->Id : Handle{slot, ++generation_};
        if (existing && existing->X == object->X && existing->Y == object->Y &&
            InfantrySlot(existing->SubCell) == InfantrySlot(object->SubCell))
            object->Placement = existing->Placement;
        Replace(slot, std::move(object), true);
        return true;
    }

    void Pool::LinkImportedUnits()
    {
        if (kind_ != Kind::Unit) return;
        // Imports can also supply forward references. Only rows with a
        // reference need resolving once the final numeric order is known.
        for (int slot : followers_)
        {
            auto& obj = *slots_[slot].Value;
            const auto* target = At(SlotAt(obj.FollowsIndex));
            const auto id = target ? target->Id : Handle{};
            if (obj.Follows == id) continue;
            Remember(slot);
            obj.Follows = id;
        }
    }

    void Pool::Import(const Rows& rows)
    {
        loaded_ = true;
        const auto before = Version();
        // Free absent keys before allocating their replacements. This also keeps
        // a section replacement close to the host's signed 16-bit slot limit.
        if (Size())
        {
            std::vector<bool> keep(slots_.size());
            for (const auto& [key, value] : rows)
            {
                // The file can only name the top terrain object. A rebuild
                // must not discard its other in-memory occupants.
                const auto it = keys_.find(std::string(key));
                if (it != keys_.end())
                    for (int slot : it->second) keep[slot] = true;
            }
            for (int i = 0; i < Capacity(); ++i)
                if (!keep[i] && At(i)) Replace(i, nullptr, true);
        }
        for (const auto& [key, value] : rows) LoadRow(key, value);
        if (before != Version()) LinkImportedUnits();
        pending_.clear();
        orderChanged_ = false;
    }

    // A single explicit INI edit is already materialized. Its numeric references
    // have the same meaning as if the resulting INI had just been loaded.
    void Pool::ImportRow(std::string_view key, const char* value)
    {
        loaded_ = true;
        const auto* previous = Find(std::string(key));
        const bool inserted = !previous;
        if (!value)
        {
            if (!previous) return;
            // A raw key deletion removes the whole cell. An object deletion
            // via Remove() only pops that particular terrain object.
            const std::string removedKey(key);
            do
            {
                Replace(previous->Id.Slot, nullptr, true);
                previous = Find(removedKey);
            } while (previous);
        }
        else if (!LoadRow(key, value)) return;
        if (kind_ == Kind::Unit)
        {
            if (inserted || !value) LinkImportedUnits();
            else
            {
                const int slot = Find(std::string(key))->Id.Slot;
                auto& obj = *slots_[slot].Value;
                Link(obj, obj.FollowsIndex);
            }
        }
        orderChanged_ = false;
    }

    FString Pool::ScriptEdit::Read(const Pool& pool, int slot)
    {
        const auto* obj = pool.At(slot);
        if (owner_ != &pool) removed_.reset();
        owner_ = &pool;
        read_ = obj ? obj->Id : Handle{};
        readVersion_ = pool.Version();
        return pool.Value(slot);
    }

    bool Pool::ScriptEdit::Remove(Pool& pool, int ordinal)
    {
        removed_.reset();
        const int slot = pool.SlotAt(ordinal);
        const auto* current = pool.At(slot);
        if (current && IsTechno(pool.Type()) && owner_ == &pool &&
            readVersion_ == pool.Version() && read_ == current->Id)
        {
            ordinal_ = ordinal;
            hadOrder_ = pool.orderValid_;
            removed_ = std::make_unique<Object>(*current);
        }
        read_ = {};
        if (!pool.Remove(slot)) return false;
        removedVersion_ = pool.Version();
        return true;
    }

    bool Pool::ScriptEdit::TryApply(Pool& pool, const FString& row)
    {
        auto previous = std::move(removed_);
        if (!previous || owner_ != &pool || pool.Version() != removedVersion_ ||
            pool.At(previous->Id.Slot) || pool.Find(previous->Key)) return false;
        // The VM has already validated Execute and the minimum column count.
        // Never turn an addition, move, replacement type or new subcell into
        // a property edit. Those still use the normal placement checks.
        auto data = Parse(pool.Type(), previous->Key, row);
        if (data.TypeID != previous->TypeID || data.X != previous->X || data.Y != previous->Y ||
            data.SubCell != previous->SubCell) return false;
        // Replace invalidates the ordinal cache lazily. If any intervening
        // read rebuilt it, it has one fewer row. Otherwise the same key and
        // slot restore both order and ranks exactly, even in a long script.
        const bool reuseOrder = hadOrder_ && pool.order_.size() == size_t(pool.Size()) + 1;
        if (pool.Type() == Kind::Unit)
        {
            const int target = data.FollowsIndex;
            if (target == ordinal_) previous->Follows = previous->Id;
            else if (reuseOrder && static_cast<size_t>(target) < pool.order_.size())
                previous->Follows = pool.At(pool.order_[target])->Id;
            else pool.Link(*previous, target > ordinal_ ? target - 1 : target);
        }
        const int slot = previous->Id.Slot;
        static_cast<Data&>(*previous) = std::move(data);
        previous->Original = row;
        pool.Replace(slot, std::move(previous), false);
        if (reuseOrder && pool.Version() == removedVersion_ + 1) pool.orderValid_ = true;
        return true;
    }

    Data Pool::Editable(const Object& obj) const
    {
        Data result = obj;
        result.FollowsIndex = FollowIndex(obj);
        return result;
    }

    Handle Pool::Add(const Data& data, FString key, int suggestedSlot, std::optional<FString> original, uint32_t buildingSeed)
    {
        if (key.empty())
            key = (kind_ == Kind::Terrain || kind_ == Kind::CellTag) ? CellKey(data.X, data.Y) : AvailableKey();
        if (kind_ != Kind::Terrain && Find(key)) return {};
        if (slots_.size() > SHRT_MAX && (free_.empty() || *free_.begin() > SHRT_MAX)) return {};
        loaded_ = true;
        auto obj = std::make_unique<Object>();
        static_cast<Data&>(*obj) = data;
        if (kind_ == Kind::Building)
            obj->BuildingSeed = buildingSeed ? buildingSeed : NewBuildingSeed();
        obj->Key = std::move(key);
        obj->Original = std::move(original);
        Link(*obj, data.FollowsIndex);
        const Handle id{Allocate(suggestedSlot <= SHRT_MAX ? suggestedSlot : -1), ++generation_};
        obj->Id = id;
        Replace(id.Slot, std::move(obj), false);
        return id;
    }

    bool Pool::Edit(Handle id, const Data& data)
    {
        const auto* old = Resolve(id);
        if (!old) return false;
        if (static_cast<const Data&>(*old) == data && FollowIndex(*old) == data.FollowsIndex) return true;
        auto obj = std::make_unique<Object>(*old);
        static_cast<Data&>(*obj) = data;
        if (kind_ == Kind::Unit) Link(*obj, data.FollowsIndex);
        if (old->X != data.X || old->Y != data.Y || InfantrySlot(old->SubCell) != InfantrySlot(data.SubCell))
            obj->Placement = 0;
        if ((kind_ == Kind::Terrain || kind_ == Kind::CellTag) && (old->X != data.X || old->Y != data.Y))
        {
            obj->Key = CellKey(data.X, data.Y);
            if (kind_ == Kind::CellTag && Find(obj->Key)) return false;
        }
        Replace(id.Slot, std::move(obj), false);
        return true;
    }

    bool Pool::Remove(Handle id)
    {
        if (!Resolve(id)) return false;
        Replace(id.Slot, nullptr, false);
        return true;
    }

    bool Pool::Remove(int slot)
    {
        const auto* obj = At(slot);
        return obj && Remove(obj->Id);
    }

    void Pool::Translate(int dx, int dy, const std::function<bool(int, int)>& inBounds)
    {
        // All objects move by the same delta. A destination key may still be
        // occupied by the next row, so permit temporary overlap during this pass.
        for (int slot = 0; slot < Capacity(); ++slot)
        {
            const auto* old = At(slot);
            if (!old) continue;
            const int64_t x = int64_t(old->X) + dx, y = int64_t(old->Y) + dy;
            if (x < 0 || x > INT_MAX || y < 0 || y > INT_MAX ||
                !inBounds(static_cast<int>(x), static_cast<int>(y)))
            {
                Remove(slot);
                continue;
            }
            if (!dx && !dy) continue;
            auto moved = std::make_unique<Object>(*old);
            moved->X = static_cast<int>(x);
            moved->Y = static_cast<int>(y);
            if (kind_ == Kind::Terrain || kind_ == Kind::CellTag)
                moved->Key = CellKey(moved->X, moved->Y);
            Replace(slot, std::move(moved), false);
        }
    }

    Checkpoint Pool::Record()
    {
        auto checkpoint = std::make_shared<Delta>();
        checkpoint->Document = document_;
        history_ = checkpoint;
        return checkpoint;
    }

    void Pool::Restore(const Checkpoint& checkpoint)
    {
        if (!checkpoint || checkpoint->Document != document_) return;
        if (history_.lock() == checkpoint) history_.reset();
        // The key index allows temporary collisions during moves. Restore
        // unchanged identities in place, even when two packed keys swap.
        for (const auto& [slot, obj] : checkpoint->Before)
        {
            if (obj) Replace(slot, std::make_unique<Object>(*obj), false);
            else if (At(slot)) Replace(slot, nullptr, false);
        }
    }
}
