#pragma once

#include "CMapGenBridge.h"

#include <CMapData.h>
#include <CTileTypeClass.h>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <ostream>
#include <utility>
#include "../Miscs/Hooks.INI.h"

struct MapGenTarget
{
    int left;
    int top;
    int right;
    int bottom;
    const std::set<MapCoord>* mask = nullptr;

    bool Contains(int x, int y) const
    {
        return x >= left && x <= right && y >= top && y <= bottom
            && (!mask || mask->contains({x, y}));
    }
};

inline MapGenTarget GetMapGenTarget(const MapGenRequest& req, int width, int height,
                                   int x1, int y1, int x2, int y2)
{
    const int last = width + height - 1;
    if (req.wholeMap)
        return {1, 1, last, last};

    const auto* mask = req.selected.empty() ? nullptr : &req.selected;
    if (mask)
    {
        x1 = x2 = mask->begin()->X;
        y1 = y2 = mask->begin()->Y;
        for (const auto& point : *mask)
        {
            x1 = (std::min)(x1, point.X);
            x2 = (std::max)(x2, point.X);
            y1 = (std::min)(y1, point.Y);
            y2 = (std::max)(y2, point.Y);
        }
    }
    if (x1 > x2) std::swap(x1, x2);
    if (y1 > y2) std::swap(y1, y2);
    return {(std::max)(x1, 1), (std::max)(y1, 1), (std::min)(x2, last), (std::min)(y2, last), mask};
}

// Only the YRM fields the editor consumes, plus the ramp from its own TMP.
struct MapGenCell
{
    int tile = -1, sub = 0, level = 0, overlay = -1, overlayData = 0, ramp = 0;
};

// The CLI can add these native high and low bridge overlays over existing
// artwork. Other overlays, including custom bridge types, remain protected.
inline constexpr bool IsMapGenBridgeDeck(int overlay)
{
    return overlay == 24 || overlay == 25 || overlay == 237 || overlay == 238
        || (overlay >= 74 && overlay <= 101) || (overlay >= 205 && overlay <= 232);
}

// Smoothing can replace a CLI tile or reset its display variant.
// Compare the final image with the editor cell captured before the write.
struct MapGenAppearance
{
    WORD tile;
    BYTE sub;
    int alt;

    explicit MapGenAppearance(const CellData& cell)
        : tile(cell.TileIndex), sub(cell.TileSubIndex), alt(cell.Flag.AltIndex) {}

    template<class Choose>
    int FinalAlt(const CellData& cell, bool selection, bool bridge, int altCount, Choose choose) const
    {
        if (bridge || altCount <= 0) return 0;
        if (selection && (tile == cell.TileIndex || (tile == 0xFFFF && cell.TileIndex == 0))
            && sub == cell.TileSubIndex && alt >= 0 && alt <= altCount)
            return alt;
        return choose(0, altCount + 1);
    }
};

struct MapGenChanges
{
    bool ground, overlay;
    bool Any() const { return ground || overlay; }
};

inline constexpr int MapGenMaxEditorLevel = 14;

// Keep the original editor state while the CLI runs. YRM has no representation
// for extended overlays and cannot distinguish implicit from explicit clear land.
struct MapGenSelection
{
    struct Entry
    {
        int tile = 0, sub = 0, level = 0, overlay = -1, overlayData = 0;
        bool selected = false, occupied = false, heightOnly = false, painted = false, ordinarySlope = false;

        bool Editable() const { return selected && (!occupied || heightOnly) && overlay < 0; }
        bool CanPlaceObjects() const { return Editable() && !occupied && !tile && !sub; }
        bool Accepts(const MapGenCell& result) const
        {
            // A start can follow the plateau without losing its original surface.
            if (heightOnly)
                return Editable() && tile == result.tile && !result.sub && result.overlay < 0
                    && result.level >= 0 && result.level <= MapGenMaxEditorLevel;
            if (CanPlaceObjects()) return true;
            if (ordinarySlope && Editable() && !sub)
                return result.overlay < 0 || IsMapGenBridgeDeck(result.overlay);
            // Structures can take the place of ordinary paint. An unused flat
            // must keep its paint, and arbitrary overlays cannot replace it.
            if (painted && Editable() && !sub)
                return result.tile > 0 && (result.overlay < 0 || IsMapGenBridgeDeck(result.overlay));
            // Retained artwork can only gain a bridge deck.
            return Editable() && tile == result.tile && sub == result.sub && level == result.level
                && (result.overlay < 0 || IsMapGenBridgeDeck(result.overlay));
        }
        MapGenChanges Changes(const MapGenCell& result) const
        {
            if (!Accepts(result))
                return {};
            return {tile != result.tile || sub != result.sub || level != result.level,
                    result.overlay >= 0};
        }

        static Entry Read(const CellData& cell, WORD overlay, bool selected, bool occupied,
                          bool protectWaypoints = true, bool painted = false, bool ordinarySlope = false)
        {
            occupied |= cell.Structure >= 0 || cell.Terrain >= 0 || cell.Smudge >= 0
                || cell.Aircraft >= 0 || cell.Unit >= 0 || cell.Infantry[0] >= 0
                || cell.Infantry[1] >= 0 || cell.Infantry[2] >= 0
                || cell.CellTag >= 0 || cell.BaseNode.BasenodeID >= 0 || cell.Tube >= 0
                || (cell.TileIndex != 0xFFFF && cell.TileIndexHiPart != 0)
                || cell.Flag.NotAValidCell || cell.Flag.IsHiddenCell;
            // Multiplayer markers need dry ground. Campaign waypoints are
            // coordinates and may sit on any terrain, including water.
            const int tile = cell.TileIndex == 0xFFFF ? 0 : cell.TileIndex;
            const bool marker = protectWaypoints && cell.Waypoint >= 0;
            const bool lift = marker && selected && !occupied && (!tile || painted) && !cell.TileSubIndex
                && overlay == 0xFFFF && cell.Height <= MapGenMaxEditorLevel;
            return {tile, cell.TileSubIndex, cell.Height, overlay == 0xFFFF ? -1 : overlay,
                    cell.OverlayData, selected, occupied || marker, lift, painted, ordinarySlope};
        }
    };

    MapGenSelection(int width, int height)
        : width(width), height(height), stride(width + height), cells(stride * stride) {}

    // All callers use editor X/Y. In the file, X is editor Y and Y is editor X.
    Entry& At(int x, int y) { return cells[y + x * stride]; }
    const Entry& At(int x, int y) const { return cells[y + x * stride]; }

    void Occupy(int x, int y)
    {
        if (x <= 0 || x >= stride) return;
        const auto [first, last] = EditorYRange(x);
        if (y >= first && y <= last)
        {
            auto& entry = At(x, y);
            entry.occupied = true;
            entry.heightOnly = false;
        }
    }

    template<class Visit>
    void ForEach(Visit visit) const
    {
        for (int x = 1; x < stride; ++x)
        {
            const auto [first, last] = EditorYRange(x);
            for (int y = first; y <= last; ++y)
                visit(x, y);
        }
    }

    bool HasEditableCells() const
    {
        return std::any_of(cells.begin(), cells.end(), [](const Entry& c) { return c.Editable(); });
    }

    void Write(std::ostream& out) const
    {
        const bool hasMarkers = std::any_of(cells.begin(), cells.end(), [](const Entry& c) { return c.heightOnly; });
        out << "FA2SP_SELECTION\t" << (hasMarkers ? 2 : 1) << '\t' << width << '\t' << height << '\t'
            << (2 * width - 1) * height << '\n';
        ForEach([&](int x, int y) {
            const auto& c = At(x, y);
            out << y << '\t' << x << '\t' << c.tile << '\t' << c.sub << '\t' << c.level << '\t'
                << c.overlay << '\t' << c.overlayData << '\t' << int(c.selected) << '\t'
                << (c.heightOnly ? 2 : int(c.occupied)) << '\n';
        });
    }

private:
    // Solve CMapData::IsCoordInMap for editor Y at a fixed editor X.
    std::pair<int, int> EditorYRange(int x) const
    {
        return {1 + std::abs(width - x), (std::min)(width + x - 1, width + 2 * height - x)};
    }

    int width, height, stride;
    std::vector<Entry> cells;
};

MapGenSelection CaptureMapGenSelection(const MapGenTarget& target);

// Terrain keys encode editor coordinates, independently of CTerrainData's Y/X field order.
inline std::string MapGenTerrainKey(int x, int y)
{
    return std::to_string(1000 * x + y);
}

inline void WriteMapGenTerrain(CINIExt& ini, int x, int y, const char* type)
{
    const auto key = MapGenTerrainKey(x, y);
    ini.WriteString("Terrain", key.c_str(), type);
}

inline bool MatchesMapGenTerrain(CINI& ini, int x, int y, const char* type)
{
    const auto key = MapGenTerrainKey(x, y);
    const auto value = ini.GetString("Terrain", key.c_str());
    return _stricmp(value.GetString(), type) == 0;
}

inline std::string MapGenPatchLocation(const char* code, int x, int y)
{
    return std::string(code) + " at (" + std::to_string(x) + "," + std::to_string(y) + ")";
}


inline const CTileBlockClass* MapGenTileFrame(const CTileTypeClass& image, int sub)
{
    if (!image.TileBlockDatas || sub < 0 || sub >= image.TileBlockCount
        || sub >= static_cast<int>(image.Width) * image.Height)
        return nullptr;
    const auto& frame = image.TileBlockDatas[sub];
    return frame.ImageData ? &frame : nullptr;
}

inline bool IsMapGenOrdinarySlope(const CTileTypeClass& image, int rampBase)
{
    if (rampBase < 0 || image.TileSet != rampBase || image.Width != 1 || image.Height != 1 || image.TileBlockCount != 1)
        return false;
    const auto* frame = MapGenTileFrame(image, 0);
    return frame && frame->RampType && !frame->Height;
}

inline bool IsMapGenPaint(const CTileTypeClass& image, const std::set<int>& floorSets)
{
    if (image.Width != 1 || image.Height != 1 || image.TileBlockCount != 1 || !floorSets.contains(image.TileSet))
        return false;
    const auto* frame = MapGenTileFrame(image, 0);
    return frame && !frame->Height && !frame->RampType;
}

template<class FindReplacement>
bool CheckMapGenFootprint(CMapData& map, const CTileTypeClass* type, int x, int y,
                          const MapGenCell& image, bool original,
                          const FindReplacement& findReplacement, std::string& reason)
{
    if (image.tile == 0xFFFF)
        return true;
    const auto* frame = type ? MapGenTileFrame(*type, image.sub) : nullptr;
    if (!frame)
    {
        if (original)
            return true;
        reason = MapGenPatchLocation("missing_tmp_frame", x, y);
        return false;
    }

    // TMP sub-indices run along the game's X axis, which is editor Y.
    const int anchorX = x - image.sub / type->Width;
    const int anchorY = y - image.sub % type->Width;
    const int datum = image.level - frame->Height;
    bool retainedOutside = false;
    bool changedInside = false;
    for (int sub = 0; sub < type->TileBlockCount; ++sub)
    {
        const auto* part = MapGenTileFrame(*type, sub);
        if (!part)
            continue;
        const int px = anchorX + sub / type->Width;
        const int py = anchorY + sub % type->Width;
        if (!map.IsCoordInMap(px, py))
            continue;
        const auto* replacement = findReplacement(px, py);
        const auto& current = *map.GetCellAt(px, py);
        const int level = datum + part->Height;
        const bool oldMatches = current.TileIndex == image.tile && current.TileSubIndex == sub
            && current.Height == level;
        const bool matches = replacement ? replacement->tile == image.tile && replacement->sub == sub
            && replacement->level == level : oldMatches;
        if (!original && !matches)
        {
            reason = MapGenPatchLocation("tmp_footprint_mismatch", px, py);
            return false;
        }
        retainedOutside |= !replacement && matches;
        changedInside |= replacement && !matches && oldMatches;
    }
    if (original && retainedOutside && changedInside)
    {
        reason = MapGenPatchLocation("selection_splits_existing_tmp", anchorX, anchorY);
        return false;
    }
    return true;
}

template<class Write, class Restore>
bool WriteMapGenTransaction(Write&& write, Restore&& restore, std::string& reason)
{
    try
    {
        write();
    }
    catch (const std::exception& error)
    {
        restore();
        reason = error.what();
        return false;
    }
    catch (...)
    {
        restore();
        reason = "An unexpected error interrupted the map write";
        return false;
    }
    if (!reason.empty())
    {
        restore();
        return false;
    }
    return true;
}

struct GeneratedMap
{
    struct Object { MapCoord coords; std::string type; };
    std::vector<Object> structures, trees;
    std::vector<MapGenCell> cells;
    int stride = 0;
};

MapGenError ApplyGeneratedMap(const GeneratedMap& generator, const MapGenTarget& target,
                              const MapGenSelection* selection, std::string* failureDetail);
