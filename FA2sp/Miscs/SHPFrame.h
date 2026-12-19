#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>

namespace SHPFrame
{
    // The decoded frame is a packed rectangle, possibly clipped by the canvas.
    // Dimensions and offsets originate from signed 16-bit SHP header fields.
    inline void CopyToCanvas(unsigned char* dst, int width, int height,
        const unsigned char* src, int x, int y, int w, int h)
    {
        const size_t size = size_t(width) * height;
        if (x == 0 && y == 0 && w == width && h == height)
        {
            std::memcpy(dst, src, size);
            return;
        }

        std::memset(dst, 0, size);
        const int left = (std::max)(0, x);
        const int right = (std::min)(width, x + w);
        const int top = (std::max)(0, y);
        const int bottom = (std::min)(height, y + h);
        if (left >= right || top >= bottom)
            return;

        for (int row = top; row < bottom; ++row)
            std::memcpy(dst + size_t(row) * width + left,
                src + size_t(row - y) * w + (left - x), right - left);
    }

    // Frame dimensions are signed in the SHP header. Reject non-positive
    // sizes before computing the number of bytes, even when a buffer exists.
    inline void RemapIndices(unsigned char* pixels, int width, int height, std::span<const int> lookup)
    {
        if (!pixels || width <= 0 || height <= 0 || lookup.size() != 256)
            return;
        const auto count = size_t(width) * height;
        for (size_t i = 0; i < count; ++i)
            pixels[i] = static_cast<unsigned char>(lookup[pixels[i]]);
    }

    // Reuse the inclusive row extents already computed for the software blitter.
    // Keep the legacy bounds even for a completely transparent frame.
    template<typename Image>
    bool UpdateBounds(Image& image, const unsigned char* pixels, int width, int height)
    {
        int left = width - 1, top = height - 1, right = 0, bottom = 0;
        bool empty = true;
        for (int y = 0; width > 0 && y < height; ++y)
        {
            const auto& row = image.pPixelValidRanges[y];
            if (row.First > row.Last)
                continue;
            // At width one the empty sentinel (width - 1, 0) is also a valid span.
            if (width == 1 && !pixels[y])
                continue;
            left = (std::min)(left, int(row.First));
            right = (std::max)(right, int(row.Last));
            top = (std::min)(top, y);
            bottom = y;
            empty = false;
        }
        image.ValidX = left;
        image.ValidY = top;
        image.ValidWidth = right - left + 1;
        image.ValidHeight = bottom - top + 1;
        return !empty;
    }
}
