#include "CMapGenPatch.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <set>

#include "../Ext/CMapData/Body.h"
#include "../Logger.h"

namespace
{
    using MapGenConnections::Cell;
    using MapGenConnections::XY;

    struct CellEdit
    {
        int x, y, index;
        Cell surface;
    };

    struct ObjectPlacement
    {
        int index;
        const char* type;
    };

    struct WaypointPlacement
    {
        int id;
        int packedCell;
        int index;
    };

    struct MapPatch
    {
        const MapGenTarget& target;
        std::vector<int> offsets;
        std::vector<CellEdit> cells;
        std::vector<ppmfc::CString> terrainKeys;
        std::vector<std::pair<ppmfc::CString, int>> oldWaypoints;
        std::vector<WaypointPlacement> waypoints;
        std::vector<int> oldTrees;
        std::vector<int> smudges, infantry, units, aircraft, buildings;
        std::vector<ObjectPlacement> trees, structures;
        std::vector<std::vector<XY>> keptFoundations, removedFoundations, newFoundations;

        int Offset(int x, int y) const
        {
            return x - target.left + (y - target.top) * (target.right - target.left + 1);
        }

        const CellEdit* Find(int x, int y) const
        {
            if (!target.Contains(x, y))
                return nullptr;
            const int offset = offsets[Offset(x, y)];
            return offset >= 0 ? &cells[offset] : nullptr;
        }
    };

    const CTileBlockClass* FrameAt(int tile, int sub)
    {
        if (tile < 0 || tile >= CMapDataExt::TileDataCount)
            return nullptr;
        return MapGenTileFrame(CMapDataExt::TileData[tile], sub);
    }

    Cell ReadSurface(CMapDataExt& map, int x, int y, int greenTile)
    {
        const int index = map.GetCoordIndex(x, y);
        const auto& cell = *map.GetCellAt(index);
        const auto* frame = FrameAt(cell.TileIndex, cell.TileSubIndex);
        const WORD overlay = map.GetOverlayAt(index);
        return {cell.TileIndex, cell.TileSubIndex, cell.Height, frame ? frame->RampType : 0,
                false, cell.TileIndex == greenTile, false,
                overlay == 0xFFFF ? -1 : overlay, cell.OverlayData};
    }

    bool SameFrame(const Cell& cell, int tile, int sub, int level)
    {
        return cell.tile == tile && cell.sub == sub && cell.level == level;
    }

    bool CheckFootprint(CMapDataExt& map, const MapPatch& patch, const CellEdit& edit,
                        const Cell& image, bool original, std::string& reason)
    {
        const auto* type = image.tile >= 0 && image.tile < CMapDataExt::TileDataCount
            ? &CMapDataExt::TileData[image.tile] : nullptr;
        return CheckMapGenFootprint(map, type, edit.x, edit.y, image, original,
            [&](int x, int y) -> const Cell* {
                const auto* replacement = patch.Find(x, y);
                return replacement ? &replacement->surface : nullptr;
            }, reason);
    }

    bool CheckPatchFootprints(CMapDataExt& map, const MapPatch& patch, bool selection, std::string& reason)
    {
        for (const auto& edit : patch.cells)
        {
            if (selection && !CheckFootprint(map, patch, edit, ReadSurface(map, edit.x, edit.y, -1), true, reason))
                return false;
            if (!CheckFootprint(map, patch, edit, edit.surface, false, reason))
                return false;
        }
        return true;
    }

    std::vector<XY> BuildingFootprint(const char* name, int x, int y)
    {
        const int type = CMapDataExt::GetBuildingTypeIndex(name);
        const auto found = CMapDataExt::BuildingDataExts.find(type);
        if (type < 0 || found == CMapDataExt::BuildingDataExts.end())
            return {};
        const auto& data = found->second;
        std::vector<XY> footprint;
        if (data.IsCustomFoundation())
        {
            for (const auto& block : *data.Foundations)
                footprint.emplace_back(y + block.X, x + block.Y);
        }
        else
        {
            for (int dy = 0; dy < data.Width; ++dy)
                for (int dx = 0; dx < data.Height; ++dx)
                    footprint.emplace_back(y + dy, x + dx);
        }
        return footprint;
    }

    bool PrepareObjects(CMapDataExt& map, const RandomMapGenerator& generator,
                        const MapGenRequest& request, MapPatch& patch, std::string& reason)
    {
        const auto& target = patch.target;
        if (!request.wholeMap)
            patch.terrainKeys = FindMapGenTerrainKeys(map.INI, target.left, target.top,
                                                    target.right, target.bottom);
        for (int i = 0; i < map.TerrainDatas.size(); ++i)
        {
            const auto& tree = map.TerrainDatas[i];
            if (!tree.Flag && (request.wholeMap || patch.Find(tree.Y, tree.X)))
                patch.oldTrees.push_back(i);
        }
        for (int i = static_cast<int>(map.SmudgeDatas.size()) - 1; i >= 0; --i)
        {
            const auto& item = map.SmudgeDatas[i];
            if (patch.Find(item.Y, item.X))
                patch.smudges.push_back(i);
        }
        for (int i = static_cast<int>(map.InfantryDatas.size()) - 1; i >= 0; --i)
        {
            const auto& item = map.InfantryDatas[i];
            if (patch.Find(std::atoi(item.X), std::atoi(item.Y)))
                patch.infantry.push_back(i);
        }
        for (int i = static_cast<int>(map.UnitDatas.size()) - 1; i >= 0; --i)
        {
            const auto& item = map.UnitDatas[i];
            if (patch.Find(std::atoi(item.X), std::atoi(item.Y)))
                patch.units.push_back(i);
        }
        const auto& buildingIndices = CMapDataExt::StructureIndexMap;
        const auto& buildings = CMapDataExt::BuildingRenderDatasFix;
        for (int index = static_cast<int>(buildingIndices.size()) - 1; index >= 0; --index)
        {
            const int iniIndex = buildingIndices[index];
            if (iniIndex < 0 || static_cast<size_t>(iniIndex) >= buildings.size())
                continue;
            const auto& building = buildings[iniIndex];
            auto footprint = BuildingFootprint(building.ID, building.X, building.Y);
            if (footprint.empty())
                footprint.emplace_back(building.Y, building.X);
            bool inside = false, outside = false;
            for (const auto& [y, x] : footprint)
            {
                if (patch.Find(x, y))
                    inside = true;
                else if (map.IsCoordInMap(x, y))
                    outside = true;
            }
            if (inside && outside)
            {
                reason = MapGenPatchLocation("selection_splits_existing_building", building.X, building.Y);
                return false;
            }
            if (inside)
            {
                patch.buildings.push_back(index);
                patch.removedFoundations.push_back(std::move(footprint));
            }
            else
                patch.keptFoundations.push_back(std::move(footprint));
        }

        const auto generatedCell = [&](const CellStruct& coords) {
            return patch.Find(coords.Y + target.dy, coords.X + target.dx);
        };
        std::set<int> occupied;
        for (const auto& building : generator.GetStructures())
        {
            const auto* base = generatedCell(building.coords);
            if (!base || !building.typeName || !building.ShouldExport(request.withTech))
                continue;
            auto footprint = BuildingFootprint(building.typeName, base->x, base->y);
            if (footprint.empty())
            {
                reason = MapGenPatchLocation("missing_building_foundation", base->x, base->y);
                return false;
            }
            for (const auto& [y, x] : footprint)
            {
                const auto* cell = patch.Find(x, y);
                if (!cell)
                {
                    reason = MapGenPatchLocation("generated_building_crosses_boundary", x, y);
                    return false;
                }
                if (cell->surface.ramp != 0 || cell->surface.level != base->surface.level
                    || !occupied.insert(cell->index).second)
                {
                    reason = MapGenPatchLocation("invalid_building_foundation", x, y);
                    return false;
                }
            }
            patch.structures.push_back({base->index, building.typeName});
            patch.newFoundations.push_back(std::move(footprint));
        }
        for (const auto& tree : generator.GetTerrainObjects())
        {
            const auto* cell = generatedCell(tree.coords);
            if (!cell || !tree.typeName)
                continue;
            if (cell->y >= 1000)
            {
                reason = MapGenPatchLocation("unencodable_terrain_coordinate", cell->x, cell->y);
                return false;
            }
            if (!occupied.insert(cell->index).second)
            {
                reason = MapGenPatchLocation("terrain_object_overlaps_occupied_cell", cell->x, cell->y);
                return false;
            }
            patch.trees.push_back({cell->index, tree.typeName});
        }
        return true;
    }

    bool CheckSelection(CMapDataExt& map, const RandomMapGenerator& generator,
                        MapPatch& patch, std::string& reason)
    {
        auto before = generator.CaptureTerrainConnections();
        before.cells.clear();
        before.foundations = patch.keptFoundations;
        before.foundations.insert(before.foundations.end(), patch.removedFoundations.begin(),
                                  patch.removedFoundations.end());
        for (int y = 1; y < map.MapWidthPlusHeight; ++y)
        {
            for (int x = 1; x < map.MapWidthPlusHeight; ++x)
            {
                if (!map.IsCoordInMap(x, y))
                    continue;
                auto surface = ReadSurface(map, x, y, before.beachTile);
                surface.locked = patch.Find(x, y) == nullptr;
                before.cells.emplace(XY{y, x}, surface);
            }
        }
        auto after = before;
        after.foundations = patch.keptFoundations;
        after.foundations.insert(after.foundations.end(), patch.newFoundations.begin(),
                                 patch.newFoundations.end());
        for (const auto& cell : patch.cells)
            after.cells.at({cell.y, cell.x}) = cell.surface;

        // A flat seam can establish a common datum for the entire selection.
        // Translate complete pieces together, then validate the result to be written.
        if (const int offset = MapGenSelectionLevelOffset(after))
        {
            for (auto& cell : patch.cells)
            {
                cell.surface.level += offset;
                after.cells.at({cell.y, cell.x}).level = cell.surface.level;
            }
            Logger::Debug("[MapGen] selection datum shift=%+d\n", offset);
        }
        if (!CheckPatchFootprints(map, patch, true, reason))
            return false;

        MapGenConnections::Issue failure;
        if (MapGenConnections::ValidateSelectionTerrain(before, after, failure))
            return true;

        reason = failure.code.empty() ? "Selection breaks a checked terrain structure"
            : MapGenPatchLocation(failure.code.c_str(), failure.y, failure.x);
        return false;
    }

    bool PrepareStartingContent(CMapDataExt& map, const RandomMapGenerator& generator,
                                const MapGenRequest& request, MapPatch& patch, std::string& reason)
    {
        const auto& target = patch.target;
        for (const auto& area : generator.GetStartingAreas()) for (const auto& cell : area) {
            const int x = cell.second+target.dy, y = cell.first+target.dx;
            const auto* edit = patch.Find(x,y);
            if (!edit) {
                reason = MapGenPatchLocation("starting_area_crosses_selection",x,y);
                return false;
            }
        }
        const auto& starts = generator.GetStartingPoints();
        if (starts.empty() || !map.IsMultiOnly()) return true;

        std::array<bool,MapGenControls::MaximumPlayers> taken{};
        std::set<int> keptCells;
        if (auto* section = map.INI.GetSection("Waypoints")) {
            for (const auto& [key,value] : section->GetEntities()) {
                char* end = nullptr;
                const char* name = key.GetString();
                const long id = std::strtol(name,&end,10);
                const int packed = std::atoi(value.GetString());
                const bool player = end != name && !*end && id >= 0 && id < MapGenControls::MaximumPlayers;
                if (player && (request.wholeMap || patch.Find(packed/1000,packed%1000))) {
                    patch.oldWaypoints.emplace_back(key,packed);
                    continue;
                }
                if (player) taken[id] = true;
                keptCells.insert(packed);
            }
        }
        for (const auto& start : starts) {
            const int x = start.coords.Y+target.dy, y = start.coords.X+target.dx;
            const auto* edit = patch.Find(x,y);
            const int packed = 1000*x+y;
            const auto id = std::find(taken.begin(),taken.end(),false);
            if (!edit || y >= 1000 || keptCells.count(packed) || id == taken.end()) {
                reason = MapGenPatchLocation("starting_waypoint_slot_or_position_unavailable",x,y);
                return false;
            }
            *id = true;
            patch.waypoints.push_back({static_cast<int>(id-taken.begin()),packed,edit->index});
        }
        return true;
    }

    bool PreparePatch(CMapDataExt& map, const RandomMapGenerator& generator,
                      const MapGenRequest& request, MapPatch& patch, std::string& reason)
    {
        const auto& target = patch.target;
        const int width = target.right - target.left + 1;
        const int height = target.bottom - target.top + 1;
        patch.offsets.assign(static_cast<size_t>(width) * height, -1);
        for (int y = target.top; y <= target.bottom; ++y)
        {
            for (int x = target.left; x <= target.right; ++x)
            {
                if (!map.IsCoordInMap(x, y))
                    continue;
                const auto* source = generator.GetCellAt(y - target.dx, x - target.dy);
                const int index = map.GetCoordIndex(x, y);
                const int overlayIndex = y + x * CMapDataExt::X_PLUS_Y_LIMIT;
                if (!source || index < 0 || index >= map.CellDataCount || !map.GetCellAt(index)
                    || static_cast<size_t>(index) >= CMapDataExt::CellDataExts.size()
                    || overlayIndex < 0 || static_cast<size_t>(overlayIndex) >= CMapDataExt::NewOverlay.size()
                    || static_cast<size_t>(overlayIndex) >= CMapDataExt::NewOverlayData.size())
                {
                    reason = MapGenPatchLocation("invalid_map_patch_coordinate", x, y);
                    return false;
                }
                const auto* frame = FrameAt(source->IsoTileTypeIndex, source->Height);
                const int overlay = source->OverlayTypeIndex >= 0 ? source->OverlayTypeIndex : -1;
                if (overlay >= 0xFFFF || source->Level < 0 || source->Level > MapGenMaxEditorLevel)
                {
                    reason = MapGenPatchLocation("invalid_ground_or_overlay", x, y);
                    return false;
                }
                const auto& dst = *map.GetCellAt(index);
                if (dst.Aircraft >= 0)
                    patch.aircraft.push_back(dst.Aircraft);
                patch.offsets[patch.Offset(x, y)] = static_cast<int>(patch.cells.size());
                patch.cells.push_back({x, y, index, {source->IsoTileTypeIndex, source->Height,
                    source->Level, frame ? frame->RampType : 0, false,
                    source->IsoTileTypeIndex == generator.GetGreenTileDebug(), false, overlay,
                    source->OverlayData}});
            }
        }
        if (patch.cells.empty())
        {
            reason = "The selection contains no editable map cells";
            return false;
        }
        std::sort(patch.aircraft.begin(), patch.aircraft.end(), std::greater<>());
        patch.aircraft.erase(std::unique(patch.aircraft.begin(), patch.aircraft.end()), patch.aircraft.end());
        if (request.wholeMap && !CheckPatchFootprints(map, patch, false, reason))
            return false;
        if (!PrepareObjects(map, generator, request, patch, reason)
            || !PrepareStartingContent(map, generator, request, patch, reason))
            return false;
        return request.wholeMap || CheckSelection(map, generator, patch, reason);
    }

    FString ResolveHouseName(CINI& ini)
    {
        const auto* neutral = "Neutral";
        auto* section = ini.GetSection("Houses");
        if (!section)
            return neutral;
        FString first;
        bool hasNeutral = false;
        for (const auto& [key, value] : section->GetEntities())
        {
            const char* name = value.GetString();
            if (!name || !*name)
                continue;
            if (first.empty())
                first = name;
            if (_stricmp(name, "Neutral House") == 0)
                return name;
            hasNeutral |= _stricmp(name, neutral) == 0;
        }
        return hasNeutral || first.empty() ? FString(neutral) : first;
    }

    void WritePatch(CMapDataExt& map, const MapGenRequest& request, const MapPatch& patch,
                    const FString& house)
    {
        auto& document = CINIExt::CurrentDocument();
        RemoveMapGenTerrain(document, patch.terrainKeys, request.wholeMap);
        for (int index : patch.oldTrees) map.DeleteTerrainData(index);
        for (int index : patch.smudges) map.DeleteSmudgeData(index);
        for (int index : patch.infantry) map.DeleteInfantryData(index);
        for (int index : patch.units) map.DeleteUnitData(index);
        for (int index : patch.buildings) map.DeleteBuildingData(index);
        for (int index : patch.aircraft) map.DeleteAircraftData(index);

        for (const auto& edit : patch.cells)
        {
            auto& dst = *map.GetCellAt(edit.index);
            const auto& src = edit.surface;
            dst.Structure = dst.Terrain = dst.Smudge = dst.Unit = dst.Aircraft = -1;
            dst.Infantry[0] = dst.Infantry[1] = dst.Infantry[2] = -1;
            dst.TileIndex = static_cast<WORD>(src.tile);
            dst.TileIndexHiPart = 0;
            dst.TileSubIndex = static_cast<BYTE>(src.sub);
            if (CMapDataExt::IsBridgeTerrainTile(src.tile))
                dst.Flag.AltIndex = 0;
            dst.Height = static_cast<BYTE>(src.level);
            dst.IceGrowth = 0;
            map.SetNewOverlayAt(edit.x, edit.y, src.overlay >= 0 ? static_cast<WORD>(src.overlay) : 0xFFFF, false);
            if (src.overlay >= 0)
                map.SetNewOverlayDataAt(edit.x, edit.y, static_cast<BYTE>(src.overlayData), false);
        }
        // Generated mineral fields already carry their final smoothed data.
        // Smoothing against the live map here would change the player budgets.
        for (const auto& edit : patch.cells)
            map.UpdateMapPreviewAt(edit.x, edit.y);
        // Native placement fills TerrainDatas and the cell reference. Keep
        // the INI row alongside it for writeback and undo.
        for (const auto& tree : patch.trees)
        {
            map.SetTerrainData(tree.type, tree.index);
            WriteMapGenTerrain(document, map.GetXFromCoordIndex(tree.index),
                              map.GetYFromCoordIndex(tree.index), tree.type);
        }
        for (const auto& building : patch.structures)
            map.SetBuildingData(nullptr, building.type, house, building.index, "");

        CMapDataExt::UpdateFieldStructureData_Optimized();
        map.UpdateFieldUnitData(false);
        map.UpdateFieldInfantryData(false);
        map.UpdateFieldAircraftData(false);

        if (!patch.waypoints.empty()) {
            for (const auto& old : patch.oldWaypoints) document.DeleteKey("Waypoints",old.first);
            for (const auto& wp : patch.waypoints) {
                const auto key = std::to_string(wp.id), value = std::to_string(wp.packedCell);
                document.WriteString("Waypoints",key.c_str(),value.c_str());
            }
            map.UpdateFieldWaypointData(false);
            for (const auto& old : patch.oldWaypoints) {
                const int x = old.second/1000, y = old.second%1000;
                for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy)
                    if (CMapDataExt::IsInMapPreviewRect(x+dx,y+dy)) map.UpdateMapPreviewAt(x+dx,y+dy);
            }
        }
    }
}

MapGenError ApplyGeneratedMap(const RandomMapGenerator& generator, const MapGenRequest& request,
                              const MapGenTarget& target, std::string* failureDetail)
{
    auto& map = *CMapDataExt::GetExtension();
    const auto fail = [&](MapGenError error, const std::string& reason) {
        Logger::Error("[MapGen] writeback refused: %s\n", reason.c_str());
        if (failureDetail)
            *failureDetail = reason;
        return error;
    };
    MapPatch patch{target};
    std::string reason;
    Logger::Debug("[MapGen] preflight whole=%d bounds=(%d,%d)-(%d,%d)\n",
                  request.wholeMap ? 1 : 0, target.left, target.top, target.right, target.bottom);
    if (!PreparePatch(map, generator, request, patch, reason))
        return fail(MapGenError::PatchRejected, reason);

    const int flags = ObjectRecord::Terrain | ObjectRecord::Smudge | ObjectRecord::Building
        | ObjectRecord::Unit | ObjectRecord::Aircraft | ObjectRecord::Infantry
        | (patch.waypoints.empty() ? 0 : ObjectRecord::Waypoint);
    auto record = std::make_unique<MixedRecord>();
    record->record(target.left, target.top, target.right + 1, target.bottom + 1, flags, true);
    map.UndoRedoDatas.reserve(map.UndoRedoDatas.size() + 1);
    const auto house = ResolveHouseName(map.INI);
    const auto write = [&] {
        WritePatch(map, request, patch, house);
        for (const auto& edit : patch.cells)
        {
            const auto actual = ReadSurface(map, edit.x, edit.y, -1);
            if (!SameFrame(actual, edit.surface.tile, edit.surface.sub, edit.surface.level)
                || (CMapDataExt::IsBridgeTerrainTile(actual.tile) && map.GetCellAt(edit.index)->Flag.AltIndex != 0)
                || actual.overlay != edit.surface.overlay
                || (actual.overlay >= 0 && actual.overlayData != edit.surface.overlayData))
            {
                reason = MapGenPatchLocation("map_write_mismatch", edit.x, edit.y);
                return;
            }
        }
        for (const auto& tree : patch.trees)
        {
            const int x = map.GetXFromCoordIndex(tree.index);
            const int y = map.GetYFromCoordIndex(tree.index);
            const int terrainIndex = map.GetCellAt(tree.index)->Terrain;
            const auto* terrain = terrainIndex >= 0 && terrainIndex < map.TerrainDatas.size()
                ? &map.TerrainDatas[terrainIndex] : nullptr;
            if (!terrain || terrain->Flag || terrain->Y != x || terrain->X != y
                || _stricmp(terrain->TypeID.GetString(), tree.type) != 0
                || !MatchesMapGenTerrain(map.INI, x, y, tree.type))
            {
                reason = MapGenPatchLocation("terrain_object_write_mismatch", x, y);
                return;
            }
        }
        for (const auto& waypoint : patch.waypoints) {
            const auto key = std::to_string(waypoint.id);
            if (map.INI.GetInteger("Waypoints",key.c_str(),-1) == waypoint.packedCell
                && map.GetCellAt(waypoint.index)->Waypoint >= 0) continue;
            reason = "The generated starting waypoint could not be written";
            return;
        }
        const auto& placed = CMapDataExt::BuildingRenderDatasFix;
        for (const auto& building : patch.structures)
        {
            const int x = map.GetXFromCoordIndex(building.index);
            const int y = map.GetYFromCoordIndex(building.index);
            const auto matches = [x, y, &building](const BuildingRenderData& actual) {
                return actual.X == x && actual.Y == y && _stricmp(actual.ID.c_str(), building.type) == 0;
            };
            if (std::none_of(placed.begin(), placed.end(), matches))
            {
                reason = MapGenPatchLocation("building_write_mismatch", x, y);
                return;
            }
        }
    };
    if (!WriteMapGenTransaction(write, [&] { record->recover(); }, reason))
        return fail(MapGenError::PatchFailed, reason);

    CMapDataExt::CommitMixedRecord(std::move(record));
    Logger::Debug("[MapGen] wrote %d cells\n", static_cast<int>(patch.cells.size()));
    return MapGenError::None;
}
