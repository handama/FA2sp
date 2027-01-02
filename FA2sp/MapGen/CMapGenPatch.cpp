#include "CMapGenPatch.h"

#include <algorithm>
#include <memory>
#include <set>
#include <stdexcept>

#include "../Ext/CMapData/Body.h"
#include "../Helpers/STDHelpers.h"

namespace
{
    struct CurveRecord final : MixedRecord
    {
        MapGenCurveHistory history;
        CurveRecord(const MapGenCurve& from, const MapGenCurve& to) : history(from, to) {}
    };

    using Cell = MapGenCell;
    using XY = std::pair<int, int>;

    struct CellEdit
    {
        int x, y, index;
        Cell surface;
        MapGenChanges changes;
        MapGenAppearance before;
    };

    struct ObjectPlacement
    {
        int index;
        const char* type;
    };

    struct MapPatch
    {
        const MapGenTarget& target;
        const MapGenSelection* selection;
        std::vector<int> offsets;
        std::vector<CellEdit> cells;
        std::vector<int> oldTrees;
        std::vector<int> smudges, infantry, units, aircraft, buildings;
        std::vector<ObjectPlacement> trees, structures;

        bool HasChanges() const
        {
            return !trees.empty() || !structures.empty() || std::any_of(cells.begin(), cells.end(),
                [](const CellEdit& edit) { return edit.changes.Any(); });
        }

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

    Cell ReadSurface(CMapDataExt& map, int x, int y)
    {
        const int index = map.GetCoordIndex(x, y);
        const auto& cell = *map.GetCellAt(index);
        const auto* frame = FrameAt(cell.TileIndex, cell.TileSubIndex);
        const WORD overlay = map.GetOverlayAt(index);
        return {cell.TileIndex, cell.TileSubIndex, cell.Height,
                overlay == 0xFFFF ? -1 : overlay, cell.OverlayData, frame ? frame->RampType : 0};
    }

    bool CheckFootprint(CMapDataExt& map, const MapPatch& patch, const CellEdit& edit,
                        const Cell& image, bool original, std::string& reason)
    {
        const auto* type = image.tile >= 0 && image.tile < CMapDataExt::TileDataCount
            ? &CMapDataExt::TileData[image.tile] : nullptr;
        return CheckMapGenFootprint(map, type, edit.x, edit.y, image, original,
            [&](int x, int y) -> const Cell* {
                const auto* replacement = patch.Find(x, y);
                return replacement && replacement->changes.ground ? &replacement->surface : nullptr;
            }, reason);
    }

    bool CheckPatchFootprints(CMapDataExt& map, const MapPatch& patch, std::string& reason)
    {
        for (const auto& edit : patch.cells)
        {
            if (!edit.changes.ground) continue;
            if (patch.selection && !CheckFootprint(map, patch, edit, ReadSurface(map, edit.x, edit.y), true, reason))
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
        std::vector<XY> footprint;
        found->second.VisitFoundation([&](int dx, int dy) { footprint.emplace_back(x + dx, y + dy); });
        return footprint;
    }

    void CollectForRebuild(CMapDataExt& map, MapPatch& patch)
    {
        auto collect = [&](MapObjects::Kind kind, std::vector<int>& result) {
            const auto& pool = MapObjects::Objects(kind);
            for (int slot : pool.Ordered())
            {
                const auto* obj = pool.At(slot);
                if (kind == MapObjects::Kind::Terrain || patch.Find(obj->X, obj->Y))
                    result.push_back(slot);
            }
        };
        collect(MapObjects::Kind::Terrain, patch.oldTrees);
        collect(MapObjects::Kind::Infantry, patch.infantry);
        collect(MapObjects::Kind::Unit, patch.units);
        collect(MapObjects::Kind::Aircraft, patch.aircraft);
        for (int i = static_cast<int>(map.SmudgeDatas.size()) - 1; i >= 0; --i)
        {
            const auto& item = map.SmudgeDatas[i];
            if (patch.Find(item.Y, item.X))
                patch.smudges.push_back(i);
        }
        const auto& buildings = MapObjects::Objects(MapObjects::Kind::Building);
        for (int index : buildings.Ordered())
        {
            const auto& building = *buildings.At(index);
            auto footprint = BuildingFootprint(building.TypeID, building.X, building.Y);
            if (footprint.empty())
                footprint.emplace_back(building.X, building.Y);
            if (std::any_of(footprint.begin(), footprint.end(),
                [&](const XY& pos) { return patch.Find(pos.first, pos.second) != nullptr; }))
                patch.buildings.push_back(index);
        }
    }

    bool PrepareObjects(const GeneratedMap& generator, MapPatch& patch, std::string& reason)
    {
        const auto freeObjectCell = [&](int x, int y) -> const CellEdit* {
            const auto* cell = patch.Find(x, y);
            if (cell && patch.selection && !patch.selection->At(x, y).CanPlaceObjects())
                return nullptr;
            return cell;
        };
        const auto generatedCell = [&](const MapCoord& coords) {
            return freeObjectCell(coords.Y, coords.X);
        };
        std::set<int> occupied;
        for (const auto& building : generator.structures)
        {
            const auto* base = generatedCell(building.coords);
            if (!base)
                continue;
            auto footprint = BuildingFootprint(building.type.c_str(), base->x, base->y);
            if (footprint.empty())
            {
                reason = MapGenPatchLocation("missing_building_foundation", base->x, base->y);
                return false;
            }
            if (patch.selection && std::any_of(footprint.begin(), footprint.end(),
                [&](const XY& pos) { return !freeObjectCell(pos.first, pos.second); }))
                continue;
            for (const auto& [x, y] : footprint)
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
            patch.structures.push_back({base->index, building.type.c_str()});
        }
        for (const auto& tree : generator.trees)
        {
            const auto* cell = generatedCell(tree.coords);
            if (!cell)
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
            patch.trees.push_back({cell->index, tree.type.c_str()});
        }
        return true;
    }

    bool CanAccessCell(CMapDataExt& map, int x, int y)
    {
        const int index = map.GetCoordIndex(x, y);
        const int overlayIndex = y + x * CMapDataExt::X_PLUS_Y_LIMIT;
        return map.CellDatas && index >= 0 && index < map.CellDataCount
            && static_cast<size_t>(index) < CMapDataExt::CellDataExts.size()
            && overlayIndex >= 0 && static_cast<size_t>(overlayIndex) < CMapDataExt::NewOverlay.size()
            && static_cast<size_t>(overlayIndex) < CMapDataExt::NewOverlayData.size();
    }

    bool PreparePatch(CMapDataExt& map, const GeneratedMap& generator,
                      MapPatch& patch, std::string& reason, bool redraw)
    {
        const auto& target = patch.target;
        const int width = target.right - target.left + 1;
        const int height = target.bottom - target.top + 1;
        patch.offsets.assign(static_cast<size_t>(width) * height, -1);
        for (int y = target.top; y <= target.bottom; ++y)
        {
            for (int x = target.left; x <= target.right; ++x)
            {
                if (!target.Contains(x, y) || !map.IsCoordInMap(x, y))
                    continue;
                const auto* before = patch.selection ? &patch.selection->At(x, y) : nullptr;
                if (before && !before->Editable())
                    continue;
                if (x >= generator.stride || y >= generator.stride || !CanAccessCell(map, x, y))
                {
                    reason = MapGenPatchLocation("invalid_map_patch_coordinate", x, y);
                    return false;
                }
                const auto& source = generator.cells[y + x * generator.stride];
                const auto* frame = FrameAt(source.tile, source.sub);
                if (!frame || source.level < 0 || source.level > MapGenMaxEditorLevel)
                {
                    reason = MapGenPatchLocation("invalid_generated_tile", x, y);
                    return false;
                }
                if (before && !redraw && !before->Accepts(source))
                {
                    reason = MapGenPatchLocation("selection_replaces_existing_terrain", x, y);
                    return false;
                }
                // Keep unchanged writable cells available for new object foundations.
                // Only the differences participate in ground validation and writes.
                auto changes = redraw
                    ? MapGenChanges{before->tile != source.tile || before->sub != source.sub || before->level != source.level, false}
                    : before ? before->Changes(source) : MapGenChanges{true, true};
                patch.offsets[patch.Offset(x, y)] = static_cast<int>(patch.cells.size());
                const int index = map.GetCoordIndex(x, y);
                patch.cells.push_back({x, y, index, source, changes, MapGenAppearance(*map.GetCellAt(index))});
                patch.cells.back().surface.ramp = frame->RampType;
            }
        }
        if (!CheckPatchFootprints(map, patch, reason))
            return false;
        if (!patch.selection)
            CollectForRebuild(map, patch);
        return PrepareObjects(generator, patch, reason);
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

    void WritePatch(CMapDataExt& map, const MapPatch& patch,
                    const FString& house)
    {
        for (int index : patch.oldTrees) map.DeleteTerrainData(index);
        for (int index : patch.smudges) map.DeleteSmudgeData(index);
        for (int index : patch.infantry) map.DeleteInfantryData(index);
        for (int index : patch.units) map.DeleteUnitData(index);
        for (int index : patch.buildings) map.DeleteBuildingData(index);
        for (int index : patch.aircraft) map.DeleteAircraftData(index);

        for (const auto& edit : patch.cells)
        {
            if (!edit.changes.Any()) continue;
            auto& dst = *map.GetCellAt(edit.index);
            const auto& src = edit.surface;
            if (!patch.selection)
            {
                dst.Structure = dst.Terrain = dst.Smudge = dst.Unit = dst.Aircraft = -1;
                dst.Infantry[0] = dst.Infantry[1] = dst.Infantry[2] = -1;
                dst.IceGrowth = 0;
            }
            if (edit.changes.ground)
            {
                // Preserve implicit clear land and painted ground under a waypoint.
                if (!patch.selection || !patch.selection->At(edit.x, edit.y).heightOnly)
                {
                    // Do not expose an old variant while smoothing a new image.
                    dst.Flag.AltIndex = 0;
                    dst.TileIndex = static_cast<WORD>(src.tile);
                    dst.TileIndexHiPart = 0;
                    dst.TileSubIndex = static_cast<BYTE>(src.sub);
                }
                dst.Height = static_cast<BYTE>(src.level);
            }
            if (edit.changes.overlay)
            {
                // Generated mineral fields already carry their final smoothed data.
                map.SetNewOverlayAt(edit.x, edit.y, src.overlay >= 0 ? static_cast<WORD>(src.overlay) : 0xFFFF, false);
                if (src.overlay >= 0)
                    map.SetNewOverlayDataAt(edit.x, edit.y, static_cast<BYTE>(src.overlayData), false);
            }
        }
        for (const auto& tree : patch.trees)
            map.SetTerrainData(tree.type, tree.index);
        for (const auto& building : patch.structures)
            map.SetBuildingData(nullptr, building.type, house, building.index, "");
    }
}

MapGenSelection CaptureMapGenSelection(const MapGenTarget& target, bool curve)
{
    auto& map = *CMapDataExt::GetExtension();
    MapGenSelection selection(map.Size.Width, map.Size.Height);
    const bool protectWaypoints = map.IsMultiOnly();
    const int startLimit = curve && protectWaypoints ? CMapDataExt::GetPlayerWaypointLimit() : 0;
    // Only the four dry LAT families are ordinary floor. A flat road,
    // abutment or shore is a retained structure even if it is walkable.
    CINI* theater = CINI::CurrentTheater;
    if (!theater) theater = &CINI::Temperate();
    const int rampBase = theater->GetInteger("General", "RampBase", -1);
    std::set<int> floorSets;
    for (const auto* key : {"RoughTile", "ClearToRoughLat", "SandTile", "ClearToSandLat",
                            "GreenTile", "ClearToGreenLat", "PaveTile", "ClearToPaveLat"})
    {
        const int group = theater->GetInteger("General", key, -1);
        if (group >= 0) floorSets.insert(group);
    }
    selection.ForEach([&](int x, int y) {
        if (!CanAccessCell(map, x, y))
            throw std::runtime_error(MapGenPatchLocation("invalid_map_snapshot_coordinate", x, y));
        const int index = map.GetCoordIndex(x, y);
        auto& cell = *map.GetCellAt(index);
        const int tile = cell.TileIndex == 0xFFFF ? 0 : cell.TileIndex;
        const auto* extra = CMapDataExt::GetColdOrNull(index);
        const bool occupied = (curve && protectWaypoints && cell.Waypoint >= 0)
            || !FrameAt(tile, cell.TileSubIndex) || cell.Height > MapGenMaxEditorLevel
            || CMapDataExt::IsHiddenCell(&cell) || CMapDataExt::HasAnnotation(index)
            || (extra && (!extra->BaseNodes.empty() || !extra->Structures.empty()
                || !extra->Terrains.empty() || !extra->Smudges.empty() || !extra->SmudgeParts.empty()));
        const bool selected = target.Contains(x, y);
        const bool painted = selected && !occupied && tile && !cell.TileSubIndex
            && IsMapGenPaint(CMapDataExt::TileData[tile], floorSets);
        const bool ordinarySlope = selected && !occupied && tile && !cell.TileSubIndex
            && IsMapGenOrdinarySlope(CMapDataExt::TileData[tile], rampBase);
        selection.At(x, y) = MapGenSelection::Entry::Read(cell, map.GetOverlayAt(index),
            selected, occupied, protectWaypoints, painted, ordinarySlope);
    });

    // Include stacked objects and complete foundations, even for anchors outside
    // a sparse selection. Imported custom foundations may omit their own anchor.
    for (const auto& pool : MapObjects::Current())
        for (const int slot : pool.Ordered())
        {
            const auto& obj = *pool.At(slot);
            selection.Occupy(obj.X, obj.Y);
            if (pool.Type() == MapObjects::Kind::Building)
                for (const auto& [x, y] : BuildingFootprint(obj.TypeID, obj.X, obj.Y))
                    selection.Occupy(x, y);
        }
    for (const auto& smudge : map.SmudgeDatas)
        if (!smudge.Flag)
            selection.Occupy(smudge.Y, smudge.X);
    if (startLimit)
    {
        const auto starts = CMapDataExt::ReadPlayerWaypointCells(CINIExt::CurrentDocument());
        for (int id = 0; id < startLimit; ++id)
        {
            const int x = starts[id] / MapFormat::PackedCellBase;
            const int y = starts[id] % MapFormat::PackedCellBase;
            if (!selection.Contains(x, y)) continue;
            selection.Occupy(x, y);
            selection.At(x, y).playerStart = true;
        }
    }
    return selection;
}

bool CMapGenBridge::RestoreCurve(const HistoryRecord* record, bool redo, MapGenCurve& curve)
{
    const auto* saved = dynamic_cast<const CurveRecord*>(record);
    const auto* state = saved ? saved->history.Selection(curve.historySession, redo) : nullptr;
    if (!state) return false;
    try
    {
        auto restored = *state;
        const auto size = CMapData::Instance->Size;
        const int last = size.Width + size.Height - 1;
        restored.snapshot = std::make_shared<MapGenSelection>(CaptureMapGenSelection({1, 1, last, last}, true));
        curve = std::move(restored);
        return true;
    }
    catch (const std::exception&)
    {
        curve.snapshot.reset();
        return false;
    }
}

MapGenError MapGenPublication::Apply(const Completed& job, std::string* failureDetail, MapGenCurve* redraw)
{
    const auto& original = *job.original;
    const auto& target = job.target;
    const auto& generator = job.result;
    const auto& previous = job.previous;
    const auto& receipt = job.receipt;
    const bool wholeMap = job.request.wholeMap;
    auto& map = *CMapDataExt::GetExtension();
    const auto fail = [&](MapGenError error, const std::string& reason) {
        if (failureDetail)
            *failureDetail = reason;
        return error;
    };
    const int last = map.Size.Width + map.Size.Height - 1;
    const MapGenTarget all{1, 1, last, last};
    if ((redraw != nullptr) != previous.has_value() || (redraw != nullptr) != receipt.has_value() ||
        (wholeMap && (redraw || target.mask)) ||
        CaptureMapGenSelection(redraw ? all : target, redraw != nullptr) != original)
        return fail(MapGenError::PatchRejected, "stale_generator_request");

    const auto* selection = wholeMap ? nullptr : &original;
    MapPatch patch{target, selection};
    std::string reason;
    if (redraw)
    {
        if (!selection) return fail(MapGenError::PatchRejected, "missing_curve_snapshot");
        try
        {
            *redraw = receipt->Trace();
            if (MapGenCurveHasStart(*redraw, original)) return MapGenError::PlayerStartBlocked;
            redraw->historySession = previous->historySession;
            receipt->Check(generator, target);
            ValidateMapGenRedraw(generator, *selection, target);
        }
        catch (const std::exception& ex)
        {
            return fail(MapGenError::PatchRejected, ex.what());
        }
    }
    if (!PreparePatch(map, generator, patch, reason, redraw != nullptr))
        return fail(MapGenError::PatchRejected, reason);
    if (!patch.HasChanges())
        return MapGenError::None;

    int flags = 0;
    if (!selection)
        flags = ObjectRecord::Terrain | ObjectRecord::Smudge | ObjectRecord::Building
            | ObjectRecord::Unit | ObjectRecord::Aircraft | ObjectRecord::Infantry;
    else
    {
        if (!patch.trees.empty()) flags |= ObjectRecord::Terrain;
        if (!patch.structures.empty()) flags |= ObjectRecord::Building;
    }
    std::unique_ptr<MixedRecord> record;
    if (redraw && previous) record = std::make_unique<CurveRecord>(*previous, *redraw);
    else record = std::make_unique<MixedRecord>();
    record->record(target.left, target.top, target.right + 1, target.bottom + 1, flags, true);
    map.UndoRedoDatas.reserve(map.UndoRedoDatas.size() + 1);
    const auto house = ResolveHouseName(map.INI);
    const auto write = [&] {
        WritePatch(map, patch, house);
        // Transaction verification below explicitly checks the serialized data.
        if (flags & ObjectRecord::Terrain)
            MapObjects::Flush(MapObjects::Kind::Terrain);
        for (const auto& edit : patch.cells)
        {
            if (!edit.changes.Any()) continue;
            const auto actual = ReadSurface(map, edit.x, edit.y);
            const int tile = actual.tile == 0xFFFF ? 0 : actual.tile;
            if (tile != edit.surface.tile || actual.sub != edit.surface.sub || actual.level != edit.surface.level
                || (edit.changes.ground && CMapDataExt::IsBridgeTerrainTile(tile) && map.GetCellAt(edit.index)->Flag.AltIndex != 0)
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

        // Validate the CLI output before normalizing its display tiles.
        // Keep both passes inside the same undo record as the patch.
        if (patch.selection)
        {
            std::vector<BYTE> mask(map.CellDataCount);
            for (const auto& edit : patch.cells)
                if (const auto& old = patch.selection->At(edit.x, edit.y);
                    !old.heightOnly && (redraw ? !redraw->cells.contains({edit.x, edit.y})
                                                : !old.tile || old.painted || old.ordinarySlope))
                    mask[edit.index] = 1;
            CMapDataExt::SmoothLAT(mask);
            CMapDataExt::SmoothWater(mask);
        }
        for (const auto& edit : patch.cells)
        {
            auto& cell = *map.GetCellAt(edit.index);
            const bool smoothed = cell.TileIndex != edit.surface.tile || cell.TileSubIndex != edit.surface.sub;
            if ((!selection || !selection->At(edit.x, edit.y).heightOnly)
                && (edit.changes.ground || smoothed || cell.Flag.AltIndex != edit.before.alt)
                && cell.TileIndex < CMapDataExt::TileDataCount)
            {
                const auto& tile = CMapDataExt::TileData[cell.TileIndex];
                cell.Flag.AltIndex = edit.before.FinalAlt(cell, selection != nullptr,
                    CMapDataExt::IsBridgeTerrainTile(cell.TileIndex), tile.AltTypeCount,
                    [](int first, int past) { return STDHelpers::RandomSelectInt(first, past); });
            }
            if (edit.changes.Any() || smoothed || cell.Flag.AltIndex != edit.before.alt)
                map.UpdateMapPreviewAt(edit.x, edit.y);
        }
        if (redraw)
        {
            // Snapshot after local LAT and water normalization, while rollback
            // is still possible if the effective edit disappeared.
            redraw->snapshot = std::make_shared<MapGenSelection>(
                CaptureMapGenSelection({1, 1, last, last}, true));
            selection->ForEach([&](int x, int y) {
                const auto& before = selection->At(x, y);
                const auto& after = redraw->snapshot->At(x, y);
                if (!target.Contains(x, y) && before != after)
                    throw std::runtime_error(MapGenPatchLocation("curve_finish_outside_scope", x, y));
                if (!redraw->cells.contains({x, y})) return;
                const auto& sealed = generator.cells.at(y + x * generator.stride);
                if (after.tile != sealed.tile || after.sub != sealed.sub || after.level != sealed.level)
                    throw std::runtime_error(MapGenPatchLocation("curve_finish_changed_native_frame", x, y));
            });
            if (*redraw->snapshot == *selection)
                reason = "curve_unchanged";
        }
    };
    if (!WriteMapGenTransaction(write, [&] { record->recover(); }, reason))
        return fail(MapGenError::PatchFailed, reason);

    CMapDataExt::CommitMixedRecord(std::move(record));
    return MapGenError::None;
}
