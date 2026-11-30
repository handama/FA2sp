#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

namespace MapFormat
{
    inline constexpr int Vera20kMaxSpan = 1024;
    inline constexpr int PackedCellBase = 1000;
    inline constexpr int OriginalPlayerStarts = 8;
    inline constexpr int Vera20kMaxPlayerStarts = 120;
    using PlayerStartCells = std::array<int, Vera20kMaxPlayerStarts>;

    constexpr int OverlayStride(int span)
    {
        if (span <= 512)
            return 512;
        return span <= Vera20kMaxSpan ? 1024 : 2048;
    }

    constexpr bool CanPackCell(int x, int y)
    {
        return x >= 0 && y >= 0 && y < PackedCellBase;
    }

    constexpr int PlayerStartLimit(int declared)
    {
        return declared >= 1 && declared <= Vera20kMaxPlayerStarts
            ? declared : OriginalPlayerStarts;
    }

    constexpr int FirstUnusedPlayerStart(const PlayerStartCells& cells)
    {
        const auto free = std::find(cells.begin(), cells.end(), 0);
        return free == cells.end() ? -1 : static_cast<int>(free - cells.begin());
    }

    // The first unused ID is above all of the occupied slots it will promote.
    constexpr bool PromotesExistingWaypoints(int nextId, int currentLimit)
    {
        return nextId > currentLimit;
    }

    // A complete plane identifies its layout, including files from older FA2sp
    // versions which switched strides at equality. Short packs use the map stride.
    template<typename Cell, typename Decode>
    void ReadOverlayPlane(std::string_view bytes, std::size_t bytesPerCell,
        int destinationStride, std::vector<Cell>& destination, Decode decode)
    {
        const std::size_t sourceCells = bytes.size() / bytesPerCell;
        std::size_t sourceStride = destinationStride;
        for (const std::size_t stride : { 512u, 1024u, 2048u })
        {
            if (sourceCells == stride * stride)
            {
                sourceStride = stride;
                break;
            }
        }

        const auto stride = static_cast<std::size_t>(destinationStride);
        const auto* source = reinterpret_cast<const unsigned char*>(bytes.data());
        const auto columns = std::min(sourceStride, stride);
        for (std::size_t y = 0; y < columns; ++y)
        {
            const std::size_t rowStart = y * sourceStride;
            if (rowStart >= sourceCells)
                break;
            const auto rowCells = std::min(columns, sourceCells - rowStart);
            for (std::size_t x = 0; x < rowCells; ++x)
                destination[y * stride + x] = decode(source + (rowStart + x) * bytesPerCell);
        }
    }
}
