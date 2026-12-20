#pragma once

#include "ObjectStore.h"
#include <CMapData.h>
#include <unordered_set>

namespace MapObjects
{
    enum class Layers { Top, All };
    constexpr Layers BrushLayers(int width, int height)
    {
        return width > 1 || height > 1 ? Layers::All : Layers::Top;
    }

    // Half-open bounds keep even brush sizes aligned with the cursor outline.
    struct BrushBounds
    {
        int Left, Top, Right, Bottom;
        constexpr BrushBounds(int x, int y, int width, int height)
            : Left(x - width / 2), Top(y - height / 2), Right(Left + width), Bottom(Top + height) {}
    };

    struct TechnoHit
    {
        Kind Type = Kind::Count;
        short Slot = -1;

        int HostType() const
        {
            switch (Type)
            {
            case Kind::Infantry: return 0;
            case Kind::Building: return 1;
            case Kind::Aircraft: return 2;
            case Kind::Unit: return 3;
            default: return -1;
            }
        }
    };
    using LayerFilter = bool (*)(Kind, short);
    TechnoHit PickTechno(int x, int y, int mask = -1);

    // FA2 rejects overlaps for the placement tool and warns for supplied
    // building records (including drag and Shift-drag).
    bool CanPlaceBuilding(const FString& type, int x, int y, bool warnOnly, int movingSlot = -1);

    // One physical position can contain several rows in an imported map.
    // Placement and paste previews reserve positions without touching the map.
    class InfantryPositions
    {
    public:
        static InfantryPositions At(int x, int y, int moving = -1,
            bool overwrite = false, bool clearTerrain = false);
        explicit InfantryPositions(int terrainBits = -1) : terrainBits_(terrainBits) {}

        void Include(const Pool& infantry, int x, int y, int moving = -1)
        {
            for (int slot : infantry.AtCell(x, y))
                if (slot != moving) occupied_ |= Bit(infantry.At(slot)->SubCell);
        }

        int Reserve(int requested, bool gameDefault)
        {
            if (!Bit(requested) || (occupied_ & Bit(requested)))
            {
                if (!(occupied_ & Bit(4))) requested = gameDefault ? 4 : (occupied_ ? 1 : 0);
                else if (!(occupied_ & Bit(2))) requested = 2;
                else if (!(occupied_ & Bit(3))) requested = 3;
                else return -1;
            }

            // With terrain, FA2 only accepts 2, 3 and 4, in that fallback
            // order. Zero occupation bits is distinct from no terrain.
            if (terrainBits_ >= 0 && (requested < 2 || (terrainBits_ & Bit(requested))))
            {
                requested = -1;
                for (int sub : {2, 3, 4})
                    if (!((occupied_ | terrainBits_) & Bit(sub)))
                    {
                        requested = sub;
                        break;
                    }
            }
            occupied_ |= Bit(requested);
            return requested;
        }

    private:
        static constexpr int Bit(int subCell)
        {
            constexpr int masks[] = {4, 1, 2}; // OccupationBits for front, right, left
            const int slot = InfantrySlot(subCell);
            return slot < 0 ? 0 : masks[slot];
        }

        int occupied_ = 0;
        int terrainBits_;
    };

    // Borrowed for one draw pass or selection. Never retain this view across
    // an edit. The engine-facing fields remain the top of each stack.
    class CellLayers
    {
    public:
        static CellLayers At(int x, int y);
        using Buildings = std::vector<std::pair<short, short>>;

        CellLayers(const CellData& cell, const Buildings* buildings, Store& store = Current())
            : cell_(&cell), buildings_(buildings), store_(&store) {}

        // Bottom to top. Infantry subpositions 0/1/4 share one host slot.
        // A negative subSlot visits all three host slots independently.
        template<class Fn>
        void Visit(Kind kind, Layers scope, Fn&& fn, int subSlot = -1) const
        {
            auto visit = [&](short top, int sub) {
                if (top < 0) return;
                const auto& pool = (*store_)[kind];
                const auto* stack = scope == Layers::All ? pool.StackAt(top) : nullptr;
                if (!stack)
                {
                    fn(top);
                    return;
                }
                for (int slot : *stack)
                {
                    if (slot > SHRT_MAX) continue;
                    if (sub >= 0 && InfantrySlot(pool.At(slot)->SubCell) != sub) continue;
                    fn(static_cast<short>(slot));
                }
            };
            switch (kind)
            {
            case Kind::Unit: visit(cell_->Unit, -1); break;
            case Kind::Aircraft: visit(cell_->Aircraft, -1); break;
            case Kind::Infantry:
                if (subSlot < 0)
                    for (int i = 0; i != 3; ++i) visit(cell_->Infantry[i], i);
                else if (subSlot < 3)
                    visit(cell_->Infantry[subSlot], subSlot);
                break;
            case Kind::Building:
                if (cell_->Structure < 0) break;
                if (scope == Layers::Top || !buildings_ || buildings_->size() < 2)
                    fn(cell_->Structure);
                else
                    for (auto [slot, type] : *buildings_) fn(slot);
                break;
            default: break;
            }
        }

        template<class Ignore>
        bool HasBlockingBuilding(int movingSlot, Ignore&& ignored) const
        {
            bool blocked = false;
            Visit(Kind::Building, Layers::All, [&](short slot) {
                if (blocked || slot == movingSlot) return;
                const auto* building = (*store_)[Kind::Building].At(slot);
                if (building && !ignored(building->TypeID)) blocked = true;
            });
            return blocked;
        }

        // Reverse sprite order. A hidden top must not block its visible neighbours.
        TechnoHit Pick(int mask, int subSlot, LayerFilter visible) const
        {
            TechnoHit hit;
            auto pick = [&](Kind kind, int sub = -1) {
                if (hit.Slot >= 0 || !(mask & HistoryFlags[Index(kind)])) return;
                Visit(kind, Layers::All, [&](short slot) {
                    if (visible(kind, slot)) hit = {kind, slot};
                }, sub);
            };
            if (subSlot >= 0) pick(Kind::Infantry, subSlot);
            else
                for (int i = 0; i < 3; ++i) pick(Kind::Infantry, i);
            pick(Kind::Aircraft);
            pick(Kind::Unit);
            pick(Kind::Building);
            return hit;
        }

    private:
        const CellData* cell_;
        const Buildings* buildings_;
        Store* store_;
    };

    // Collect before mutating. Editing may reallocate a stack, move a unit,
    // remove a cold cell or expose a new top. A foundation can span many cells.
    class LayerSelection
    {
    public:
        explicit LayerSelection(Store& store = Current()) : store_(store) {}

        int Flags() const { return flags_; }

        void Add(TechnoHit hit)
        {
            if (hit.Slot < 0) return;
            if (hit.Type == Kind::Building && !buildings_.insert(hit.Slot).second) return;
            if (const auto* obj = store_[hit.Type].At(hit.Slot))
            {
                targets_.emplace_back(hit.Type, obj->Id);
                flags_ |= HistoryFlags[Index(hit.Type)];
            }
        }

        void Add(const CellLayers& cell, Kind kind, Layers scope, int subSlot = -1, LayerFilter filter = nullptr)
        {
            cell.Visit(kind, scope, [&](short slot) {
                if (!filter || filter(kind, slot)) Add({kind, slot});
            }, subSlot);
        }

        template<class Fn>
        void Apply(Fn&& fn) const
        {
            for (const auto& [kind, id] : targets_)
                if (const auto* obj = store_[kind].Resolve(id))
                    fn(kind, *obj);
        }

        void Erase() const
        {
            // Removing from the top avoids repeated shifts in deep stacks.
            for (auto it = targets_.rbegin(); it != targets_.rend(); ++it)
                store_[it->first].Remove(it->second);
        }

    private:
        Store& store_;
        int flags_ = 0;
        std::unordered_set<short> buildings_;
        std::vector<std::pair<Kind, Handle>> targets_;
    };
}
