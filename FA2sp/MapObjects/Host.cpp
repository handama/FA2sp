#include "../Ext/CMapData/Body.h"
#include "../LogicObjects/LogicHost.h"
#include "../Ext/CFinalSunDlg/Body.h"
#include "../Ext/CTileSetBrowserFrame/TabPages/MapObjectList.h"
#include "../Miscs/Hooks.INI.h"
#include "Host.h"
#include "CellLayers.h"

namespace MapObjects
{
    namespace
    {
        using Map = CMapDataExt;
        bool rebuilding = false;
        struct DisplayChanges
        {
            unsigned Depth = 0;
            bool Overlay = false;
            bool Lamps = false;
            std::vector<int> Cells;
        };
        DisplayChanges pending;
        struct FacingPreview
        {
            Kind Type;
            Handle Id;
            Data Preview;
        };
        std::optional<FacingPreview> preview;

        int Cell(int x, int y)
        {
            const auto& map = CMapData::Instance();
            if (x < 0 || y < 0 || x >= map.MapWidthPlusHeight || y >= map.MapWidthPlusHeight) return -1;
            const int pos = x + y * map.MapWidthPlusHeight;
            return pos < map.CellDataCount ? pos : -1;
        }

        void RedrawCell(int x, int y)
        {
            auto& map = CMapData::Instance();
            if (Map::SkipUpdateMinimap || !map.IsCoordInMap(x, y)) return;
            if (pending.Depth) pending.Cells.push_back(map.GetCoordIndex(x, y));
            else map.UpdateMapPreviewAt(x, y);
        }

        void AddToStack(std::vector<std::pair<short, short>>& stack, Kind kind, const Object& obj, short type)
        {
            const auto& pool = Objects(kind);
            auto it = stack.end();
            while (it != stack.begin())
            {
                const auto* other = pool.At(it[-1].first);
                if (!other || other->Placement <= obj.Placement) break;
                --it;
            }
            stack.emplace(it, static_cast<short>(obj.Id.Slot), type);
        }

        void ProjectBuilding(int slot, const Object& obj, bool add, bool unchangedShape = false)
        {
            auto& map = CMapData::Instance();
            auto& render = Map::BuildingRenderDatasFix;
            if (slot >= static_cast<int>(render.size()))
                render.resize(slot + 1);
            const auto index = Map::GetBuildingTypeIndex(obj.TypeID);
            const auto& shape = Map::BuildingDataExts[index];
            if (add) render[slot].Load(obj, Map::GetHouseRemapColor(obj.House));
            auto visit = [&](int dx, int dy) {
                const int x = obj.X + dx, y = obj.Y + dy;
                const int pos = Cell(x, y);
                if (pos < 0) return;
                if (unchangedShape)
                {
                    RedrawCell(x, y);
                    return;
                }
                auto& cell = map.CellDatas[pos];
                auto& cold = Map::GetCold(pos);
                if (add)
                {
                    AddToStack(cold.Structures, Kind::Building, obj, index);
                    cell.Structure = cold.Structures.back().first;
                    cell.TypeListIndex = cold.Structures.back().second;
                }
                else
                {
                    cold.Structures_erase(slot);
                    if (cell.Structure == slot)
                    {
                        cell.Structure = cold.Structures.empty() ? -1 : cold.Structures.back().first;
                        cell.TypeListIndex = cold.Structures.empty() ? -1 : cold.Structures.back().second;
                    }
                    Map::PruneColdIfEmpty(pos);
                }
                RedrawCell(x, y);
            };
            if (Cell(obj.X, obj.Y) >= 0) shape.VisitFoundation(visit);
            if (!add)
            {
                render[slot] = {};
                Map::BuildingCenterCoords.erase(slot);
            }
            else if (!unchangedShape && ExtConfigs::InGameDisplay_RemapableOverlay &&
                Cell(obj.X, obj.Y) >= 0 && !Variables::RulesMap.GetBool(obj.TypeID, "Wall"))
                Map::BuildingCenterCoords[slot] = {obj.X + shape.Height / 2, obj.Y + shape.Width / 2};
        }

        // FA2 directly indexes these two host-owned vectors. They are projections
        // with holes, updated only for the slot being edited.
        void ProjectHostVector(Kind kind, int slot, const Object* obj)
        {
            auto& map = CMapData::Instance();
            if (kind == Kind::Infantry)
            {
                auto& list = map.InfantryDatas;
                if (slot >= static_cast<int>(list.size()))
                {
                    CInfantryData empty{};
                    empty.Flag = true;
                    list.resize(slot + 1, empty);
                }
                if (obj) ToHost(*obj, list[slot]);
                else list[slot].Flag = true;
            }
            if (kind == Kind::Terrain)
            {
                auto& list = map.TerrainDatas;
                if (slot >= static_cast<int>(list.size()))
                {
                    CTerrainData empty{};
                    empty.Flag = true;
                    list.resize(slot + 1, empty);
                }
                auto& dst = list[slot];
                dst.Flag = !obj;
                if (!obj) return;
                dst.TypeID = obj->TypeID.c_str();
                dst.Y = obj->X;
                dst.X = obj->Y;
            }
        }

        void ProjectCell(Kind kind, int slot, const Object& obj, bool add)
        {
            auto& map = CMapData::Instance();
            if (kind == Kind::Building)
            {
                ProjectBuilding(slot, obj, add);
                return;
            }
            const int pos = Cell(obj.X, obj.Y);
            if (pos < 0) return;
            auto& cell = map.CellDatas[pos];
            const auto& pool = Objects(kind);
            const int sub = InfantrySlot(obj.SubCell);
            auto update = [&](short& ref) {
                if (!add && ref != slot) return;
                ref = -1;
                const auto& occupants = pool.AtCell(obj.X, obj.Y);
                for (auto it = occupants.rbegin(); it != occupants.rend(); ++it)
                {
                    if ((!add && *it == slot) || *it > SHRT_MAX) continue;
                    if (kind == Kind::Infantry && InfantrySlot(pool.At(*it)->SubCell) != sub) continue;
                    ref = *it;
                    break;
                }
            };
            switch (kind)
            {
            case Kind::Unit: update(cell.Unit); break;
            case Kind::Aircraft: update(cell.Aircraft); break;
            case Kind::Infantry:
                if (sub >= 0) update(cell.Infantry[sub]);
                break;
            case Kind::CellTag: update(cell.CellTag); return;
            case Kind::Waypoint:
                if (map.IsCoordInMap(obj.X, obj.Y)) update(cell.Waypoint);
                if (!rebuilding && !Map::SkipUpdateMinimap) Map::RedrawWaypointAt(obj.PackedCell());
                return;
            case Kind::Terrain:
            {
                auto& cold = Map::GetCold(pos);
                if (add)
                {
                    auto it = map.TerrainTypes.find(obj.TypeID.c_str());
                    const int type = it == map.TerrainTypes.end() ? -1 : it->second;
                    AddToStack(cold.Terrains, Kind::Terrain, obj, type);
                    cell.Terrain = cold.Terrains.back().first;
                    cell.TerrainType = cold.Terrains.back().second;
                }
                else
                {
                    cold.Terrains_erase(slot);
                    if (cell.Terrain == slot)
                    {
                        cell.Terrain = cold.Terrains.empty() ? -1 : cold.Terrains.back().first;
                        cell.TerrainType = cold.Terrains.empty() ? -1 : cold.Terrains.back().second;
                    }
                    Map::PruneColdIfEmpty(pos);
                }
                break;
            }
            default: return;
            }
            RedrawCell(obj.X, obj.Y);
        }

        void Changed(Kind kind, int slot, const Object* before, const Object* after)
        {
            auto& map = CMapData::Instance();
            if (slot <= SHRT_MAX && map.CellDatas && map.CellDataCount > 0)
            {
                if (!rebuilding) ProjectHostVector(kind, slot, after);
                const bool samePlacement = before && after && before->Placement == after->Placement &&
                    before->X == after->X && before->Y == after->Y && before->TypeID == after->TypeID;
                if (samePlacement)
                {
                    if (kind == Kind::Building) ProjectBuilding(slot, *after, true, true);
                    else if (IsTechno(kind) && before->House != after->House && Cell(after->X, after->Y) >= 0)
                        RedrawCell(after->X, after->Y);
                }
                else
                {
                    if (before) ProjectCell(kind, slot, *before, false);
                    if (after) ProjectCell(kind, slot, *after, true);
                }
                if (kind == Kind::Building && !rebuilding)
                {
                    if (ExtConfigs::InGameDisplay_RemapableOverlay && (!samePlacement || before->House != after->House))
                    {
                        if (pending.Depth) pending.Overlay = true;
                        else Map::RemapableOverlay_RefreshBuildingIndices();
                    }
                    if (CFinalSunDlgExt::CurrentLighting != 31000 &&
                        (!samePlacement || before->PoweredOn != after->PoweredOn) &&
                        ((before && LightingSourceTint::IsLamp(before->TypeID)) ||
                         (after && LightingSourceTint::IsLamp(after->TypeID))))
                    {
                        if (pending.Depth) pending.Lamps = true;
                        else LightingSourceTint::CalculateMapLamps();
                    }
                }
            }
            // The placement preview adds and removes temporary objects of all
            // four types. Project them for drawing without queuing list updates.
            if (!rebuilding && !Map::PlaceStructure_Preview)
            {
                if (IsTechno(kind)) MapObjectList::Instance.ObjectChanged(kind, slot);
                auto tagged = [](const Object* p) { return p && !p->Tag.empty() && p->Tag != "<none>" && p->Tag != "None"; };
                if (kind == Kind::Waypoint) Logic::MapLinkChanged(true);
                else if ((tagged(before) || tagged(after)) && (!before || !after || before->Tag != after->Tag ||
                    before->X != after->X || before->Y != after->Y || before->TypeID != after->TypeID))
                    Logic::MapLinkChanged(false);
            }
        }

        void ClearFields(Kind kind)
        {
            auto& map = CMapData::Instance();
            if (kind == Kind::Building)
            {
                Map::BuildingRenderDatasFix.clear();
                Map::BuildingCenterCoords.clear();
                Map::ClearColdFields([](CellDataExtColdData& cell) { cell.Structures.clear(); });
            }
            if (kind == Kind::Terrain)
            {
                map.TerrainDatas.clear();
                Map::ClearColdFields([](CellDataExtColdData& cell) { cell.Terrains.clear(); });
            }
            if (kind == Kind::Infantry) map.InfantryDatas.clear();
            for (int pos = 0; pos < map.CellDataCount; ++pos)
            {
                auto& cell = map.CellDatas[pos];
                switch (kind)
                {
                case Kind::Unit: cell.Unit = -1; break;
                case Kind::Infantry: std::fill_n(cell.Infantry, 3, short(-1)); break;
                case Kind::Building: cell.Structure = cell.TypeListIndex = -1; break;
                case Kind::Aircraft: cell.Aircraft = -1; break;
                case Kind::Terrain: cell.Terrain = -1; cell.TerrainType = -1; break;
                case Kind::Waypoint: cell.Waypoint = -1; break;
                case Kind::CellTag: cell.CellTag = -1; break;
                default: break;
                }
            }
        }
    }

    InfantryPositions InfantryPositions::At(int x, int y, int moving, bool overwrite, bool clearTerrain)
    {
        const auto pos = Cell(x, y);
        if (pos < 0) return InfantryPositions(7);
        int terrainBits = -1;
        if (!clearTerrain && ExtConfigs::InfantrySubCell_OccupationBits)
        {
            const int slot = CMapData::Instance->CellDatas[pos].Terrain;
            if (const auto* terrain = Objects(Kind::Terrain).At(slot))
            {
                const bool snow = CINIExt::CurrentDocument->GetString("Map", "Theater") == "SNOW";
                terrainBits = Variables::RulesMap.GetInteger(terrain->TypeID,
                    snow ? "SnowOccupationBits" : "TemperateOccupationBits", 7) & 7;
            }
        }
        InfantryPositions result(terrainBits);
        if (!overwrite) result.Include(Objects(Kind::Infantry), x, y, moving);
        return result;
    }

    bool PrepareInfantry(Data& data, int movingSlot)
    {
        data.SubCell = InfantryPositions::At(data.X, data.Y, movingSlot)
            .Reserve(data.SubCell, ExtConfigs::InfantrySubCell_GameDefault);
        return data.SubCell >= 0;
    }

    CellLayers CellLayers::At(int x, int y)
    {
        auto& map = CMapData::Instance();
        const int pos = map.GetCoordIndex(x, y);
        const auto* cold = Map::GetColdOrNull(pos);
        return {map.CellDatas[pos], cold ? &cold->Structures : nullptr};
    }

    DisplayBatch::DisplayBatch()
    {
        ++pending.Depth;
    }

    DisplayBatch::~DisplayBatch()
    {
        if (!--pending.Depth) Flush();
    }

    void DisplayBatch::Flush()
    {
        // Rebuild expensive full-map effects once, after all centers and
        // light sources are in their final positions.
        if (std::exchange(pending.Overlay, false)) Map::RemapableOverlay_RefreshBuildingIndices();
        if (std::exchange(pending.Lamps, false)) LightingSourceTint::CalculateMapLamps();
        if (pending.Cells.empty()) return;
        auto cells = std::exchange(pending.Cells, {});
        std::sort(cells.begin(), cells.end());
        auto& map = CMapData::Instance();
        const auto end = std::unique(cells.begin(), cells.end());
        for (auto it = cells.begin(); it != end; ++it)
            if (*it >= 0 && *it < map.CellDataCount)
                map.UpdateMapPreviewAt(map.GetXFromCoordIndex(*it), map.GetYFromCoordIndex(*it));
    }

    void ResetDocument()
    {
        Logic::ResetDocument();
        Logic::Install();
        preview.reset();
        Current().Reset();
        Current().Listen(Changed);
        MapObjectList::Instance.InvalidateRows();
    }

    void UpdateFields(Kind kind, bool save)
    {
        if (save)
        {
            Flush(kind);
            return;
        }
        auto& pool = Objects(kind);
        // Raw writers must materialize before modifying the section. When the
        // host requests only a field rebuild, keep unsaved objects authoritative.
        pool.Listen(nullptr);
        if (!pool.Dirty()) ReadSection(CINIExt::CurrentDocument(), pool);
        pool.Listen(Changed);
        auto& map = CMapData::Instance();
        if (!map.CellDatas) return;
        rebuilding = true;
        ClearFields(kind);
        // The native minimap (4A266A) directly dereferences the infantry
        // vector. A cell may select a later slot on the very first projection.
        // Construct all host records before publishing any cell indices.
        if (kind == Kind::Infantry || kind == Kind::Terrain)
        {
            const int capacity = std::min(pool.Capacity(), SHRT_MAX + 1);
            if (kind == Kind::Infantry) map.InfantryDatas.reserve(capacity);
            else map.TerrainDatas.reserve(capacity);
            for (int slot = 0; slot < capacity; ++slot)
                if (const auto* obj = pool.At(slot)) ProjectHostVector(kind, slot, obj);
        }
        for (int slot : pool.Ordered())
            Changed(kind, slot, nullptr, pool.At(slot));
        rebuilding = false;
        if (kind == Kind::Building)
        {
            if (ExtConfigs::InGameDisplay_RemapableOverlay) Map::RemapableOverlay_RefreshBuildingIndices();
            if (CFinalSunDlgExt::CurrentLighting != 31000) LightingSourceTint::CalculateMapLamps();
        }
        if (kind == Kind::Waypoint) Map::RedrawPlayerWaypoints();
        if (IsTechno(kind)) MapObjectList::Instance.InvalidateRows();
    }

    void Translate(int dx, int dy)
    {
        auto& map = CMapData::Instance();
        for (auto& pool : Current())
        {
            // Cell storage has just been reallocated. Rebuild the projections
            // once, after all the old cell keys have been displaced.
            pool.Listen(nullptr);
            pool.Translate(dx, dy, [&](int x, int y) {
                return x < map.MapWidthPlusHeight && y < map.MapWidthPlusHeight && map.IsCoordInMap(x, y);
            });
            UpdateFields(pool.Type(), false);
        }
    }

    void SetCellTag(int x, int y, const char* tag)
    {
        auto& pool = Objects(Kind::CellTag);
        Data data;
        data.X = x;
        data.Y = y;
        data.Tag = tag;
        const auto key = CellKey(x, y);
        if (auto* obj = pool.Find(key)) pool.Edit(obj->Id, data);
        else pool.Add(data, key);
    }

    void SetWaypoint(const char* key, int x, int y)
    {
        auto& pool = Objects(Kind::Waypoint);
        Data data;
        data.X = x;
        data.Y = y;
        if (auto* obj = pool.Find(key)) pool.Edit(obj->Id, data);
        else pool.Add(data, key);
    }

    void ChangeFacingPreview(Kind kind, int slot, int facing)
    {
        if (const auto* obj = Objects(kind).At(slot))
        {
            preview.emplace(FacingPreview{kind, obj->Id, *obj});
            preview->Preview.Facing = facing;
        }
    }

    const Data* RenderData(Kind kind, const Object& object)
    {
        if (preview && preview->Type == kind && preview->Id == object.Id) return &preview->Preview;
        return &object;
    }

    void ClearFacingPreview() { preview.reset(); }
}
