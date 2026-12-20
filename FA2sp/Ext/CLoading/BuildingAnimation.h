#pragma once

#include <algorithm>
#include <cstdint>

namespace BuildingAnimation
{
    // Frame indices are absolute in the SHP. A damaged animation often reuses
    // the same file with a different loop. The upper bound is exclusive.
    struct Range
    {
        int First = 0;
        int Count = 0;
    };

    inline Range Resolve(int frames, bool shadow, int start, int end, int loopStart, int loopEnd)
    {
        const int limit = shadow ? frames / 2 : frames;
        if (limit <= 0) return {};

        // Prefer the loop, then the animation's Start/End, then the usable
        // part of the SHP. Some art files reverse the loop's two endpoints.
        int first = (std::max)(0, loopStart < 0 ? start : loopStart);
        int last = loopEnd > 0 ? loopEnd : (end > 0 ? end : limit);
        if (first > last) std::swap(first, last);
        last = (std::min)(last, limit);
        if (first >= last) return {};
        return { first, last - first };
    }

    // The object's generation survives a move, an INI reorder and undo.
    // Placement, slot numbers and cell coordinates can each change or be reused.
    inline uint32_t Phase(uint64_t generation, uint32_t seed)
    {
        uint32_t value = uint32_t(generation) ^ uint32_t(generation >> 32) ^ seed;
        value ^= value >> 16;
        value *= 0x7feb352dU;
        value ^= value >> 15;
        value *= 0x846ca68bU;
        return value ^ (value >> 16);
    }

    inline int FrameIndex(uint32_t phase, int count)
    {
        return count > 1 ? static_cast<int>(phase % count) : 0;
    }

    // Keep the DirectX depth slices aligned to the original building origin
    // even when a cropped layer lies entirely above or below that origin.
    template<class Emit>
    void SplitRows(int height, int anchor, Emit&& emit)
    {
        constexpr int step = 30;
        int cut = anchor % step;
        if (cut <= 0) cut += step;
        for (int top = 0; top < height; top = cut, cut += step)
            emit(top, (std::min)(cut, height) - top, (cut - anchor) / step);
    }

    // Partition exactly as ClipAndLoadBuilding does, before trimming each
    // strip. A small animation can be entirely on one side of the origin.
    template<class Coords, class Emit>
    void Split(int imageWidth, int deltaX, int foundationWidth, const Coords& bottom, Emit&& emit)
    {
        int left = 0;
        const int center = imageWidth / 2 - deltaX;
        for (int i = 0, count = static_cast<int>(bottom.size()); i < count && left < imageWidth; ++i)
        {
            int right = imageWidth;
            if (i + 1 < count)
            {
                right = center + (bottom[i].Y - bottom[i].X) * 30;
                if (i >= foundationWidth - 1) right += 30;
                right = std::clamp(right, left, imageWidth);
            }
            if (right > left) emit(i, left, right);
            left = right;
        }
    }
}
