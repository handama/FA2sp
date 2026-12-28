#pragma once

#include <CMapData.h>
#include <set>
#include <span>
#include <vector>

// Empty mask is the editor's whole-map command. A selection must own an
// entire old image before replacing it, and every cell of each new image.
template<class Choose>
void SmoothWaterTiles(CMapData& map, std::span<const BYTE> mask,
    std::set<int>& bigTiles, std::set<int>& smallTiles, Choose choose)
{
    const int side = map.MapWidthPlusHeight;
    const int count = map.CellDataCount;
    if (smallTiles.empty() || side <= 0 || count <= 0 || (!mask.empty() && mask.size() != size_t(count)))
        return;

    const auto writable = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= side || y >= side || !map.IsCoordInMap(x, y))
            return false;
        const int index = map.GetCoordIndex(x, y);
        return index < count && (mask.empty() || mask[index]);
    };
    std::vector<BYTE> water(count);
    for (int i = 0; i < count; ++i)
    {
        const int x = i % side, y = i / side;
        if (!writable(x, y)) continue;
        const auto& cell = map.CellDatas[i];
        if (bigTiles.contains(cell.TileIndex))
        {
            if (!mask.empty())
            {
                // TMP X advances along editor Y.
                const int left = x - cell.TileSubIndex / 2;
                const int top = y - cell.TileSubIndex % 2;
                if (cell.TileSubIndex >= 4 || !writable(left, top) || !writable(left, top + 1)
                    || !writable(left + 1, top) || !writable(left + 1, top + 1))
                    continue;
            }
        }
        else if (!smallTiles.contains(cell.TileIndex)) continue;
        water[i] = 1;
    }

    const auto place = [&](int index, int tile, BYTE sub) {
        auto& cell = map.CellDatas[index];
        cell.TileIndex = static_cast<WORD>(tile);
        cell.TileSubIndex = sub;
        cell.Flag.AltIndex = 0;
        water[index] = 0;
    };
    if (!bigTiles.empty())
    {
        for (int i = 0; i + side + 1 < count; ++i)
        {
            if (!water[i] || i % side == side - 1) continue;
            const int indices[] = {i, i + side, i + 1, i + side + 1};
            bool fits = true;
            for (int j : indices)
                if (!water[j] || map.CellDatas[j].Height != map.CellDatas[i].Height)
                    fits = false;
            if (!fits) continue;
            const int tile = choose(bigTiles);
            for (BYTE sub = 0; sub < 4; ++sub)
                place(indices[sub], tile, sub);
        }
    }
    for (int i = 0; i < count; ++i)
        if (water[i]) place(i, choose(smallTiles), 0);
}
