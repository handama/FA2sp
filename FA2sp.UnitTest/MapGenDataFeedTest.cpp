#include "TestCommon.h"
#include <MapGen/CMapGenDataFeed.h>

TEST(MapGenDataFeedTest, EmptyImageIsNotAFrameEvenWhenFlagIsSet)
{
    CTileBlockClass block{};
    block.HasValidImage = TRUE;
    block.ImageData = nullptr;
    const auto attr = CMapGenDataFeed::ConvertTileBlock(block, 3, 4);
    EXPECT_FALSE(attr.hasFrame);
    EXPECT_EQ(attr.cellsInX, 3);
    EXPECT_EQ(attr.cellsInY, 4);
}

TEST(MapGenDataFeedTest, ImagePointerAndGeometryMatchEditorPlacement)
{
    unsigned char image = 1;
    CTileBlockClass block{};
    block.HasValidImage = FALSE;
    block.ImageData = &image;
    block.Height = 3;
    block.RampType = 11;
    const auto attr = CMapGenDataFeed::ConvertTileBlock(block, 3, 4);
    EXPECT_TRUE(attr.hasFrame);
    EXPECT_EQ(attr.heightOffset, 3);
    EXPECT_EQ(attr.rampType, 11);
}
