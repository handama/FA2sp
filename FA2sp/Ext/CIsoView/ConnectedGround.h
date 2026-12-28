#pragma once

#include <CMapData.h>
#include <set>
#include <vector>

// Flood fill and area paste share this traversal. Its result is also the
// visited set. Cell validity belongs to the map and survives terrain undo.
template<class Hidden, class Matches>
std::set<MapCoord> FindConnectedGround(CMapData& map, MapCoord start,
    const std::set<MapCoord>* mask, Hidden hidden, Matches matches)
{
    std::set<MapCoord> result;
    std::vector<MapCoord> pending;
    auto enqueue = [&](MapCoord p, const CellData* from) {
        if (!map.IsCoordInMap(p.X, p.Y) || result.contains(p) || (mask && !mask->contains(p)))
            return;
        auto* cell = map.TryGetCellAt(p.X, p.Y);
        if (cell->Flag.NotAValidCell || hidden(cell) || (from && !matches(*from, *cell)))
            return;
        result.insert(p);
        pending.push_back(p);
    };

    enqueue(start, nullptr);
    while (!pending.empty())
    {
        const auto p = pending.back();
        pending.pop_back();
        const auto* cell = map.GetCellAt(p.X, p.Y);
        enqueue({p.X - 1, p.Y}, cell);
        enqueue({p.X + 1, p.Y}, cell);
        enqueue({p.X, p.Y - 1}, cell);
        enqueue({p.X, p.Y + 1}, cell);
    }
    return result;
}
