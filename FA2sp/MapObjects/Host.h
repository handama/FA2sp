#pragma once

#include <CMapData.h>
#include "ObjectIni.h"

namespace MapObjects
{
    // These conversions are confined to FA2's public string-based ABI. Render
    // code consumes Data directly. The field order is defined in ObjectStore.cpp.
    template<class T>
    Data FromHost(const T& src)
    {
        Data result;
        result.TypeID = src.TypeID;
        result.House = src.House;
        result.Tag = src.Tag;
        result.X = atoi(src.X);
        result.Y = atoi(src.Y);
        result.Facing = atoi(src.Facing);
        result.Health = atoi(src.Health);
        if constexpr (std::is_same_v<T, CBuildingData>)
        {
            result.AISellable = atoi(src.AISellable) != 0;
            result.AIRebuildable = atoi(src.AIRebuildable) != 0;
            result.PoweredOn = atoi(src.PoweredOn) != 0;
            result.Upgrades = atoi(src.Upgrades);
            result.SpotLight = atoi(src.SpotLight);
            result.Upgrade1 = src.Upgrade1;
            result.Upgrade2 = src.Upgrade2;
            result.Upgrade3 = src.Upgrade3;
            result.AIRepairable = atoi(src.AIRepairable) != 0;
            result.Nominal = atoi(src.Nominal) != 0;
        }
        else
        {
            result.Status = src.Status;
            result.VeterancyPercentage = atoi(src.VeterancyPercentage);
            result.Group = atoi(src.Group);
            result.AutoNORecruitType = atoi(src.AutoNORecruitType) != 0;
            result.AutoYESRecruitType = atoi(src.AutoYESRecruitType) != 0;
            if constexpr (!std::is_same_v<T, CAircraftData>)
                result.IsAboveGround = atoi(src.IsAboveGround) != 0;
            if constexpr (std::is_same_v<T, CUnitData>)
                result.FollowsIndex = src.FollowsIndex.IsEmpty() ? -1 : atoi(src.FollowsIndex);
            if constexpr (std::is_same_v<T, CInfantryData>)
                result.SubCell = atoi(src.SubCell);
        }
        return result;
    }

    template<class T>
    void ToHost(const Object& src, T& result)
    {
        result.TypeID = src.TypeID.c_str();
        result.House = src.House.c_str();
        result.Tag = src.Tag.c_str();
        result.X.Format("%d", src.X);
        result.Y.Format("%d", src.Y);
        result.Facing.Format("%d", src.Facing);
        result.Health.Format("%d", src.Health);
        result.Flag = false;
        if constexpr (std::is_same_v<T, CBuildingData>)
        {
            result.AISellable = src.AISellable ? "1" : "0";
            result.AIRebuildable = src.AIRebuildable ? "1" : "0";
            result.PoweredOn = src.PoweredOn ? "1" : "0";
            result.Upgrades.Format("%d", src.Upgrades);
            result.SpotLight.Format("%d", src.SpotLight);
            result.Upgrade1 = src.Upgrade1.c_str();
            result.Upgrade2 = src.Upgrade2.c_str();
            result.Upgrade3 = src.Upgrade3.c_str();
            result.AIRepairable = src.AIRepairable ? "1" : "0";
            result.Nominal = src.Nominal ? "1" : "0";
        }
        else
        {
            result.Status = src.Status.c_str();
            result.VeterancyPercentage.Format("%d", src.VeterancyPercentage);
            result.Group.Format("%d", src.Group);
            result.AutoNORecruitType = src.AutoNORecruitType ? "1" : "0";
            result.AutoYESRecruitType = src.AutoYESRecruitType ? "1" : "0";
            if constexpr (!std::is_same_v<T, CAircraftData>)
                result.IsAboveGround = src.IsAboveGround ? "1" : "0";
            if constexpr (std::is_same_v<T, CUnitData>)
                result.FollowsIndex.Format("%d", Objects(Kind::Unit).FollowIndex(src));
            if constexpr (std::is_same_v<T, CInfantryData>)
                result.SubCell.Format("%d", src.SubCell);
        }
    }

    template<class T>
    bool Read(Kind k, int slot, T& dst)
    {
        if (const auto* obj = Objects(k).At(slot))
        {
            ToHost(*obj, dst);
            return true;
        }
        dst = T{};
        dst.Flag = true;
        return false;
    }

    template<class T>
    bool Edit(Kind k, int slot, const T& src)
    {
        auto& pool = Objects(k);
        const auto* obj = pool.At(slot);
        return obj && pool.Edit(obj->Id, FromHost(src));
    }

    // Share automatic property brushes and placement rules with Lua snapshots.
    // The returned handle identifies exactly the new occupant, even for equal rows.
    Handle Place(CUnitData& unit, const std::optional<FString>& original, const FString& key = {});
    Handle Place(CAircraftData& aircraft, const std::optional<FString>& original, const FString& key = {});
    Handle Place(CInfantryData& infantry, const std::optional<FString>& original, int suggestedSlot = -1, const FString& key = {});
    bool Place(CBuildingData& building, std::optional<FString> original, FString key, bool warnOnly);
    bool PrepareInfantry(Data& data, int movingSlot = -1);
    // Scripts still need to observe every object change, including a deletion
    // immediately followed by another query. Only visual work can wait.
    class DisplayBatch
    {
    public:
        DisplayBatch();
        ~DisplayBatch();
        DisplayBatch(const DisplayBatch&) = delete;
        DisplayBatch& operator=(const DisplayBatch&) = delete;
        static void Flush();
    };

    void ResetDocument();
    void UpdateFields(Kind kind, bool save);
    void Translate(int dx, int dy);
    void SetCellTag(int x, int y, const char* tag);
    void SetWaypoint(const char* key, int x, int y);
    void ChangeFacingPreview(Kind kind, int slot, int facing);
    const Data* RenderData(Kind kind, const Object& object);
    void ClearFacingPreview();
}
