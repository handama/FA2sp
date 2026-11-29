#include "TestCommon.h"
#include "Miscs/MapLighting.h"

using namespace MapLighting;

TEST(MapRenderLightingTest, BrightnessUsesAll63Rows)
{
    int previous = -1;
    for (int brightness = 0; brightness <= 2000; ++brightness)
    {
        const int row = BrightnessLevel(brightness / 1000.0f);
        EXPECT_GE(row, previous);
        EXPECT_LE(row, previous + 1);
        previous = row;
    }
    EXPECT_EQ(previous, 62);
    EXPECT_EQ(BrightnessLevel(-0.2f), 0);
    EXPECT_EQ(BrightnessLevel(0.5f), 15);
    EXPECT_EQ(BrightnessLevel(1.0f), 31);
    EXPECT_EQ(BrightnessLevel(5.0f), 62);
}

TEST(MapRenderLightingTest, SaturatedTintRetainsChannelRatios)
{
    const auto rgb = Evaluate(1.8f, {2.4f, 1.0f, 0.5f}, 0.0f, true);
    EXPECT_FLOAT_EQ(rgb.red, 2.0f);
    EXPECT_FLOAT_EQ(rgb.green, 1.0f);
    EXPECT_FLOAT_EQ(rgb.blue, 0.5f);

    const auto dark = Evaluate(1.0f, {-0.8f, 0.0f, -1.0f}, 0.0f, true);
    EXPECT_FLOAT_EQ(dark.red, 0.0f);
    EXPECT_FLOAT_EQ(dark.green, 0.0f);
    EXPECT_FLOAT_EQ(dark.blue, 0.0f);
}

TEST(MapRenderLightingTest, LampOverrideTruncatesOnlyOmittedValues)
{
    const auto rules = [](std::string_view key) -> const char* {
        if (key == "LightIntensity") return "0.6";
        if (key == "LightRedTint") return "1.75";
        if (key == "LightGreenTint") return "-0.5";
        if (key == "LightVisibility") return "750";
        return nullptr;
    };
    const auto map = [](std::string_view key) -> const char* {
        return key == "LightGreenTint" ? "25%" : nullptr;
    };
    const auto empty = [](const char*) -> const char* { return nullptr; };
    const auto fromRules = ReadLamp(rules, empty, false, true);
    EXPECT_TRUE(fromRules.Emits());
    EXPECT_FLOAT_EQ(fromRules.intensity, 0.6f);
    EXPECT_FLOAT_EQ(fromRules.tint.red, 1.75f);
    EXPECT_FLOAT_EQ(fromRules.tint.green, -0.5f);

    const auto fromMap = ReadLamp(rules, map, true, true);
    EXPECT_FALSE(fromMap.Emits());
    EXPECT_EQ(fromMap.visibility, 750);
    EXPECT_FLOAT_EQ(fromMap.intensity, 0.0f);
    EXPECT_FLOAT_EQ(fromMap.tint.red, 1.0f);
    EXPECT_FLOAT_EQ(fromMap.tint.green, 0.25f);
    EXPECT_FLOAT_EQ(fromMap.tint.blue, 1000.0f);
}

TEST(MapRenderLightingTest, FoundationAndRadiusAreMeasuredInMapCoordinates)
{
    const Lamp lamp{256, 1.0f, {}};
    const auto corner = PlaceLamp(lamp, 10, 20, 0, 0);
    EXPECT_EQ(corner.centerX, 9.5);
    EXPECT_EQ(corner.centerY, 19.5);

    LampTint sum;
    AccumulateLamp(sum, corner, 10, 20, true);
    EXPECT_FLOAT_EQ(sum.ambient, 75.0f / 256.0f);
    AccumulateLamp(sum, corner, 11, 20, true);
    EXPECT_FLOAT_EQ(sum.ambient, 75.0f / 256.0f);

    const auto rectangle = PlaceLamp(lamp, 10, 20, 2, 3);
    EXPECT_EQ(rectangle.centerX, 11.0);
    EXPECT_EQ(rectangle.centerY, 20.5);
}

TEST(MapRenderLightingTest, UnitsAddBrightnessBeforeChoosingARow)
{
    const LampTint lamp{0.8f, 0.0f, 0.0f, 0.1f};
    const auto unit = EvaluateCell(0.4f, 0.0f, 0.0f, 0, {}, lamp,
        TintObject(true, 0, true, false), 0, 0.2f, true);
    EXPECT_FLOAT_EQ(unit.red, 21.0f / 31.0f);
    EXPECT_FLOAT_EQ(unit.green, unit.red);
    EXPECT_FLOAT_EQ(unit.blue, unit.red);
    EXPECT_TRUE(TintObject(true, 0, true, true));
}

TEST(MapRenderLightingTest, NegativeLampsSubtractBeforeClamping)
{
    LampTint sum;
    AccumulateLamp(sum, PlaceLamp({50000, 0.4f, {}}, 10, 20, 1, 1), 10, 20, true);
    AccumulateLamp(sum, PlaceLamp({50000, -1.0f, {}}, 10, 20, 1, 1), 10, 20, true);
    EXPECT_FLOAT_EQ(sum.ambient, -0.6f);

    const auto rgb = EvaluateCell(0.5f, 0.0f, 0.0f, 0, {}, sum, true, -1, 0.0f, true);
    EXPECT_FLOAT_EQ(rgb.red, 0.0f);
    EXPECT_FLOAT_EQ(rgb.green, 0.0f);
    EXPECT_FLOAT_EQ(rgb.blue, 0.0f);
}

TEST(MapRenderLightingTest, TunnelTileAnimationUsesCellHeightPlusFour)
{
    constexpr int cellHeight = 1;
    const LampTint lamp{0.0f, 0.0f, 0.0f, 0.1f};
    const auto floor = EvaluateCell(0.3f, 0.0f, 0.1f, cellHeight, {}, lamp, true, -10, 0.0f, true);
    const auto roof = EvaluateCell(0.3f, 0.0f, 0.1f, cellHeight + TunnelTileAnimHeightOffset,
        {}, lamp, true, -10, 0.0f, true);
    EXPECT_FLOAT_EQ(floor.red, 15.0f / 31.0f);
    EXPECT_FLOAT_EQ(roof.red, 27.0f / 31.0f);
}
