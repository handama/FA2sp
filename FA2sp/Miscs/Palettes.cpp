#include "Palettes.h"
#include "Hooks.INI.h"
#include "MapLighting.h"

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
        p.TintColors(ColorMults::GetTerrainColorMult(location));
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
        p.TintColors({0.7f, 0.7f, 0.7f});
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

    if (LightingStruct::CurrentLighting != LightingStruct::NoLighting)
    {
        if (!isopal)
        {
            p.TintColors(ColorMults::GetObjectColorMult(remap, location, false, extraLightType));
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
			p.TintColors(ColorMults::GetTerrainColorMult(locat));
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

void LightingPalette::TintColors(ColorMults mults, bool isObject)
{
    this->Colors = *PaletteCache::GetOrCreate(
        this->OriginPalette,
        &this->Colors,
        mults,
        isObject,
        this->RemapKey
    );
}

Palette* LightingPalette::GetPalette()
{
    return &this->Colors;
}

namespace
{
    MapLighting::Lamp ReadLampType(const FString& id, bool gameLighting)
    {
        const auto rules = CINI::Rules->GetSection(id);
        const auto map = CINIExt::CurrentDocument->GetSection(id);
        const auto read = [](INISection* section, const char* key) -> const char* {
            if (section)
                if (const auto value = section->TryGetString(key))
                    return value->GetString();
            return nullptr;
        };
        return MapLighting::ReadLamp(
            [&](const char* key) { return read(rules, key); },
            [&](const char* key) { return read(map, key); },
            map != nullptr, gameLighting);
    }

    ColorMults EvaluateCellLighting(Cell3DLocation location, bool tintRgb, int objectType = -1)
    {
        const auto& lighting = LightingStruct::CurrentLighting;
        const auto lamp = LightingSourceTint::ApplyLamp(location.X, location.Y);
        float extraLight = 0.0f;
        switch (objectType)
        {
        case 0: extraLight = CMapDataExt::ExtraUnitLight; break;
        case 1: extraLight = CMapDataExt::ExtraInfantryLight; break;
        case 2: extraLight = CMapDataExt::ExtraAircraftLight; break;
        }

        const auto result = MapLighting::EvaluateCell(lighting.Ambient, lighting.Ground, lighting.Level,
            location.Height, {lighting.Red, lighting.Green, lighting.Blue},
            {lamp.RedTint, lamp.GreenTint, lamp.BlueTint, lamp.AmbientTint},
            tintRgb, objectType, extraLight, CFinalSunDlgExt::CurrentLighting == 31001);
        return {result.red, result.green, result.blue};
    }
}

LightingSourceTint LightingSourceTint::ApplyLamp(int x, int y)
{
    if (CMapDataExt::Instance->IsCoordInMap(x, y))
    {
        const auto index = CMapData::Instance->GetCoordIndex(x, y);
        if (static_cast<size_t>(index) < CMapDataExt::CellDataExts.size())
            return CMapDataExt::CellDataExts[index].Lighting;
    }
    return {};
}

void LightingSourceTint::CalculateMapLamps()
{
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return;

    CMapDataExt::LightingBuildingTypes.clear();
    FHashMap<MapLighting::Lamp> lampTypes;
    std::vector<MapLighting::LampSource> sources;
    const bool gameLighting = CFinalSunDlgExt::CurrentLighting == 31001;
    for (const auto& building : CMapDataExt::BuildingRenderDatasFix)
    {
        const auto& id = building.ID;
        if (id.empty()) continue; // unoccupied slot
        // An edit can turn any placed building into a lamp, even when it is currently off.
        CMapDataExt::LightingBuildingTypes.insert(id);
        if (!building.poweredOn)
            continue;

        auto [type, inserted] = lampTypes.try_emplace(id);
        if (inserted)
            type->second = ReadLampType(id, gameLighting);
        if (!type->second.Emits())
            continue;

        const int index = CMapDataExt::GetBuildingTypeIndex(id);
        if (index < 0)
            continue;

        const auto& foundation = CMapDataExt::BuildingDataExts[index];
        sources.push_back(MapLighting::PlaceLamp(type->second, building.X, building.Y,
            foundation.RealWidth, foundation.RealHeight));
    }

    const auto map = &CMapData::Instance();
    for (int y = 0; y < map->MapWidthPlusHeight; ++y)
    {
        for (int x = 0; x < map->MapWidthPlusHeight; ++x)
        {
            if (!map->IsCoordInMap(x, y))
                continue;

            MapLighting::LampTint sum;
            for (const auto& source : sources)
                MapLighting::AccumulateLamp(sum, source, x, y, gameLighting);

            auto& cell = CMapDataExt::CellDataExts[map->GetCoordIndex(x, y)];
            cell.Lighting = {sum.red, sum.green, sum.blue, sum.ambient};
        }
    }
}

bool LightingSourceTint::IsLamp(ppmfc::CString id)
{
    return ReadLampType(id, CFinalSunDlgExt::CurrentLighting == 31001).Emits();
}

Palette* PaletteCache::GetOrCreate(
    Palette* origin, Palette* remapped,
    ColorMults mults,
    bool isObject, unsigned int remapKey)
{
    LightingKey key{
        origin,
        static_cast<uint16_t>(std::clamp(mults.RedTint, 0.0f, 2.0f) * 256.0f),
        static_cast<uint16_t>(std::clamp(mults.GreenTint, 0.0f, 2.0f) * 256.0f),
        static_cast<uint16_t>(std::clamp(mults.BlueTint, 0.0f, 2.0f) * 256.0f),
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
    if (LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return {1.0f, 1.0f, 1.0f};

    return EvaluateCellLighting(location, true);
}

ColorMults ColorMults::GetObjectColorMult(bool remap, Cell3DLocation location, bool isopal, int extraLightType)
{
    if (extraLightType == -100 || LightingStruct::CurrentLighting == LightingStruct::NoLighting)
        return {1.0f, 1.0f, 1.0f};

    if (isopal)
    {
        const auto& lighting = LightingStruct::CurrentLighting;
        const float base = std::clamp(lighting.Ambient - lighting.Ground, 0.0f, 2.0f);
        const float level = std::clamp(lighting.Ambient - lighting.Ground + lighting.Level * location.Height, 0.0f, 2.0f);
        const float multiplier = (std::min)(base * level, 1.0f);
        return {multiplier, multiplier, multiplier};
    }

    const bool tintRgb = MapLighting::TintObject(remap, extraLightType,
        CFinalSunDlgExt::CurrentLighting == 31001, ExtConfigs::LightingPreview_MultUnitColor);
    return EvaluateCellLighting(location, tintRgb, extraLightType);
}

ColorMults ColorMults::GetOverlayColorMult(Cell3DLocation location, Renderer::OverlayType* pType)
{
    if (CMapDataExt::IsOre(pType->OverlayIndex))
        return {1.0f, 1.0f, 1.0f};

    if (pType->IsHighBridge())
        location.Height = (std::min)(location.Height + 4, 14);
    return GetTerrainColorMult(location);
}
