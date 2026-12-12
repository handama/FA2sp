#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <emmintrin.h>

namespace SoftwareShadow
{
    // Each category darkens a pixel at most once. The most recent writer
    // still supplies its height, including writes from the same category.
    enum class Layer : unsigned char { BuildingInfantry = 1, Terrain = 2, Overlay = 4 };

    // A byte cell height scaled by 30 plus a signed byte of local relief.
    using CellHeight = std::uint16_t;
    static_assert(255 * 30 + 127 <= UINT16_MAX);

    inline constexpr auto Attenuation = [] {
        std::array<unsigned short, 8> table{};
        for (unsigned mask = 0; mask < table.size(); ++mask)
        {
            unsigned factor = 256;
            for (int i = std::popcount(mask); i > 0; --i)
                factor = factor * 127 / 255;
            table[mask] = static_cast<unsigned short>(factor);
        }
        return table;
    }();

    inline void MarkRow(const unsigned char* src, int count, Layer layer, unsigned char* mask,
        unsigned char* heights, unsigned char height)
    {
        for (int i = 0; i < count; ++i)
        {
            if (!src[i])
                continue;
            mask[i] |= static_cast<unsigned char>(layer);
            if (heights)
                heights[i] = height;
        }
    }

    // The surface is BGRA. Keep alpha unchanged, even on repeated overlaps.
    inline void DrawRow(unsigned char* dest, const unsigned char* mask, int width,
        const unsigned char* heights, const CellHeight* cells)
    {
        const auto darken = [&](int x) {
            if (cells && cells[x] > 30 * heights[x] + 30)
                return;
            auto* pixel = dest + x * 4;
            const unsigned factor = Attenuation[mask[x]];
            for (int i = 0; i < 3; ++i)
                pixel[i] = static_cast<unsigned char>((pixel[i] * factor) >> 8);
        };
        int x = 0;
        for (; x + 16 <= width; x += 16)
        {
            const auto block = _mm_loadu_si128(reinterpret_cast<const __m128i*>(mask + x));
            unsigned bits = _mm_movemask_epi8(_mm_cmpeq_epi8(block, _mm_setzero_si128())) ^ 0xffffu;
            while (bits)
            {
                darken(x + std::countr_zero(bits));
                bits &= bits - 1;
            }
        }
        for (; x < width; ++x)
            if (mask[x])
                darken(x);
    }
}
