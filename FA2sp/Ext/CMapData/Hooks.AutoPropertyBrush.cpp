#include <Helpers/Macro.h>

#include "Body.h"
#include "../CIsoView/Body.h"
#include "../CFinalSunDlg/Body.h"
#include "../../FA2sp.h"

// Intercept placement before the native routine serializes the record and
// invalidates every object. Keep the original automatic brush conditions.
namespace
{
    template<class T>
    void PlaceMobile(const T* provided, const T& defaults,
        const char* type, const char* house, int pos, const FString& suggested)
    {
        auto& map = CMapData::Instance();
        T data = provided ? *provided : defaults;
        if (!provided)
        {
            if (!type || !house || map.MapWidthPlusHeight <= 0) return;
            data.TypeID = type;
            data.House = house;
            data.X.Format("%d", map.GetXFromCoordIndex(pos));
            data.Y.Format("%d", map.GetYFromCoordIndex(pos));
        }
        MapObjects::Place(data, {}, suggested);
    }

    template<class T>
    MapObjects::Handle AddMobile(MapObjects::Kind kind, T& data,
        const std::optional<FString>& original, const FString& suggested)
    {
        const auto& command = CIsoView::CurrentCommand();
        if (!(command.Command == 1 && command.Type == 7)
            && !CIsoView::GetInstance()->Drag && command.Command != 21)
        {
            if constexpr (std::is_same_v<T, CUnitData>)
            {
                if (CViewObjectsExt::PlacingRandomVehicle < 0 && command.Command == 1 && command.Type == 4)
                    data.Facing.Format("%d", CIsoViewExt::AutoPropertyBrushFacing[3]);
                if (CIsoViewExt::AutoPropertyBrush[3]) CViewObjectsExt::ApplyPropertyBrush_Vehicle(data);
            }
            else
            {
                if (CViewObjectsExt::PlacingRandomAircraft < 0 && command.Command == 1 && command.Type == 3)
                    data.Facing.Format("%d", CIsoViewExt::AutoPropertyBrushFacing[0]);
                if (CIsoViewExt::AutoPropertyBrush[0]) CViewObjectsExt::ApplyPropertyBrush_Aircraft(data);
            }
        }
        auto& objects = MapObjects::Objects(kind);
        return objects.Add(MapObjects::FromHost(data), objects.Find(suggested) ? FString{} : suggested,
            -1, original);
    }
}

MapObjects::Handle MapObjects::Place(CUnitData& data, const std::optional<FString>& original, const FString& key)
{
    return AddMobile(Kind::Unit, data, original, key);
}

MapObjects::Handle MapObjects::Place(CAircraftData& data, const std::optional<FString>& original, const FString& key)
{
    return AddMobile(Kind::Aircraft, data, original, key);
}

DEFINE_HOOK(4B0B30, CMapData_SetUnitData, 7)
{
    GET_STACK(CUnitData*, provided, 0x4);
    GET_STACK(const char*, type, 0x8);
    GET_STACK(const char*, house, 0xC);
    GET_STACK(int, pos, 0x10);
    REF_STACK(ppmfc::CString, key, 0x14);
    if (provided && R->Stack<DWORD>(0) == 0x515688)
    {
        const FString row = *R->ESI<ppmfc::CString*>();
        R->EAX(MapObjects::Place(*provided, row, FString(key)) ? 1 : 0);
    }
    else
        PlaceMobile(provided, ExtConfigs::DefaultUnitProperty, type, house, pos, key);
    std::destroy_at(&key); // by-value CString, normally destroyed by the skipped epilogue
    return 0x4B1732;
}

DEFINE_HOOK(4B0060, CMapData_SetAircraftData, 7)
{
    GET_STACK(CAircraftData*, provided, 0x4);
    GET_STACK(const char*, type, 0x8);
    GET_STACK(const char*, house, 0xC);
    GET_STACK(int, pos, 0x10);
    REF_STACK(ppmfc::CString, key, 0x14);
    if (provided && R->Stack<DWORD>(0) == 0x515BC0)
    {
        const FString row = *R->ESI<ppmfc::CString*>();
        R->EAX(MapObjects::Place(*provided, row, FString(key)) ? 1 : 0);
    }
    else
        PlaceMobile(provided, ExtConfigs::DefaultAircraftProperty, type, house, pos, key);
    std::destroy_at(&key); // by-value CString, normally destroyed by the skipped epilogue
    return 0x4B0B22;
}
