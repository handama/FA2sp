#include "../FA2sp.h"
#include "../Ext/CMapData/Body.h"
#include "EditorHost.h"

namespace FScript
{
    using MapObjects::Kind;
    using MapObjects::Objects;

    namespace
    {
        Kind ObjectKind(Op code)
        {
            switch (code)
            {
            case Op::GetVehicle: case Op::AddVehicle: case Op::DeleteVehicle: return Kind::Unit;
            case Op::GetStructure: case Op::AddStructure: case Op::DeleteStructure: return Kind::Building;
            case Op::GetAircraft: case Op::AddAircraft: case Op::DeleteAircraft: return Kind::Aircraft;
            case Op::GetInfantry: case Op::AddInfantry: case Op::DeleteInfantry: return Kind::Infantry;
            default: return Kind::Count;
            }
        }

    }

    FString EditorHost::Describe(Kind kind, const char* key, const char* fallback)
    {
        FString description = Text(key, fallback);
        switch (kind)
        {
        case Kind::Unit: return description.Replace("%1", Text("FScript.Vehicle", "Vehicle"));
        case Kind::Aircraft: return description.Replace("%1", Text("FScript.Aircraft", "Aircraft"));
        case Kind::Infantry: return description.Replace("%1", Text("FScript.Infantry", "Infantry"));
        case Kind::Terrain: return description.Replace("%1", Text("FScript.Terrain", "Terrain"));
        default: return description.Replace("%1", Text("FScript.Building", "Structure"));
        }
    }

    bool EditorHost::Add(Kind kind, const FString& row)
    {
        const int minimum = kind == Kind::Aircraft ? 12 : kind == Kind::Building ? 17 : 14;
        if (1 + std::count(row.begin(), row.end(), ',') < minimum) return false;
        auto& state = edits_[MapObjects::Index(kind)];
        auto& pool = Objects(kind);
        const FString key = std::exchange(state.Key, {});
        const int slot = std::exchange(state.Slot, -1);

        // A matched property edit restores its original layer, including a
        // hidden object in an overlapping cell. Only new placements test space.
        if (state.Edit.TryApply(pool, row)) return true;
        MapObjects::Object item;
        static_cast<MapObjects::Data&>(item) = MapObjects::Parse(kind, key, row);
        if (!CMapDataExt::IsCoordInFullMap(item.X, item.Y)) return false;
        const auto* cell = CMapData::Instance->GetCellAt(item.X, item.Y);
        switch (kind)
        {
        case Kind::Infantry:
        {
            CInfantryData data;
            MapObjects::ToHost(item, data);
            data.SubCell = "-1"; // Native AddInfantry chooses a free subcell.
            return static_cast<bool>(MapObjects::Place(data, row, slot, key));
        }
        case Kind::Unit:
        {
            if (cell->Unit >= 0) return false;
            CUnitData data;
            MapObjects::ToHost(item, data);
            data.FollowsIndex.Format("%d", item.FollowsIndex);
            return static_cast<bool>(MapObjects::Place(data, row, key));
        }
        case Kind::Aircraft:
        {
            if (cell->Aircraft >= 0) return false;
            CAircraftData data;
            MapObjects::ToHost(item, data);
            return static_cast<bool>(MapObjects::Place(data, row, key));
        }
        case Kind::Building:
        {
            if (cell->Structure >= 0) return false;
            CBuildingData data;
            MapObjects::ToHost(item, data);
            return MapObjects::Place(data, row, key, true);
        }
        default: return false;
        }
    }

    void EditorHost::Object(Context& context, Op code, Arguments p)
    {
        auto& map = CMapData::Instance();
        switch (code)
        {
        case Op::GetFreeWaypoint:
            context.Set(p[0], Objects(Kind::Waypoint).AvailableKey());
            break;
        case Op::GetWaypointPos:
        {
            const auto* point = Objects(Kind::Waypoint).Find(p[0]);
            context.Set(p[1], std::to_string(point ? point->X : 0));
            context.Set(p[2], std::to_string(point ? point->Y : 0));
            break;
        }
        case Op::SetWaypoint:
        {
            auto& points = Objects(Kind::Waypoint);
            const std::string id = atoi(p[0].c_str()) < 0 ? "" : p[0];
            if (context.SafeMode && !id.empty() && points.Find(id)) break;
            const int x = atoi(p[1].c_str()), y = atoi(p[2].c_str());
            // Native scripts use a linear cell index. The rain scripts in
            // particular can carry X into the next row at the right edge.
            const int64_t pos = int64_t(y) * map.MapWidthPlusHeight + x;
            const bool valid = pos >= 0 && pos < map.CellDataCount;
            if (valid)
            {
                const int cell = static_cast<int>(pos);
                MapObjects::SetWaypoint(id.c_str(), map.GetXFromCoordIndex(cell), map.GetYFromCoordIndex(cell));
                redraw_ = true;
            }
            context.Print(Text("FScript.Waypoint", "Waypoint") + " " + id.c_str() + " " +
                (valid ? Text("FScript.WaypointSet", "set.")
                    : Text("FScript.WaypointFailed", "moving failed!")));
            break;
        }
        case Op::AddTerrain:
        case Op::AddSmudge:
        {
            const bool terrain = code == Op::AddTerrain;
            if (terrain && !context.AddAllowed) break;
            const int x = atoi(p[1].c_str()), y = atoi(p[2].c_str());
            if (!CMapDataExt::IsCoordInFullMap(x, y)) break;
            const auto* cell = map.GetCellAt(x, y);
            if (terrain)
            {
                if (cell->Terrain >= 0) break;
                map.SetTerrainData(p[0].c_str(), map.GetCoordIndex(x, y));
            }
            else
            {
                if (cell->Smudge >= 0) break;
                CSmudgeData data{};
                data.TypeID = p[0].c_str();
                data.X = x;
                data.Y = y;
                map.SetSmudgeData(&data);
            }
            FString message = terrain ? Text("FScript.AddTerrain", "Terrain added: %1")
                : Text("FScript.AddSmudge", "Smudge added: %1");
            message.Replace("%1", p[0]);
            context.Print(message + " at " + p[1].c_str() + "/" + p[2].c_str());
            redraw_ = true;
            break;
        }
        case Op::IsTerrainDeleted: case Op::IsInfantryDeleted:
        {
            const auto& pool = Objects(code == Op::IsTerrainDeleted ? Kind::Terrain : Kind::Infantry);
            context.Set(p[0], pool.SlotAt(atoi(p[1].c_str())) < 0 ? "1" : "0");
            break;
        }
        case Op::DeleteTerrain:
        {
            if (!context.DeleteAllowed) break;
            auto& pool = Objects(Kind::Terrain);
            if (pool.Remove(pool.SlotAt(atoi(p[0].c_str()))))
            {
                context.Print(Text("FScript.DeleteTerrain", "Terrain deleted"));
                redraw_ = true;
            }
            else context.Print(Describe(Kind::Terrain, "FScript.BadIndex", "%1 deletion failed, invalid index"));
            break;
        }
        case Op::GetVehicle: case Op::GetAircraft: case Op::GetInfantry: case Op::GetStructure:
        {
            const auto kind = ObjectKind(code);
            const auto& pool = Objects(kind);
            const int slot = pool.SlotAt(atoi(p[1].c_str()));
            context.Set(p[0], slot < 0 ? FString{} : edits_[MapObjects::Index(kind)].Edit.Read(pool, slot));
            break;
        }
        case Op::DeleteVehicle: case Op::DeleteAircraft: case Op::DeleteInfantry: case Op::DeleteStructure:
        {
            if (!context.DeleteAllowed) break;
            const auto kind = ObjectKind(code);
            auto& state = edits_[MapObjects::Index(kind)];
            auto& pool = Objects(kind);
            const int index = atoi(p[0].c_str());
            const int slot = pool.SlotAt(index);
            if (const auto* item = pool.At(slot))
            {
                state.Key = item->Key;
                state.Slot = slot;
                state.Edit.Remove(pool, index);
                context.Print(Describe(kind, "FScript.DeleteObject", "%1 deleted"));
                redraw_ = true;
            }
            else context.Print(Describe(kind, "FScript.BadIndex", "%1 deletion failed, invalid index"));
            break;
        }
        case Op::AddVehicle: case Op::AddAircraft: case Op::AddInfantry: case Op::AddStructure:
        {
            const auto kind = ObjectKind(code);
            if (Add(kind, p[0]))
            {
                context.Print(Describe(kind, "FScript.AddObject", "%1 added"));
                redraw_ = true;
            }
            else context.Print(Describe(kind, "FScript.AddFailed", "Add%1 failed"));
            break;
        }
        default: context.Fail("Unknown map command"); break;
        }
    }
}
