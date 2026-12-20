#include "../Helpers/STDHelpers.h"
#include "../FA2sp.h"
#include "../Ext/CMapData/Body.h"
#include "../Miscs/MultiSelection.h"
#include "EditorHost.h"

namespace FScript
{
    namespace
    {
        int CellInfo(int x, int y, int type)
        {
            using MapObjects::Kind;
            using MapObjects::Objects;
            auto& map = CMapData::Instance();
            auto& cell = *map.GetCellAt(x, y);
            switch (type)
            {
            case 0: return CMapDataExt::GetSafeTileIndex(cell.TileIndex);
            case 1: return cell.TileSubIndex;
            case 2: return cell.Flag.AltIndex;
            case 3: return cell.Height;
            case 4: case 5: case 6: case 7:
            {
                const auto& tile = CMapDataExt::TileData[CMapDataExt::GetSafeTileIndex(cell.TileIndex)];
                if (type == 6) return tile.AllowToPlace;
                if (type == 7) return tile.TileSet;
                if (!tile.TileBlockDatas || cell.TileSubIndex >= tile.TileBlockCount) return -1;
                const auto& block = tile.TileBlockDatas[cell.TileSubIndex];
                return type == 4 ? static_cast<int>(block.TerrainType) : block.RampType;
            }
            case 8: case 9: case 10: return Objects(Kind::Infantry).Ordinal(cell.Infantry[type - 8]);
            case 11: return Objects(Kind::Aircraft).Ordinal(cell.Aircraft);
            case 12: return Objects(Kind::Building).Ordinal(cell.Structure);
            case 13: return Objects(Kind::Unit).Ordinal(cell.Unit);
            case 14: return Objects(Kind::Terrain).Ordinal(cell.Terrain);
            case 15:
            {
                // The host already indexes the full footprint, including the
                // non-origin cells of multi-cell smudges.
                if (auto* cold = CMapDataExt::GetColdOrNull(map.GetCoordIndex(x, y)))
                    for (const int index : cold->SmudgeParts)
                        if (index >= 0 && index < map.SmudgeDatas.size() && !map.SmudgeDatas[index].Flag)
                            return index;
                return -1;
            }
            case 16: return Objects(Kind::Waypoint).Ordinal(cell.Waypoint);
            case 17: return cell.Overlay;
            case 18: return cell.OverlayData;
            case 19: return MultiSelection::IsSelected(x, y);
            case 20: return CMapDataExt::IsHiddenCell(&cell);
            default: return -1;
            }
        }

        bool Hidden(bool current, int mode)
        {
            return mode == 0 || (mode == 2 && !current);
        }

        void Select(int x, int y, int mode)
        {
            if (mode == 0) MultiSelection::AddCoord(x, y);
            else if (mode == 1) MultiSelection::RemoveCoord(x, y);
            else if (mode == 2) MultiSelection::ReverseStatus(x, y);
        }

        void ApplyTiles(Op code, int index, int mode, int sub)
        {
            if (mode < 0 || mode > 2) return;
            const bool hide = code == Op::HideTileSet || code == Op::HideTileIndex;
            int first, end;
            if (code == Op::HideTileSet || code == Op::MultiSelectTileSet)
            {
                const auto& starts = CMapDataExt::TileSet_starts;
                if (index < 0 || size_t(index) + 1 >= starts.size()) return;
                first = starts[index];
                end = starts[index + 1];
                sub = -1;
            }
            else
            {
                first = CMapDataExt::GetSafeTileIndex(index);
                end = first + 1;
            }
            if (first < 0 || first >= end || end > CMapDataExt::TileDataCount) return;
            if (hide && sub < 0)
            {
                for (int i = first; i < end; ++i)
                {
                    auto& tile = (*CTileTypeClass::Instance)[i];
                    tile.IsHidden = Hidden(tile.IsHidden, mode);
                }
                return;
            }

            // A tileset is contiguous. Scan the cells once, with a range test
            // instead of checking every tile in the set for every cell.
            auto& map = CMapData::Instance();
            for (int pos = 0; pos < map.CellDataCount; ++pos)
            {
                auto& cell = map.CellDatas[pos];
                const int tile = CMapDataExt::GetSafeTileIndex(cell.TileIndex);
                if (tile < first || tile >= end || (sub >= 0 && sub != cell.TileSubIndex)) continue;
                if (hide) cell.Flag.IsHiddenCell = Hidden(cell.Flag.IsHiddenCell, mode);
                else Select(map.GetXFromCoordIndex(pos), map.GetYFromCoordIndex(pos), mode);
            }
        }
    }

    void EditorHost::Tile(Context& context, Op code, Arguments p)
    {
        auto& map = CMapData::Instance();
        auto arg = [&](size_t i, int fallback = 0) { return i < p.size() ? atoi(p[i].c_str()) : fallback; };
        if (code == Op::GetCellInfo || code == Op::IsCoordInMap)
        {
            const int x = arg(1), y = arg(2), type = arg(3);
            const bool valid = CMapDataExt::IsCoordInFullMap(x, y) && map.IsCoordInMap(x, y);
            if (code == Op::IsCoordInMap) context.Set(p[0], valid ? "1" : "0");
            else if (valid && type >= 0 && type <= 20) context.Set(p[0], std::to_string(CellInfo(x, y, type)));
            return;
        }

        const int x = arg(0), y = arg(1), value = arg(2);
        if (code == Op::DeleteSmudge)
        {
            if (x < 0 || x >= map.SmudgeDatas.size() || map.SmudgeDatas[x].Flag)
                return context.Print(Text("UserScriptDeleteSmudgeInvalid", "Smudge deletion failed, invalid index"));
            map.DeleteSmudgeData(x);
        }
        else if (code == Op::HideTileSet || code == Op::HideTileIndex ||
            code == Op::MultiSelectTileSet || code == Op::MultiSelectTileIndex)
            ApplyTiles(code, x, y, arg(3, -1));
        else
        {
            if (!CMapDataExt::IsCoordInFullMap(x, y) || !map.IsCoordInMap(x, y)) return;
            const int pos = map.GetCoordIndex(x, y);
            auto& cell = *map.GetCellAt(pos);
            switch (code)
            {
            case Op::PlaceTileAt:
            {
                if (value < 0 || value >= CMapDataExt::TileDataCount) return;
                const auto& tile = CMapDataExt::TileData[value];
                if (tile.TileBlockCount <= 0) return;
                const int alt = arg(4, -1);
                cell.TileIndex = value;
                cell.TileSubIndex = std::clamp(arg(3), 0, int(tile.TileBlockCount) - 1);
                cell.Flag.AltIndex = alt < 0 ? RandomIndex(0, tile.AltTypeCount + 1)
                    : std::min(alt, int(tile.AltTypeCount));
                map.UpdateMapPreviewAt(x, y);
                break;
            }
            case Op::SetHeightAt:
            {
                const int64_t before = p.size() > 3 && !IsTrue(p[3]) ? cell.Height : 0;
                cell.Height = static_cast<byte>(std::clamp<int64_t>(before + value, 0, 14));
                break;
            }
            case Op::SetOverlay: CMapDataExt::GetExtension()->SetNewOverlayAt(pos, static_cast<WORD>(value)); break;
            case Op::SetOverlayData: map.SetOverlayDataAt(pos, static_cast<byte>(value)); break;
            case Op::HideTileAt:
                if (value >= 0 && value <= 2) cell.Flag.IsHiddenCell = Hidden(cell.Flag.IsHiddenCell, value);
                break;
            case Op::MultiSelectTileAt: Select(x, y, value); break;
            default: return;
            }
        }
        redraw_ = true;
    }
}
