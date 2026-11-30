#include <gtest/gtest.h>

#include "Ext/CMapData/MapFormat.h"

TEST(MapFormatTest, OverlayStrideUsesInclusiveMapSpanLimits)
{
    EXPECT_EQ(MapFormat::OverlayStride(511), 512);
    EXPECT_EQ(MapFormat::OverlayStride(512), 512);
    EXPECT_EQ(MapFormat::OverlayStride(513), 1024);
    EXPECT_EQ(MapFormat::OverlayStride(1024), 1024);
    EXPECT_EQ(MapFormat::OverlayStride(1025), 2048);
    EXPECT_EQ(MapFormat::OverlayStride(2047), 2048);
}

TEST(MapFormatTest, ReadsLegacyOverlayRowsAtTheCorrectCoordinates)
{
    std::string source(1024 * 1024, '\0');
    source[19 * 1024 + 94] = 15;
    source[19 * 1024 + 850] = 27;
    std::vector<unsigned char> destination(512 * 512, 0);
    MapFormat::ReadOverlayPlane(source, 1, 512, destination,
        [](const unsigned char* cell) { return cell[0]; });

    EXPECT_EQ(destination[19 * 512 + 94], 15);
    EXPECT_EQ(std::count(destination.begin(), destination.end(), 15), 1);
    EXPECT_EQ(std::count(destination.begin(), destination.end(), 27), 0);
}

TEST(MapFormatTest, ReadsLegacyWordOverlaysWithoutLosingTheirHighByte)
{
    const auto position = 600 * 2048 + 800;
    std::string source(2048 * 2048 * 2, '\0');
    source[position * 2] = 23;
    source[position * 2 + 1] = 2;
    std::vector<unsigned short> destination(1024 * 1024, 0);
    MapFormat::ReadOverlayPlane(source, 2, 1024, destination,
        [](const unsigned char* cell) { return static_cast<unsigned short>(cell[0] | (cell[1] << 8)); });

    EXPECT_EQ(destination[600 * 1024 + 800], 535);
}

TEST(MapFormatTest, PackedCoordinatesKeepTheHighAndLowAxesDistinct)
{
    EXPECT_TRUE(MapFormat::CanPackCell(1000, 999));
    EXPECT_FALSE(MapFormat::CanPackCell(999, 1000));
}

TEST(MapFormatTest, FindsHolesAndTheFinalPlayerLocation)
{
    MapFormat::PlayerStartCells cells{};
    EXPECT_EQ(MapFormat::FirstUnusedPlayerStart(cells), 0);
    cells.fill(1001);
    cells[8] = 0;
    cells[119] = 0;
    EXPECT_EQ(MapFormat::FirstUnusedPlayerStart(cells), 8);
    cells[8] = 1002;
    EXPECT_EQ(MapFormat::FirstUnusedPlayerStart(cells), 119);
    cells[119] = 1003;
    EXPECT_EQ(MapFormat::FirstUnusedPlayerStart(cells), -1);
    EXPECT_EQ(MapFormat::PlayerStartLimit(120), 120);
    EXPECT_EQ(MapFormat::PlayerStartLimit(121), 8);
}

TEST(MapFormatTest, ConfirmsOnlyWhenTheNewStartPromotesAnExistingWaypoint)
{
    constexpr int currentLimit = 10;
    MapFormat::PlayerStartCells cells{};
    std::fill_n(cells.begin(), currentLimit, 1001);
    cells[17] = 1002;
    EXPECT_FALSE(MapFormat::PromotesExistingWaypoints(
        MapFormat::FirstUnusedPlayerStart(cells), currentLimit));

    cells[10] = 1003;
    EXPECT_TRUE(MapFormat::PromotesExistingWaypoints(
        MapFormat::FirstUnusedPlayerStart(cells), currentLimit));

    cells[9] = 0;
    EXPECT_FALSE(MapFormat::PromotesExistingWaypoints(
        MapFormat::FirstUnusedPlayerStart(cells), currentLimit));
}
