#pragma once

#include "CMapGenBridge.h"

#include <CMapData.h>
#include <CTileTypeClass.h>
#include <algorithm>
#include <exception>
#include <optional>
#include "../Miscs/Hooks.INI.h"

struct MapGenTarget
{
    int left;
    int top;
    int right;
    int bottom;
    // Generator X/Y offsets, in the map file's coordinate order.
    int dx;
    int dy;

    bool Contains(int x, int y) const
    {
        return x >= left && x <= right && y >= top && y <= bottom;
    }
};

// Terrain keys encode editor coordinates, independently of CTerrainData's
// historical Y/X field order. Clear the saved source before rebuilding caches.
inline std::vector<ppmfc::CString> FindMapGenTerrainKeys(CINI& ini, int x1, int y1, int x2, int y2)
{
    std::vector<ppmfc::CString> keys;
    auto* section = ini.GetSection("Terrain");
    if (!section)
        return keys;
    for (const auto& [key, value] : section->GetEntities())
    {
        char* end = nullptr;
        const long encoded = std::strtol(key.GetString(), &end, 10);
        if (end == key.GetString() || *end || encoded < 0)
            continue;
        const int x = encoded / 1000;
        const int y = encoded % 1000;
        if (x >= x1 && x <= x2 && y >= y1 && y <= y2)
            keys.push_back(key);
    }
    return keys;
}

inline void RemoveMapGenTerrain(CINIExt& ini, const std::vector<ppmfc::CString>& keys, bool wholeMap)
{
    if (wholeMap)
        ini.DeleteSection("Terrain");
    else
        for (const auto& key : keys)
            ini.DeleteKey("Terrain", key);
}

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

inline constexpr int MapGenMaxEditorLevel = 14;

inline int MapGenSelectionLevelOffset(const MapGenConnections::Snapshot& scene)
{
    using namespace MapGenConnections;
    constexpr XY directions[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const auto isFlat = [&](const Cell& cell) {
        return cell.ramp == 0 && !scene.shapes.contains(cell.tile) && !scene.roadShapes.contains(cell.tile);
    };
    std::optional<int> offset;
    int lowest = MapGenMaxEditorLevel;
    int highest = 0;
    for (const auto& [point, cell] : scene.cells)
    {
        if (cell.locked)
            continue;
        lowest = (std::min)(lowest, cell.level);
        highest = (std::max)(highest, cell.level);
        for (const auto& direction : directions)
        {
            const auto neighbor = scene.cells.find({point.first + direction.first, point.second + direction.second});
            if (neighbor == scene.cells.end() || !neighbor->second.locked)
                continue;
            const auto& edge = neighbor->second;
            const int difference = edge.level - cell.level;
            if (!isFlat(cell) || !isFlat(edge) || (offset && *offset != difference))
                return 0;
            offset = difference;
        }
    }
    if (!offset || lowest + *offset < 0 || highest + *offset > MapGenMaxEditorLevel)
        return 0;
    return *offset;
}

inline const CTileBlockClass* MapGenTileFrame(const CTileTypeClass& image, int sub)
{
    if (!image.TileBlockDatas || sub < 0 || sub >= image.TileBlockCount
        || sub >= static_cast<int>(image.Width) * image.Height)
        return nullptr;
    const auto& frame = image.TileBlockDatas[sub];
    return frame.ImageData ? &frame : nullptr;
}

template<class FindReplacement>
bool CheckMapGenFootprint(CMapData& map, const CTileTypeClass* type, int x, int y,
                          const MapGenConnections::Cell& image, bool original,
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

MapGenError ApplyGeneratedMap(const RandomMapGenerator& generator, const MapGenRequest& request,
                              const MapGenTarget& target, std::string* failureDetail);
