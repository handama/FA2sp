#include "MultiSelection.h"
#include "CopyPaste.h"
#include "ClipboardUnits.h"
#include "../MapObjects/CellLayers.h"
#include <CFinalSunDlg.h>
#include <CIsoView.h>
#include <Helpers/Macro.h>
#include <Drawing.h>
#include <CTileTypeClass.h>
#include <CLoading.h>
#include <CMapData.h>
#include "../Ext/CIsoView/Body.h"
#include "../Ext/CMapData/Body.h"
#include <span>
#include "../Helpers/TheaterHelpers.h"

namespace
{
    ClipboardUnits::ExternalTargets externalUnitTargets;
    DWORD unitClipboardSequence = 0;
}

std::set<MapCoord> CopyPaste::PastedCoords;
bool CopyPaste::CopyWholeMap = false;
bool CopyPaste::OnLButtonDownPasted = false;
bool CopyPaste::IsCutting = false;
std::vector<TileRule> CopyPaste::TileConvertRules;
char CopyPaste::CurrentTileConvertTheaters[2];

const char* CopyPaste::GetString(const MyClipboardData& cell, const StringField& field, MyClipboardData* pBufferBase)
{
    if (field.Length == 0 || field.Offset == 0)
        return "";
    return (const char*)((char*)pBufferBase + field.Offset);
}

void CopyPaste::Copy(const std::set<MapCoord>& selection)
{
    ClipboardUnits::ExternalTargets outside;
    std::vector<MyClipboardData> data;
    std::vector<std::string> extraStrings;

    int relativeHeight = 14;
    int lowest = 14;
    int highest = 0;

    auto pushString = [&](std::string text, StringField& field) {
        if (text.empty()) return;
        field.Offset = UINT32_MAX; // assigned when the cell table is complete
        extraStrings.push_back(std::move(text));
    };

    int objectMask = 0;
    const bool multipleCells = selection.size() > 1;
    for (const auto& coords : selection)
    {
        if (!ExtConfigs::DisplayObjectsOutside && !CMapData::Instance->IsCoordInMap(coords.X, coords.Y)
            || ExtConfigs::DisplayObjectsOutside && !CMapDataExt::IsCoordInFullMap(coords.X, coords.Y))
            continue;

        auto pos = CMapData::Instance->GetCoordIndex(coords.X, coords.Y);
        auto pCell = CMapData::Instance->GetCellAt(pos);
        auto& pCellExt = CMapDataExt::CellDataExts[pos];
        MyClipboardData item = {};
        auto tileIndex = pCell->TileIndex == 0xFFFF ? 0 : pCell->TileIndex;
        item.X = coords.X;
        item.Y = coords.Y;
        item.Overlay = pCellExt.NewOverlay;
        item.OverlayData = pCell->OverlayData;
        item.TileIndex = tileIndex;
        item.TileIndexHiPart = pCell->TileIndexHiPart;
        item.TileSubIndex = pCell->TileSubIndex;
        item.TileSet = CMapDataExt::TileData[CMapDataExt::GetSafeTileIndex(tileIndex)].TileSet;
        item.TileSetSubIndex = tileIndex - CMapDataExt::TileSet_starts[item.TileSet];
        item.Height = pCell->Height;
        item.IceGrowth = pCell->IceGrowth;
        item.Flag = pCell->Flag;

        relativeHeight = std::min(relativeHeight, pCell->Height -
            CMapDataExt::TileData[CMapDataExt::GetSafeTileIndex(tileIndex)].TileBlockDatas[pCell->TileSubIndex].Height);
        lowest = std::min(lowest, (int)pCell->Height);
        highest = std::max(highest, (int)pCell->Height);

        if (const auto* terrain = MapObjects::Objects(MapObjects::Kind::Terrain).At(pCell->Terrain))
        {
            pushString(terrain->TypeID, item.TerrainData);
            objectMask |= ObjectRecord::RecordType::Terrain;
        }

        if (pCell->Smudge > -1
            && pCell->Smudge < CMapData::Instance->SmudgeDatas.size()) {
            auto& smudge = CMapData::Instance->SmudgeDatas[pCell->Smudge];
            if (smudge.X == coords.Y && smudge.Y == coords.X)
            {
                pushString(static_cast<const char*>(smudge.TypeID), item.SmudgeData);
                objectMask |= ObjectRecord::RecordType::Smudge;
            }
        }

        // Copy each structure once at its anchor, including foundations with a hole there.
        using namespace MapObjects;
        auto copyStack = [&](Kind kind, StringField& first, StringField* second = nullptr,
                             StringField* third = nullptr) {
            const auto& pool = Objects(kind);
            std::string rows[3];
            int index = 0;
            for (int slot : pool.AtCell(coords.X, coords.Y))
            {
                if (slot > SHRT_MAX) continue;
                if (kind == Kind::Infantry)
                {
                    index = InfantrySlot(pool.At(slot)->SubCell);
                    if (index < 0) continue;
                }
                // A later building can cover an earlier one whose anchor sorts after it.
                uint64_t metadata = 0;
                if (multipleCells && kind == Kind::Building)
                    metadata = pool.At(slot)->Placement;
                else if (kind == Kind::Unit)
                    metadata = ClipboardUnits::SourceId(pool, slot, outside, [&](const auto& leader) {
                        return selection.contains({leader.X, leader.Y});
                    });
                ClipboardRows::Append(rows[index], pool.Value(slot), metadata);
                if (kind == Kind::Building && index < 2) ++index;
                objectMask |= HistoryFlags[Index(kind)];
            }
            pushString(std::move(rows[0]), first);
            if (second) pushString(std::move(rows[1]), *second);
            if (third) pushString(std::move(rows[2]), *third);
        };
        copyStack(Kind::Building, item.BuildingData, &item.BuildingData_2, &item.BuildingData_3);
        if (pCell->Aircraft >= 0) copyStack(Kind::Aircraft, item.AircraftData);
        if (pCell->Infantry[0] >= 0 || pCell->Infantry[1] >= 0 || pCell->Infantry[2] >= 0)
            copyStack(Kind::Infantry, item.InfantryData_1, &item.InfantryData_2, &item.InfantryData_3);
        if (pCell->Unit >= 0) copyStack(Kind::Unit, item.UnitData);
        data.push_back(item);
    }

    if (data.empty()) return;
    int realLowest = lowest;
    lowest -= relativeHeight;
    highest -= relativeHeight;
    while (lowest < 0) {
        relativeHeight--;
        lowest++;
    }
    while (highest > 14) {
        relativeHeight++;
        highest--;
    }
    if (relativeHeight != 0) {
        for (auto& cell : data) {
            cell.Height -= relativeHeight;
        }
    }

    size_t headerSize = 16;
    size_t structSize = sizeof(MyClipboardData) * data.size();
    size_t totalSize = headerSize + structSize;
    for (const auto& str : extraStrings)
    {
        const size_t bytes = ClipboardRows::Bytes(str);
        if (bytes > SIZE_MAX - totalSize) return;
        totalSize += bytes;
    }

    HGLOBAL hGlobal = GlobalAlloc(GMEM_SHARE | GMEM_MOVEABLE, totalSize);
    if (!hGlobal) {
        MessageBox(NULL, "Failed to allocate global memory!", "Error", MB_OK);
        return;
    }

    char* pBuffer = (char*)GlobalLock(hGlobal);
    if (!pBuffer) {
        MessageBox(NULL, "Failed to lock hGlobal handle!", "Error", MB_OK);
        GlobalFree(hGlobal);
        return;
    }

    reinterpret_cast<int*>(pBuffer)[0] = 0; // multi-selection flag
    reinterpret_cast<size_t*>(pBuffer)[1] = data.size();
    reinterpret_cast<int*>(pBuffer)[2] = CLoading::Instance->TheaterIdentifier;
    reinterpret_cast<int*>(pBuffer)[3] = objectMask;

    memcpy(pBuffer + headerSize, data.data(), structSize);

    char* pWrite = pBuffer + headerSize + structSize;
    MyClipboardData* arr = (MyClipboardData*)(pBuffer + headerSize);

    size_t strIndex = 0;
    auto fixOffset = [&](StringField& field) {
        if (field.Offset == UINT32_MAX)
            ClipboardRows::Write(pBuffer + headerSize, pWrite, field, extraStrings[strIndex++]);
    };

    for (size_t i = 0; i < data.size(); ++i) {
        auto& item = arr[i];
        fixOffset(item.TerrainData);
        fixOffset(item.SmudgeData);
        fixOffset(item.BuildingData);
        fixOffset(item.BuildingData_2);
        fixOffset(item.BuildingData_3);
        fixOffset(item.AircraftData);
        fixOffset(item.InfantryData_1);
        fixOffset(item.InfantryData_2);
        fixOffset(item.InfantryData_3);
        fixOffset(item.UnitData);
    }

    GlobalUnlock(hGlobal);

    const bool opened = OpenClipboard(CFinalSunApp::Instance->m_pMainWnd->m_hWnd);
    const bool copied = opened && EmptyClipboard() && SetClipboardData(CFinalSunApp::Instance->ClipboardFormat, hGlobal);
    if (opened) CloseClipboard();
    if (!copied)
    {
        GlobalFree(hGlobal);
        MessageBox(NULL, "Failed to set clipboard data", "Error", 0);
        return; // do not remove the source objects on a failed cut
    }

    // Keep live handles out of the shared clipboard. Replacing its contents
    // invalidates these references even if the next copy uses the same ordinals.
    externalUnitTargets = std::move(outside);
    unitClipboardSequence = externalUnitTargets.empty() ? 0 : GetClipboardSequenceNumber();

    if (IsCutting)
    {
        RECT bounds
        {
            std::numeric_limits<LONG>::max(),
            std::numeric_limits<LONG>::max(),
            std::numeric_limits<LONG>::min(),
            std::numeric_limits<LONG>::min()
        };
        for (const auto& cell : selection)
        {
            bounds.left = std::min<LONG>(bounds.left, cell.X);
            bounds.right = std::max<LONG>(bounds.right, cell.X);
            bounds.top = std::min<LONG>(bounds.top, cell.Y);
            bounds.bottom = std::max<LONG>(bounds.bottom, cell.Y);
        }

        ObjectRecord::RecordType all = static_cast<ObjectRecord::RecordType>(
            ObjectRecord::Building | ObjectRecord::Unit | ObjectRecord::Aircraft | ObjectRecord::Infantry |
            ObjectRecord::Terrain | ObjectRecord::Smudge
            );
        CMapDataExt::MakeMixedRecord(bounds.left, bounds.top,
            bounds.right + 2, bounds.bottom + 2, all);

        for (const auto& cell : data)
        {
            auto nIndex = CMapData::Instance->GetCoordIndex(cell.X, cell.Y);
            auto pCell = CMapData::Instance->GetCellAt(nIndex);

            // Only remove copied anchors. A selected edge of a neighbouring
            // building must not remove that building.
            auto cut = [&](MapObjects::Kind kind) {
                auto& pool = MapObjects::Objects(kind);
                const auto slots = pool.AtCell(cell.X, cell.Y);
                for (auto it = slots.rbegin(); it != slots.rend(); ++it)
                {
                    if (*it > SHRT_MAX) continue;
                    if (kind == MapObjects::Kind::Infantry && MapObjects::InfantrySlot(pool.At(*it)->SubCell) < 0)
                        continue;
                    pool.Remove(*it);
                }
            };
            if (CIsoViewExt::PasteInfantries) cut(MapObjects::Kind::Infantry);
            if (CIsoViewExt::PasteUnits) cut(MapObjects::Kind::Unit);
            if (CIsoViewExt::PasteAircrafts) cut(MapObjects::Kind::Aircraft);
            if (CIsoViewExt::PasteStructures) cut(MapObjects::Kind::Building);
            if (CIsoViewExt::PasteTerrains && pCell->Terrain != -1)
                CMapData::Instance->DeleteTerrainData(pCell->Terrain);
            if (CIsoViewExt::PasteSmudges && pCell->Smudge != -1)
                CMapData::Instance->DeleteSmudgeData(pCell->Smudge);
            if (CIsoViewExt::PasteOverlays)
                CMapDataExt::GetExtension()->SetNewOverlayAt(nIndex, 0xFFFF);
            if (CIsoViewExt::PasteGround)
            {
                CMapDataExt::GetExtension()->PlaceTileAt(cell.X, cell.Y, 0, 3);
                pCell->Height = realLowest;
            }
            CMapData::Instance->UpdateMapPreviewAt(cell.X, cell.Y);
        }
        CIsoView::GetInstance()->RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    }
}

void CopyPaste::Paste(int X, int Y, int nBaseHeight, MyClipboardData* data, size_t length,
     int recordType, const std::set<MapCoord>* validCoords, ClipboardUnits::Links* areaLinks, bool usePreview)
{
    if (!areaLinks)
        CopyPaste::PastedCoords.clear();
    if (X < 0 || Y < 0 || X > CMapData::Instance().MapWidthPlusHeight || Y > CMapData::Instance().MapWidthPlusHeight)
        return;
    std::span<MyClipboardData> cells{ data, data + length };

    RECT bounds
    {
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::min(),
        std::numeric_limits<LONG>::min()
    };
    for (const auto& cell : cells)
    {
        bounds.left = std::min<LONG>(bounds.left, cell.X);
        bounds.right = std::max<LONG>(bounds.right, cell.X);
        bounds.top = std::min<LONG>(bounds.top, cell.Y);
        bounds.bottom = std::max<LONG>(bounds.bottom, cell.Y);
    }
    const MapCoord center = { (int)std::ceil(double(bounds.left + bounds.right) / 2.0), (int)std::ceil(double(bounds.top + bounds.bottom) / 2.0) };

    if (!OnLButtonDownPasted)
    {
        CMapDataExt::RecordingPreviewHistory = true;
        CMapData::Instance->SaveUndoRedoData(true, bounds.left - center.X + X, bounds.top - center.Y + Y,
            bounds.right - center.X + X + 2, bounds.bottom - center.Y + Y + 2);
    }
    else if (!validCoords)
    {        
        if (CIsoViewExt::PasteOverriding)
        {
            for (const auto& cell : cells)
            {
                int offset_x = cell.X - center.X;
                int offset_y = cell.Y - center.Y;
                if (!ExtConfigs::DisplayObjectsOutside && !CMapData::Instance->IsCoordInMap(X + offset_x, Y + offset_y)
                    || ExtConfigs::DisplayObjectsOutside && !CMapDataExt::IsCoordInFullMap(X + offset_x, Y + offset_y))
                    continue;

                auto nCellIndex = CMapData::Instance->GetCoordIndex(X + offset_x, Y + offset_y);
                auto pCell = CMapData::Instance->GetCellAt(nCellIndex);

                if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(pCell))
                    continue;

                if (CIsoViewExt::PasteInfantries)
                    for (int subpos = 0; subpos < 3; subpos++)
                        if (pCell->Infantry[subpos] != -1)
                            recordType |= ObjectRecord::RecordType::Infantry;
                if (CIsoViewExt::PasteUnits && pCell->Unit != -1)
                    recordType |= ObjectRecord::RecordType::Unit;
                if (CIsoViewExt::PasteAircrafts && pCell->Aircraft != -1)
                    recordType |= ObjectRecord::RecordType::Aircraft;
                if (CIsoViewExt::PasteStructures && pCell->Structure != -1)
                    recordType |= ObjectRecord::RecordType::Building;
                if (CIsoViewExt::PasteTerrains && pCell->Terrain != -1)
                    recordType |= ObjectRecord::RecordType::Terrain;
                if (CIsoViewExt::PasteSmudges && pCell->Smudge != -1)
                    recordType |= ObjectRecord::RecordType::Smudge;
            }
        }
        CMapDataExt::MakeMixedRecord(bounds.left - center.X + X, bounds.top - center.Y + Y,
            bounds.right - center.X + X + 2, bounds.bottom - center.Y + Y + 2, recordType);
    }

    if (OnLButtonDownPasted && CIsoViewExt::PasteOverriding)
    {
        MapObjects::LayerSelection remove;
        for (const auto& cell : cells)
        {
            int offset_x = cell.X - center.X;
            int offset_y = cell.Y - center.Y;

            if (validCoords && validCoords->find({ X + offset_x, Y + offset_y }) == validCoords->end())
                continue;

            if (!ExtConfigs::DisplayObjectsOutside && !CMapData::Instance->IsCoordInMap(X + offset_x, Y + offset_y)
                || ExtConfigs::DisplayObjectsOutside && !CMapDataExt::IsCoordInFullMap(X + offset_x, Y + offset_y))
                continue;

            auto nCellIndex = CMapData::Instance->GetCoordIndex(X + offset_x, Y + offset_y);
            auto pCell = CMapData::Instance->GetCellAt(nCellIndex);

            if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(pCell))
                continue;

            using namespace MapObjects;
            const auto layers = CellLayers::At(X + offset_x, Y + offset_y);
            if (CIsoViewExt::PasteInfantries) remove.Add(layers, Kind::Infantry, Layers::All);
            if (CIsoViewExt::PasteUnits) remove.Add(layers, Kind::Unit, Layers::All);
            if (CIsoViewExt::PasteAircrafts) remove.Add(layers, Kind::Aircraft, Layers::All);
            if (CIsoViewExt::PasteStructures) remove.Add(layers, Kind::Building, Layers::All);
            if (CIsoViewExt::PasteTerrains && pCell->Terrain != -1)
                CMapData::Instance->DeleteTerrainData(pCell->Terrain);
            if (CIsoViewExt::PasteSmudges && pCell->Smudge != -1)
                CMapData::Instance->DeleteSmudgeData(pCell->Smudge);
        }
        remove.Erase();
    }

    auto lowest_height = 14;
    for (const auto& cell : cells)
    {
        int offset_x = cell.X - center.X;
        int offset_y = cell.Y - center.Y;

        if (validCoords && validCoords->find({ X + offset_x, Y + offset_y }) == validCoords->end())
            continue;

        if (!ExtConfigs::DisplayObjectsOutside && !CMapData::Instance->IsCoordInMap(X + offset_x, Y + offset_y)
            || ExtConfigs::DisplayObjectsOutside && !CMapDataExt::IsCoordInFullMap(X + offset_x, Y + offset_y))
            continue;

        const auto pCell = CMapData::Instance->TryGetCellAt(X + offset_x, Y + offset_y);
        if (pCell->Height < lowest_height)
            lowest_height = pCell->Height;
    }

    // The cell table is spatially sorted. Keep the order between buildings at
    // different anchors, including interleaved layers and partial foundations.
    // Views into the locked clipboard last until this call returns.
    struct BuildingRow
    {
        std::string_view Text;
        int X, Y;
        uint64_t Placement;
    };
    std::vector<BuildingRow> buildings;
    const auto* buffer = reinterpret_cast<const char*>(data);
    std::optional<ClipboardUnits::Batch> vehicles;
    static ClipboardBuildingPreview buildingPreview;
    const auto clipboardSequence = GetClipboardSequenceNumber();
    auto place = [&](MapObjects::Kind kind, MapObjects::Data&& obj, std::string_view row,
                     int x, int y, uint64_t metadata) {
        obj.X = x;
        obj.Y = y;
        const auto seed = kind == MapObjects::Kind::Building && usePreview
            ? buildingPreview.Seed(clipboardSequence, row.data() - buffer) : 0u;
        if (!OnLButtonDownPasted)
        {
            auto& preview = CMapDataExt::GetCold(CMapData::Instance->GetCoordIndex(x, y)).PasteObjects;
            preview.push_back({kind, std::move(obj), kind == MapObjects::Kind::Building ? metadata : 0, seed});
        }
        else if (kind == MapObjects::Kind::Unit)
        {
            if (!vehicles) vehicles.emplace();
            vehicles->Add(MapObjects::Objects(kind), obj, row, metadata);
        }
        else
            MapObjects::Objects(kind).Add(obj, {}, -1, FString(row), seed);
    };

    nBaseHeight += lowest_height;
    for (const auto& cell : cells)
    {
        int offset_x = cell.X - center.X;
        int offset_y = cell.Y - center.Y;

        if (validCoords && validCoords->find({ X + offset_x, Y + offset_y }) == validCoords->end())
            continue;

        if (!ExtConfigs::DisplayObjectsOutside && !CMapData::Instance->IsCoordInMap(X + offset_x, Y + offset_y)
            || ExtConfigs::DisplayObjectsOutside && !CMapDataExt::IsCoordInFullMap(X + offset_x, Y + offset_y))
            continue;

        auto nCellIndex = CMapData::Instance->GetCoordIndex(X + offset_x, Y + offset_y);
        auto pCell = CMapData::Instance->GetCellAt(nCellIndex);
        
        if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(pCell))
            continue;

        auto& pCellExt = CMapDataExt::CellDataExts[nCellIndex];

        if (CIsoViewExt::PasteOverlays)
        {
            CMapData::Instance->DeleteTiberium(std::min(pCellExt.NewOverlay, (word)0xFF), pCell->OverlayData);
            pCell->Overlay = std::min(cell.Overlay, (word)0xff);
            pCellExt.NewOverlay = cell.Overlay;
            pCell->OverlayData = cell.OverlayData;
            CMapDataExt::NewOverlay[Y + offset_y + (X + offset_x) * CMapDataExt::X_PLUS_Y_LIMIT] = cell.Overlay;
            CMapData::Instance->AddTiberium(std::min(pCellExt.NewOverlay, (word)0xFF), pCell->OverlayData);
        }
        if (CIsoViewExt::PasteGround)
        {
            if (!TileConvertRules.empty())
            {
				pCell->TileIndex = cell.TileIndex;
                pCell->TileSubIndex = cell.TileSubIndex;
                pCell->Height = std::clamp(cell.Height + nBaseHeight, 0, 14);

                ConvertTile(*pCell);

				pCell->TileIndex = CMapDataExt::GetSafeTileIndex(pCell->TileIndex);
				pCell->TileSubIndex = CMapDataExt::GetSafeSubTileIndex(pCell->TileIndex, pCell->TileSubIndex);
			}
            else
            {
                if (cell.TileSet < CMapDataExt::TileSet_starts.size() - 1
                    && CMapDataExt::TileSet_starts[cell.TileSet] + cell.TileSetSubIndex < CMapDataExt::TileSet_starts[cell.TileSet + 1])
                    pCell->TileIndex = CMapDataExt::TileSet_starts[cell.TileSet] + cell.TileSetSubIndex;

                pCell->TileSubIndex = cell.TileSubIndex;
                pCell->Height = std::clamp(cell.Height + nBaseHeight, 0, 14);

                if (CMapDataExt::IsBridgeTileSet(cell.TileSet))
                {
                    pCell->Flag.AltIndex = 0;
                }

                pCell->TileIndex = CMapDataExt::GetSafeTileIndex(pCell->TileIndex);
				pCell->TileSubIndex = CMapDataExt::GetSafeSubTileIndex(pCell->TileIndex, pCell->TileSubIndex);
            }

            pCell->TileIndexHiPart = cell.TileIndexHiPart;
            pCell->IceGrowth = cell.IceGrowth;
            //pCell->Flag = cell.Flag;
        }

        using namespace MapObjects;
        auto paste = [&](Kind kind, const StringField& field, InfantryPositions* positions = nullptr) {
            // One field contains all rows sharing one source subcell. Move
            // the stack together, but never put it on an occupied position.
            std::optional<int> destination;
            ClipboardRows::VisitWithMetadata(buffer, field, [&](std::string_view row, uint64_t metadata) {
                auto obj = Parse(kind, {}, row);
                if (positions)
                {
                    if (!destination)
                        destination = positions->Reserve(obj.SubCell, ExtConfigs::InfantrySubCell_GameDefault);
                    if (*destination < 0) return;
                    if (InfantrySlot(obj.SubCell) != InfantrySlot(*destination))
                        obj.SubCell = *destination;
                }
                place(kind, std::move(obj), row, X + offset_x, Y + offset_y, metadata);
            });
        };
        if (CIsoViewExt::PasteStructures)
        {
            for (auto field : {cell.BuildingData, cell.BuildingData_2, cell.BuildingData_3})
                ClipboardRows::VisitWithMetadata(buffer, field, [&](std::string_view row, uint64_t placement) {
                    buildings.push_back({row, X + offset_x, Y + offset_y, placement});
                });
        }
        if (CIsoViewExt::PasteUnits) paste(Kind::Unit, cell.UnitData);
        if (CIsoViewExt::PasteAircrafts) paste(Kind::Aircraft, cell.AircraftData);
        if (CIsoViewExt::PasteInfantries &&
            (cell.InfantryData_1.Length || cell.InfantryData_2.Length || cell.InfantryData_3.Length))
        {
            auto positions = InfantryPositions::At(X + offset_x, Y + offset_y, -1,
                CIsoViewExt::PasteOverriding, CIsoViewExt::PasteOverriding && CIsoViewExt::PasteTerrains);
            paste(Kind::Infantry, cell.InfantryData_1, &positions);
            paste(Kind::Infantry, cell.InfantryData_2, &positions);
            paste(Kind::Infantry, cell.InfantryData_3, &positions);
        }

        const char* smudgeStr = GetString(cell, cell.SmudgeData, data);
        if (CIsoViewExt::PasteSmudges && *smudgeStr)
        {
            if (OnLButtonDownPasted)
            {
                CSmudgeData data;
                data.TypeID = smudgeStr;
                data.X = Y + offset_y;
                data.Y = X + offset_x;
                CMapData::Instance->SetSmudgeData(&data);
            }
            else
            {
                CMapDataExt::GetCold(nCellIndex).PasteSmudge = smudgeStr;
            }
        }

        const char* terrainStr = GetString(cell, cell.TerrainData, data);
        if (CIsoViewExt::PasteTerrains && *terrainStr)
        {
            if(OnLButtonDownPasted)
            {
                CMapData::Instance->SetTerrainData(terrainStr, CMapData::Instance->GetCoordIndex(X + offset_x, Y + offset_y));
            }
            else
            {
                CMapDataExt::GetCold(nCellIndex).PasteTerrain = terrainStr;
            }
        }

        CMapData::Instance->UpdateMapPreviewAt(X + offset_x, Y + offset_y);
        CopyPaste::PastedCoords.insert(MapCoord{ X + offset_x, Y + offset_y });
        // Overwrite previews hide the old occupants. A committed paste has
        // already replaced them and must draw the new occupants immediately.
        pCellExt.IsPasteCell = !OnLButtonDownPasted;
    }

    if (vehicles)
    {
        const bool sameCopy = unitClipboardSequence && unitClipboardSequence == GetClipboardSequenceNumber();
        ClipboardUnits::Links links;
        vehicles->Collect(areaLinks ? *areaLinks : links, sameCopy ? &externalUnitTargets : nullptr);
        if (!areaLinks) links.Apply(MapObjects::Objects(MapObjects::Kind::Unit));
    }

    if (!buildings.empty())
    {
        auto earlier = [](const auto& a, const auto& b) { return a.Placement < b.Placement; };
        if (!std::is_sorted(buildings.begin(), buildings.end(), earlier))
            std::stable_sort(buildings.begin(), buildings.end(), earlier);
        // Preview layers follow existing buildings in exactly the order in
        // which the pool will assign fresh placement numbers on commit.
        auto order = MapObjects::Objects(MapObjects::Kind::Building).Version();
        for (const auto& item : buildings)
            place(MapObjects::Kind::Building, MapObjects::Parse(MapObjects::Kind::Building, {}, item.Text),
                item.Text, item.X, item.Y, ++order);
    }
    if (OnLButtonDownPasted && usePreview) buildingPreview.Finish();
}

void CopyPaste::PasteArea(int X, int Y, int nBaseHeight, MyClipboardData* data, size_t length, int recordType)
{
    if (!OnLButtonDownPasted)
    {
        Paste(X, Y, nBaseHeight, data, length, recordType);
        return;
    }

    CopyPaste::PastedCoords.clear();
    if (X < 0 || Y < 0 || X > CMapData::Instance().MapWidthPlusHeight || Y > CMapData::Instance().MapWidthPlusHeight)
        return;

    std::unique_ptr<std::set<MapCoord>> recordCoords = std::make_unique<std::set<MapCoord>>();
    auto& map = CMapData::Instance;
    for (int i = 0; i < map->CellDataCount; ++i)
    {
        auto& cell = map->CellDatas[i];
        cell.Flag.NotAValidCell = FALSE;
    }
    CIsoViewExt::GetSameConnectedCells(X, Y, X, Y, recordCoords.get());

    RECT validBounds
    {
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::min(),
        std::numeric_limits<LONG>::min()
    };
    for (const auto& cell : *recordCoords)
    {
        validBounds.left = std::min<LONG>(validBounds.left, cell.X);
        validBounds.right = std::max<LONG>(validBounds.right, cell.X);
        validBounds.top = std::min<LONG>(validBounds.top, cell.Y);
        validBounds.bottom = std::max<LONG>(validBounds.bottom, cell.Y);
    }

    auto AllRecordTypes = static_cast<ObjectRecord::RecordType>(
        ObjectRecord::Building | ObjectRecord::Unit |
        ObjectRecord::Aircraft | ObjectRecord::Infantry |
        ObjectRecord::Terrain | ObjectRecord::Smudge
        );

    CMapDataExt::MakeMixedRecord(validBounds.left, validBounds.top,
        validBounds.right + 2, validBounds.bottom + 2, AllRecordTypes);

    std::span<MyClipboardData> cells{ data, data + length };
    CRect bounds
    {
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::max(),
        std::numeric_limits<LONG>::min(),
        std::numeric_limits<LONG>::min()
    };
    for (const auto& cell : cells)
    {
        bounds.left = std::min<LONG>(bounds.left, cell.X);
        bounds.right = std::max<LONG>(bounds.right, cell.X);
        bounds.top = std::min<LONG>(bounds.top, cell.Y);
        bounds.bottom = std::max<LONG>(bounds.bottom, cell.Y);
    }
    bounds.right += 1;
    bounds.bottom += 1;

    std::set<MapCoord> placements;
    std::set<MapCoord> placementsExpanded;
    int tileOriginY = Y - bounds.Height();
    int tileOriginX = X - bounds.Width();
    for (const auto& coord : *recordCoords)
    {
        int localY = ((coord.Y - tileOriginY) % bounds.Height() + bounds.Height()) % bounds.Height();
        int localX = ((coord.X - tileOriginX) % bounds.Width() + bounds.Width()) % bounds.Width();

        if (localY == 0 && localX == 0)
            placements.insert(coord);
    }
    for (auto& coord : placements)
    {
        int dx[3] = { -bounds.Width(), 0, bounds.Width() };
        int dy[3] = { -bounds.Height(), 0, bounds.Height() };

        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                placementsExpanded.insert({ coord.X + dx[i], coord.Y + dy[j] });
    }

    ClipboardUnits::Links links;
    for (auto& coord : placementsExpanded)
        Paste(coord.X, coord.Y, nBaseHeight, data, length, recordType, recordCoords.get(), &links, coord.X == X && coord.Y == Y);
    links.Apply(MapObjects::Objects(MapObjects::Kind::Unit));
}

void CopyPaste::LoadTileConvertRule(char sourceTheater, char currentTheater)
{
    if (CurrentTileConvertTheaters[0] == sourceTheater && CurrentTileConvertTheaters[1] == currentTheater)
		return;

	CurrentTileConvertTheaters[0] = sourceTheater;
	CurrentTileConvertTheaters[1] = currentTheater;
	TileConvertRules.clear();
    if (sourceTheater == currentTheater)
        return;

    bool reverse = false;
    FString iniSection;
    iniSection.Format("%s2%sTileRules", 
        TheaterHelpers::GetSuffix(sourceTheater), 
        TheaterHelpers::GetSuffix(currentTheater));

    std::string path = CFinalSunApp::Instance->ExePath();
    path += "\\TileConvertRules.ini";

    CINI ini;
    ini.ClearAndLoad(path.c_str());

    if (!ini.SectionExists(iniSection))
    {
        iniSection.Format("%s2%sTileRules",
            TheaterHelpers::GetSuffix(currentTheater),
            TheaterHelpers::GetSuffix(sourceTheater));
        reverse = true;
	}

    if (auto pSection = ini.GetSection(iniSection))
    {
        for (const auto& [key, value] : pSection->GetEntities())
        {
            std::vector<FString> separates = FString::SplitString(value, "|");
            if (separates.size() < 2) continue;

            TileRule rule;

            std::vector<FString> srcParts = FString::SplitString(separates[0], 0, "-");
            int srcStart = std::atoi(srcParts[0]);
            int srcEnd = (srcParts.size() > 1) ? std::atoi(srcParts[1]) : srcStart;
            for (int i = srcStart; i <= srcEnd; ++i)
                rule.sourceTiles.push_back(i);

            bool isRandom = separates[1].Find("~") != -1;
            rule.isRandom = isRandom;

            std::vector<FString> dstParts;
            if (isRandom)
                dstParts = FString::SplitString(separates[1], 0, "~");
            else
                dstParts = FString::SplitString(separates[1], 0, "-");

            int dstStart = std::atoi(dstParts[0]);
            int dstEnd = (dstParts.size() > 1) ? std::atoi(dstParts[1]) : dstStart;
            for (int i = dstStart; i <= dstEnd; ++i)
                rule.destinationTiles.push_back(i);

            if (separates.size() >= 3)
            {
                if (separates[2] != "*") {
                    rule.hasHeightOverride = true;
                    rule.heightOverride = std::clamp(std::atoi(separates[2]), 0, 14);
                }
            }

            if (separates.size() >= 4)
            {
                rule.hasSubIndexOverride = true;
                rule.subIndexOverride = std::atoi(separates[3]);
            }

            rule.reverse = reverse;

            TileConvertRules.push_back(rule);
        }
    }
}

void CopyPaste::ConvertTile(CellData& cell)
{
    for (const auto& rule : TileConvertRules)
    {
        const std::vector<int>& fromTiles =
            rule.reverse ? rule.destinationTiles : rule.sourceTiles;

        const std::vector<int>& toTiles =
            rule.reverse ? rule.sourceTiles : rule.destinationTiles;

        auto it = std::find(fromTiles.begin(), fromTiles.end(), cell.TileIndex);
        if (it == fromTiles.end())
            continue;

        if (rule.isRandom)
        {
            int rangeSize = static_cast<int>(toTiles.size());
            if (rangeSize > 0)
            {
                int randIndex = rand() % rangeSize;
                cell.TileIndex = toTiles[randIndex];
            }
        }
        else if (toTiles.size() == 1)
        {
            cell.TileIndex = toTiles[0];
        }
        else if (toTiles.size() == fromTiles.size())
        {
            int idx = static_cast<int>(std::distance(fromTiles.begin(), it));
            cell.TileIndex = toTiles[idx];
        }
        else if (!toTiles.empty())
        {
            cell.TileIndex = toTiles[0];
        }

        if (rule.hasHeightOverride)
            cell.Height = rule.heightOverride;

        if (rule.hasSubIndexOverride)
            cell.TileSubIndex = rule.subIndexOverride;

        if (CMapDataExt::IsBridgeTerrainTile(CMapDataExt::GetSafeTileIndex(cell.TileIndex)))
        {
            cell.Flag.AltIndex = 0;
        }

        return;
    }
}

DEFINE_HOOK(435F10, CFinalSunDlg_Tools_Copy, 7)
{
    GET(CFinalSunDlg*, pThis, ECX);

    pThis->PlaySound(CFinalSunDlg::FASoundType::Normal);

    if (ExtConfigs::EnableMultiSelection && MultiSelection::GetCount())
    {
        CopyPaste::CopyWholeMap = false;
        CopyPaste::Copy(MultiSelection::SelectedCoords);
    }
    else
        CIsoView::CurrentCommand->Command = FACurrentCommand::TileCopy;

    return 0x435F24;
}

DEFINE_HOOK(4C3460, CMapData_Copy, 5)
{
    GET(CMapDataExt*, pThis, ECX);
    GET_STACK(int, left, 0x4);
    GET_STACK(int, top, 0x8);
    GET_STACK(int, right, 0xC);
    GET_STACK(int, bottom, 0x10);
    
    if (left == 0 && top == 0 && right == 0 && bottom == 0)
        CopyPaste::CopyWholeMap = true;
    else
        CopyPaste::CopyWholeMap = false;

    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > pThis->MapWidthPlusHeight) right = pThis->MapWidthPlusHeight;
    if (bottom > pThis->MapWidthPlusHeight) bottom = pThis->MapWidthPlusHeight;

    if (right == 0) right = pThis->MapWidthPlusHeight;
    if (bottom == 0) bottom = pThis->MapWidthPlusHeight;

    std::set<MapCoord> coords;
    for (int x = left; x < right; ++x)
    {
        for (int y = top; y < bottom; ++y)
        {
            coords.insert({ x,y });
        }
    }
    CopyPaste::Copy(coords);

    return 0x4C384B;
}

DEFINE_HOOK(459FFB, CIsoView_OnMouseMove_Paste_Snapshot_SkipRedo, 6)
{
    return 0x45A00F;
}

DEFINE_HOOK(46168E, CIsoView_OnLButtonDown_Paste_Snapshot, 6)
{
    CopyPaste::OnLButtonDownPasted = true;
    return 0x4616A2;
}

DEFINE_HOOK(435F5A, CFinalSunDlg_Tools_PasteCenter, 5)
{
    CopyPaste::OnLButtonDownPasted = true;
    return 0;
}

static bool pasteSuccess = false;
DEFINE_HOOK(4C3850, CMapData_PasteAt, 8)
{
    GET_STACK(const int, X, 0x4);
    GET_STACK(const int, Y, 0x8);
    GET_STACK(const char, nBaseHeight, 0xC);

    pasteSuccess = true;
    OpenClipboard(CFinalSunApp::Instance->m_pMainWnd->m_hWnd);
    HANDLE hData = GetClipboardData(CFinalSunApp::Instance->ClipboardFormat);
    auto ptr = GlobalLock(hData);
    const size_t bytes = GlobalSize(hData);

    if (ptr && bytes >= 16)
    {
        if (reinterpret_cast<int*>(ptr)[0] == 0) // New paste
        {
            const auto length = reinterpret_cast<size_t*>(ptr)[1];
            const int identifier = reinterpret_cast<int*>(ptr)[2];
            const int recordType = reinterpret_cast<int*>(ptr)[3];
            CopyPaste::LoadTileConvertRule(identifier, CLoading::Instance->TheaterIdentifier);
            const auto p = reinterpret_cast<MyClipboardData*>(reinterpret_cast<char*>(ptr) + 16);
            const std::span<const char> buffer(reinterpret_cast<const char*>(p), bytes - 16);
            auto valid = [&] {
                if (!length || length > buffer.size() / sizeof(MyClipboardData)) return false;
                for (const auto& cell : std::span(p, length))
                {
                    for (auto field : {cell.TerrainData, cell.SmudgeData, cell.BuildingData, cell.BuildingData_2,
                        cell.BuildingData_3, cell.UnitData, cell.AircraftData, cell.InfantryData_1,
                        cell.InfantryData_2, cell.InfantryData_3})
                        if (!ClipboardRows::Valid(buffer, field, length * sizeof(MyClipboardData))) return false;
                }
                return true;
            };
            if (!valid())
            {
                pasteSuccess = CopyPaste::OnLButtonDownPasted = false;
                GlobalUnlock(hData);
                CloseClipboard();
                return 0x4C388B;
            }
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
                CopyPaste::PasteArea(X, Y, nBaseHeight, p, length, recordType);
            else
                CopyPaste::Paste(X, Y, nBaseHeight, p, length, recordType);
            if (!CopyPaste::OnLButtonDownPasted)
                CMapDataExt::RecordingPreviewHistory = true;
            CopyPaste::OnLButtonDownPasted = false;
            GlobalUnlock(hData);
            CloseClipboard();
            return 0x4C388B;
        }
        else // Vanilla paste method
        {
            GlobalUnlock(hData);
            CloseClipboard();

            if (!CopyPaste::OnLButtonDownPasted)
                CMapDataExt::RecordingPreviewHistory = true;
            CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
            if (!CopyPaste::OnLButtonDownPasted)
                CMapDataExt::RecordingPreviewHistory = true;
            CopyPaste::OnLButtonDownPasted = false;
            return 0;
        }
    }

    pasteSuccess = false;
    CIsoView::CurrentCommand->Command = 0x0;
    CIsoView::CurrentCommand->Type = 0;
    GlobalUnlock(hData);
    CloseClipboard();
    return 0x4C388B;
}

DEFINE_HOOK(45A022, CIsoView_OnMouseMove_Paste_SkipUndo, 8)
{
    return pasteSuccess ? 0 : 0x45AEF6;
}

DEFINE_HOOK(4616AD, CIsoView_OnLButtonDown_Paste_SkipUndo, 8)
{
    GET(const int, X, EDX);
    GET(const int, Y, ECX);
    GET(const char, nBaseHeight, EAX);
    CMapData::Instance->Paste(X, Y, nBaseHeight);
    return pasteSuccess ? 0x4616BA : 0x46686A;
}
