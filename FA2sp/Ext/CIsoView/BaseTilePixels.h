#pragma once

#include <CPalette.h>
#include <CTileTypeClass.h>
#include <algorithm>
#include <array>
#include <cstdint>

namespace BaseTilePixels
{
    constexpr int Width = 60;
    constexpr int Height = 30;
    using Pixels = std::array<uint32_t, Width * Height>;

    // Index zero is transparent but its RGB still comes from the palette.
    inline void Expand(const CTileBlockClass& tile, const Palette& palette,
                       const bool (&mask)[Width * Height], Pixels& output)
    {
        const auto rgba = [&](unsigned char index) {
            const auto& color = palette.Data[index];
            return color.R | (color.G << 8) | (color.B << 16) | (index ? 0xff000000u : 0u);
        };
        output.fill(rgba(0));
        const int dx = tile.XMinusExX;
        const int dy = tile.YMinusExY;
        const int bottom = std::min<int>(tile.BlockHeight, Height - dy);
        for (int y = std::max(0, -dy); y < bottom; ++y)
        {
            const auto& range = tile.pPixelValidRanges[y];
            const int left = std::max<int>({0, -dx, range.First});
            const int right = std::min<int>({tile.BlockWidth, Width - dx, range.Last + 1});
            for (int x = left; x < right; ++x)
            {
                const int pos = (y + dy) * Width + x + dx;
                if (mask[pos])
                    output[pos] = rgba(tile.ImageData[y * tile.BlockWidth + x]);
            }
        }
    }
}
