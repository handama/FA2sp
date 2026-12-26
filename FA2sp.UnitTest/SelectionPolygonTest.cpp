#include "TestCommon.h"
#include <Miscs/SelectionPolygon.h>
#include <set>

TEST(SelectionPolygonTest, WaitsForClosureAndIgnoresDegenerateClicks)
{
    SelectionPolygon polygon;
    int count = 0;
    auto visit = [&](int, int) { ++count; };
    for (MapCoord p : std::vector<MapCoord>{{0,0}, {0,0}, {1,0}, {0,0}, {2,0}, {0,0}})
        polygon.Click(p, visit);
    EXPECT_EQ(3u, polygon.Vertices().size());
    polygon.Click({0,2}, visit);
    EXPECT_EQ(0, count);
    polygon.Click({0,0}, visit);
    EXPECT_EQ(6, count);
    EXPECT_TRUE(polygon.Vertices().empty());
}

TEST(SelectionPolygonTest, AddsAndRemovesConcaveAreaIncludingEdgesInEitherDirection)
{
    SelectionPolygon polygon;
    std::set<MapCoord> selected{{9,9}};
    std::vector<MapCoord> path{{1,1}, {5,1}, {5,5}, {3,3}, {1,5}, {1,1}};
    for (auto p : path)
        polygon.Click(p, [&](int x, int y) { selected.insert({x,y}); });
    EXPECT_EQ(22u, selected.size());
    EXPECT_TRUE(selected.contains({3,3}));
    EXPECT_TRUE(selected.contains({4,4}));
    EXPECT_FALSE(selected.contains({3,4}));
    EXPECT_TRUE(selected.contains({3,2}));

    std::reverse(path.begin(), path.end());
    for (auto p : path)
        polygon.Click(p, [&](int x, int y) { selected.erase({x,y}); });
    EXPECT_EQ(1u, selected.size());
    EXPECT_TRUE(selected.contains({9,9}));
}

TEST(SelectionPolygonTest, CancelDiscardsUnfinishedPath)
{
    SelectionPolygon polygon;
    auto visit = [](int, int) { FAIL(); };
    polygon.Click({1,1}, visit);
    polygon.Click({4,1}, visit);
    polygon.Click({4,4}, visit);
    polygon.Clear();
    polygon.Click({1,1}, visit);
    EXPECT_EQ(1u, polygon.Vertices().size());
}
