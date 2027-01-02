#include "RendererTypes.h"
#include "../../Helpers/TriggerRegistry.h"

using namespace Renderer;

const char* SmudgeType::IniSection = "SmudgeTypes";
const char* TerrainType::IniSection = "TerrainTypes";
const char* OverlayType::IniSection = "OverlayTypes";
const char* BuildingType::IniSection = "BuildingTypes";
const char* InfantryType::IniSection = "InfantryTypes";
const char* VehicleType::IniSection = "VehicleTypes";
const char* AircraftType::IniSection = "AircraftTypes";

int Renderer::RampType2TiltType(int rampType)
{
    if (!ExtConfigs::ExtTilts)
		return 0;
	switch (rampType)
    {
    case 0:
    case 17:
    case 18:
    case 19:
    case 20:
        return 0;  
    case 1:
        return 1;  
    case 2:
        return 2;  
    case 3:
        return 3;  
    case 4:
        return 4;  
    case 5:
        return 5;  
    case 6:
        return 6;  
    case 7:
        return 7;  
    case 8:
        return 8;  
    case 9:
        return 5;  
    case 10:
        return 6;  
    case 11:
        return 7;  
    case 12:
        return 8;  
    case 13:
        return 9;  
    case 14:
        return 10;  
    case 15:
        return 11;  
    case 16:
        return 12;  
    default:
        return 0;
    }
}

void SmudgeType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Smudge;
    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    auto imageName = CLoadingExt::GetImageName(ID, 0);
    pImageData = CLoadingExt::GetImageDataFromMap(imageName);

    if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering)
    {
        pImageData->GetTexture();
    }
}

void TerrainType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Terrain;

    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    IsTiberiumTree = Variables::RulesMap.GetBool(ID, "SpawnsTiberium");
    HasCustomPalette = CLoadingExt::CustomPaletteTerrains.find(ID) != CLoadingExt::CustomPaletteTerrains.end();

    auto imageName = CLoadingExt::GetImageName(ID, 0);
    pImageData = CLoadingExt::GetImageDataFromMap(imageName);

    if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering)
    {
        pImageData->GetTexture();
    }

    if (ExtConfigs::InGameDisplay_Shadow)
    {
        auto shadowImageName = CLoadingExt::GetImageName(ID, 0, true);
        pShadowData = CLoadingExt::GetImageDataFromMap(shadowImageName);
        if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering)
        {
            pShadowData->GetTexture();
        }
    }

    if (ExtConfigs::InGameDisplay_AlphaImage)
    {
        int avaFacings = CLoadingExt::GetAlphaImageFacing(ID);
        if (avaFacings > 0)
        {
            auto AIName = CLoadingExt::GetAlphaImageName(ID, 0, 0);
            pAlphaImageData = CLoadingExt::GetImageDataFromMap(AIName);
            if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering)
            {
                pAlphaImageData->GetTexture(nullptr, true);
            }
        }
    }
}

void OverlayType::Init(WORD nOverlay)
{
    ID = Variables::RulesMap.GetValueAt("OverlayTypes", nOverlay);
    Type = CLoadingExt::GameObjectType::Overlay;
    OverlayIndex = nOverlay;
    TypeData = CMapDataExt::GetOverlayTypeData(nOverlay);

    IsImageLoaded = CLoadingExt::IsOverlayLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadOverlay(ID, nOverlay);
        IsImageLoaded = true;
    }

    int nMax = ExtConfigs::OverlayDataLimit;
    auto itr = CLoadingExt::OverlayDataLimits.find(nOverlay);
    if (itr != CLoadingExt::OverlayDataLimits.end())
        nMax = itr->second;
    nMax = std::min(ExtConfigs::OverlayDataLimit, nMax);

    for (int i = 0; i < nMax; ++i)
    {
        auto imageName = CLoadingExt::GetOverlayName(nOverlay, i);
        pImageData[i] = CLoadingExt::GetImageDataFromMap(imageName);

        if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering
             && (!TypeData.Wall || !ExtConfigs::InGameDisplay_RemapableOverlay))
        {
            pImageData[i]->GetTexture();
        }

        if (ExtConfigs::InGameDisplay_Shadow)
        {
            auto shadowImageName = CLoadingExt::GetOverlayName(nOverlay, i, true);
            pShadowData[i] = CLoadingExt::GetImageDataFromMap(shadowImageName);

            if (CLoadingExt::ObjectsNeedReloaded  && ExtConfigs::DirectXRendering
                && (!TypeData.Wall || !ExtConfigs::InGameDisplay_RemapableOverlay))
            {
                pShadowData[i]->GetTexture();
            }
        }
    }
}

void TechnoType::InitTechnoAttachmentInfo()
{
    TechnoAttachmentInfo = CMapDataExt::GetTechnoAttachmentInfo(ID);
}

void BuildingType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Building;

    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    IsTerrainPalette = CMapDataExt::TerrainPaletteBuildings.find(ID) != CMapDataExt::TerrainPaletteBuildings.end();
    IsDamagedAsRubble = CMapDataExt::DamagedAsRubbleBuildings.find(ID) != CMapDataExt::DamagedAsRubbleBuildings.end();
    CanOccupyFire = Variables::RulesMap.GetBool(ID, "CanOccupyFire");
    LeaveRubble = Variables::RulesMap.GetBool(ID, "LeaveRubble");
    HasTurret = Variables::RulesMap.GetBool(ID, "Turret");
    Cloakable = Variables::RulesMap.GetBool(ID, "Cloakable");
    TurretAnimIsVoxel = Variables::RulesMap.GetBool(ID, "TurretAnimIsVoxel");
    TechLevel = Variables::RulesMap.GetInteger(ID, "TechLevel");
    FacingCount = CLoadingExt::GetAvailableFacing(ID);

    auto ArtID = CLoadingExt::GetArtID(ID);
    PowerUp1LocXX = CINI::Art->GetInteger(ArtID, "PowerUp1LocXX", 0);
    PowerUp1LocYY = CINI::Art->GetInteger(ArtID, "PowerUp1LocYY", 0);
    PowerUp2LocXX = CINI::Art->GetInteger(ArtID, "PowerUp2LocXX", 0);
    PowerUp2LocYY = CINI::Art->GetInteger(ArtID, "PowerUp2LocYY", 0);
    PowerUp3LocXX = CINI::Art->GetInteger(ArtID, "PowerUp3LocXX", 0);
    PowerUp3LocYY = CINI::Art->GetInteger(ArtID, "PowerUp3LocYY", 0);

    const int BuildingIdx = CMapDataExt::GetBuildingTypeIndex(ID);
    BuildingIndex = BuildingIdx;
    pDataExt = &CMapDataExt::BuildingDataExts[BuildingIdx];

    int aiFacings = CLoadingExt::GetAlphaImageFacing(ID);
    for (int i = 0; i < FacingCount; ++i)
    {
        FString imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_NORMAL);
        pImageData[i] = &CLoadingExt::GetBuildingClipImageDataFromMap(imageName);

        imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_DAMAGED);
        pDamagedImageData[i] = &CLoadingExt::GetBuildingClipImageDataFromMap(imageName);

        imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_RUBBLE);
        pRubbleImageData[i] = &CLoadingExt::GetBuildingClipImageDataFromMap(imageName);

        if (ExtConfigs::InGameDisplay_Shadow)
        {
            imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_NORMAL, true);
            pShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);

            imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_DAMAGED, true);
            pDamagedShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);

            imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_RUBBLE, true);
            pRubbleShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);
        }

        if (CanOccupyFire && TechLevel < 0)
        {
            imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_GARRISONDAMAGED);
            pGarrisonDamagedImageData[i] = &CLoadingExt::GetBuildingClipImageDataFromMap(imageName);

            if (ExtConfigs::InGameDisplay_Shadow)
            {
                imageName = CLoadingExt::GetBuildingImageName(ID, i, CLoadingExt::GBIN_GARRISONDAMAGED, true);
                pGarrisonDamagedShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);
            }
        }

        if (ExtConfigs::InGameDisplay_AlphaImage && aiFacings > 0)
        {
            auto AIName = CLoadingExt::GetAlphaImageName(ID, i * 256 / FacingCount, aiFacings);
            pAlphaImageData[i] = CLoadingExt::GetImageDataFromMap(AIName);
        }
    }

    InitTechnoAttachmentInfo();
}

void VehicleType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Vehicle;

    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    ShouldUseDefaultImage = true;
    FacingCount = CLoadingExt::GetAvailableFacing(ID);
    TiltCount = CLoadingExt::ExtTilts[ID] ? CLoadingExt::TiltTypes.size() : 1;
    pImageData.resize(FacingCount * TiltCount, nullptr);
    pShadowData.resize(FacingCount * TiltCount, nullptr);

    const auto& loadedTilts = CLoadingExt::LoadedTilts[ID];
    for (int i = 0; i < FacingCount; ++i)
    {
        for (int tiltIdx : loadedTilts)
        {
            int idx = i * TiltCount + tiltIdx;
            FString imageName = CLoadingExt::GetImageName(ID, i, false, false, false, tiltIdx);
            pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
            if (tiltIdx == 0 && ImageDataClassSafe::IsVisibleImage(pImageData[idx]))
                ShouldUseDefaultImage = false;

            if (ExtConfigs::InGameDisplay_Shadow)
            {
                imageName = CLoadingExt::GetImageName(ID, i, true, false, false, tiltIdx);
                pShadowData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
            }
        }
    }

    if (auto pValue = Variables::RulesMap.TryGetString(ID, "WaterImage"))
        WaterImage = Renderer::GetOrCreateVehicle(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "Image.ConditionYellow"))
        ConditionYellowImage = Renderer::GetOrCreateVehicle(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "Image.ConditionRed"))
        ConditionRedImage = Renderer::GetOrCreateVehicle(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "WaterImage.ConditionYellow"))
        ConditionYellowWaterImage = Renderer::GetOrCreateVehicle(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "WaterImage.ConditionRed"))
        ConditionRedWaterImage = Renderer::GetOrCreateVehicle(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "UnloadingClass"))
        UnloadingImage = Renderer::GetOrCreateVehicle(*pValue);

    if (ExtConfigs::UseDefaultUnitImage)
        DefaultImage = Renderer::GetOrCreateVehicle("FA2DEFAULT_UNIT");

    IsHoveringUnit = Variables::RulesMap.GetString(ID, "SpeedType") == "Hover"
        && (Variables::RulesMap.GetString(ID, "Locomotor") == "Hover"
            || Variables::RulesMap.GetString(ID, "Locomotor") == "{4A582742-9839-11d1-B709-00A024DDAFD1}");
    Cloakable = Variables::RulesMap.GetBool(ID, "Cloakable");

    InitTechnoAttachmentInfo();
}

void AircraftType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Aircraft;

    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    ShouldUseDefaultImage = true;
    FacingCount = CLoadingExt::GetAvailableFacing(ID);
    TiltCount = CLoadingExt::ExtTilts[ID] ? CLoadingExt::TiltTypes.size() : 1;
    pImageData.resize(FacingCount * TiltCount, nullptr);

    const auto& loadedTilts = CLoadingExt::LoadedTilts[ID];
    for (int i = 0; i < FacingCount; ++i)
    {
        for (int tiltIdx : loadedTilts)
        {
            int idx = i * TiltCount + tiltIdx;
            FString imageName = CLoadingExt::GetImageName(ID, i, false, false, false, tiltIdx);
            pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
            if (tiltIdx == 0 && ImageDataClassSafe::IsVisibleImage(pImageData[idx]))
                ShouldUseDefaultImage = false;
        }
    }
 
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "Image.ConditionYellow"))
        ConditionYellowImage = Renderer::GetOrCreateAircraft(*pValue);
    
    if (auto pValue = Variables::RulesMap.TryGetString(ID, "Image.ConditionRed"))
        ConditionRedImage = Renderer::GetOrCreateAircraft(*pValue);
    
    if (ExtConfigs::UseDefaultUnitImage)
        DefaultImage = Renderer::GetOrCreateAircraft("FA2DEFAULT_AIRCRAFT");

    Cloakable = Variables::RulesMap.GetBool(ID, "Cloakable");

    InitTechnoAttachmentInfo();
}

void InfantryType::Init(FString_view id)
{
    ID = id;
    Type = CLoadingExt::GameObjectType::Infantry;

    IsImageLoaded = CLoadingExt::IsImageLoaded(ID);
    if (!IsImageLoaded)
    {
        CLoadingExt::GetExtension()->LoadObjects(ID, Type);
        IsImageLoaded = true;
    }

    FacingCount = 8;
    IsDeployer = Variables::RulesMap.GetBool(ID, "Deployer");
    Swimable = CLoadingExt::SwimableInfantries.contains(ID);
    Cloakable = Variables::RulesMap.GetBool(ID, "Cloakable");
    
    ShouldUseDefaultImage = true;
    for (int i = 0; i < FacingCount; ++i)
    {
        FString imageName = CLoadingExt::GetImageName(ID, i);
        pImageData[i] = CLoadingExt::GetImageDataFromMap(imageName);
        if (ImageDataClassSafe::IsVisibleImage(pImageData[i]))
            ShouldUseDefaultImage = false;

        if (ExtConfigs::InGameDisplay_Shadow)
        {
            imageName = CLoadingExt::GetImageName(ID, i, true);
            pShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);
        }

        if (IsDeployer)
        {
            imageName = CLoadingExt::GetImageName(ID, i, false, true, false);
            pDeployImageData[i] = CLoadingExt::GetImageDataFromMap(imageName);

            if (!ImageDataClassSafe::IsValidImage(pDeployImageData[i]))
                pDeployImageData[i] = pImageData[i];

            if (ExtConfigs::InGameDisplay_Shadow)
            {
                imageName = CLoadingExt::GetImageName(ID, i, true, true, false);
                pDeployShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);

                if (!ImageDataClassSafe::IsValidImage(pDeployShadowData[i]))
                    pDeployShadowData[i] = pShadowData[i];
            }
        }

        if (Swimable)
        {
            imageName = CLoadingExt::GetImageName(ID, i, false, false, true);
            pWaterImageData[i] = CLoadingExt::GetImageDataFromMap(imageName);

            if (!ImageDataClassSafe::IsValidImage(pWaterImageData[i]))
                pWaterImageData[i] = pImageData[i];

            if (ExtConfigs::InGameDisplay_Shadow)
            {
                imageName = CLoadingExt::GetImageName(ID, i, true, false, true);
                pWaterShadowData[i] = CLoadingExt::GetImageDataFromMap(imageName);

                if (!ImageDataClassSafe::IsValidImage(pWaterShadowData[i]))
                    pWaterShadowData[i] = pShadowData[i];
            }
        }
    }

    if (ExtConfigs::UseDefaultUnitImage)
        DefaultImage = Renderer::GetOrCreateInfantry("FA2DEFAULT_INFANTRY");

    InitTechnoAttachmentInfo();
}

ImageDataClassSafe* SmudgeType::GetImageData() const
{
    return pImageData;
}

ImageDataClassSafe* TerrainType::GetImageData() const
{
    return pImageData;
}

ImageDataClassSafe* TerrainType::GetShadowData() const
{
    return pShadowData;
}

ImageDataClassSafe* TerrainType::GetAlphaImageData() const
{
    return pAlphaImageData;
}

ImageDataClassSafe* OverlayType::GetImageData(BYTE nOverlayData) const
{
    return pImageData[nOverlayData];
}

ImageDataClassSafe* OverlayType::GetShadowData(BYTE nOverlayData) const
{
    return pShadowData[nOverlayData];
}

bool Renderer::OverlayType::IsBridge() const
{
    return IsHighBridge() ||
        (OverlayIndex >= 0x4A && OverlayIndex <= 0x65) ||
        (OverlayIndex >= 0xCD && OverlayIndex <= 0xEC);
}

bool Renderer::OverlayType::IsHighBridge() const
{
    return OverlayIndex == 0x18 || OverlayIndex == 0x19 ||
        OverlayIndex == 0x3B || OverlayIndex == 0x3C ||
        OverlayIndex == 0xED || OverlayIndex == 0xEE ||
        CMapDataExt::IsExtraBridgeOverlay(OverlayIndex);
}

bool Renderer::OverlayType::IsVisibleInMapRendererOrNormal() const
{
    return OverlayIndex != 0xffff && (!CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(ID)
        == CIsoViewExt::MapRendererIgnoreObjects.end());
}

std::vector<std::unique_ptr<ImageDataClassSafe>>* BuildingType::GetImageData(int rawFacing, int status, int forceFacing) const
{
    int nFacing = 0;
    if (FacingCount > 1)
    {
        nFacing = (FacingCount + 7 * FacingCount / 8 - (rawFacing * FacingCount / 256) % FacingCount) % FacingCount;
    }
    if (forceFacing > -1)
    {
        nFacing = forceFacing;
    }

    std::vector<std::unique_ptr<ImageDataClassSafe>>* ret = nullptr;
    switch (status)
    {
    case CLoadingExt::GBIN_NORMAL:
        ret = pImageData[nFacing];
        break;
    case CLoadingExt::GBIN_DAMAGED:
        ret = pDamagedImageData[nFacing];
        break;
    case CLoadingExt::GBIN_RUBBLE:
        ret = pRubbleImageData[nFacing];
        break;
    case CLoadingExt::GBIN_GARRISONDAMAGED:
        ret = pGarrisonDamagedImageData[nFacing];
        break;
    default:
        break;
    }

    static std::vector<std::unique_ptr<ImageDataClassSafe>> emptyVec = [] {
        std::vector<std::unique_ptr<ImageDataClassSafe>> v;

        auto p = std::make_unique<ImageDataClassSafe>();
        p->pPalette = Palette::PALETTE_UNIT;
        p->ClipOffsets.FullWidth = 0;
        p->ClipOffsets.LeftOffset = 0;

        v.push_back(std::move(p));
        return v;
        }();

    return ret ? ret : &emptyVec;
}

ImageDataClassSafe* BuildingType::GetShadowData(int nFacing, int status) const
{
    switch (status)
    {
    case CLoadingExt::GBIN_NORMAL:
        return pShadowData[nFacing];
    case CLoadingExt::GBIN_DAMAGED:
        return pDamagedShadowData[nFacing];
    case CLoadingExt::GBIN_RUBBLE:
        return pRubbleShadowData[nFacing];
    case CLoadingExt::GBIN_GARRISONDAMAGED:
        return pGarrisonDamagedShadowData[nFacing];
    default:
        break;
    }
    return pShadowData[nFacing];
}

ImageDataClassSafe* Renderer::BuildingType::GetAlphaImageData(int rawFacing) const
{
    return pAlphaImageData[rawFacing * FacingCount / 256];
}

ImageDataClassSafe* Renderer::BuildingType::GetBundledImageData(int forceFacing)
{
    if (!pBundledImageData[forceFacing])
    {
        auto clips = GetImageData(0, 0, forceFacing);
        pBundledImageData[forceFacing] = std::move(CLoadingExt::BindClippedImages(*clips));
    }
    return pBundledImageData[forceFacing].get();
}

void Renderer::BuildingType::InvalidateCachedBundles()
{
    for (int i = 0; i < FACING_MAX; ++i)
    {
        if (!pBundledImageData[i])
            continue;

        pBundledImageData[i]->ReleaseCachedTextures();
        pBundledImageData[i].reset();
    }
}

VehicleType* Renderer::VehicleType::GetAlteredType(const CUnitDataFS& obj, const LandType landType)
{
    VehicleType* pType = this;
    if (ExtConfigs::InGameDisplay_Water)
    {
        if ((landType == LandType::Water || landType == LandType::Beach) && !obj.IsAboveGround)
        {
            pType = WaterImage;
        }
    }
    if (ExtConfigs::InGameDisplay_Damage)
    {
        int HP = obj.Health;
        if (static_cast<int>((CMapDataExt::ConditionYellow + 0.001f) * 256) > HP)
        {
            pType = ConditionYellowImage;
        }
        if (static_cast<int>((CMapDataExt::ConditionRed + 0.001f) * 256) > HP)
        {
            pType = ConditionRedImage;
        }
        if (ExtConfigs::InGameDisplay_Water)
        {
            if ((landType == LandType::Water || landType == LandType::Beach) && !obj.IsAboveGround)
            {
                if (static_cast<int>((CMapDataExt::ConditionYellow + 0.001f) * 256) > HP)
                {
                    pType = ConditionYellowWaterImage;
                }
                if (static_cast<int>((CMapDataExt::ConditionRed + 0.001f) * 256) > HP)
                {
                    pType = ConditionRedWaterImage;
                }
            }
        }
    }

    if (ExtConfigs::InGameDisplay_Deploy && obj.Status == "Unload")
    {
        pType = UnloadingImage;
    }

    return pType;
}

ImageDataClassSafe* Renderer::VehicleType::GetImageData(const CUnitDataFS& obj, const LandType landType, const int rampType)
{
    auto pType = GetAlteredType(obj, landType);
    if (!pType)
        pType = this;

    if (DefaultImage && ExtConfigs::UseDefaultUnitImage && pType->ShouldUseDefaultImage)
        pType = DefaultImage;

    int nFacing = (std::clamp(obj.Facing, 0, 255) * pType->FacingCount / 256) % pType->FacingCount;
    int tiltIdx = (pType->TiltCount == 1 ? 0 : RampType2TiltType(rampType));

    if (tiltIdx > 0)
    {
        auto& loaded = CLoadingExt::LoadedTilts[pType->ID];
        if (loaded.find(tiltIdx) == loaded.end())
        {
            CLoadingExt::GetExtension()->LoadVehicleOrAircraft(pType->ID, tiltIdx);
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                int idx = i * pType->TiltCount + tiltIdx;
                FString imageName = CLoadingExt::GetImageName(pType->ID, i, false, false, false, tiltIdx);
                pType->pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
                if (ExtConfigs::InGameDisplay_Shadow)
                {
                    FString shadowName = CLoadingExt::GetImageName(pType->ID, i, true, false, false, tiltIdx);
                    pType->pShadowData[idx] = CLoadingExt::GetImageDataFromMap(shadowName);
                }
            }
        }
    }

    return pType->pImageData[nFacing * pType->TiltCount + tiltIdx];
}

ImageDataClassSafe* Renderer::VehicleType::GetShadowData(const CUnitDataFS& obj, const LandType landType, const int rampType)
{
    auto pType = GetAlteredType(obj, landType);
    if (!pType)
        pType = this;

    if (DefaultImage && ExtConfigs::UseDefaultUnitImage && pType->ShouldUseDefaultImage)
        pType = DefaultImage;

    int nFacing = (std::clamp(obj.Facing, 0, 255) * pType->FacingCount / 256) % pType->FacingCount;
    int tiltIdx = (pType->TiltCount == 1 ? 0 : RampType2TiltType(rampType));

    if (tiltIdx > 0)
    {
        auto& loaded = CLoadingExt::LoadedTilts[pType->ID];
        if (loaded.find(tiltIdx) == loaded.end())
        {
            CLoadingExt::GetExtension()->LoadVehicleOrAircraft(pType->ID, tiltIdx);
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                int idx = i * pType->TiltCount + tiltIdx;
                FString imageName = CLoadingExt::GetImageName(pType->ID, i, false, false, false, tiltIdx);
                pType->pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
                if (ExtConfigs::InGameDisplay_Shadow)
                {
                    FString shadowName = CLoadingExt::GetImageName(pType->ID, i, true, false, false, tiltIdx);
                    pType->pShadowData[idx] = CLoadingExt::GetImageDataFromMap(shadowName);
                }
            }
        }
    }

    return pType->pShadowData[nFacing * pType->TiltCount + tiltIdx];
}

ImageDataClassSafe* Renderer::VehicleType::GetTechnoAttachmentImageData(int nFacing, bool bShadow, const int rampType) const
{
    auto pType = this;
    if (DefaultImage && ExtConfigs::UseDefaultUnitImage_TechnoAttachment && pType->ShouldUseDefaultImage)
        pType = DefaultImage;
    int tiltIdx = (pType->TiltCount == 1 ? 0 : RampType2TiltType(rampType));

    if (tiltIdx > 0)
    {
        auto& loaded = CLoadingExt::LoadedTilts[pType->ID];
        if (loaded.find(tiltIdx) == loaded.end())
        {
            CLoadingExt::GetExtension()->LoadVehicleOrAircraft(pType->ID, tiltIdx);
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                int idx = i * pType->TiltCount + tiltIdx;
                FString imageName = CLoadingExt::GetImageName(pType->ID, i, false, false, false, tiltIdx);
                pType->pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
                if (ExtConfigs::InGameDisplay_Shadow)
                {
                    FString shadowName = CLoadingExt::GetImageName(pType->ID, i, true, false, false, tiltIdx);
                    pType->pShadowData[idx] = CLoadingExt::GetImageDataFromMap(shadowName);
                }
            }
        }
    }

    int index = nFacing * pType->TiltCount + tiltIdx;
    return bShadow ? pType->pShadowData[index] : pType->pImageData[index];
}

AircraftType* Renderer::AircraftType::GetAlteredType(const CAircraftDataFS& obj)
{
    AircraftType* pType = this;
    if (ExtConfigs::InGameDisplay_Damage)
    {
        int HP = obj.Health;
        if (static_cast<int>((CMapDataExt::ConditionYellow + 0.001f) * 256) > HP)
        {
            pType = ConditionYellowImage;
        }
        if (static_cast<int>((CMapDataExt::ConditionRed + 0.001f) * 256) > HP)
        {
            pType = ConditionRedImage;
        }
    }

    return pType;
}

ImageDataClassSafe* Renderer::AircraftType::GetImageData(const CAircraftDataFS& obj, const int rampType)
{
    auto pType = GetAlteredType(obj);
    if (!pType)
        pType = this;

    if (DefaultImage && ExtConfigs::UseDefaultUnitImage && pType->ShouldUseDefaultImage)
        pType = DefaultImage;

    int nFacing = (std::clamp(obj.Facing, 0, 255) * pType->FacingCount / 256) % pType->FacingCount;
    int tiltIdx = (pType->TiltCount == 1 ? 0 : RampType2TiltType(rampType));

    if (tiltIdx > 0)
    {
        auto& loaded = CLoadingExt::LoadedTilts[pType->ID];
        if (loaded.find(tiltIdx) == loaded.end())
        {
            CLoadingExt::GetExtension()->LoadVehicleOrAircraft(pType->ID, tiltIdx);
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                int idx = i * pType->TiltCount + tiltIdx;
                FString imageName = CLoadingExt::GetImageName(pType->ID, i, false, false, false, tiltIdx);
                pType->pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
            }
        }
    }

    return pType->pImageData[nFacing * pType->TiltCount + tiltIdx];
}

ImageDataClassSafe* Renderer::AircraftType::GetTechnoAttachmentImageData(int nFacing, const int rampType) const
{
    auto pType = this;
    if (DefaultImage && ExtConfigs::UseDefaultUnitImage_TechnoAttachment && pType->ShouldUseDefaultImage)
        pType = DefaultImage;
    int tiltIdx = (pType->TiltCount == 1 ? 0 : RampType2TiltType(rampType));

    if (tiltIdx > 0)
    {
        auto& loaded = CLoadingExt::LoadedTilts[pType->ID];
        if (loaded.find(tiltIdx) == loaded.end())
        {
            CLoadingExt::GetExtension()->LoadVehicleOrAircraft(pType->ID, tiltIdx);
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                int idx = i * pType->TiltCount + tiltIdx;
                FString imageName = CLoadingExt::GetImageName(pType->ID, i, false, false, false, tiltIdx);
                pType->pImageData[idx] = CLoadingExt::GetImageDataFromMap(imageName);
            }
        }
    }

    return pType->pImageData[nFacing * pType->TiltCount + tiltIdx];
}

ImageDataClassSafe* Renderer::InfantryType::GetImageData(const MapObjects::Data& obj, const LandType landType) const
{
    int nFacing = 7 - (std::clamp(obj.Facing, 0, 255) / 32) % 8;
    if (DefaultImage && ExtConfigs::UseDefaultUnitImage && ShouldUseDefaultImage)
        return DefaultImage->pImageData[nFacing];

    bool bWater = ExtConfigs::InGameDisplay_Water && Swimable
        && (landType == LandType::Water || landType == LandType::Beach)
        && !obj.IsAboveGround;

    if (bWater)
        return pWaterImageData[nFacing];

    bool bDeploy = ExtConfigs::InGameDisplay_Deploy
        && obj.Status == "Unload" && IsDeployer;

    if (bDeploy)
        return pDeployImageData[nFacing];
    return pImageData[nFacing];
}

ImageDataClassSafe* Renderer::InfantryType::GetShadowData(const MapObjects::Data& obj, const LandType landType) const
{
    int nFacing = 7 - (std::clamp(obj.Facing, 0, 255) / 32) % 8;
    if (DefaultImage && ExtConfigs::UseDefaultUnitImage && ShouldUseDefaultImage)
        return DefaultImage->pShadowData[nFacing];

    bool bWater = ExtConfigs::InGameDisplay_Water && Swimable
        && (landType == LandType::Water || landType == LandType::Beach)
        && !obj.IsAboveGround;

    if (bWater)
        return pWaterShadowData[nFacing];

    bool bDeploy = ExtConfigs::InGameDisplay_Deploy
        && obj.Status == "Unload" && IsDeployer;

    if (bDeploy)
        return pDeployShadowData[nFacing];
    return pShadowData[nFacing];
}

ImageDataClassSafe* Renderer::InfantryType::GetTechnoAttachmentImageData(int nFacing, bool bShadow) const
{
    if (DefaultImage && ExtConfigs::UseDefaultUnitImage_TechnoAttachment && ShouldUseDefaultImage)
        return bShadow ? DefaultImage->pShadowData[nFacing] : DefaultImage->pImageData[nFacing];

    return bShadow ? pShadowData[nFacing] : pImageData[nFacing];
}

SmudgeType* Renderer::GetOrCreateSmudge(FString_view id)
{
    auto [itr, inserted] = SmudgeTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id);

    return &itr->second;
}

TerrainType* Renderer::GetOrCreateTerrain(FString_view id)
{
    auto [itr, inserted] = TerrainTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id);

    return &itr->second;
}

OverlayType* Renderer::GetOrCreateOverlay(WORD nOverlay)
{
    static unsigned revision = 0;
    if (revision != TriggerRegistry::overlayRevision)
    {
        revision = TriggerRegistry::overlayRevision;
        OverlayTypes.clear();
    }
    auto [itr, inserted] = OverlayTypes.try_emplace(nOverlay);

    if (inserted)
        itr->second.Init(nOverlay);

    return &itr->second;
}

BuildingType* Renderer::GetOrCreateBuilding(FString_view id)
{
    auto [itr, inserted] = BuildingTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id); 

    return &itr->second;
}

VehicleType* Renderer::GetOrCreateVehicle(FString_view id)
{
    auto [itr, inserted] = VehicleTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id);

    return &itr->second;
}

AircraftType* Renderer::GetOrCreateAircraft(FString_view id)
{
    auto [itr, inserted] = AircraftTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id);

    return &itr->second;
}

InfantryType* Renderer::GetOrCreateInfantry(FString_view id)
{
    auto [itr, inserted] = InfantryTypes.try_emplace(id);

    if (inserted)
        itr->second.Init(id);

    return &itr->second;
}

void Renderer::Building::Reload(short index)
{
    Visible = false;
    firstDrawA = true;
    firstDrawB = true;
    Group = {};
    Slot = index;
    const auto* object = MapObjects::Objects(MapObjects::Kind::Building).At(index);
    if (!object)
    {
        pType = nullptr;
        pObjectData = nullptr;
        return;
    }
    Placement = object->Placement;
    pObjectData = MapObjects::RenderData(MapObjects::Kind::Building, *object);
    const auto& data = *pObjectData;
    if (!pType || typeEpoch != TypeEpoch || objectRevision != object->Revision)
    {
        pType = GetOrCreateBuilding(data.TypeID);
        typeEpoch = TypeEpoch;
        objectRevision = object->Revision;
    }
    if (static_cast<size_t>(index) >= CMapDataExt::BuildingRenderDatasFix.size()) return;
    pRenderData = &CMapDataExt::BuildingRenderDatasFix[index];
    pCellData = CMapData::Instance->TryGetCellAt(pRenderData->X, pRenderData->Y);
    BuildingSeed = object->BuildingSeed;
    HouseColor = pRenderData->HouseColor;

    if (CLoadingExt::ObjectsNeedReloaded)
    {
        auto pType = GetType();

        if (ExtConfigs::DirectXRendering)
        {
            bool bunker = pType->CanOccupyFire && pType->TechLevel < 0;
            for (int i = 0; i < pType->FacingCount; ++i)
            {
                for (int j = 0; j < (bunker ? 4 : 3); ++j)
                {
                    auto clips = pType->GetImageData(i, j);
                    for (auto &pData : *clips)
                    {
                        if (ImageDataClassSafe::IsValidImage(pData.get()))
                        {                   
                            pData->GetBuildingColoredTextures(pData->pPalette, HouseColor, true);
                        }
                    }
    
                    auto pData = pType->GetShadowData(i, j);
                    if (ImageDataClassSafe::IsValidImage(pData))
                    {                   
                        pData->GetTexture();
                    }
                }
            }
        }

        for (int upgrade = 0; upgrade < pRenderData->PowerUpCount; ++upgrade)
        {
            const auto &upg = upgrade == 0 ? pRenderData->PowerUp1 : (upgrade == 1 ? pRenderData->PowerUp2 : pRenderData->PowerUp3);
            if (upg.GetLength() == 0)
                continue;

            auto pUpgType = Renderer::GetOrCreateBuilding(upg);
            auto pUpgData = pUpgType->GetBundledImageData(0);
            auto pUpgShadow = pUpgType->GetShadowData(0, 0);
            if (ExtConfigs::DirectXRendering)
            {
                if (ImageDataClassSafe::IsValidImage(pUpgData))
                {                   
                    pUpgData->GetBuildingColoredTextures(pUpgData->pPalette, HouseColor, true);
                }

                if (ImageDataClassSafe::IsValidImage(pUpgShadow))
                {                   
                    pUpgShadow->GetTexture();
                }
            }
        }
    }

    if (!CIsoViewExt::DrawStructures)
        return;

    bool FilterVisible = false;
    bool RenderMapVisible = false;
    if (CIsoViewExt::DrawStructuresFilter && CViewObjectsExt::BuildingBrushDlgBF)
    {     
        auto CheckValue = [&](int nCheckBoxIdx, const ppmfc::CString& src, const auto& dst)
        {
            if (CViewObjectsExt::BuildingBrushBoolsBF[nCheckBoxIdx - 1300])
            {
                if constexpr (std::is_integral_v<std::decay_t<decltype(dst)>>)
                    return static_cast<int>(dst) == atoi(src);
                else
                    return dst == src;
            }
            return true;
        };

        const auto& filter = CViewObjectsExt::ObjectFilterB;
        if (filter.empty() || std::find(filter.begin(), filter.end(), data.TypeID) != filter.end())
        {
            if (CheckValue(1300, CViewObjectsExt::BuildingBrushDlgBF->CString_House, data.House) &&
                CheckValue(1301, CViewObjectsExt::BuildingBrushDlgBF->CString_HealthPoint, data.Health) &&
                CheckValue(1302, CViewObjectsExt::BuildingBrushDlgBF->CString_Direction, data.Facing) &&
                CheckValue(1303, CViewObjectsExt::BuildingBrushDlgBF->CString_Sellable, data.AISellable) &&
                CheckValue(1304, CViewObjectsExt::BuildingBrushDlgBF->CString_Rebuildable, data.AIRebuildable) &&
                CheckValue(1305, CViewObjectsExt::BuildingBrushDlgBF->CString_EnergySupport, data.PoweredOn) &&
                CheckValue(1306, CViewObjectsExt::BuildingBrushDlgBF->CString_UpgradeCount, data.Upgrades) &&
                CheckValue(1307, CViewObjectsExt::BuildingBrushDlgBF->CString_Spotlight, data.SpotLight) &&
                CheckValue(1308, CViewObjectsExt::BuildingBrushDlgBF->CString_Upgrade1, data.Upgrade1) &&
                CheckValue(1309, CViewObjectsExt::BuildingBrushDlgBF->CString_Upgrade2, data.Upgrade2) &&
                CheckValue(1310, CViewObjectsExt::BuildingBrushDlgBF->CString_Upgrade3, data.Upgrade3) &&
                CheckValue(1311, CViewObjectsExt::BuildingBrushDlgBF->CString_AIRepairs, data.AIRepairable) &&
                CheckValue(1312, CViewObjectsExt::BuildingBrushDlgBF->CString_ShowName, data.Nominal) &&
                CheckValue(1313, CViewObjectsExt::BuildingBrushDlgBF->CString_Tag, data.Tag))
                FilterVisible = true;
        }
    }
    else if (!CIsoViewExt::DrawStructuresFilter)
    {
        FilterVisible = true;
    }

    if (!CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(GetData()->TypeID)
        == CIsoViewExt::MapRendererIgnoreObjects.end())
        RenderMapVisible = true;

    Visible = FilterVisible && RenderMapVisible;
}

void Renderer::Building::InitOnPaste(const CBuildingDataFS& data, BuildingRenderData& render)
{
    Visible = true;
    firstDrawA = true;
    firstDrawB = true;
    pObjectData = &data;
    pType = GetOrCreateBuilding(data.TypeID);
    pRenderData = &render;
    pCellData = CMapData::Instance->TryGetCellAt(pRenderData->X, pRenderData->Y);
    HouseColor = pRenderData->HouseColor;
}

const CBuildingDataFS* Renderer::Building::GetData()
{
    return pObjectData;
}

bool Renderer::Object::IsVisible()
{
    return Visible;
}

RemapColor Renderer::Object::GetHouseColor()
{
    return HouseColor;
}

RemapColor Renderer::FrameHouseColors::Get(const char* house)
{
    if (!house)
        return CMapDataExt::GetHouseRemapColor(nullptr);
    if (const auto it = values.find(house); it != values.end())
        return it->second;
    const auto color = CMapDataExt::GetHouseRemapColor(house);
    values.emplace(house, color);
    return color;
}

void Renderer::Vehicle::Reload(short index, FrameHouseColors* colors)
{
    Visible = false;
    const auto* object = MapObjects::Objects(MapObjects::Kind::Unit).At(index);
    if (!object)
    {
        pType = nullptr;
        pObjectData = nullptr;
        return;
    }
    pObjectData = MapObjects::RenderData(MapObjects::Kind::Unit, *object);
    const auto& data = *pObjectData;
    if (!pType || typeEpoch != TypeEpoch || objectRevision != object->Revision)
    {
        pType = GetOrCreateVehicle(data.TypeID);
        typeEpoch = TypeEpoch;
        objectRevision = object->Revision;
    }
    auto* type = static_cast<VehicleType*>(pType);
    HouseColor = colors ? colors->Get(data.House) : CMapDataExt::GetHouseRemapColor(data.House);

    if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering && type->FacingCount > 0)
    {
        auto pData = type->GetImageData(data, LandType::Water);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            auto newPal = PalettesManager::GetColoredPalette(pData->pPalette, HouseColor);
            pData->GetColoredTexture(newPal, HouseColor);
        }
        pData = type->GetImageData(data, LandType::Clear13);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            auto newPal = PalettesManager::GetColoredPalette(pData->pPalette, HouseColor);
            pData->GetColoredTexture(newPal, HouseColor);
        }

        pData = type->GetShadowData(data, LandType::Water);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            pData->GetTexture();
        }
        pData = type->GetShadowData(data, LandType::Clear13);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            pData->GetTexture();
        }
    }

    if (!CIsoViewExt::DrawUnits)
        return;

    bool FilterVisible = false;
    bool RenderMapVisible = false;

    if (CIsoViewExt::DrawUnitsFilter && CViewObjectsExt::VehicleBrushDlgF)
    {
        auto CheckValue = [&](int nCheckBoxIdx, const ppmfc::CString& src, const auto& dst)
        {
            if (CViewObjectsExt::VehicleBrushBoolsF[nCheckBoxIdx - 1300])
            {
                if constexpr (std::is_integral_v<std::decay_t<decltype(dst)>>)
                    return static_cast<int>(dst) == atoi(src);
                else
                    return dst == src;
            }
            return true;
        };
        const auto& filter = CViewObjectsExt::ObjectFilterV;
        if (filter.empty() || std::find(filter.begin(), filter.end(), data.TypeID) != filter.end())
        {
            if (CheckValue(1300, CViewObjectsExt::VehicleBrushDlgF->CString_House, data.House) &&
                CheckValue(1301, CViewObjectsExt::VehicleBrushDlgF->CString_HealthPoint, data.Health) &&
                CheckValue(1302, CViewObjectsExt::VehicleBrushDlgF->CString_State, data.Status) &&
                CheckValue(1303, CViewObjectsExt::VehicleBrushDlgF->CString_Direction, data.Facing) &&
                CheckValue(1304, CViewObjectsExt::VehicleBrushDlgF->CString_VeteranLevel, data.VeterancyPercentage) &&
                CheckValue(1305, CViewObjectsExt::VehicleBrushDlgF->CString_Group, data.Group) &&
                CheckValue(1306, CViewObjectsExt::VehicleBrushDlgF->CString_OnBridge, data.IsAboveGround) &&
                CheckValue(1307, CViewObjectsExt::VehicleBrushDlgF->CString_FollowerID, MapObjects::Objects(MapObjects::Kind::Unit).FollowIndex(*object)) &&
                CheckValue(1308, CViewObjectsExt::VehicleBrushDlgF->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
                CheckValue(1309, CViewObjectsExt::VehicleBrushDlgF->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
                CheckValue(1310, CViewObjectsExt::VehicleBrushDlgF->CString_Tag, data.Tag))
                FilterVisible = true;
        }
    }
    else if (!CIsoViewExt::DrawUnitsFilter)
    {
        FilterVisible = true;
    }

    if (!CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(GetData()->TypeID)
        == CIsoViewExt::MapRendererIgnoreObjects.end())
        RenderMapVisible = true;

    Visible = FilterVisible && RenderMapVisible;
}

const CUnitDataFS* Renderer::Vehicle::GetData()
{
    return pObjectData;
}

void Renderer::Infantry::Reload(short index, FrameHouseColors* colors)
{
    Visible = false;
    const auto* object = MapObjects::Objects(MapObjects::Kind::Infantry).At(index);
    if (!object)
    {
        pType = nullptr;
        pObjectData = nullptr;
        return;
    }
    pObjectData = MapObjects::RenderData(MapObjects::Kind::Infantry, *object);
    const auto& data = *pObjectData;
    if (!pType || typeEpoch != TypeEpoch || objectRevision != object->Revision)
    {
        pType = GetOrCreateInfantry(data.TypeID);
        typeEpoch = TypeEpoch;
        objectRevision = object->Revision;
    }
    auto* type = static_cast<InfantryType*>(pType);
    HouseColor = colors ? colors->Get(data.House) : CMapDataExt::GetHouseRemapColor(data.House);

    if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering && type->FacingCount > 0)
    {
        auto pData = type->GetImageData(data, LandType::Water);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            auto newPal = PalettesManager::GetColoredPalette(pData->pPalette, HouseColor);
            pData->GetColoredTexture(newPal, HouseColor);
        }
        pData = type->GetImageData(data, LandType::Clear13);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            auto newPal = PalettesManager::GetColoredPalette(pData->pPalette, HouseColor);
            pData->GetColoredTexture(newPal, HouseColor);
        }

        pData = type->GetShadowData(data, LandType::Water);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            pData->GetTexture();
        }
        pData = type->GetShadowData(data, LandType::Clear13);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            pData->GetTexture();
        }
    }

    if (!CIsoViewExt::DrawInfantries)
        return;

    bool FilterVisible = false;
    bool RenderMapVisible = false;
    if (CIsoViewExt::DrawInfantriesFilter && CViewObjectsExt::InfantryBrushDlgF)
    {
        auto CheckValue = [&](int nCheckBoxIdx, const ppmfc::CString& src, const auto& dst)
        {
            if (CViewObjectsExt::InfantryBrushBoolsF[nCheckBoxIdx - 1300])
            {
                if constexpr (std::is_integral_v<std::decay_t<decltype(dst)>>)
                    return static_cast<int>(dst) == atoi(src);
                else
                    return dst == src;
            }
            return true;
        };

        const auto& filter = CViewObjectsExt::ObjectFilterI;
        if (filter.empty() || std::find(filter.begin(), filter.end(), data.TypeID) != filter.end())
        {
            if (CheckValue(1300, CViewObjectsExt::InfantryBrushDlgF->CString_House, data.House) &&
                CheckValue(1301, CViewObjectsExt::InfantryBrushDlgF->CString_HealthPoint, data.Health) &&
                CheckValue(1302, CViewObjectsExt::InfantryBrushDlgF->CString_State, data.Status) &&
                CheckValue(1303, CViewObjectsExt::InfantryBrushDlgF->CString_Direction, data.Facing) &&
                CheckValue(1304, CViewObjectsExt::InfantryBrushDlgF->CString_VerteranStatus, data.VeterancyPercentage) &&
                CheckValue(1305, CViewObjectsExt::InfantryBrushDlgF->CString_Group, data.Group) &&
                CheckValue(1306, CViewObjectsExt::InfantryBrushDlgF->CString_OnBridge, data.IsAboveGround) &&
                CheckValue(1307, CViewObjectsExt::InfantryBrushDlgF->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
                CheckValue(1308, CViewObjectsExt::InfantryBrushDlgF->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
                CheckValue(1309, CViewObjectsExt::InfantryBrushDlgF->CString_Tag, data.Tag))
                FilterVisible = true;
        }
    }
    else if (!CIsoViewExt::DrawInfantriesFilter)
    {
        FilterVisible = true;
    }

    if (!CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(GetData()->TypeID)
        == CIsoViewExt::MapRendererIgnoreObjects.end())
        RenderMapVisible = true;

    Visible = FilterVisible && RenderMapVisible;
}

const MapObjects::Data* Renderer::Infantry::GetData()
{
    return pObjectData;
}

void Renderer::Infantry::OffsetInfantrySubcell(int& x, int& y, int rampType)
{
	OffsetInfantrySubcell(x, y, GetData()->SubCell, rampType);
}

void Renderer::Infantry::OffsetInfantrySubcell(int& x, int& y, int subcell, int rampType)
{
	int rampSide = -1;
    switch (subcell)
    {
    case 2:
        x += 15;
        y += 15;
		rampSide = 1;
		break;
    case 3:
        x -= 15;
        y += 15;
		rampSide = 3;
        break;
    case 4:
        y += 22;
		rampSide = 2;
        break;
    default:
        y += 15;
        break;
    }
    if (CFinalSunApp::Instance->FlatToGround)
		return;

	if (rampType == 0)
		return;

    if (rampType >= 16)
    {
		y -= 7;
		return;
	}

    if (rampType - 1 >= 12 && rampType - 1 <= 15)
    {
        y -= 7;
    }
    switch (rampSide)
    {
    case 0:
		y -= 15 * RampTypes[rampType - 1].top / 2;
        break;
    case 1:
		y -= 15 * RampTypes[rampType - 1].right / 2;
        break;
    case 2:
		y -= 15 * RampTypes[rampType - 1].bottom / 2;
        break;
    case 3:
		y -= 15 * RampTypes[rampType - 1].left / 2;
        break;
    case -1:
		y -= 15 * RampTypes[rampType - 1].left / 2;
        break;
	default:
        break;
    }
}

void Renderer::Aircraft::Reload(short index, FrameHouseColors* colors)
{
    Visible = false;
    const auto* object = MapObjects::Objects(MapObjects::Kind::Aircraft).At(index);
    if (!object)
    {
        pType = nullptr;
        pObjectData = nullptr;
        return;
    }
    pObjectData = MapObjects::RenderData(MapObjects::Kind::Aircraft, *object);
    const auto& data = *pObjectData;
    if (!pType || typeEpoch != TypeEpoch || objectRevision != object->Revision)
    {
        pType = GetOrCreateAircraft(data.TypeID);
        typeEpoch = TypeEpoch;
        objectRevision = object->Revision;
    }
    auto* type = static_cast<AircraftType*>(pType);
    HouseColor = colors ? colors->Get(data.House) : CMapDataExt::GetHouseRemapColor(data.House);

    if (CLoadingExt::ObjectsNeedReloaded && ExtConfigs::DirectXRendering && type->FacingCount > 0)
    {
        auto pData = type->GetImageData(data);
        if (ImageDataClassSafe::IsValidImage(pData))
        {
            auto newPal = PalettesManager::GetColoredPalette(pData->pPalette, HouseColor);
            pData->GetColoredTexture(newPal, HouseColor);
        }
    }

    if (!CIsoViewExt::DrawAircrafts)
        return;

    bool FilterVisible = false;
    bool RenderMapVisible = false;
    if (CIsoViewExt::DrawAircraftsFilter && CViewObjectsExt::AircraftBrushDlgF)
    {
        auto CheckValue = [&](int nCheckBoxIdx, const ppmfc::CString& src, const auto& dst)
        {
            if (CViewObjectsExt::AircraftBrushBoolsF[nCheckBoxIdx - 1300])
            {
                if constexpr (std::is_integral_v<std::decay_t<decltype(dst)>>)
                    return static_cast<int>(dst) == atoi(src);
                else
                    return dst == src;
            }
            return true;
        };
        const auto& filter = CViewObjectsExt::ObjectFilterA;
        if (filter.empty() || std::find(filter.begin(), filter.end(), data.TypeID) != filter.end())
        {
            if (CheckValue(1300, CViewObjectsExt::AircraftBrushDlgF->CString_House, data.House) &&
                CheckValue(1301, CViewObjectsExt::AircraftBrushDlgF->CString_HealthPoint, data.Health) &&
                CheckValue(1302, CViewObjectsExt::AircraftBrushDlgF->CString_Direction, data.Facing) &&
                CheckValue(1303, CViewObjectsExt::AircraftBrushDlgF->CString_State, data.Status) &&
                CheckValue(1304, CViewObjectsExt::AircraftBrushDlgF->CString_VeteranLevel, data.VeterancyPercentage) &&
                CheckValue(1305, CViewObjectsExt::AircraftBrushDlgF->CString_Group, data.Group) &&
                CheckValue(1306, CViewObjectsExt::AircraftBrushDlgF->CString_AutoCreateNoRecruitable, data.AutoNORecruitType) &&
                CheckValue(1307, CViewObjectsExt::AircraftBrushDlgF->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType) &&
                CheckValue(1308, CViewObjectsExt::AircraftBrushDlgF->CString_Tag, data.Tag))
                FilterVisible = true;
        }
    }
    else if (!CIsoViewExt::DrawAircraftsFilter)
    {
        FilterVisible = true;
    }

    if (!CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(GetData()->TypeID)
        == CIsoViewExt::MapRendererIgnoreObjects.end())
        RenderMapVisible = true;

    Visible = FilterVisible && RenderMapVisible;
}

const CAircraftDataFS* Renderer::Aircraft::GetData()
{
    return pObjectData;
}

VehicleType* Renderer::Vehicle::GetType()
{
    return static_cast<VehicleType*>(pType);
}

InfantryType* Renderer::Infantry::GetType()
{
    return static_cast<InfantryType*>(pType);
}

AircraftType* Renderer::Aircraft::GetType()
{
    return static_cast<AircraftType*>(pType);
}

BuildingType* Renderer::Building::GetType()
{
    return static_cast<BuildingType*>(pType);
}

BuildingRenderData* Renderer::Building::GetRender()
{
    return pRenderData;
}

CellData * Renderer::Building::GetCellData()
{
    return pCellData;
}

bool Renderer::ObjectType::IsVisibleInMapRendererOrNormal() const
{
    return !CIsoViewExt::RenderingMap
        || CIsoViewExt::RenderingMap
        && CIsoViewExt::MapRendererIgnoreObjects.find(ID)
        == CIsoViewExt::MapRendererIgnoreObjects.end();
}
