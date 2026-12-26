#pragma once

#include <CMapData.h>
#include <algorithm>
#include <vector>

class SelectionPolygon
{
public:
    const std::vector<MapCoord>& Vertices() const { return vertices; }
    void Clear() { vertices.clear(); }

    template<typename Apply>
    void Click(MapCoord point, Apply apply)
    {
        if (vertices.empty() || point != vertices.front())
        {
            if (vertices.empty() || point != vertices.back())
                vertices.push_back(point);
            return;
        }

        if (vertices.size() < 3 || std::all_of(vertices.begin() + 2, vertices.end(),
            [&](MapCoord p) { return Cross(vertices[0], vertices[1], p) == 0; }))
            return;

        auto [left, right] = std::ranges::minmax(vertices, {}, &MapCoord::X);
        auto [top, bottom] = std::ranges::minmax(vertices, {}, &MapCoord::Y);
        for (int y = top.Y; y <= bottom.Y; ++y)
            for (int x = left.X; x <= right.X; ++x)
                if (Contains({ x, y }))
                    apply(x, y);
        Clear();
    }

private:
    std::vector<MapCoord> vertices;

    static long long Cross(MapCoord a, MapCoord b, MapCoord p)
    {
        return 1LL * (b.X - a.X) * (p.Y - a.Y) - 1LL * (b.Y - a.Y) * (p.X - a.X);
    }

    bool Contains(MapCoord p) const
    {
        bool inside = false;
        auto a = vertices.back();
        for (auto b : vertices)
        {
            const auto cross = Cross(a, b, p);
            if (cross == 0 && p.X >= std::min(a.X, b.X) && p.X <= std::max(a.X, b.X)
                && p.Y >= std::min(a.Y, b.Y) && p.Y <= std::max(a.Y, b.Y))
                return true;

            // Count rightward ray crossings, including only one end of each edge.
            if ((a.Y > p.Y) != (b.Y > p.Y) && (cross > 0) == (b.Y > a.Y))
                inside = !inside;
            a = b;
        }
        return inside;
    }
};
