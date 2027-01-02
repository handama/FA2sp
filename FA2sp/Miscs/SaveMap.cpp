#include "SaveMap.h"
#include "../Helpers/IniOutput.h"

#include <Helpers/Macro.h>

#include <CINI.h>
#include <CFinalSunApp.h>
#include <CFinalSunDlg.h>
#include <CLoading.h>
#include <CMapData.h>

#include "../FA2sp.h"
#include "../FA2sp.Constants.h"

#include "../Algorithms/sha1.h"
#include "../Algorithms/base64.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <fstream>
#include <format>
#include <filesystem>
#include "FileWatcher.h"
#include "../Helpers/STDHelpers.h"
#include "../Algorithms/lcw.h"
#include "../Algorithms/lzo.h"
#include "../Helpers/Translations.h"
#include "../Ext/CMapData/Body.h"
#include "Palettes.h"
#include "Hooks.INI.h"
#include "../Ext/CLoading/Body.h"
#include "../ExtraWindow/CNewMMXSavingOptionsDlg/CNewMMXSavingOptionsDlg.h"
#include "../Ext/CFinalSunApp/Body.h"
#include "../Helpers/Helper.h"
#include "../Helpers/TheaterHelpers.h"
#include "../Helpers/CINIOrderTracker.h"
#include "../Helpers/TriggerRegistry.h"

std::optional<std::filesystem::file_time_type> SaveMapExt::SaveTime;

static std::string to_short_filename(const std::filesystem::path& p, const std::unordered_set<std::string>& existing) {
    FString stem = p.stem().string();
    stem.Replace(" ", "");
    std::string ext = p.extension().string();

    if (ext.size() > 4) {
        ext = ext.substr(0, 4);
    }

    if (stem.size() <= 8) {
        std::string candidate = stem + ext.c_str();
        if (!existing.count(candidate)) {
            return candidate;
        }
    }

    std::string base = stem.substr(0, 6);
    int counter = 1;

    while (true) {
        std::string candidate = base + "~" + std::to_string(counter) + ext;
        if (!existing.count(candidate)) {
            return candidate;
        }
        ++counter;
    }
}

DEFINE_HOOK(4D5505, CSaveOption_CTOR_DefaultValue, 0)
{
    int nValue = CMapData::Instance->IsMultiOnly() ? 
        ExtConfigs::SaveMap_DefaultPreviewOptionMP : 
        ExtConfigs::SaveMap_DefaultPreviewOptionSP
        ;

    R->EBX(std::clamp(nValue, 0, 2));
    
    return 0x4D550E;
}

// FA2 SaveMap is almost O(N^4), who wrote that?
DEFINE_HOOK(428D97, CFinalSunDlg_SaveMap, 7)
{
    GET(CINI*, pINI, EAX);
    GET_STACK(CFinalSunDlg*, pThis, STACK_OFFS(0x3F4, 0x36C));
    REF_STACK(ppmfc::CString, filepath, STACK_OFFS(0x3F4, -0x4));
    GET_STACK(int, previewOption, STACK_OFFS(0x3F4, 0x1AC));

    pThis->MyViewFrame.StatusBar.SetWindowText(Translations::TranslateOrDefault("SavingMap", "Saving map..."));
    pThis->MyViewFrame.StatusBar.UpdateWindow();

    if (SaveMapExt::SaveMap(pINI, pThis, filepath, previewOption, true, false))
        pThis->AddToRecentFile(filepath);

    return 0x42A859;
}

DEFINE_HOOK(42B30F, CFinalSunDlg_SaveMap_SkipMapDTOR, 7)
{
    return 0x42B323;
}

DEFINE_HOOK(42B2AF, CFinalSunDlg_SaveMap_SkipDeleteFile, 7)
{
    return 0x42B2C2;
}

DEFINE_HOOK(42686A, CFinalSunDlg_SaveMap_SetDefaultExtension, 5)
{
    int defaultExtention = 1;
    
    if (ExtConfigs::SaveMap_OnlySaveMAP)
    {
        defaultExtention = 4;
    }
    else if (CMapData::Instance->IsMultiOnly() && CLoading::HasMdFile())
    {
        defaultExtention = 2;
    }
    else if (CMapData::Instance->IsMultiOnly() && !CLoading::HasMdFile())
    {
        defaultExtention = 3;
    }
    else if (!CMapData::Instance->IsMultiOnly())
    {
        defaultExtention = 4;
    }

    R->Stack<int>(STACK_OFFS(0x3CC, (0x280 + 0x14)), defaultExtention);

    return 0;
}

//ppmfc::CString filePath;
//DEFINE_HOOK(4268DC, CFinalSunDlg_SaveMap_RenameMapPath, 7)
//{
//    GET(CFinalSunDlg*, pThis, ECX);
//
//    filePath = CFinalSunApp::Instance().MapPath();
//
//    if (ExtConfigs::SaveMap_OnlySaveMAP)
//    {
//        int nExtIndex = filePath.ReverseFind('.');
//        if (nExtIndex == -1)
//            filePath += ".map";
//        else
//            filePath = filePath.Mid(0, nExtIndex) + ".map";
//    }
//    else if (ExtConfigs::SaveMap_MultiPlayOnlySaveYRM && CMapData::Instance->IsMultiOnly())
//    {
//        int nExtIndex = filePath.ReverseFind('.');
//        if (nExtIndex == -1)
//            filePath += ".yrm";
//        else
//            filePath = filePath.Mid(0, nExtIndex) + ".yrm";
//    }
//    else if (!CMapData::Instance->IsMultiOnly() && ExtConfigs::SaveMap_SinglePlayOnlySaveMAP)
//    {
//        int nExtIndex = filePath.ReverseFind('.');
//        if (nExtIndex == -1)
//            filePath += ".map";
//        else
//            filePath = filePath.Mid(0, nExtIndex) + ".map";
//    }
//
//    strcpy(CFinalSunApp::Instance().MapPath, filePath);
//
//    return 0;
//}
//
//DEFINE_HOOK(426921, CFinalSunDlg_SaveMap_RenameMapPath2, 6)
//{
//    R->Stack<LPCSTR>(STACK_OFFS(0x3CC, 0x3BC), filePath);
//    return 0;
//}

DEFINE_HOOK(42A8F5, CFinalSunDlg_SaveMap_ReplaceCopyFile, 7)
{
    //REF_STACK(ppmfc::CString, filepath, STACK_OFFS(0x3F4, -0x4));
    return 0x42A911;
}
 
DEFINE_HOOK(42B2EA, CFinalSunDlg_SaveMap_SkipStringDTOR, C)
{
    return 0x42B30F;
}

static int GetSavedPlayerWaypointLimit(CINI& ini)
{
    const int declared = ini.GetInteger("Basic", "MaxPlayers");
    return ExtConfigs::Vera20kPlayerLocations || declared > MapFormat::OriginalPlayerStarts
        ? MapFormat::PlayerStartLimit(declared) : MapFormat::OriginalPlayerStarts;
}

static void UpdatePlayerStartHeader(CINIExt& ini)
{
    auto& map = CMapData::Instance();
    if (!map.IsMultiOnly())
        return;

    const auto cells = CMapDataExt::ReadPlayerWaypointCells(ini);
    const int limit = GetSavedPlayerWaypointLimit(ini);
    int count = 0;
    FString key;
    FString value;
    for (int id = 0; id < limit; ++id)
    {
        const int cell = cells[id];
        const int x = cell / MapFormat::PackedCellBase;
        const int y = cell % MapFormat::PackedCellBase;
        if (!map.IsCoordInMap(x, y))
            continue;

        key.Format("Waypoint%d", ++count);
        value.Format("%d,%d", (7680 * (y - x) / 256 + 15360) / 60,
            3840 * (x + y + 1) / 256 / 30);
        ini.WriteString("Header", key, value);
    }

    for (int i = count + 1; i <= MapFormat::Vera20kMaxPlayerStarts; ++i)
    {
        key.Format("Waypoint%d", i);
        ini.DeleteKey("Header", key);
    }
    ini.WriteString("Header", "NumberStartingPoints", STDHelpers::IntToString(count));

    struct GetHeaderRect
    {
        static void Get(int& startx, int& starty, int& width, int& height)
        {
            JMP_STD(0x523DD0);
        }
    };
    int startx, starty, width, height;
    GetHeaderRect::Get(startx, starty, width, height);
    ini.WriteString("Header", "StartX", STDHelpers::IntToString(startx));
    ini.WriteString("Header", "StartY", STDHelpers::IntToString(starty));
    ini.WriteString("Header", "Width", STDHelpers::IntToString(width));
    ini.WriteString("Header", "Height", STDHelpers::IntToString(height));
}

bool SaveMapExt::SaveMapSilent(FString filepath, bool panic)
{
    auto ini = &CINIExt::CurrentDocument;
    FString buffer;

    int previewOption = 1;
    if (!panic)
    {
        SaveMapExt::StopTimer();
        CIsoViewExt::SetStatusBarText(Translations::TranslateOrDefault("SavingMap", "Saving map..."));
        previewOption = ini->GetInteger("FA2spVersionControl", "LastPreviewOption", 2);
    }

    CMapData::Instance->UpdateINIFile(SaveMapFlag::UpdateMapFieldData);

    if (SaveMap(ini, CFinalSunDlg::Instance(), filepath, previewOption, false, panic))
    {
        if (!panic)
        {
            buffer = "Map saved as \"%1\"";
            Translations::GetTranslationItem("FileSaved", buffer);
            Translations::TranslateStringVariables(1, buffer, filepath);
            CIsoViewExt::SetStatusBarText(buffer);
        }
        return true;
    }
    return false;
}

std::unique_ptr<CINIExt, GameUniqueDeleter<CINIExt>> SaveMapExt::LoadIncludedEntries(CINI* pINI)
{
    const char* includeSection = ExtConfigs::IncludeType ? "$Include" : "#include";
    auto pInclude = pINI->GetSection(includeSection);

    std::unique_ptr<CINIExt, GameUniqueDeleter<CINIExt>> includeIni;
    if (pInclude && ExtConfigs::AllowIncludes)
    {
        includeIni = MakeGameUnique<CINIExt>();
        FString buffer = " \n";

        std::vector<std::pair<ppmfc::CString, ppmfc::CString>> currentIncludeInis;

        CINIOrderTracker::VisitEntries(pINI, includeSection, pInclude, ExtConfigs::SaveMap_AdaptiveSorting,
            [&](const auto& key, const auto& value) { currentIncludeInis.emplace_back(key, value); }, false);
        includeIni->LoadINIExt((uint8_t*)buffer.data(), buffer.length(), nullptr, true, true, true, &currentIncludeInis);
    }

    return includeIni;
}

bool SaveMapExt::SaveMap(CINI* pINI, CFinalSunDlg* pFinalSun, FString filepath, int previewOption, bool showDialog, bool panic)
{
    MapObjects::BeforeDocument(pINI);
    if (pINI == &CINIExt::CurrentDocument)
    {
        MapObjects::LayerEdges foundations;
        for (const auto& [pos, cell] : CMapDataExt::GetColdEntries())
        {
            const auto& layers = cell.Structures;
            for (size_t i = 1; i < layers.size(); ++i)
                foundations.emplace_back(layers[i - 1].first, layers[i].first);
        }
        for (const auto& pool : MapObjects::Current())
            if (MapObjects::IsTechno(pool.Type()))
                MapObjects::SaveLayerOrder(CINIExt::CurrentDocument(), pool,
                    pool.Type() == MapObjects::Kind::Building ? std::move(foundations) : MapObjects::LayerEdges{});
    }
    if (!panic)
    {
        SaveMapExt::ResetTimer();
        UpdatePlayerStartHeader(*reinterpret_cast<CINIExt*>(pINI));
    }

    if (SaveMapExt::IsAutoSaving)
        previewOption = 1;

    FileWatcher::IsSavingMap = false;
    TempValueHolder saving(FileWatcher::IsSavingMap, true);

    ppmfc::CString buffer;
    buffer.Format("%d", pINI->GetInteger("FA2spVersionControl", "Version") + 1);
    pINI->WriteString("FA2spVersionControl", "Version", buffer);

    Logger::Raw("SaveMap : Now removing empty sections and keys.\n");
    std::vector<ppmfc::CString> sectionsToRemove;
    for (auto& section_pair : pINI->Dict)
    {
        buffer = section_pair.first;
        buffer.Trim();
        if (buffer.GetLength() == 0 || section_pair.second.GetEntities().size() == 0)
            sectionsToRemove.push_back(section_pair.first);

        std::vector<ppmfc::CString> keysToRemove;
        for (auto& key_pair : section_pair.second.GetEntities())
        {
            buffer = key_pair.first;
            buffer.Trim();
            if (buffer.GetLength() == 0)
                keysToRemove.push_back(key_pair.first);
        }

        for (auto& key : keysToRemove)
            pINI->DeleteKey(section_pair.first, key);

        if (section_pair.second.GetEntities().size() == 0)
            sectionsToRemove.push_back(section_pair.first);
    }
    for (auto& section : sectionsToRemove)
        pINI->DeleteSection(section);

    if (previewOption == 2)
    {
        // No preview / hidden preview.
        Logger::Raw("SaveMap : Generating a hidden map preview.\n");
        pINI->DeleteSection("Preview");
        pINI->DeleteSection("PreviewPack");
        pINI->WriteString("Preview", "Size", "0,0,1,1");
        pINI->WriteString("PreviewPack", "1", "BwADABQAAAARAAA=");
    }
    else if (previewOption == 0)
    {
        // Generate new preview.
        Logger::Raw("SaveMap : Generating a new map preview.\n");

        if (ExtConfigs::SaveMaps_BetterMapPreview && CMapData::Instance->IsMultiOnly())
        {
            std::unordered_set<ppmfc::CString> IgnoreObjects;
            const auto& overlays = Variables::RulesMap.ParseIndicies("OverlayTypes", true);
            for (const auto& ID : overlays)
            {
                if (Variables::RulesMap.GetBool(ID, "IsRubble"))
                    IgnoreObjects.insert(ID);
            }

            auto safeColorBtye = [](int x)
            {
                if (x > 255)
                    x = 255;
                if (x < 0)
                    x = 0;
                return (byte)x;
            };
            auto heightExtraLight = [safeColorBtye](int rgb, int h, LightingStruct ret)
            {
                return safeColorBtye(rgb * (ret.Ambient - ret.Ground + ret.Level * h));
            };
            auto isSafePos = [](int x, int y)
            {
                int dPows = x * CMapData::Instance().MapWidthPlusHeight + y;
                if (dPows < CMapData::Instance().CellDataCount)
                    return true;
                return false;
            };
            auto getPos = [](int x, int y)
            {
                int dPows = x * CMapData::Instance().MapWidthPlusHeight + y;
                if (dPows < CMapData::Instance().CellDataCount)
                    return dPows;
                return 0;
            };
            auto isIgnored = [&IgnoreObjects](const char* id)
            {
                return IgnoreObjects.find(id) != IgnoreObjects.end();
            };

            std::vector<int[2]>playerLocation;

            pINI->DeleteSection("Preview");
            pINI->DeleteSection("PreviewPack");

            auto& map = CINIExt::CurrentDocument();
            auto thisTheater = map.GetString("Map", "Theater");

            auto tiledata = CMapDataExt::TileData;

            auto size = STDHelpers::SplitString(map.GetString("Map", "Size", "0,0,0,0"), 3);
            auto lSize = STDHelpers::SplitString(map.GetString("Map", "LocalSize", "0,0,0,0"), 3);

            int mapwidth = atoi(size[2]);
            int mapheight = atoi(size[3]);

            int mpL = atoi(lSize[0]);
            int mpT = atoi(lSize[1]);
            int mpW = atoi(lSize[2]);
            int mpH = atoi(lSize[3]);

            int lb = mpL * 2 - 1;
            int rb = (mpL + mpW) * 2 - 1;
            int tb = mpT - 2 - 2;
            int bb = mpT + mpH + 2 - 1;
            int lwidth = rb - lb + 1;
            int lheight = bb - tb + 1;

            const size_t imageBufferSize =
                static_cast<size_t>(std::max(1, mapwidth)) * 2 *
                static_cast<size_t>(std::max(1, mapheight)) * 3;
            const size_t imageLocalBufferSize =
                static_cast<size_t>(std::max(1, lwidth)) *
                static_cast<size_t>(std::max(1, lheight)) * 3;

            auto image = std::unique_ptr<unsigned char[]>(new unsigned char[imageBufferSize] {0});
            auto imageLocal = std::unique_ptr<unsigned char[]>(new unsigned char[imageLocalBufferSize] {0});

            auto& mapData = CMapData::Instance();

            ppmfc::CString pSize;
            pSize.Format("0,0,%d,%d", lwidth, lheight);
            pINI->WriteString("Preview", "Size", pSize);

            std::vector<MapCoord> PlayerLocations;
            const int playerLimit = GetSavedPlayerWaypointLimit(*pINI);

            for (auto& cell : CMapDataExt::CellDataExts)
            {
                cell.AroundPlayerLocation = false;
                cell.AroundHighBridge = false;
            }
            for (int i = 0; i < mapData.CellDataCount; i++)
            {
                CellDataExt& cellExt = CMapDataExt::CellDataExts[i];
                CellData& cell = mapData.CellDatas[i];
                int X = i / mapData.MapWidthPlusHeight;
                int Y = i % mapData.MapWidthPlusHeight;

                if (mapData.IsMultiOnly() && cell.Waypoint != -1)
                {
                    const auto* wp = MapObjects::Objects(MapObjects::Kind::Waypoint).At(cell.Waypoint);
                    if (const int id = wp ? wp->KeyNumber : -1; id >= 0 && id < playerLimit)
                    {
                        bool found = false;
                        MapCoord pl;
                        pl.X = 0;
                        pl.Y = 0;

                        for (int y = 0; y < mapheight; y++)
                        {
                            for (int x = 0; x < mapwidth * 2; x++)
                            {
                                int dx = x;
                                int dy = y * 2 + x % 2;
                                int rx = (dx + dy) / 2 + 1;
                                int ry = dy - rx + mapwidth + 1;

                                if (rx == X && ry == Y)
                                {
                                    pl.X = x;
                                    pl.Y = y;
                                    found = true;
                                    break;
                                }
                            }
                            if (found)
                                break;
                        }

                        PlayerLocations.push_back(pl);
                    }
                }

                auto overlay = cellExt.NewOverlay;
                auto overlayD = cell.OverlayData;
                if (overlay == 24 || overlay == 25 || overlay == 237 || overlay == 238) //high bridge
                {
                    if (overlayD >= 0 && overlayD <= 8) //NW-SE
                    {
                        CMapDataExt::CellDataExts[getPos(X, Y)].AroundHighBridge = true;
                        CMapDataExt::CellDataExts[getPos(X, Y - 1)].AroundHighBridge = true;
                        CMapDataExt::CellDataExts[getPos(X, Y + 1)].AroundHighBridge = true;

                    }
                    else if (overlayD >= 9 && overlayD <= 17) //NE-SW
                    {
                        CMapDataExt::CellDataExts[getPos(X, Y)].AroundHighBridge = true;
                        CMapDataExt::CellDataExts[getPos(X - 1, Y)].AroundHighBridge = true;
                        CMapDataExt::CellDataExts[getPos(X + 1, Y)].AroundHighBridge = true;
                    }
                }
            }

            int index = 0;
            int index2 = 0;
            for (int y = 0; y < mapheight; y++)
            {
                for (int x = 0; x < mapwidth * 2; x++)
                {
                    int dx = x;
                    int dy = y * 2 + x % 2;
                    int rx = (dx + dy) / 2 + 1;
                    int ry = dy - rx + mapwidth + 1;

                    int dPows = rx * mapData.MapWidthPlusHeight + ry;
                    if (dPows < mapData.CellDataCount)
                    {
                        if (mapData.IsCoordInMap(ry, rx))
                        {
                            CellDataExt& cellExt = CMapDataExt::CellDataExts[dPows];
                            CellData& cell = mapData.CellDatas[dPows];
                            int tileIndex = cell.TileIndex;
                            if (tileIndex >= CMapDataExt::TileDataCount)
                                tileIndex = 0;
                            int tileSubIndex = cell.TileSubIndex;
                            if (tileSubIndex >= tiledata[tileIndex].TileBlockCount)
                                tileSubIndex = 0;

                            auto colorL = tiledata[tileIndex].TileBlockDatas[tileSubIndex].RadarColorLeft;
                            auto colorR = tiledata[tileIndex].TileBlockDatas[tileSubIndex].RadarColorRight;
                            RGBClass color;
                            color.R = colorL.B * (14 - cell.Height) / 14 + colorR.B * cell.Height / 14;
                            color.G = colorL.G * (14 - cell.Height) / 14 + colorR.G * cell.Height / 14;
                            color.B = colorL.R * (14 - cell.Height) / 14 + colorR.R * cell.Height / 14;

                            auto overlay = cellExt.NewOverlay;
                            auto overlayD = cell.OverlayData;
                            if (overlay != 0xFFFF && !isIgnored(Variables::RulesMap.GetValueAt("OverlayTypes", overlay)))
                            {
                                auto radarColor = CMapDataExt::GetOverlayTypeData(overlay).RadarColor;
                                if (overlay == 100 || overlay == 101 || overlay == 231 || overlay == 232) //broken bridge
                                {
                                }
                                else if (overlay == 24 || overlay == 25 || overlay == 237 || overlay == 238) //high bridge
                                {
                                }
                                else
                                {
                                    color = RGB(radarColor.R, radarColor.G, radarColor.B);
                                }
                            }
                            if (cellExt.AroundHighBridge)
                                color = RGB(107, 109, 107);

                            int type = cell.TerrainType;
                            auto name = Variables::RulesMap.GetValueAt("TerrainTypes", type);
                            if (!name.IsEmpty())
                            {
                                if (name.Find("TREE") != -1)
                                    color = RGB(0, 194, 0);
                                else if (name.Find("TIBTRE") != -1)
                                    color = RGB(10, 10, 10);
                                else
                                    color = RGB(69, 68, 69);
                            }

                            //no need to get house color
                            if (cell.Structure != -1 || cell.Infantry[0] != -1 || cell.Infantry[1] != -1 || cell.Infantry[2] != -1 || cell.Unit != -1 || cell.Aircraft != -1)
                                color = RGB(123, 125, 123);
                            if (const auto* building = MapObjects::Objects(MapObjects::Kind::Building).At(cell.Structure))
                                if (Variables::RulesMap.GetBool(building->TypeID, "NeedsEngineer"))
                                    color = RGB(215, 215, 215);

                            LightingStruct ret;
                            switch (CFinalSunDlgExt::CurrentLighting)
                            {
                            case 31001:
                            case 31002:
                            case 31003:
                                ret = LightingStruct::GetCurrentLighting();
                                break;
                            default:
                                ret.Red = 1.0f;
                                ret.Green = 1.0f;
                                ret.Blue = 1.0f;
                                ret.Ambient = 1.0f;
                                ret.Ground = 0.0f;
                                ret.Level = 0.0078125f;
                                break;
                            }

                            color.R = safeColorBtye(heightExtraLight(color.R, cell.Height, ret) * ret.Red);
                            color.G = safeColorBtye(heightExtraLight(color.G, cell.Height, ret) * ret.Green);
                            color.B = safeColorBtye(heightExtraLight(color.B, cell.Height, ret) * ret.Blue);

                            for (auto& pl : PlayerLocations)
                            {
                                if (pl.X - x <= 2 && pl.X - x >= -1 && pl.Y - y <= 2 && pl.Y - y >= -1)
                                    color = RGB(240, 0, 0);
                            }

                            byte r = (byte)color.R;
                            byte g = (byte)color.G;
                            byte b = (byte)color.B;

                            image[index++] = r;
                            image[index++] = g;
                            image[index++] = b;

                        }
                        else
                        {
                            image[index++] = 0;
                            image[index++] = 0;
                            image[index++] = 0;
                        }
                        //get localsize preview
                        if (x >= lb && x <= rb
                            && y >= tb && y <= bb)
                        {
                            imageLocal[index2++] = image[index - 3];
                            imageLocal[index2++] = image[index - 2];
                            imageLocal[index2++] = image[index - 1];
                        }
                    }
                }
            }
            auto data = lzo::compress(imageLocal.get(), static_cast<int>(imageLocalBufferSize));
            data = base64::encode(data);
            pINI->WriteBase64String("PreviewPack", data.data(), data.length());
        }
        else
            CMapData::Instance->UpdateINIFile(SaveMapFlag::UpdatePreview);
    }
    else
    {
        // Do not update preview.
        Logger::Raw("SaveMap : Retaining current map preview.\n");
    }
    if (!panic && !SaveMapExt::IsAutoSaving)
        pINI->WriteString("FA2spVersionControl", "LastPreviewOption", STDHelpers::IntToString(previewOption));

    std::ofstream fout;
    fout.exceptions(std::ofstream::failbit | std::ofstream::badbit);

    bool saveAsUTF8 = CMapDataExt::IsUTF8File || ExtConfigs::UTF8Support_AlwaysSaveAsUTF8;

    VEHGuard v(false);
    std::filesystem::path p(filepath.c_str());
    FString ext = p.extension().string();

    CNewMMXSavingOptionsDlg dlg;
    ext.MakeLower();
    bool saveAsMMX = (ext == ".mmx" || ext == ".yro") && !SaveMapExt::IsAutoSaving;
    if (saveAsMMX)
    {
        auto oriName = pFinalSun->PKTHeader.GetString("MultiMaps", "1");
        dlg.m_Description = pFinalSun->PKTHeader.GetString(oriName, "Description");
        dlg.m_MinPlayers = pFinalSun->PKTHeader.GetString(oriName, "MinPlayers");
        dlg.m_Maxplayers = pFinalSun->PKTHeader.GetString(oriName, "MaxPlayers");

        if (showDialog && dlg.DoModal() == IDCANCEL) return false;

        pINI->WriteString("Basic", "Official", "Yes");

        std::unordered_set<std::string> used;
        filepath = (p.parent_path().string() + "\\" + to_short_filename(p, used)).c_str();
        p = std::filesystem::path(filepath.c_str());
    }

    Logger::Raw("SaveMap : Trying to save map to %s.\n", filepath);

    try
    {
        fout.open(filepath, std::ios::out | std::ios::trunc);
        if (fout.is_open())
        {
            pINI->DeleteSection("Digest");

            std::ostringstream oss;

            if (CMapDataExt::IsNewMap || !ExtConfigs::SaveMap_KeepComments)
            {
                FString comments;
                if (ExtConfigs::SaveMap_FileEncodingComment)
                {
                    comments += "; ";
                    if (saveAsUTF8)
                        comments += Translations::TranslateOrDefault("SaveMap_FileEncodingComment1_UTF8", "This file is encoded as UTF8, please open it in this format");
                    else
                        comments += Translations::TranslateOrDefault("SaveMap_FileEncodingComment1", "This file is encoded as ANSI/GBK, please open it in this format");

                    comments += "\n";
                    comments += "; ";
                    comments += Translations::TranslateOrDefault("SaveMap_FileEncodingComment2", "If non ASCII characters (such as Chinese) are used");
                    comments += "\n";
                    comments += "; ";
                    comments += Translations::TranslateOrDefault("SaveMap_FileEncodingComment3", "modifying the file with incorrect encoding will result in garbled characters");
                    comments += "\n";
                    comments += "\n";
                }

                comments += "; Map created with FinalAlert 2(tm) Mission Editor\n";
                comments += "; Get it at http://www.westwood.com\n";
                comments += "; note that all comments were truncated\n";
                comments += "\n";
                comments += "; This FA2 uses FA2sp created by secsome, modified by Handama & E1Elite\n";
                comments += "; Get the lastest dll at https://github.com/handama/FA2sp\n";
                comments += "; Current version : "  PRODUCT_STR  ", "  __str(HDM_PRODUCT_VERSION)  "\n\n";

                oss << comments;
            }

            auto includeIni = panic ? nullptr : LoadIncludedEntries(pINI);

            auto saveSection = [&oss, &includeIni, pINI](INISection* pSection, const FString& sectionName)
            {
                auto* included = includeIni ? includeIni->GetSection(sectionName) : nullptr;
                const auto front = CMapDataExt::MapFrontlineComments.find(sectionName);
                const auto inLine = CMapDataExt::MapInlineComments.find(sectionName);
                bool wroteSection = false;

                auto writeCommentBlock = [&oss](const FString& comment)
                {
                    if (comment.empty())
                        return;

                    std::istringstream iss(comment);
                    FString line;
                    bool first = true;

                    while (std::getline(iss, line))
                    {
                        if (!first)
                            oss << "\n";
                        first = false;

                        line.Trim();
                        if (!line.empty())
                            oss << "; " << line;
                    }

                    oss << "\n";
                };

                auto writeSectionHeaderOnce = [&]()
                {
                    if (wroteSection)
                        return;

                    auto fsIt = CMapDataExt::MapFrontsectionComments.find(sectionName);
                    if (fsIt != CMapDataExt::MapFrontsectionComments.end())
                    {
                        writeCommentBlock(fsIt->second);
                    }

                    oss << "[" << sectionName << "]";

                    auto isIt = CMapDataExt::MapInsectionComments.find(sectionName);
                    if (isIt != CMapDataExt::MapInsectionComments.end())
                    {
                        oss << " ; " << isIt->second;
                    }

                    oss << "\n";
                    wroteSection = true;
                };

                auto writeEntry = [&](const ppmfc::CString& key, const ppmfc::CString& value)
                {
                    if (pINI == &CINI::CurrentDocument && TriggerRegistry::IsInherited(sectionName,key,value)) return;
                    if (included)
                    {
                        auto& keys = included->GetEntities();
                        auto itr = keys.find(key);
                        if (itr != keys.end() && itr->second == value)
                            return;
                    }

                    writeSectionHeaderOnce();
                    if (front != CMapDataExt::MapFrontlineComments.end())
                        if (const auto it = front->second.find(key); it != front->second.end())
                            writeCommentBlock(it->second);

                    oss << key << "=" << value;
                    if (inLine != CMapDataExt::MapInlineComments.end())
                        if (const auto it = inLine->second.find(key); it != inLine->second.end())
                            oss << " ; " << it->second;
                    oss << "\n";
                };

                CINIOrderTracker::VisitEntries(pINI, sectionName, pSection, ExtConfigs::SaveMap_AdaptiveSorting, writeEntry);

                if (wroteSection)
                    oss << "\n";
            };


            auto theater = pINI->GetString("Map", "Theater");
            for (const auto& [o, n] : TheaterHelpers::GetIniTheaterNamePairs())
            {
                if (_strcmpi(o, theater) == 0)
                {
                    pINI->WriteString("Map", "Theater", n);
                }
            }

            // Add "Header" for single-player map to prevent loading error
            if (const auto pSection = pINI->GetSection("Header"))
            {
                saveSection(pSection, "Header");
            }
            else if (!CMapData::Instance->IsMultiOnly())
            {
                oss << "[Header]\n";
                oss << "NumberStartingPoints" << "=" << "0" << "\n";
                oss << "\n";
            }

            // Dirty fix: vanilla YR needs "Preview" and "PreviewPack" before "Map"
            // So we just put them at first.
            if (const auto pSection = pINI->GetSection("Preview"))
            {
                saveSection(pSection, "Preview");
            }
            if (const auto pSection = pINI->GetSection("PreviewPack"))
            {
                saveSection(pSection, "PreviewPack");
            }

            const bool preserveSections = !SaveMapExt::IsAutoSaving && ExtConfigs::SaveMap_PreserveINISorting;
            CINIOrderTracker::VisitSections(pINI, preserveSections,
                [&](const ppmfc::CString& sectionName, INISection* pSection) {
                    if (sectionName != "Preview" && sectionName != "PreviewPack" &&
                        sectionName != "Header" && sectionName != "Digest")
                        saveSection(pSection, sectionName);
                });

            // Digest covers exactly the pre-encoding map, before [Digest].
            unsigned char hash[20];
            {
                const auto source = oss.view();
                SHA1::hash(hash, source.data(), source.size());
            }

            char hash_value[64] = { 0 };
            sprintf_s(
                hash_value,
                "%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
                hash[0], hash[1], hash[2], hash[3], hash[4],
                hash[5], hash[6], hash[7], hash[8], hash[9],
                hash[10], hash[11], hash[12], hash[13], hash[14],
                hash[15], hash[16], hash[17], hash[18], hash[19]
            );
            Logger::Raw("SaveMap : Map SHA1 hash: %s\n", hash_value);

            // As sha1 hash length is only 20, the length of base64 result won't
            // go over the limitation of uublock's 70 per line. So only one row!
            oss << "[Digest]\n1=" << base64::encode(hash, 20) << "\n";

            theater = pINI->GetString("Map", "Theater");
            for (const auto& [o, n] : TheaterHelpers::GetIniTheaterNamePairs())
            {
                if (_strcmpi(n, theater) == 0)
                {
                    pINI->WriteString("Map", "Theater", o);
                }
            }

            auto output = IniOutput::Take(oss, saveAsUTF8);
            if (saveAsMMX)
            {
                FString core = p.stem().string();
                FString MMX = core + ".map";
                FString PKT = core + ".pkt";

                auto itr = pFinalSun->PKTHeader.Dict.end();
                for (size_t i = 0, sz = pFinalSun->PKTHeader.Dict.size();
                    i < sz && itr != pFinalSun->PKTHeader.Dict.begin(); ++i) {
                    --itr;
                    itr->second.~INISection();
                    pFinalSun->PKTHeader.Dict.manual_erase(itr);
                }

                pFinalSun->PKTHeader.WriteString("MultiMaps", "1", core);
                pFinalSun->PKTHeader.WriteString(core, "Description", dlg.m_Description);
                pFinalSun->PKTHeader.WriteString(core, "CD", "2");
                pFinalSun->PKTHeader.WriteString(core, "MinPlayers", dlg.m_MinPlayers);
                pFinalSun->PKTHeader.WriteString(core, "MaxPlayers", dlg.m_Maxplayers);
                pFinalSun->PKTHeader.WriteString(core, "GameMode", pINI->GetString("Basic", "GameMode", "standard"));

                MixPacker mix;
                mix.Add(MMX, output.data(), output.size());

                std::ostringstream pkt;
                for (auto& section : pFinalSun->PKTHeader.Dict)
                {
                    pkt << "[" << section.first << "]\n";
                    for (const auto& pair : section.second.GetEntities())
                        pkt << pair.first << "=" << pair.second << "\n";
                    pkt << "\n";
                }
                auto packet = std::move(pkt).str();
                mix.Add(PKT, packet.data(), packet.size());
                fout.close();
                if (mix.Pack(filepath))
                {
                    Logger::Raw("SaveMap : Successfully saved %u sections.\n", pINI->Dict.size());
                }
            }
            else
            {
                fout.write(output.data(), output.size());
                fout.flush();
                fout.close();
                Logger::Raw("SaveMap : Successfully saved %u sections.\n", pINI->Dict.size());
            }
        }
        else
        {
            ppmfc::CString buffer;
            buffer.Format("Failed to create file %s.\n", filepath);
            Logger::Raw(buffer);
            buffer.Format(Translations::TranslateOrDefault("CannotCreateFile", "Cannot create file: %s.\n"), filepath);
            ::MessageBox(NULL, buffer, Translations::TranslateOrDefault("Error", "Error"), MB_OK | MB_ICONERROR);
            return false;
        }
    }
    catch (const std::ios_base::failure& e)
    {
        UNREFERENCED_PARAMETER(e);
        ppmfc::CString buffer;
        buffer.Format(
            Translations::TranslateOrDefault(
                "CannotCreateFile",
                "Cannot create file: %s.\n"),
            filepath
        );

        ::MessageBox(NULL, buffer,
            Translations::TranslateOrDefault("Error", "Error"),
            MB_OK | MB_ICONERROR);

        return false;
    }

    if (panic)
        SaveMapExt::ResetTimer();

    std::ifstream fin;
    fin.open(filepath, std::ios::in | std::ios::binary);
    if (fin.is_open())
    {
        fin.close();

        if (!SaveMapExt::IsAutoSaving) {
            SaveMapExt::SaveTime = std::filesystem::last_write_time(filepath.c_str());
            FileWatcher::IsMapJustSaved = true;
            FileWatcher::IsSavingMap = false;
        }
    }

    return true;
}

void SaveMapExt::ResetTimer()
{
    StopTimer();
    if (ExtConfigs::SaveMap_AutoSave_Interval >= 30)
    {
        if (Timer = SetTimer(NULL, NULL, 1000 * ExtConfigs::SaveMap_AutoSave_Interval, SaveMapCallback))
            Logger::Debug("Successfully created timer with ID = %p.\n", Timer);
        else
            Logger::Debug("Failed to create timer! Auto-save is currently unable to use!\n");
    }
}

void SaveMapExt::StopTimer()
{
    if (Timer != NULL)
    {
        KillTimer(NULL, Timer);
        Timer = NULL;
    }
}

void SaveMapExt::RemoveEarlySaves()
{
    if (ExtConfigs::SaveMap_AutoSave_MaxCount != -1)
    {
        struct FileTimeComparator
        {
            bool operator()(const FILETIME& a, const FILETIME& b) const { return CompareFileTime(&a, &b) == -1; }
        };

        std::map<FILETIME, ppmfc::CString, FileTimeComparator> m;
        auto mapName = CINIExt::CurrentDocument->GetString("Basic", "Name", "No Name");

        /*
        * Fix : Windows file name cannot begin with space and cannot have following characters:
        * \ / : * ? " < > |
        */
        for (int i = 0; i < mapName.GetLength(); ++i)
            if (mapName[i] == '\\' || mapName[i] == '/' || mapName[i] == ':' ||
                mapName[i] == '*' || mapName[i] == '?' || mapName[i] == '"' ||
                mapName[i] == '<' || mapName[i] == '>' || mapName[i] == '|'
                )
                mapName.SetAt(i, '-');

        const auto ext =
            !ExtConfigs::SaveMap_OnlySaveMAP && CMapData::Instance->IsMultiOnly() ?
            CLoading::HasMdFile() ?
            "yrm" :
            "mpr" :
            "map";

        ppmfc::CString buffer;
        buffer.Format("%s\\AutoSaves\\%s\\%s-*.%s",
            CFinalSunAppExt::ExePathExt,
            mapName,
            mapName,
            ext
        );

        WIN32_FIND_DATA Data;
        auto hFindData = FindFirstFile(buffer, &Data);
        while (hFindData != INVALID_HANDLE_VALUE)
        {
            m[Data.ftLastWriteTime] = Data.cFileName;
            if (!FindNextFile(hFindData, &Data))
                break;
        }

        int count = m.size() - ExtConfigs::SaveMap_AutoSave_MaxCount;
        if (count <= 0)
            return;

        auto itr = m.begin();
        while (count != 0)
        {
            buffer.Format("%s\\AutoSaves\\%s\\%s", CFinalSunAppExt::ExePathExt, mapName, itr->second);
            DeleteFile(buffer);
            ++itr;
            --count;
        }
    }
}

void CALLBACK SaveMapExt::SaveMapCallback(HWND hwnd, UINT message, UINT iTimerID, DWORD dwTime)
{
    if (!ExtConfigs::SaveMap_AutoSave)
    {
        StopTimer();
        return;
    }

    Logger::Debug("SaveMapCallback called, trying to auto save map. hwnd = %08X, message = %d, iTimerID = %d, dwTime = %d.\n",
        (int)hwnd, message, iTimerID, dwTime);

    if (!CMapData::Instance->MapWidthPlusHeight || !CMapData::Instance->FieldDataAllocated)
    {
        StopTimer();
        return;
    }
    if (CIsoView::GetInstance()->lpDDPrimarySurface->IsLost() != DD_OK)
    {
        StopTimer();
        return;
    }

    SYSTEMTIME time;
    GetLocalTime(&time);

    auto mapName = CINIExt::CurrentDocument->GetString("Basic", "Name", "No Name");

    /*
    * Fix : Windows file name cannot begin with space and cannot have following characters:
    * \ / : * ? " < > |
    */
    for (int i = 0; i < mapName.GetLength(); ++i)
        if (mapName[i] == '\\' || mapName[i] == '/' || mapName[i] == ':' ||
            mapName[i] == '*' || mapName[i] == '?' || mapName[i] == '"' ||
            mapName[i] == '<' || mapName[i] == '>' || mapName[i] == '|'
            )
            mapName.SetAt(i, '-');

    if (mapName == "")
        mapName = "Empty Name";

    const auto ext =
        !ExtConfigs::SaveMap_OnlySaveMAP && CMapData::Instance->IsMultiOnly() ?
        CLoading::HasMdFile() ?
        "yrm" :
        "mpr" :
        "map";

    ppmfc::CString buffer = CFinalSunAppExt::ExePathExt;
    buffer += "\\AutoSaves\\";
    CreateDirectory(buffer, nullptr);
    buffer += mapName;
    CreateDirectory(buffer, nullptr);

    buffer.Format("%s\\AutoSaves\\%s\\%s-%04d%02d%02d-%02d%02d%02d-%03d.%s",
        CFinalSunAppExt::ExePathExt,
        mapName,
        mapName,
        time.wYear, time.wMonth, time.wDay,
        time.wHour, time.wMinute, time.wSecond,
        time.wMilliseconds,
        ext
    );

    IsAutoSaving = true;
    SaveMapExt::SaveMapSilent(buffer);
    IsAutoSaving = false;

    RemoveEarlySaves();
}

bool SaveMapExt::IsAutoSaving = false;
UINT_PTR SaveMapExt::Timer = NULL;

DEFINE_HOOK(426E50, CFinalSunDlg_SaveMap_AutoSave_StopTimer, 7)
{
    SaveMapExt::StopTimer();
    return 0;
}

DEFINE_HOOK(42B3AC, CFinalSunDlg_SaveMap_AutoSave_ResetTimer, 7)
{
    SaveMapExt::ResetTimer();
    return 0;
}

DEFINE_HOOK(427949, CFinalSunDlg_SaveMap_AutoSave_SkipDialog, A)
{
    return SaveMapExt::IsAutoSaving ? 0x428CF6 : 0;
}

DEFINE_HOOK(42B294, CFinalSunDlg_SaveMap_AutoSave_SkipEditFilesMenu, 8)
{
    return SaveMapExt::IsAutoSaving ? 0x42B2AF : 0;
}

DEFINE_HOOK(437D84, CFinalSunDlg_LoadMap_StopTimer, 5)
{
    if (ExtConfigs::SaveMap_AutoSave)
        SaveMapExt::StopTimer();
    return 0;
}

DEFINE_HOOK(438D90, CFinalSunDlg_LoadMap_ResetTimer, 7)
{
    if (ExtConfigs::SaveMap_AutoSave && CMapData::Instance->MapWidthPlusHeight)
        SaveMapExt::ResetTimer();
    return 0;
}

DEFINE_HOOK(42CBE0, CFinalSunDlg_CreateMap_StopTimer, 5)
{
    if (ExtConfigs::SaveMap_AutoSave)
        SaveMapExt::StopTimer();
    return 0;
}

DEFINE_HOOK(42E18E, CFinalSunDlg_CreateMap_ResetTimer, 7)
{
    if (ExtConfigs::SaveMap_AutoSave && CMapData::Instance->MapWidthPlusHeight)
        SaveMapExt::ResetTimer();
    return 0;
}

DEFINE_HOOK(424959, CFinalSunDlg_OpenMap_SkipMMXCheck, 6)
{
    return 0x424C57;
}

DEFINE_HOOK(4375CE, CFinalSunDlg_OpenMap2_SkipMMXCheck, 6)
{
    return 0x4378DB;
}

DEFINE_HOOK(49D63A, CFinalSunDlg_LoadMap_HandleMMXFile, 5)
{
    GET(CINIExt*, ini, ESI);
    GET(const char*, pFileName, EDI);

    std::filesystem::path p(pFileName);
    FString ext = p.extension().string();
    ext.MakeLower();
    CMapDataExt::IsMMXFile = false;
    int mixIndex = -114;
    auto& manager = MixLoader::MMXHolder();
    if (ext == ".mmx" || ext == ".yro")
    {
        if (auto id = manager.LoadMixFile(pFileName))
        {
            CMapDataExt::IsMMXFile = true;
            mixIndex = id;
            Logger::Debug("CMapData::LoadMap(): Loaded %s file %s.\n", ext, pFileName);
        }
    }

    if (CMapDataExt::IsMMXFile)
    {
        auto loadFileInMix = [&manager](const char* filename, DWORD* pDwSize, int nMix) -> unsigned char*
        {
            size_t sizeM = 0;
            auto result = manager.LoadFile(filename, &sizeM, nMix);
            if (result && sizeM > 0)
            {
                auto pBuffer = GameCreateArray<unsigned char>(sizeM);
                memcpy(pBuffer, result.get(), sizeM);
                if (pDwSize)
                    *pDwSize = (DWORD)sizeM;
                return pBuffer;
            }
            return nullptr;
        };

        DWORD size = 0;
        if (auto file = loadFileInMix((p.stem().string() + ".map").c_str(), &size, mixIndex))
        {
            ini->LoadINIExt(file, size, nullptr, true, true, true);
            if (auto pkt = loadFileInMix((p.stem().string() + ".pkt").c_str(), &size, mixIndex))
            {
                ((CINIExt*)(&CFinalSunDlg::Instance->PKTHeader))->LoadINIExt(pkt, size, nullptr, true, true, false);
            }
            manager.Clear();
            return 0x49D644;
        }
        Logger::Raw("CMapData::LoadMap(): Failed to open %s, fallback to default parser.\n", p.stem().string() + ".map");
    }
    ini->ClearAndLoad(pFileName, 1);

    manager.Clear();
    return 0x49D644;
}
