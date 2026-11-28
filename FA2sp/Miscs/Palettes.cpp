#include "Palettes.h"
#include "Hooks.INI.h"

#include <CPalette.h>
#include <Drawing.h>
#include <CMixFile.h>
#include <CLoading.h>

#include <algorithm>

#include "../Ext/CFinalSunDlg/Body.h"
#include "../Ext/CMapData/Body.h"
#include "../Ext/CLoading/Body.h"
#include "MultiSelection.h"
#include "../Ext/CIsoView/RendererTypes.h"

const LightingStruct LightingStruct::NoLighting = { -1,-1,-1,-1,-1,-1 };
LightingStruct LightingStruct::CurrentLighting;

FMap<Palette*> PalettesManager::OriginPaletteFiles;
std::unordered_map<Palette*, std::map<std::pair<RemapColor, LightingStruct>, LightingPalette>> PalettesManager::CalculatedPaletteFiles;
std::unordered_map<Palette*, std::unordered_map<RemapColor, LightingPalette>> PalettesManager::CalculatedColoredPaletteFiles;
std::unordered_map<Palette*, std::map<std::pair<RemapColor, LightingStruct>, LightingPalette>> PalettesManager::CalculatedDimmedPaletteFiles;
std::unordered_map<Palette*, std::map<LightingStruct, LightingPalette>> PalettesManager::CalculatedPaletteFilesNoRemap;
PaletteCache::CacheMap PaletteCache::Cache;
std::map<RemapColor, std::array<BGRStruct, 16>> PaletteCache::CalculatedRemapableColors;
std::list<LightingPalette> PalettesManager::CalculatedObjectPaletteFiles;
std::vector<Palette*> PalettesManager::CalculatedMixedPalettes;
Palette* PalettesManager::CurrentIso;
bool PalettesManager::NeedReloadLighting = false;

void PalettesManager::Release()
{
    Logger::Debug("PalettesManager: Releasing palettes.\n");
    for (auto& pair : PalettesManager::OriginPaletteFiles)
        if (pair.second && pair.second != Palette::PALETTE_UNIT &&
            pair.second != Palette::PALETTE_ISO &&
            pair.second != Palette::PALETTE_THEATER &&
            pair.second != Palette::PALETTE_LIB)
            GameDelete(pair.second);
    for (auto& p : PalettesManager::CalculatedMixedPalettes)
        if (p) GameDelete(p);

    PalettesManager::OriginPaletteFiles.clear();
    PaletteCache::CalculatedRemapableColors.clear();
    PaletteCache::Cache.clear();
    PalettesManager::CalculatedPaletteFiles.clear();
    PalettesManager::CalculatedColoredPaletteFiles.clear();
    PalettesManager::CalculatedPaletteFilesNoRemap.clear();
    PalettesManager::CalculatedDimmedPaletteFiles.clear();
    PalettesManager::CalculatedObjectPaletteFiles.clear();
    PalettesManager::CalculatedMixedPalettes.clear();
    PalettesManager::NeedReloadLighting = true;
}

Palette* PalettesManager::GetCurrentIso()
{
    return PalettesManager::CurrentIso;
}

Palette* PalettesManager::LoadPalette(FString palname)
{
    auto itr = PalettesManager::OriginPaletteFiles.find(palname);
    if (itr != PalettesManager::OriginPaletteFiles.end())
        return itr->second;
    
    auto palToLoad = palname;
    palToLoad.Replace("iso\233NotAutoTinted", "iso");
    palToLoad.Replace("iso\233AutoTinted", "iso");

    if (auto pBuffer = (BytePalette*)CLoadingExt::GetExtension()->ReadWholeFile(palToLoad))
    {
        auto pPalette = GameCreate<Palette>();
        for (int i = 0; i < 256; ++i)
        {
            pPalette->Data[i].R = pBuffer->Data[i].red << 2;
            pPalette->Data[i].G = pBuffer->Data[i].green << 2;
            pPalette->Data[i].B = pBuffer->Data[i].blue << 2;
        }
        GameDelete(pBuffer);
        PalettesManager::OriginPaletteFiles[palname] = pPalette;
        return pPalette;
    }

    return nullptr;
}

Palette* PalettesManager::LoadTiberiumCellAnimPalette(BGRStruct& color, FString palname)
{
    FString paltable;
    paltable.Format("CellAnim%d%d%d", color.R, color.G, color.B);
    auto itr = PalettesManager::OriginPaletteFiles.find(paltable);
    if (itr != PalettesManager::OriginPaletteFiles.end())
        return itr->second;
    
    if (auto pBuffer = (BytePalette*)CLoadingExt::GetExtension()->ReadWholeFile(palname))
    {
        auto pPalette = GameCreate<Palette>();
        for (int i = 0; i < 256; ++i)
        {
            pPalette->Data[i].R = pBuffer->Data[i].red << 2;
            pPalette->Data[i].G = pBuffer->Data[i].green << 2;
            pPalette->Data[i].B = pBuffer->Data[i].blue << 2;
        }
        GameDelete(pBuffer);
        PalettesManager::OriginPaletteFiles[palname] = pPalette;

        LightingPalette p(*pPalette);
        p.RemapColors(color);
        *pPalette = *p.GetPalette();

        return pPalette;
    }

    return nullptr;
}

Palette* PalettesManager::GetPalette(Palette* pPal, RemapColor color, bool remap, Cell3DLocation location)
{
    if (remap)
    {
        auto itr = PalettesManager::CalculatedPaletteFiles[pPal].find(std::make_pair(color, LightingStruct::CurrentLighting));
        if (itr != PalettesManager::CalculatedPaletteFiles[pPal].end())
            return itr->second.GetPalette();
    }
    else
    {
        auto itr = PalettesManager::CalculatedPaletteFilesNoRemap[pPal].find(LightingStruct::CurrentLighting);
        if (itr != PalettesManager::CalculatedPaletteFilesNoRemap[pPal].end())
            return itr->second.GetPalette();
    }

    auto& p = remap ? PalettesManager::CalculatedPaletteFiles[pPal].emplace(
        std::make_pair(std::make_pair(color, LightingStruct::CurrentLighting), LightingPalette(*pPal))
    ).first->second : PalettesManager::CalculatedPaletteFilesNoRemap[pPal].emplace(
        std::make_pair(LightingStruct::CurrentLighting, LightingPalette(*pPal))
    ).first->second;
    if (remap)
        p.RemapColors(color);
    else
        p.ResetColors();

    if (LightingStruct::CurrentLighting != LightingStruct::NoLighting)
    {
        p.AdjustLighting(LightingStruct::CurrentLighting, location);
        p.TintColors();
    }
    return p.GetPalette();

}

Palette* PalettesManager::GetTileSetBrowserViewPalette(Palette* pPal, RemapColor color, bool remap, Cell3DLocation location, bool isOre)
{
    if (ExtConfigs::EnableDarkMode && ExtConfigs::EnableDarkMode_DimMap)
    {
        auto pal = (ExtConfigs::LightingPreview_TintTileSetBrowserView && !isOre) ? GetPalette(pPal, color, remap, location) : pPal;
        auto itr = PalettesManager::CalculatedDimmedPaletteFiles[pal].find(std::make_pair(color, LightingStruct::CurrentLighting));
        if (itr != PalettesManager::CalculatedDimmedPaletteFiles[pal].end())
            return itr->second.GetPalette();

        auto& p = PalettesManager::CalculatedDimmedPaletteFiles[pal].emplace(
            std::make_pair(std::make_pair(color, LightingStruct::CurrentLighting), LightingPalette(*pal))
        ).first->second;
        p.ResetColors();
        p.AmbientMult = 0.7f;
        p.RedMult = 1.0f;
        p.GreenMult = 1.0f;
        p.BlueMult = 1.0f;
        p.TintColors();
        return p.GetPalette();
    }

    return (ExtConfigs::LightingPreview_TintTileSetBrowserView && !isOre) ? GetPalette(pPal, color, remap, location) : pPal; 
}

Palette* PalettesManager::GetObjectPalette(Palette* pPal, RemapColor color, bool remap, Cell3DLocation location, bool isopal, int extraLightType)
{
    auto& p = PalettesManager::CalculatedObjectPaletteFiles.emplace_back(LightingPalette(*pPal));
    if (remap)
        p.RemapColors(color);
    else
        p.ResetColors();

    bool tintRGB = true;
    // normal lighting won't tint unit RGB
    if (remap && !ExtConfigs::LightingPreview_MultUnitColor && CFinalSunDlgExt::CurrentLighting == 31001 && extraLightType != 4)
        tintRGB = false;
    else if (!ExtConfigs::LightingPreview_MultUnitColor && CFinalSunDlgExt::CurrentLighting == 31001 && extraLightType == 5)
        tintRGB = false;
    else if (extraLightType == 6)
        tintRGB = false;

    if (LightingStruct::CurrentLighting != LightingStruct::NoLighting)
    {
        if (!isopal)
        {
            p.AdjustLighting(LightingStruct::CurrentLighting, location, tintRGB, extraLightType);
            p.TintColors();
        }
        else // isopal already tinted, so only apply level color
        {
            auto& ret = LightingStruct::CurrentLighting;
            for (int i = 0; i < 256; ++i)
            {
                float ambLevel = ret.Ambient - ret.Ground + ret.Level * location.Height;
                ambLevel = std::clamp(ambLevel, 0.0f, 2.0f);
                float amb = ret.Ambient - ret.Ground;
                amb = std::clamp(amb, 0.0f, 2.0f);
                p.Colors[i].R = (unsigned char)std::min(p.Colors[i].R / amb * ambLevel, 255.0f);
                p.Colors[i].G = (unsigned char)std::min(p.Colors[i].G / amb * ambLevel, 255.0f);
                p.Colors[i].B = (unsigned char)std::min(p.Colors[i].B / amb * ambLevel, 255.0f);
            }
        }
    }
    return p.GetPalette();
}

Palette* PalettesManager::GetColoredPalette(Palette* pPal, RemapColor color)
{
    auto [itr, inserted] = PalettesManager::CalculatedColoredPaletteFiles[pPal].try_emplace(color, *pPal);
    if (!inserted)
        return itr->second.GetPalette();
    itr->second.RemapColors(color);
    return itr->second.GetPalette();
}

Palette* PalettesManager::GetOverlayPalette(Palette* pPal, Cell3DLocation location, int overlay)
{
    auto& p = PalettesManager::CalculatedObjectPaletteFiles.emplace_back(LightingPalette(*pPal));

    if (ExtConfigs::InGameDisplay_RemapableOverlay 
        && CViewObjectsExt::WallDamageStages.find(overlay) != CViewObjectsExt::WallDamageStages.end())
    {
        auto pos = CMapData::Instance->GetCoordIndex(location.X, location.Y);
        if (pos < CMapDataExt::CellDataExts.size())
        {
            p.RemapColors(CMapDataExt::CellDataExts[pos].RemapableColor);
        }
        else
        {
            p.ResetColors();
        }
    }
    else
    {
        p.ResetColors();
    }

    auto& ret = LightingStruct::CurrentLighting;

    if (LightingStruct::CurrentLighting != LightingStruct::NoLighting)
    {
        if (!CMapDataExt::IsOre(overlay))
        {
			Cell3DLocation locat = location;
            if (overlay == 0x18 || overlay == 0x19 ||
                overlay == 0x3B || overlay == 0x3C ||
                overlay == 0xED || overlay == 0xEE)
            {            
                locat.Height += 4;
                locat.Height = std::min(locat.Height,  static_cast<short>(14));
            }
			p.AdjustLighting(LightingStruct::CurrentLighting, locat);
            p.TintColors();
        }   
    }

    return p.GetPalette();
}

LightingStruct LightingStruct::GetCurrentLighting()
{
    switch (CFinalSunDlgExt::CurrentLighting)
    {
    case 31001:
        CurrentLighting.Red = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Red", 1.0));
        CurrentLighting.Green = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Green", 1.0));
        CurrentLighting.Blue = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Blue", 0.5));
        CurrentLighting.Ambient = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Ambient", 1.0));
        CurrentLighting.Ground = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Ground", 0.008));
        CurrentLighting.Level = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "Level", 0.087));
        return CurrentLighting;
    case 31002:
        CurrentLighting.Red = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonRed", 1.0));
        CurrentLighting.Green = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonGreen", 1.0));
        CurrentLighting.Blue = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonBlue", 0.5));
        CurrentLighting.Ambient = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonAmbient", 1.0));
        CurrentLighting.Ground = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonGround", 0.008));
        CurrentLighting.Level = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "IonLevel", 0.087));
        return CurrentLighting;
    case 31003:
        CurrentLighting.Red = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorRed", 1.0));
        CurrentLighting.Green = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorGreen", 1.0));
        CurrentLighting.Blue = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorBlue", 0.5));
        CurrentLighting.Ambient = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorAmbient", 1.0));
        CurrentLighting.Ground = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorGround", 0.008));
        CurrentLighting.Level = static_cast<float>(CINIExt::CurrentDocument->GetDouble("Lighting", "DominatorLevel", 0.087));
        return CurrentLighting;
    }
    CurrentLighting = LightingStruct::NoLighting;
    // 31000
    return CurrentLighting;
}

LightingPalette::LightingPalette(Palette& originPal)
{
    this->OriginPalette = &originPal;
    this->ResetColors();
}

void LightingPalette::AdjustLighting(LightingStruct& lighting, Cell3DLocation location, bool tint, int extraLightType)
{
    const auto lamp = LightingSourceTint::ApplyLamp(location.X, location.Y);
    if (extraLightType != 6)
    {
        this->AmbientMult = lighting.Ambient + lamp.AmbientTint - lighting.Ground + lighting.Level * location.Height;
    }
    else
    {
        this->AmbientMult = lighting.Ambient - lighting.Ground + lighting.Level * location.Height;
    }
    if (extraLightType == 0)
    {
        this->AmbientMult += CMapDataExt::ExtraUnitLight;
    }
    else if (extraLightType == 1)
    {
        this->AmbientMult += CMapDataExt::ExtraInfantryLight;
    }
    else if (extraLightType == 2)
    {
        this->AmbientMult += CMapDataExt::ExtraAircraftLight;
    }

    if (tint)
    {
        if (extraLightType >= 0 && extraLightType != 4)
        {
            // lamp won't tint unit RGB
            this->RedMult = lighting.Red;
            this->GreenMult = lighting.Green;
            this->BlueMult = lighting.Blue;
        }
        else
        {
            this->RedMult = lighting.Red + lamp.RedTint;
            this->GreenMult = lighting.Green + lamp.GreenTint;
            this->BlueMult = lighting.Blue + lamp.BlueTint;
        }
    }
    else
    {
        this->RedMult = 1.0f;
        this->GreenMult = 1.0f;
        this->BlueMult = 1.0f;
    }
}

void LightingPalette::ResetColors()
{
    this->Colors = *this->OriginPalette;
    this->RemapKey = ~0u;
}

void LightingPalette::RemapColors(RemapColor color)
{
    this->ResetColors();
    this->RemapKey = color.CacheKey();
    const auto& shades = PaletteCache::GetRemapableColorArray(color);
    std::copy(shades.begin(), shades.end(), &this->Colors[16]);
}

void LightingPalette::TintColors(bool isObject)
{
    this->Colors = *PaletteCache::GetOrCreate(
        this->OriginPalette,
        &this->Colors,
        this->RedMult,
        this->GreenMult,
        this->BlueMult,
        this->AmbientMult,
        isObject,
        this->RemapKey
    );
}

Palette* LightingPalette::GetPalette()
{
    return &this->Colors;
}

LightingSourceTint LightingSourceTint::ApplyLamp(int X, int Y)
{
    if (CMapDataExt::Instance->IsCoordInMap(X, Y))
        return CMapDataExt::CellDataExts[CMapData::Instance->GetCoordIndex(X, Y)].Lighting;
    return { 0.0f, 0.0f, 0.0f, 0.0f };
}

void LightingSourceTint::CalculateMapLamps()
{
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return;

    CMapDataExt::LightingSources.clear();
    CMapDataExt::LightingBuildingTypes.clear();
    const float TOLERANCE = 0.001f;
    if (auto pSection = CINIExt::CurrentDocument->GetSection("Structures"))
    {
        for (const auto& [key,value] : pSection->GetEntities())
        {
            const auto atoms = STDHelpers::SplitString(value, 9);
            // powered on
            if (atoms[9] != "0")
            {
                const auto& ID = atoms[1];
                LightingSource ls{};
                ls.LightIntensity = Variables::RulesMap.GetSingle(ID, "LightIntensity", 0.0f);
                if (abs(ls.LightIntensity) > TOLERANCE)
                {
                    ls.LightVisibility = Variables::RulesMap.GetInteger(ID, "LightVisibility", 5000);
                    ls.LightRedTint = Variables::RulesMap.GetSingle(ID, "LightRedTint", 1.0f);
                    ls.LightGreenTint = Variables::RulesMap.GetSingle(ID, "LightGreenTint", 1.0f);
                    ls.LightBlueTint = Variables::RulesMap.GetSingle(ID, "LightBlueTint", 1.0f);
                    const int Index = CMapDataExt::GetBuildingTypeIndex(ID);
                    const int Y = atoi(atoms[3]);
                    const int X = atoi(atoms[4]);
                    const auto& DataExt = CMapDataExt::BuildingDataExts[Index];

                    ls.CenterX = X + DataExt.RealHeight / 2.0f - 0.5f;
                    ls.CenterY = Y + DataExt.RealWidth / 2.0f - 0.5f;
                    LightingSourcePosition lsp;
                    lsp.X = X;
                    lsp.Y = Y;
                    lsp.BuildingType = ID;
                    CMapDataExt::LightingSources.push_back(std::make_pair(lsp, ls));
                    CMapDataExt::LightingBuildingTypes.insert(ID);
                }
            }
        }
    }
    for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; ++x)
    {
        for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; ++y)
        {
            if (!CMapData::Instance->IsCoordInMap(x, y)) continue;
            auto& ret = CMapDataExt::CellDataExts[CMapData::Instance->GetCoordIndex(x, y)].Lighting;
            ret.RedTint = 0.0f;
            ret.GreenTint = 0.0f;
            ret.BlueTint = 0.0f;
            ret.AmbientTint = 0.0f;
            for (const auto& [idx, ls] : CMapDataExt::LightingSources)
            {
                float sqX = (x - ls.CenterX) * (x - ls.CenterX);
                float sqY = (y - ls.CenterY) * (y - ls.CenterY);
                float distanceSquare = sqX + sqY;

                if ((0 < ls.LightVisibility) && (distanceSquare * 65536 < ls.LightVisibility * ls.LightVisibility))
                {
                    float distUnits = 256.0f * sqrtf(distanceSquare);
                    float lsEffect = (ls.LightVisibility > distUnits)
                        ? (ls.LightVisibility - distUnits) / ls.LightVisibility
                        : 0.0f;
                    switch (CFinalSunDlgExt::CurrentLighting)
                    {
                        // color doesn't apply in superweapons
                    case 31002:
                    case 31003:
                    {
                        float maxTint = 0.0f;
                        if (ls.LightRedTint > maxTint) maxTint = ls.LightRedTint;
                        if (ls.LightBlueTint > maxTint) maxTint = ls.LightBlueTint;
                        if (ls.LightGreenTint > maxTint) maxTint = ls.LightGreenTint;
                        ret.AmbientTint += lsEffect * (maxTint * 0.5 + ls.LightIntensity);
                        break;
                    }
                    default:
                        ret.AmbientTint += lsEffect * ls.LightIntensity;
                        ret.RedTint += lsEffect * ls.LightRedTint;
                        ret.BlueTint += lsEffect * ls.LightBlueTint;
                        ret.GreenTint += lsEffect * ls.LightGreenTint;
                        break;
                    }
                }
            }
        }
    }
}

bool LightingSourceTint::IsLamp(ppmfc::CString ID)
{
    const float TOLERANCE = 0.001f;
    return abs(Variables::RulesMap.GetSingle(ID, "LightIntensity", 0.0f)) > TOLERANCE;
}

Palette* PaletteCache::GetOrCreate(
    Palette* origin, Palette* remapped,
    float rMult, float gMult, float bMult, float ambient,
    bool isObject, unsigned int remapKey)
{
    float rf = std::clamp(rMult * ambient, 0.0f, 2.0f);
    float gf = std::clamp(gMult * ambient, 0.0f, 2.0f);
    float bf = std::clamp(bMult * ambient, 0.0f, 2.0f);

    LightingKey key{
        origin,
        static_cast<uint16_t>(rf * 256.0f),
        static_cast<uint16_t>(gf * 256.0f),
        static_cast<uint16_t>(bf * 256.0f),
        static_cast<uint8_t>(isObject),
        remapKey
    };

    auto it = Cache.find(key);
    if (it != Cache.end())
        return &it->second;

    Palette pal;

    const auto* src = remapped->Data;
    auto* dst = pal.Data;

    int rmult = key.rmult;
    int gmult = key.gmult;
    int bmult = key.bmult;

    for (int i = 0; i < 256; ++i)
    {
        if (isObject && i >= 240 && i < 255)
        {
            dst[i] = src[i];
            continue;
        }

        int r = (src[i].R * rmult) >> 8;
        int g = (src[i].G * gmult) >> 8;
        int b = (src[i].B * bmult) >> 8;

        dst[i].R = (r > 255) ? 255 : r;
        dst[i].G = (g > 255) ? 255 : g;
        dst[i].B = (b > 255) ? 255 : b;
    }

    auto [iter, _] = Cache.emplace(key, std::move(pal));
    return &iter->second;
}

namespace
{
    struct HouseShade
    {
        float Saturation;
        float Value;
    };

    // The YR engine samples its sine table at these 16 saturation and value angles.
    constexpr std::array<HouseShade, 16> HouseShades{{
        { 0.766153932f, 0.980785251f }, { 0.794907093f, 0.908848286f },
        { 0.822413683f, 0.871970773f }, { 0.848120332f, 0.828904092f },
        { 0.871970773f, 0.780737221f }, { 0.893568873f, 0.727412581f },
        { 0.913587034f, 0.669282556f }, { 0.931605756f, 0.606731117f },
        { 0.947340250f, 0.539525807f }, { 0.961280465f, 0.469366193f },
        { 0.973116875f, 0.396105826f }, { 0.982681692f, 0.320228726f },
        { 0.990272760f, 0.242236093f }, { 0.995696604f, 0.161886379f },
        { 0.998905659f, 0.081211440f }, { 1.0f, 0.0f }
    }};

    RGBClass ConvertGameHSVToRGB(HSVClass hsv)
    {
        const int hue = hsv.H * 6;
        const int fraction = hue % 255;
        const int p = hsv.V * (255 - hsv.S) / 255;
        const int q = hsv.V * (255 - hsv.S * fraction / 255) / 255;
        const int t = hsv.V * (255 - hsv.S * (255 - fraction) / 255) / 255;

        const auto low = static_cast<unsigned char>(p);
        const auto falling = static_cast<unsigned char>(q);
        const auto rising = static_cast<unsigned char>(t);
        switch (hue / 255)
        {
        case 1: return { falling, hsv.V, low };
        case 2: return { low, hsv.V, rising };
        case 3: return { low, falling, hsv.V };
        case 4: return { rising, low, hsv.V };
        case 5: return { hsv.V, low, falling };
        default: return { hsv.V, rising, low };
        }
    }
}

const std::array<BGRStruct, 16>& PaletteCache::GetRemapableColorArray(RemapColor color)
{
    auto [entry, inserted] = CalculatedRemapableColors.try_emplace(color);
    auto& shades = entry->second;
    if (!inserted)
        return shades;

    if (ExtConfigs::UnifyHouseColors)
    {
        shades.fill(BGRStruct(color.ToRGB()));
        return shades;
    }

    const auto hsv = color.ToHSV();
    if (color.HasHSV())
    {
        for (size_t i = 0; i < shades.size(); ++i)
        {
            const auto& factor = HouseShades[i];
            const auto rgb = ConvertGameHSVToRGB({
                hsv.H,
                static_cast<unsigned char>(static_cast<double>(factor.Saturation) * hsv.S),
                static_cast<unsigned char>(static_cast<double>(factor.Value) * hsv.V)
            });
            shades[i] = { rgb.B, rgb.G, rgb.R };
        }
    }
    else
    {
        for (size_t i = 0; i < shades.size(); ++i)
        {
            const double saturationAngle = i * 0.04654211338651545 + 0.8726646259971648;
            const double valueAngle = i ? i * 0.08144869842640204 + 0.3490658503988659 : 0.1963495408493621;
            const RGBClass rgb = HSVClass{
                hsv.H,
                static_cast<unsigned char>(std::sin(saturationAngle) * hsv.S),
                static_cast<unsigned char>(std::cos(valueAngle) * hsv.V)
            };
            shades[i] = { rgb.B, rgb.G, rgb.R };
        }
    }
    return shades;
}

ColorMults ColorMults::GetTerrainColorMult(Cell3DLocation location)
{
    auto& lighting = LightingStruct::CurrentLighting;
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return { 1.0f,1.0f,1.0f };

    ColorMults ret{ 1.0f,1.0f,1.0f };
    float AmbientMult = 1.0f;
    const auto lamp = LightingSourceTint::ApplyLamp(location.X, location.Y);

    AmbientMult = lighting.Ambient + lamp.AmbientTint - lighting.Ground + lighting.Level * location.Height;
    ret.RedTint = lighting.Red + lamp.RedTint;
    ret.GreenTint = lighting.Green + lamp.GreenTint;
    ret.BlueTint = lighting.Blue + lamp.BlueTint;

    ret.RedTint = std::clamp(ret.RedTint * AmbientMult, 0.0f, 2.0f);
    ret.GreenTint = std::clamp(ret.GreenTint * AmbientMult, 0.0f, 2.0f);
    ret.BlueTint = std::clamp(ret.BlueTint * AmbientMult, 0.0f, 2.0f);

    return ret;
}

ColorMults ColorMults::GetObjectColorMult(bool remap, Cell3DLocation location, bool isopal, int extraLightType)
{
    if (extraLightType == -100)
        return { 1.0f,1.0f,1.0f };

    auto& lighting = LightingStruct::CurrentLighting;
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return { 1.0f,1.0f,1.0f };

    bool tintRGB = true;
    // normal lighting won't tint unit RGB
    if (remap && !ExtConfigs::LightingPreview_MultUnitColor && CFinalSunDlgExt::CurrentLighting == 31001 && extraLightType != 4)
        tintRGB = false;
    else if (!ExtConfigs::LightingPreview_MultUnitColor && CFinalSunDlgExt::CurrentLighting == 31001 && extraLightType == 5)
        tintRGB = false;
    else if (extraLightType == 6)
        tintRGB = false;

    ColorMults ret{ 1.0f,1.0f,1.0f };
    float AmbientMult = 1.0f;
    if (!isopal)
    {
        const auto lamp = LightingSourceTint::ApplyLamp(location.X, location.Y);
        if (extraLightType != 6)
        {
            AmbientMult = lighting.Ambient + lamp.AmbientTint - lighting.Ground + lighting.Level * location.Height;
        }
        else
        {
            AmbientMult = lighting.Ambient - lighting.Ground + lighting.Level * location.Height;
        }
        if (extraLightType == 0)
        {
            AmbientMult += CMapDataExt::ExtraUnitLight;
        }
        else if (extraLightType == 1)
        {
            AmbientMult += CMapDataExt::ExtraInfantryLight;
        }
        else if (extraLightType == 2)
        {
            AmbientMult += CMapDataExt::ExtraAircraftLight;
        }

        if (tintRGB)
        {
            if (extraLightType >= 0 && extraLightType != 4)
            {
                // lamp won't tint unit RGB
                ret.RedTint = lighting.Red;
                ret.GreenTint = lighting.Green;
                ret.BlueTint = lighting.Blue;
            }
            else
            {
                ret.RedTint = lighting.Red + lamp.RedTint;
                ret.GreenTint = lighting.Green + lamp.GreenTint;
                ret.BlueTint = lighting.Blue + lamp.BlueTint;
            }
        }
        else
        {
            ret.RedTint = 1.0f;
            ret.GreenTint = 1.0f;
            ret.BlueTint = 1.0f;
        }
    }
    else // isopal already tinted, so only apply level color
    {
        for (int i = 0; i < 256; ++i)
        {
            float ambLevel = lighting.Ambient - lighting.Ground + lighting.Level * location.Height;
            ambLevel = std::clamp(ambLevel, 0.0f, 2.0f);
            float amb = lighting.Ambient - lighting.Ground;
            amb = std::clamp(amb, 0.0f, 2.0f);
            ret.RedTint = std::min(amb * ambLevel, 1.0f);
            ret.GreenTint = std::min(amb * ambLevel, 1.0f);
            ret.BlueTint = std::min(amb * ambLevel, 1.0f);
        }
    }

    ret.RedTint = std::clamp(ret.RedTint * AmbientMult, 0.0f, 2.0f);
    ret.GreenTint = std::clamp(ret.GreenTint * AmbientMult, 0.0f, 2.0f);
    ret.BlueTint = std::clamp(ret.BlueTint * AmbientMult, 0.0f, 2.0f);

    return ret;
}

ColorMults ColorMults::GetOverlayColorMult(Cell3DLocation location, Renderer::OverlayType* pType)
{
    auto& lighting = LightingStruct::CurrentLighting;
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting || CMapDataExt::IsOre(pType->OverlayIndex))
        return { 1.0f,1.0f,1.0f };

    ColorMults ret{ 1.0f,1.0f,1.0f };
    float AmbientMult = 1.0f;
    const auto lamp = LightingSourceTint::ApplyLamp(location.X, location.Y);

	auto height = location.Height;
    if (pType->IsHighBridge())
    {
        height += 4;
        height = std::min(height, static_cast<short>(14));
    }

	AmbientMult = lighting.Ambient + lamp.AmbientTint - lighting.Ground + lighting.Level * height;
    ret.RedTint = lighting.Red + lamp.RedTint;
    ret.GreenTint = lighting.Green + lamp.GreenTint;
    ret.BlueTint = lighting.Blue + lamp.BlueTint;

    ret.RedTint = std::clamp(ret.RedTint * AmbientMult, 0.0f, 2.0f);
    ret.GreenTint = std::clamp(ret.GreenTint * AmbientMult, 0.0f, 2.0f);
    ret.BlueTint = std::clamp(ret.BlueTint * AmbientMult, 0.0f, 2.0f);

    return ret;
}
