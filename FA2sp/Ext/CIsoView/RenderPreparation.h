#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>

namespace RenderPreparation
{
    // The host routines at 45E880 and 476240 normally fetch the cell a second
    // time, via a hook, to project it. The visible pass already has its height.
    struct CellProjection
    {
        int Stride, OffsetX, OffsetY;
        bool Flat, Skip;

        struct Point { int X, Y; };
        constexpr Point Project(int x, int y, int height) const
        {
            if (Skip) return {x - OffsetX, y - OffsetY};
            return {30 * (Stride + y - x) - OffsetX,
                    15 * (x + y - (Flat ? 0 : height)) - OffsetY};
        }
    };

    template<class Cell>
    bool HasMobiles(const Cell& cell)
    {
        return cell.Aircraft >= 0 || cell.Unit >= 0 || cell.Infantry[0] >= 0 ||
            cell.Infantry[1] >= 0 || cell.Infantry[2] >= 0;
    }

    // A preview can send a strip to an empty cell after the visible pass.
    // Bind the newly allocated record to that same frame's draw pass.
    template<class Cells, class Cold, class Allocate>
    Cold* ResolvePartCell(Cells& visible, int index, Cold& empty, Allocate allocate)
    {
        if (index < 0) return nullptr;
        auto& target = visible[index];
        if (target.pCold == &empty)
            target.pCold = &allocate(target.pos);
        return target.pCold;
    }

    // Clips from overlapping foundations must be composited together. Otherwise
    // a rear building's final strip can be drawn over a newer, smaller one.
    // The nodes live in stable render slots and are reset on first use each frame.
    template<class Cell>
    class BuildingGroup
    {
    public:
        void Join(BuildingGroup& other, Cell& intersection)
        {
            auto* a = Root();
            auto* b = other.Root();
            if (a == b) return;
            if (!a->cell_) a->cell_ = b->cell_ ? b->cell_ : &intersection;
            b->parent_ = a;
        }
        Cell* DrawCell() { return Root()->cell_; }

    private:
        BuildingGroup* parent_ = nullptr;
        Cell* cell_ = nullptr;
        BuildingGroup* Root()
        {
            auto* node = this;
            while (node->parent_)
            {
                if (node->parent_->parent_) node->parent_ = node->parent_->parent_;
                node = node->parent_;
            }
            return node;
        }
    };

    // Traverse the same padded isometric bounds as terrain. Keep row order
    // for overlays whose outlines touch, including cells outside the diamond.
    template<class Bounds, class Visit>
    void ForEachVisibleIndex(int stride, int count, const Bounds& bounds, Visit visit)
    {
        if (stride <= 0 || count <= 0)
            return;
        for (int y = 0, row = 0; row < count; ++y, row += stride)
        {
            const int first = std::max({0, bounds.minSum - y + 1, bounds.minDifference + y + 1});
            const int last = std::min({stride, count - row, bounds.maxSum - y, bounds.maxDifference + y});
            for (int x = first; x < last; ++x)
                visit(row + x, x, y);
        }
    }

    // A neighbor's height is unsigned. Beyond half the virtual height it
    // cannot meet the 2*i threshold. The first diagonal can also propagate
    // a redraw across a single level. Leave forward propagation to the caller.
    template<class Map>
    bool NeedsTerrainRedraw(Map& map, int x, int y, int height, int virtualHeight)
    {
        if (virtualHeight <= 0)
            return false;
        const int limit = 2 + virtualHeight - height + height / 2;
        const int last = std::min(limit, std::max(1, virtualHeight / 2));
        for (int i = 1; i <= last; ++i)
        {
            if (!map.IsCoordInMap(x - i, y - i))
                continue;
            const auto* other = map.GetCellAt(x - i, y - i);
            const int delta = virtualHeight - other->Height;
            if (delta >= 2 * i || (i == 1 && other->Flag.RedrawTerrain && delta > 0))
                return true;
        }
        if (virtualHeight < 2)
            return false;
        auto blocks = [&](int nx, int ny, int threshold) {
            if (!map.IsCoordInMap(nx, ny))
                return false;
            const auto* other = map.GetCellAt(nx, ny);
            return other->Flag.RedrawTerrain && virtualHeight - other->Height >= threshold;
        };
        for (int i = 0; i <= last; ++i)
        {
            const int threshold = 2 * std::max(1, i);
            if (blocks(x - i - 1, y - i, threshold) || blocks(x - i, y - i - 1, threshold))
                return true;
        }
        return false;
    }

    template<class Map, class Foundation>
    bool HasOccupants(Map& map, const Foundation& foundation, int x, int y)
    {
        auto occupied = [&](int dx, int dy) {
            const auto* cell = map.TryGetCellAt(x + dx, y + dy);
            return HasMobiles(*cell);
        };
        // The editor swaps foundation axes when mapping them to cells.
        if (foundation.IsCustomFoundation())
        {
            for (const auto& block : *foundation.Foundations)
                if (occupied(block.Y, block.X))
                    return true;
        }
        else
        {
            for (int dy = 0; dy < foundation.Width; ++dy)
                for (int dx = 0; dx < foundation.Height; ++dx)
                    if (occupied(dx, dy))
                        return true;
        }
        return false;
    }

    // A small per-frame lookup for repeated terrain images. Collisions only
    // evict a cached pointer. The owning map still supplies the exact value.
    template<class Block, class Data>
    class FrameTileBlocks
    {
    public:
        explicit FrameTileBlocks(std::unordered_map<Block*, Data>& records) : records(records) {}

        Data& Get(Block* block)
        {
            const auto key = reinterpret_cast<std::uintptr_t>(block);
            auto& entry = slots[((key >> 5) ^ (key >> 15)) & (slots.size() - 1)];
            if (entry.block != block || !entry.data)
                entry = {block, &records[block]};
            return *entry.data;
        }

    private:
        struct Entry { Block* block; Data* data; };
        std::unordered_map<Block*, Data>& records;
        std::array<Entry, 1024> slots{};
    };
}
