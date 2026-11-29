#pragma once

// Lighting math used by the editor's map view and image exports.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace MapLighting
{
struct Rgb
{
    float red = 1.0f;
    float green = 1.0f;
    float blue = 1.0f;
};

struct Lamp
{
    int visibility = 5000;
    float intensity = 0.0f;
    Rgb tint;

    bool Emits() const
    {
        return visibility > 0 && std::abs(intensity) >= 0.001f;
    }
};

struct LampSource
{
    double centerX = 0.0;
    double centerY = 0.0;
    Lamp lamp;
};

struct LampTint
{
    float red = 0.0f;
    float green = 0.0f;
    float blue = 0.0f;
    float ambient = 0.0f;
};

inline float ReadNumber(const char* text, float fallback)
{
    if (!text)
        return fallback;

    char* end = nullptr;
    double value = std::strtod(text, &end);
    if (std::strchr(end, '%'))
        value *= 0.01;
    const auto result = static_cast<float>(value);
    return end != text && std::isfinite(result) ? result : fallback;
}

inline int ReadVisibility(const char* text, int fallback)
{
    if (!text)
        return fallback;

    char* end = nullptr;
    const auto value = std::strtol(text, &end, 10);
    return end != text ? static_cast<int>(std::clamp(value,
        static_cast<long>((std::numeric_limits<int>::min)()),
        static_cast<long>((std::numeric_limits<int>::max)()))) : fallback;
}

template <class ReadRules, class ReadMap>
Lamp ReadLamp(ReadRules readRules, ReadMap readMap, bool hasMapSection, bool gameLighting)
{
    const auto readScalar = [&](const char* key, float initial) {
        const float fromRules = ReadNumber(readRules(key), initial);
        // The type is read again from the map with the old per-mille value / 1000
        // as its default. That division discards the fractional part of omitted keys.
        const float fallback = hasMapSection && gameLighting ? std::trunc(fromRules) : fromRules;
        return ReadNumber(readMap(key), fallback);
    };
    const float defaultTint = gameLighting ? 1000.0f : 1.0f;

    Lamp result;
    result.visibility = ReadVisibility(readMap("LightVisibility"),
        ReadVisibility(readRules("LightVisibility"), result.visibility));
    result.intensity = readScalar("LightIntensity", 0.0f);
    result.tint.red = readScalar("LightRedTint", defaultTint);
    result.tint.green = readScalar("LightGreenTint", defaultTint);
    result.tint.blue = readScalar("LightBlueTint", defaultTint);
    return result;
}

inline LampSource PlaceLamp(Lamp lamp, int x, int y, int foundationWidth, int foundationHeight)
{
    // Artwork's width runs along the map Y axis. A 0x0 lamp is at the cell corner.
    return {x + (foundationHeight - 1) * 0.5, y + (foundationWidth - 1) * 0.5, lamp};
}

inline void AccumulateLamp(LampTint& sum, const LampSource& source, int x, int y, bool gameLighting)
{
    constexpr double leptonsPerCell = 256.0;
    const auto& lamp = source.lamp;
    const double dx = (x - source.centerX) * leptonsPerCell;
    const double dy = (y - source.centerY) * leptonsPerCell;
    const double distanceSquared = dx * dx + dy * dy;
    const double radius = lamp.visibility;
    if (radius <= 0.0 || distanceSquared >= radius * radius)
        return;

    const double distance = std::sqrt(distanceSquared);
    const auto weight = static_cast<float>((radius - (gameLighting ? std::floor(distance) : distance)) / radius);
    if (gameLighting)
    {
        sum.ambient += weight * lamp.intensity;
        sum.red += weight * lamp.tint.red;
        sum.green += weight * lamp.tint.green;
        sum.blue += weight * lamp.tint.blue;
    }
    else
    {
        // The editor's storm and dominator previews give lamps a brightness boost.
        const float strongest = (std::max)({0.0f, lamp.tint.red, lamp.tint.green, lamp.tint.blue});
        sum.ambient += weight * (lamp.intensity + 0.5f * strongest);
    }
}

inline float ClampLight(float value)
{
    return value > 0.0f ? (std::min)(value, 2.0f) : 0.0f;
}

inline int BrightnessLevel(float intensity)
{
    const int brightness = static_cast<int>(ClampLight(intensity) * 1000.0f);
    const int shade = (261 * brightness) >> 11;
    // AlphaLightingRemap's neutral alpha of 127 selects one of 63 palette rows.
    return 127 * shade * 62 / 32258;
}

inline Rgb Evaluate(float ambient, Rgb tint, float extraLight, bool gameLighting)
{
    if (!gameLighting)
    {
        ambient += extraLight;
        return {ClampLight(ambient * tint.red), ClampLight(ambient * tint.green),
            ClampLight(ambient * tint.blue)};
    }

    const float red = ClampLight(tint.red);
    const float green = ClampLight(tint.green);
    const float blue = ClampLight(tint.blue);
    const float strongest = (std::max)({red, green, blue});
    if (strongest < 0.001f)
        return {0.0f, 0.0f, 0.0f};

    const float cellBrightness = ClampLight(ambient);
    const float intensity = cellBrightness * strongest + extraLight;
    const float gain = BrightnessLevel(intensity) / (31.0f * strongest);
    return {red * gain, green * gain, blue * gain};
}

inline bool TintObject(bool remap, int objectType, bool gameLighting, bool tintUnitColor)
{
    if (!gameLighting || tintUnitColor || objectType == 4)
        return true;
    return !remap && objectType != 5;
}

inline Rgb EvaluateCell(float ambient, float ground, float level, int height, Rgb tint,
    const LampTint& lamps, bool tintRgb, int objectType, float extraLight, bool gameLighting)
{
    // Object types are the renderer's existing palette categories. Normal units and
    // buildings can receive ambient light without using the terrain's local RGB tint.
    if (objectType == 6)
        return Evaluate(ambient - ground + level * height, {}, 0.0f, gameLighting);

    if (tintRgb && (objectType < 0 || objectType == 4))
    {
        tint.red += lamps.red;
        tint.green += lamps.green;
        tint.blue += lamps.blue;
    }
    return Evaluate(ambient + lamps.ambient - ground + level * height,
        tintRgb ? tint : Rgb{}, extraLight, gameLighting);
}

inline constexpr std::array TunnelTileSetKeys{"Tunnels", "DirtTunnels", "TrackTunnels", "DirtTrackTunnels"};
inline constexpr int TunnelTileAnimHeightOffset = 4;
} // namespace MapLighting
