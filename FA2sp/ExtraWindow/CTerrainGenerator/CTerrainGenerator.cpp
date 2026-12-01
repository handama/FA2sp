#include "CTerrainGenerator.h"
#include "../../FA2sp.h"
#include <Miscs/Miscs.h>
#include "../CObjectSearch/CObjectSearch.h"
#include "../../Ext/CTileSetBrowserFrame/TabPages/TeamSort.h"
#include "../../Ext/CTileSetBrowserFrame/TabPages/TaskForceSort.h"
#include "../CNewScript/CNewScript.h"
#include <numeric>
#include "../CSearhReference/CSearhReference.h"
#include "../../Miscs/MultiSelection.h"
#include "../../Miscs/DialogStyle.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../../Ext/CMapData/HeightGenerator.h"
#include "../../MapGen/CMapGenBridge.h"
#include <algorithm>
#include <queue>

HWND CTerrainGenerator::m_hwnd;
CFinalSunDlg* CTerrainGenerator::m_parent;
CINIExt& CTerrainGenerator::map = CINIExt::CurrentDocument;
std::unique_ptr<CINI, GameUniqueDeleter<CINI>> CTerrainGenerator::ini = nullptr;
MultimapHelper& CTerrainGenerator::rules = Variables::RulesMap;
HWND CTerrainGenerator::hTab;
HWND CTerrainGenerator::hTab1Dlg;
HWND CTerrainGenerator::hTab2Dlg;
HWND CTerrainGenerator::hTab3Dlg;
HWND CTerrainGenerator::hTab4Dlg;
HWND CTerrainGenerator::hTab5Dlg;
HWND CTerrainGenerator::hTab6Dlg;
HWND CTerrainGenerator::hAdd;
HWND CTerrainGenerator::hName;
HWND CTerrainGenerator::hPreset;
HWND CTerrainGenerator::hDelete;
HWND CTerrainGenerator::hCopy;
HWND CTerrainGenerator::hOverride;
HWND CTerrainGenerator::hIgnoreLandtypes;
HWND CTerrainGenerator::hSetRange;
HWND CTerrainGenerator::hApply;
HWND CTerrainGenerator::hClear;
HWND CTerrainGenerator::hScale;
HWND CTerrainGenerator::hTileSet[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hTileIndexes[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hTileChance[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hOverlay[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hOverlayData[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hOverlayChance[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hTerrainGroup[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hTerrainChance[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hSmudgeGroup[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hSmudgeChance[TERRAIN_GENERATOR_DISPLAY];
HWND CTerrainGenerator::hRampPercent;
HWND CTerrainGenerator::hRampMinHeight;
HWND CTerrainGenerator::hRampMaxHeight;
HWND CTerrainGenerator::hRampPlaceAnchor;
HWND CTerrainGenerator::hRampAnchorHeight;
HWND CTerrainGenerator::hRampDeleteAnchor;
HWND CTerrainGenerator::hRampClearAnchor;
HWND CTerrainGenerator::hRampDescription;
HWND CTerrainGenerator::hRampPreserveAnchorHeights;
HWND CTerrainGenerator::hAvoidNonmorphableTiles;

VirtualComboBoxEx CTerrainGenerator::vcbTileSet[TERRAIN_GENERATOR_DISPLAY];
VirtualComboBoxEx CTerrainGenerator::vcbPreset;
bool CTerrainGenerator::bOverride;
bool CTerrainGenerator::bIgnoreLandtypes;
bool CTerrainGenerator::ProgrammaticallySettingText;
int CTerrainGenerator::CurrentPresetIndex;
int CTerrainGenerator::CurrentTabPage;
MapCoord CTerrainGenerator::RangeFirstCell;
MapCoord CTerrainGenerator::RangeSecondCell;
bool CTerrainGenerator::UseMultiSelection;

FMap<std::shared_ptr<TerrainGeneratorPreset>> CTerrainGenerator::TerrainGeneratorPresets;
std::shared_ptr<TerrainGeneratorPreset> CTerrainGenerator::CurrentPreset;

WNDPROC CTerrainGenerator::g_pOriginalTabPageProc = nullptr;
TransparencyHelper CTerrainGenerator::m_transparency;
LRESULT CALLBACK CTerrainGenerator::TabPageSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    return DarkTheme::MyCallWindowProcA(g_pOriginalTabPageProc, hWnd, uMsg, wParam, lParam);
}

void CTerrainGenerator::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(314),
        pWnd->GetSafeHwnd(),
        CTerrainGenerator::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CTerrainGenerator.\n");
        m_parent = NULL;
        return;
    }

}

void CTerrainGenerator::Initialize(HWND& hWnd)
{
    //RECT rcMain;
    //::GetWindowRect(m_parent->MyViewFrame.pTileSetBrowserFrame->DialogBar.GetSafeHwnd(), &rcMain);
    //int x = rcMain.left;
    //int y = rcMain.top;
    //::SetWindowPos(hWnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    hTab = GetDlgItem(hWnd, Controls::Tab);
    if (ExtConfigs::EnableDarkMode)
        ::SetWindowSubclass(hTab, DarkTheme::TabCtrlSubclassProc, 0, 0);
    hTab1Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(315), hTab, DlgProcTab1);
    hTab2Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(316), hTab, DlgProcTab2);
    hTab3Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(317), hTab, DlgProcTab3);
    hTab4Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(318), hTab, DlgProcTab4);
    hTab5Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(331), hTab, DlgProcTab5);
    hTab6Dlg = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(350), hTab, DlgProcTab6);
    if (ExtConfigs::EnableDarkMode)
    {
        SetWindowTheme(hTab, L"DarkMode_Explorer", NULL);
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab1Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab1Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab2Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab2Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab3Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab3Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab4Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab4Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab5Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab5Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
        g_pOriginalTabPageProc = (WNDPROC)GetWindowLongPtr(hTab6Dlg, GWLP_WNDPROC);
        if (g_pOriginalTabPageProc)
        {
            SetWindowLongPtr(hTab6Dlg, GWLP_WNDPROC, (LONG_PTR)TabPageSubclassProc);
        }
    }

    TCITEM tie;
    tie.mask = TCIF_TEXT;
    
    FString tabText = _T(Translations::TranslateOrDefault("CTerrainGenerator.Tiles", "Tiles"));
    tie.pszText = tabText.GetBuffer();
    TabCtrl_InsertItem(hTab, 0, &tie);
    
    FString tabText2 = _T(Translations::TranslateOrDefault("CTerrainGenerator.TerrainTypes", "Terrain Types"));
    tie.pszText = tabText2.GetBuffer();
    TabCtrl_InsertItem(hTab, 1, &tie);
    
    FString tabText3 = _T(Translations::TranslateOrDefault("CTerrainGenerator.Overlays", "Overlays"));
    tie.pszText = tabText3.GetBuffer();
    TabCtrl_InsertItem(hTab, 2, &tie);
    
    FString tabText4 = _T(Translations::TranslateOrDefault("CTerrainGenerator.Smudges", "Smudges"));
    tie.pszText = tabText4.GetBuffer();
    TabCtrl_InsertItem(hTab, 3, &tie);
    
    FString tabText5 = _T(Translations::TranslateOrDefault("CTerrainGenerator.Slopes", "Slopes"));
    tie.pszText = tabText5.GetBuffer();
    TabCtrl_InsertItem(hTab, 4, &tie);

    FString tabText6 = _T(Translations::TranslateOrDefault("CTerrainGenerator.MapGen", "Map Generator"));
    tie.pszText = tabText6.GetBuffer();
    TabCtrl_InsertItem(hTab, 5, &tie);

    tabText.ReleaseBuffer();
    tabText2.ReleaseBuffer();
    tabText3.ReleaseBuffer();
    tabText4.ReleaseBuffer();
    tabText5.ReleaseBuffer();
    tabText6.ReleaseBuffer();
    
    FString buffer;
    if (Translations::GetTranslationItem("CTerrainGenerator.Title", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName, HWND parent)
        {
            HWND hTarget = parent == NULL ? GetDlgItem(hWnd, nIDDlgItem) : GetDlgItem(parent, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };
    auto TranslateOrDefault = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName, const char* pDefault)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            SetWindowText(hTarget, Translations::TranslateOrDefault(pLabelName, pDefault));
        };

    TranslateOrDefault(1011, "CTerrainGenerator.Description", 
        "First create or select a preset, then click \"Set Range\" to select a rectangular on the map. MultiSelection is also supported."
        " Click \"Apply\" to generate the terrain. Click \"Clear\" to clear the objects in the corresponding"
        " tabs in the range. Check \"Override\" to perform a clear each time you click Apply."
        " \"Scale\"controls the fineness of the generated tile, smaller means more fragmented tiles,"
        "the recommended value is around 30. Hidden cells will be skipped.");

    Translate(2000, "CTerrainGenerator.TileSet1", hTab1Dlg);
    Translate(2006, "CTerrainGenerator.TileSet2", hTab1Dlg);
    Translate(2012, "CTerrainGenerator.TileSet3", hTab1Dlg);
    Translate(2018, "CTerrainGenerator.TileSet4", hTab1Dlg);
    Translate(2024, "CTerrainGenerator.TileSet5", hTab1Dlg);
    Translate(2002, "CTerrainGenerator.TileIndexes", hTab1Dlg);
    Translate(2008, "CTerrainGenerator.TileIndexes", hTab1Dlg);
    Translate(2014, "CTerrainGenerator.TileIndexes", hTab1Dlg);
    Translate(2020, "CTerrainGenerator.TileIndexes", hTab1Dlg);
    Translate(2026, "CTerrainGenerator.TileIndexes", hTab1Dlg);
    Translate(2004, "CTerrainGenerator.Chance", hTab1Dlg);
    Translate(2010, "CTerrainGenerator.Chance", hTab1Dlg);
    Translate(2016, "CTerrainGenerator.Chance", hTab1Dlg);
    Translate(2022, "CTerrainGenerator.Chance", hTab1Dlg);
    Translate(2028, "CTerrainGenerator.Chance", hTab1Dlg);

    Translate(4000, "CTerrainGenerator.Overlay1", hTab3Dlg);
    Translate(4006, "CTerrainGenerator.Overlay2", hTab3Dlg);
    Translate(4012, "CTerrainGenerator.Overlay3", hTab3Dlg);
    Translate(4018, "CTerrainGenerator.Overlay4", hTab3Dlg);
    Translate(4024, "CTerrainGenerator.Overlay5", hTab3Dlg);
    Translate(4002, "CTerrainGenerator.OverlayIndexes", hTab3Dlg);
    Translate(4008, "CTerrainGenerator.OverlayIndexes", hTab3Dlg);
    Translate(4014, "CTerrainGenerator.OverlayIndexes", hTab3Dlg);
    Translate(4020, "CTerrainGenerator.OverlayIndexes", hTab3Dlg);
    Translate(4026, "CTerrainGenerator.OverlayIndexes", hTab3Dlg);
    Translate(4004, "CTerrainGenerator.Chance", hTab3Dlg);
    Translate(4010, "CTerrainGenerator.Chance", hTab3Dlg);
    Translate(4016, "CTerrainGenerator.Chance", hTab3Dlg);
    Translate(4022, "CTerrainGenerator.Chance", hTab3Dlg);
    Translate(4028, "CTerrainGenerator.Chance", hTab3Dlg);

    Translate(3000, "CTerrainGenerator.Terrain1", hTab2Dlg);
    Translate(3004, "CTerrainGenerator.Terrain2", hTab2Dlg);
    Translate(3008, "CTerrainGenerator.Terrain3", hTab2Dlg);
    Translate(3012, "CTerrainGenerator.Terrain4", hTab2Dlg);
    Translate(3016, "CTerrainGenerator.Terrain5", hTab2Dlg);
    Translate(3002, "CTerrainGenerator.Chance", hTab2Dlg);
    Translate(3006, "CTerrainGenerator.Chance", hTab2Dlg);
    Translate(3010, "CTerrainGenerator.Chance", hTab2Dlg);
    Translate(3014, "CTerrainGenerator.Chance", hTab2Dlg);
    Translate(3018, "CTerrainGenerator.Chance", hTab2Dlg);

    Translate(5000, "CTerrainGenerator.Smudge1", hTab4Dlg);
    Translate(5004, "CTerrainGenerator.Smudge2", hTab4Dlg);
    Translate(5008, "CTerrainGenerator.Smudge3", hTab4Dlg);
    Translate(5012, "CTerrainGenerator.Smudge4", hTab4Dlg);
    Translate(5016, "CTerrainGenerator.Smudge5", hTab4Dlg);
    Translate(5002, "CTerrainGenerator.Chance", hTab4Dlg);
    Translate(5006, "CTerrainGenerator.Chance", hTab4Dlg);
    Translate(5010, "CTerrainGenerator.Chance", hTab4Dlg);
    Translate(5014, "CTerrainGenerator.Chance", hTab4Dlg);
    Translate(5018, "CTerrainGenerator.Chance", hTab4Dlg);

    Translate(6004, "CTerrainGenerator.SlopePercentage", hTab5Dlg);
    Translate(6000, "CTerrainGenerator.MinHeight", hTab5Dlg);
    Translate(6002, "CTerrainGenerator.MaxHeight", hTab5Dlg);
    Translate(6006, "CTerrainGenerator.AnchorHeight", hTab5Dlg);
    Translate(6008, "CTerrainGenerator.PlaceHeightAnchors", hTab5Dlg);
    Translate(6010, "CTerrainGenerator.DeleteAnchor", hTab5Dlg);
    Translate(6011, "CTerrainGenerator.ClearAnchor", hTab5Dlg);
    Translate(6012, "CTerrainGenerator.RampDesc", hTab5Dlg);
    Translate(6013, "CTerrainGenerator.PreserveAnchorHeights", hTab5Dlg);
    Translate(6014, "CTerrainGenerator.AvoidNonmorphableTiles", hTab5Dlg);

    // ---- map generator page ----
    Translate(7020, "CTerrainGenerator.MgLandType", hTab6Dlg);
    Translate(7024, "CTerrainGenerator.MgSeed", hTab6Dlg);
    Translate(7029, "CTerrainGenerator.MgRandomSeed", hTab6Dlg);
    Translate(7033, "CTerrainGenerator.MgOreDensity", hTab6Dlg);
    Translate(7034, "CTerrainGenerator.MgVegetation", hTab6Dlg);
    Translate(7039, "CTerrainGenerator.MgWater", hTab6Dlg);
    Translate(7040, "CTerrainGenerator.MgCliffDensity", hTab6Dlg);
    Translate(7008, "CTerrainGenerator.MgWholeMap", hTab6Dlg);
    Translate(7044, "CTerrainGenerator.MgConnectivity", hTab6Dlg);
    Translate(7047, "CTerrainGenerator.MgSlopeDensity", hTab6Dlg);
    Translate(7050, "CTerrainGenerator.MgRoadDensity", hTab6Dlg);
    Translate(Controls::MgLabelHighway, "CTerrainGenerator.MgHighwayDensity", hTab6Dlg);
    Translate(Controls::MgLabelPlayers, "CTerrainGenerator.MgPlayers", hTab6Dlg);
    Translate(Controls::MgLabelStartingArea, "CTerrainGenerator.MgStartingArea", hTab6Dlg);
    Translate(7017, "CTerrainGenerator.MgWithTech", hTab6Dlg);
    Translate(Controls::MgLabelSurface, "CTerrainGenerator.MgSurfaceDensity", hTab6Dlg);
    Translate(Controls::MgLabelWetness, "CTerrainGenerator.MgWetness", hTab6Dlg);

    {
        auto AddItem = [](HWND hCombo, const char* key, const char* fallback)
        {
            FString text = Translations::TranslateOrDefault(key, fallback);
            SendMessage(hCombo, CB_ADDSTRING, 0, (LPARAM)static_cast<LPCSTR>(text));
        };

        HWND hLand = GetDlgItem(hTab6Dlg, Controls::MgLandType);
        AddItem(hLand, "CTerrainGenerator.MgLandArchipelago", "Archipelago");
        AddItem(hLand, "CTerrainGenerator.MgLandContinent", "Continent");
        AddItem(hLand, "CTerrainGenerator.MgLandTeamContinent", "Team islands");
        AddItem(hLand, "CTerrainGenerator.MgLandInland", "Inland");
        SendMessage(hLand, CB_SETCURSEL, 1, 0);

        const int sliders[] = { Controls::MgOreSlider, Controls::MgVegetationSlider,
                                Controls::MgWaterSlider, Controls::MgCliffSlider,
                                Controls::MgConnectivitySlider, Controls::MgSlopeSlider, Controls::MgRoadSlider,
                                Controls::MgHighwaySlider, Controls::MgSurfaceSlider, Controls::MgWetnessSlider };
        for (int id : sliders)
        {
            HWND hSlider = GetDlgItem(hTab6Dlg, id);
            SendMessage(hSlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SendMessage(hSlider, TBM_CLEARTICS, TRUE, 0);
        }
    }

    LoadMapGenSettings();

    Translate(1001, "CTerrainGenerator.Add", NULL);
    Translate(1002, "CTerrainGenerator.Name", NULL);
    Translate(1004, "CTerrainGenerator.Preset", NULL);
    Translate(1006, "CTerrainGenerator.Delete", NULL);
    Translate(1007, "CTerrainGenerator.SetRange", NULL);
    Translate(1008, "CTerrainGenerator.Apply", NULL);
    Translate(1009, "CTerrainGenerator.Clear", NULL);
    Translate(1010, "CTerrainGenerator.Override", NULL);
    Translate(1015, "CTerrainGenerator.IgnoreLandtypes", NULL);
    Translate(1012, "CTerrainGenerator.Scale", NULL);
    Translate(1014, "CTerrainGenerator.Copy", NULL);

    hAdd = GetDlgItem(hWnd, Controls::Add);
    hName = GetDlgItem(hWnd, Controls::Name);
    hPreset = GetDlgItem(hWnd, Controls::Preset);
    hDelete = GetDlgItem(hWnd, Controls::Delete);
    hCopy = GetDlgItem(hWnd, Controls::Copy);
    hOverride = GetDlgItem(hWnd, Controls::Override);
    hIgnoreLandtypes = GetDlgItem(hWnd, Controls::IgnoreLandtypes);
    hSetRange = GetDlgItem(hWnd, Controls::SetRange);
    hApply = GetDlgItem(hWnd, Controls::Apply);
    hClear = GetDlgItem(hWnd, Controls::Clear);
    hScale = GetDlgItem(hWnd, Controls::Scale);
    hTileSet[0] = GetDlgItem(hTab1Dlg, Controls::TileSet1);
    hTileSet[1] = GetDlgItem(hTab1Dlg, Controls::TileSet2);
    hTileSet[2] = GetDlgItem(hTab1Dlg, Controls::TileSet3);
    hTileSet[3] = GetDlgItem(hTab1Dlg, Controls::TileSet4);
    hTileSet[4] = GetDlgItem(hTab1Dlg, Controls::TileSet5);
    hTileIndexes[0] = GetDlgItem(hTab1Dlg, Controls::TileIndexes1);
    hTileIndexes[1] = GetDlgItem(hTab1Dlg, Controls::TileIndexes2);
    hTileIndexes[2] = GetDlgItem(hTab1Dlg, Controls::TileIndexes3);
    hTileIndexes[3] = GetDlgItem(hTab1Dlg, Controls::TileIndexes4);
    hTileIndexes[4] = GetDlgItem(hTab1Dlg, Controls::TileIndexes5);
    hTileChance[0] = GetDlgItem(hTab1Dlg, Controls::TileChance1);
    hTileChance[1] = GetDlgItem(hTab1Dlg, Controls::TileChance2);
    hTileChance[2] = GetDlgItem(hTab1Dlg, Controls::TileChance3);
    hTileChance[3] = GetDlgItem(hTab1Dlg, Controls::TileChance4);
    hTileChance[4] = GetDlgItem(hTab1Dlg, Controls::TileChance5);
    hOverlay[0] = GetDlgItem(hTab3Dlg, Controls::Overlay1);
    hOverlay[1] = GetDlgItem(hTab3Dlg, Controls::Overlay2);
    hOverlay[2] = GetDlgItem(hTab3Dlg, Controls::Overlay3);
    hOverlay[3] = GetDlgItem(hTab3Dlg, Controls::Overlay4);
    hOverlay[4] = GetDlgItem(hTab3Dlg, Controls::Overlay5);
    hOverlayData[0] = GetDlgItem(hTab3Dlg, Controls::OverlayData1);
    hOverlayData[1] = GetDlgItem(hTab3Dlg, Controls::OverlayData2);
    hOverlayData[2] = GetDlgItem(hTab3Dlg, Controls::OverlayData3);
    hOverlayData[3] = GetDlgItem(hTab3Dlg, Controls::OverlayData4);
    hOverlayData[4] = GetDlgItem(hTab3Dlg, Controls::OverlayData5);
    hOverlayChance[0] = GetDlgItem(hTab3Dlg, Controls::OverlayChance1);
    hOverlayChance[1] = GetDlgItem(hTab3Dlg, Controls::OverlayChance2);
    hOverlayChance[2] = GetDlgItem(hTab3Dlg, Controls::OverlayChance3);
    hOverlayChance[3] = GetDlgItem(hTab3Dlg, Controls::OverlayChance4);
    hOverlayChance[4] = GetDlgItem(hTab3Dlg, Controls::OverlayChance5);
    hTerrainGroup[0] = GetDlgItem(hTab2Dlg, Controls::TerrainGroup1);
    hTerrainGroup[1] = GetDlgItem(hTab2Dlg, Controls::TerrainGroup2);
    hTerrainGroup[2] = GetDlgItem(hTab2Dlg, Controls::TerrainGroup3);
    hTerrainGroup[3] = GetDlgItem(hTab2Dlg, Controls::TerrainGroup4);
    hTerrainGroup[4] = GetDlgItem(hTab2Dlg, Controls::TerrainGroup5);
    hTerrainChance[0] = GetDlgItem(hTab2Dlg, Controls::TerrainChance1);
    hTerrainChance[1] = GetDlgItem(hTab2Dlg, Controls::TerrainChance2);
    hTerrainChance[2] = GetDlgItem(hTab2Dlg, Controls::TerrainChance3);
    hTerrainChance[3] = GetDlgItem(hTab2Dlg, Controls::TerrainChance4);
    hTerrainChance[4] = GetDlgItem(hTab2Dlg, Controls::TerrainChance5);
    hSmudgeGroup[0] = GetDlgItem(hTab4Dlg, Controls::SmudgeGroup1);
    hSmudgeGroup[1] = GetDlgItem(hTab4Dlg, Controls::SmudgeGroup2);
    hSmudgeGroup[2] = GetDlgItem(hTab4Dlg, Controls::SmudgeGroup3);
    hSmudgeGroup[3] = GetDlgItem(hTab4Dlg, Controls::SmudgeGroup4);
    hSmudgeGroup[4] = GetDlgItem(hTab4Dlg, Controls::SmudgeGroup5);
    hSmudgeChance[0] = GetDlgItem(hTab4Dlg, Controls::SmudgeChance1);
    hSmudgeChance[1] = GetDlgItem(hTab4Dlg, Controls::SmudgeChance2);
    hSmudgeChance[2] = GetDlgItem(hTab4Dlg, Controls::SmudgeChance3);
    hSmudgeChance[3] = GetDlgItem(hTab4Dlg, Controls::SmudgeChance4);
    hSmudgeChance[4] = GetDlgItem(hTab4Dlg, Controls::SmudgeChance5);
    hRampPercent = GetDlgItem(hTab5Dlg, Controls::RampPercent);
    hRampMinHeight = GetDlgItem(hTab5Dlg, Controls::RampMinHeight);
    hRampMaxHeight = GetDlgItem(hTab5Dlg, Controls::RampMaxHeight);
    hRampPlaceAnchor = GetDlgItem(hTab5Dlg, Controls::RampPlaceAnchor);
    hRampAnchorHeight = GetDlgItem(hTab5Dlg, Controls::RampAnchorHeight);
    hRampDeleteAnchor = GetDlgItem(hTab5Dlg, Controls::RampDeleteAnchor);
    hRampClearAnchor = GetDlgItem(hTab5Dlg, Controls::RampClearAnchor);
    hRampPreserveAnchorHeights = GetDlgItem(hTab5Dlg, Controls::RampPreserveAnchorHeights);
    hAvoidNonmorphableTiles = GetDlgItem(hTab5Dlg, Controls::AvoidNonmorphableTiles);

    bOverride = true;
    bIgnoreLandtypes = false;
    ProgrammaticallySettingText = false;

    for (int i = 0; i < TERRAIN_GENERATOR_DISPLAY; ++i)
    {
        vcbTileSet[i].Attach(hTileSet[i], false);
    }
    vcbPreset.Attach(hPreset, false);
    vcbPreset.EnableSortMenu("ComboSort.TerrainGenerator.Preset", "SortByLabelName");

    ShowTabPage(hWnd, 0);
    Update(hWnd);
}

void CTerrainGenerator::Update(HWND& hWnd)
{
    CurrentPreset = nullptr;
    TerrainGeneratorPresets.clear();
    HWND hParent = m_parent->MyViewFrame.pTileSetBrowserFrame->DialogBar.GetSafeHwnd();
    HWND hTileComboBox = GetDlgItem(hParent, 1366);
    int nTileCount = SendMessage(hTileComboBox, CB_GETCOUNT, NULL, NULL);
    char buffer[512] = { 0 };

    std::vector<FString> tilesets(nTileCount);
    for (int idx = 0; idx < nTileCount; ++idx)
    {
        SendMessage(hTileComboBox, CB_GETLBTEXT, idx, (LPARAM)(LPCSTR)buffer);
        tilesets[idx] = buffer;
    }
    for (int i = 0; i < TERRAIN_GENERATOR_DISPLAY; ++i)
    {
		vcbTileSet[i].Clear();
		vcbTileSet[i].AddStrings(tilesets);
        vcbTileSet[i].AddString("<none>");
    }

    SendMessage(hOverride, BM_SETCHECK, bOverride, 0);
    SendMessage(hIgnoreLandtypes, BM_SETCHECK, bIgnoreLandtypes, 0);

    if (!ini) {
        ini = MakeGameUnique<CINI>();
    }
    FString path = CFinalSunAppExt::ExePathExt;
    path += "\\TerrainGenerator.ini";
    ini->ClearAndLoad(path);
    auto itr = ini->Dict.begin();
    for (size_t i = 0, sz = ini->Dict.size(); i < sz; ++i, ++itr)
    {
        std::shared_ptr<TerrainGeneratorPreset> preset(TerrainGeneratorPreset::create(itr->first, &itr->second));
        auto currentTheater = map.GetString("Map", "Theater");
        bool skip = true;
        for (const auto& t : preset->Theaters) {
            if (t == currentTheater)
                skip = false;
        }
        if (skip)
            continue;
        TerrainGeneratorPresets[preset->ID] = std::move(preset);
    }

    SortPresets();

    int count = SendMessage(hPreset, CB_GETCOUNT, NULL, NULL);
    if (CurrentPresetIndex < 0)
        CurrentPresetIndex = 0;
    if (CurrentPresetIndex > count - 1)
        CurrentPresetIndex = count - 1;
    SendMessage(hPreset, CB_SETCURSEL, CurrentPresetIndex, NULL);
    OnSelchangePreset();
}

void CTerrainGenerator::Close(HWND& hWnd)
{
    RangeFirstCell.X = -1;
    RangeFirstCell.Y = -1;
    RangeSecondCell.X = -1;
    RangeSecondCell.Y = -1;
    UseMultiSelection = false;
    if (CIsoView::CurrentCommand->Command == 0x1F)
        CIsoView::CurrentCommand->Command = 0x0;
       
    ini = nullptr;
    CurrentPreset = nullptr;
    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);

    EndDialog(hWnd, NULL);

    CTerrainGenerator::m_hwnd = NULL;
    CTerrainGenerator::m_parent = NULL;
}

BOOL CALLBACK CTerrainGenerator::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CTerrainGenerator::Initialize(hWnd);
        m_transparency.Init(hWnd, "TerrainGeneratorOpacity");
        return TRUE;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::Preset:
            if (CODE == CBN_SELCHANGE)
                OnSelchangePreset();
            break;
        case Controls::Name:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hName, buffer, 511);
                CurrentPreset->Name = buffer;

                vcbPreset.ReplaceString(CurrentPresetIndex, ExtraWindow::FormatTriggerDisplayName(CurrentPreset->ID, CurrentPreset->Name));
                vcbPreset.SetCurSel(CurrentPresetIndex);
                SaveAndReloadPreset();
            }
            break;
        case Controls::Scale:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hScale, buffer, 511);
                CurrentPreset->Scale = atoi(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::Override:
            if (CODE == BN_CLICKED)
                bOverride =  SendMessage(hOverride, BM_GETCHECK, 0, 0);
            break;
        case Controls::IgnoreLandtypes:
            if (CODE == BN_CLICKED)
                bIgnoreLandtypes =  SendMessage(hIgnoreLandtypes, BM_GETCHECK, 0, 0);
            break;
        case Controls::SetRange:
            if (CODE == BN_CLICKED)
                OnClickSetRange();
            break;
        case Controls::Apply:
            if (CODE == BN_CLICKED)
                OnClickApply();
            break;
        case Controls::Add:
            if (CODE == BN_CLICKED)
                OnClickAdd();
            break;
        case Controls::Delete:
            if (CODE == BN_CLICKED)
                OnClickDelete(hWnd);
            break;
        case Controls::Copy:
            if (CODE == BN_CLICKED)
                OnClickCopy();
            break;
        case Controls::Clear:
            if (CODE == BN_CLICKED)
                OnClickApply(true);
            break;
        default:
            break;
        }
        break;
    }
    case WM_NOTIFY:
    {
        LPNMHDR pnmh = (LPNMHDR)lParam;

        if (pnmh->idFrom == Controls::Tab && pnmh->code == TCN_SELCHANGE)
        {
            int nSel = TabCtrl_GetCurSel(pnmh->hwndFrom);
            ShowTabPage(hWnd, nSel);
        }
    }
    break;
    case WM_CLOSE:
    {
        CTerrainGenerator::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        Update(hWnd);
        return TRUE;
    }
    case WM_MEASUREITEM:
    {
        VirtualComboBoxEx::SetWindowHeight(hWnd, lParam);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab1(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        return TRUE;
    }
    case WM_COMMAND:
    {
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::TileSet1:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTileSet(0);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTileSet(0, true);
            break;
        case Controls::TileSet2:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTileSet(1);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTileSet(1, true);
            break;
        case Controls::TileSet3:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTileSet(2);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTileSet(2, true);
            break;
        case Controls::TileSet4:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTileSet(3);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTileSet(3, true);
            break;
        case Controls::TileSet5:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTileSet(4);
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTileSet(4, true);
            break;
        case Controls::TileChance1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileChance[0], buffer, 511);
                CurrentPreset->TileSets[0].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileChance2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileChance[1], buffer, 511);
                CurrentPreset->TileSets[1].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileChance3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileChance[2], buffer, 511);
                CurrentPreset->TileSets[2].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileChance4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileChance[3], buffer, 511);
                CurrentPreset->TileSets[3].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileChance5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileChance[4], buffer, 511);
                CurrentPreset->TileSets[4].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileIndexes1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileIndexes[0], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->TileSetAvailableIndexesText[0] = buffer;
                    CurrentPreset->TileSets[0].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->TileSetAvailableIndexesText[0] = "";
                    CurrentPreset->TileSets[0].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileIndexes2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileIndexes[1], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->TileSetAvailableIndexesText[1] = buffer;
                    CurrentPreset->TileSets[1].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->TileSetAvailableIndexesText[1] = "";
                    CurrentPreset->TileSets[1].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileIndexes3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileIndexes[2], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->TileSetAvailableIndexesText[2] = buffer;
                    CurrentPreset->TileSets[2].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->TileSetAvailableIndexesText[2] = "";
                    CurrentPreset->TileSets[2].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileIndexes4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileIndexes[3], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->TileSetAvailableIndexesText[3] = buffer;
                    CurrentPreset->TileSets[3].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->TileSetAvailableIndexesText[3] = "";
                    CurrentPreset->TileSets[3].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::TileIndexes5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTileIndexes[4], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->TileSetAvailableIndexesText[4] = buffer;
                    CurrentPreset->TileSets[4].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->TileSetAvailableIndexesText[4] = "";
                    CurrentPreset->TileSets[4].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        default:
            break;
        }
        break;
    }
    break;
    case WM_CLOSE:
    {
        return TRUE;
    }
    case 114514: // used for update
    {
        return TRUE;
    }
    case WM_MOUSEMOVE:
    {
        if (m_transparency.HandleMessage(m_hwnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }
    case WM_MEASUREITEM:
    {
        VirtualComboBoxEx::SetWindowHeight(hWnd, lParam);
        return TRUE;
    }
    }
    return FALSE;
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab2(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        return TRUE;
    }
    case WM_COMMAND:
    {
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::TerrainChance1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTerrainChance[0], buffer, 511);
                CurrentPreset->TerrainTypes[0].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TerrainChance2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTerrainChance[1], buffer, 511);
                CurrentPreset->TerrainTypes[1].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TerrainChance3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTerrainChance[2], buffer, 511);
                CurrentPreset->TerrainTypes[2].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TerrainChance4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTerrainChance[3], buffer, 511);
                CurrentPreset->TerrainTypes[3].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TerrainChance5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hTerrainChance[4], buffer, 511);
                CurrentPreset->TerrainTypes[4].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::TerrainGroup1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeTerrain(0);
            }
            break;
        case Controls::TerrainGroup2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeTerrain(1);
            }
            break;
        case Controls::TerrainGroup3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeTerrain(2);
            }
            break;
        case Controls::TerrainGroup4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeTerrain(3);
            }
            break;
        case Controls::TerrainGroup5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeTerrain(4);
            }
            break;
        default:
            break;
        }
        break;
    }
    break;
    case WM_CLOSE:
    {
        return TRUE;
    }
    case 114514: // used for update
    {
        return TRUE;
    }
    case WM_MOUSEMOVE:
    {
        if (m_transparency.HandleMessage(m_hwnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }

    }
    return FALSE;
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab3(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        return TRUE;
    }
    case WM_COMMAND:
    {
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::OverlayChance1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayChance[0], buffer, 511);
                CurrentPreset->Overlays[0].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayChance2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayChance[1], buffer, 511);
                CurrentPreset->Overlays[1].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayChance3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayChance[2], buffer, 511);
                CurrentPreset->Overlays[2].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayChance4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayChance[3], buffer, 511);
                CurrentPreset->Overlays[3].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayChance5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayChance[4], buffer, 511);
                CurrentPreset->Overlays[4].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::Overlay1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeOverlay(0);
            }
            break;
        case Controls::Overlay2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeOverlay(1);
            }
            break;
        case Controls::Overlay3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeOverlay(2);
            }
            break;
        case Controls::Overlay4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeOverlay(3);
            }
            break;
        case Controls::Overlay5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeOverlay(4);
            }
            break;
        case Controls::OverlayData1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayData[0], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->OverlayAvailableDataText[0] = buffer;
                    CurrentPreset->Overlays[0].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->OverlayAvailableDataText[0] = "";
                    CurrentPreset->Overlays[0].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayData2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayData[1], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->OverlayAvailableDataText[1] = buffer;
                    CurrentPreset->Overlays[1].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->OverlayAvailableDataText[1] = "";
                    CurrentPreset->Overlays[1].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayData3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayData[2], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->OverlayAvailableDataText[2] = buffer;
                    CurrentPreset->Overlays[2].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->OverlayAvailableDataText[2] = "";
                    CurrentPreset->Overlays[2].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayData4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayData[3], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->OverlayAvailableDataText[3] = buffer;
                    CurrentPreset->Overlays[3].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->OverlayAvailableDataText[3] = "";
                    CurrentPreset->Overlays[3].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        case Controls::OverlayData5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hOverlayData[4], buffer, 511);
                FString text = buffer;
                auto atoms = FString::SplitString(text);
                if (!atoms.empty()) {
                    CurrentPreset->OverlayAvailableDataText[4] = buffer;
                    CurrentPreset->Overlays[4].HasExtraIndex = true;
                }
                else {
                    CurrentPreset->OverlayAvailableDataText[4] = "";
                    CurrentPreset->Overlays[4].HasExtraIndex = false;
                }
                SaveAndReloadPreset();
            }
            break;
        default:
            break;
        }
        break;
    }
    break;
    case WM_CLOSE:
    {
        return TRUE;
    }
    case 114514: // used for update
    {
        return TRUE;
    }
    case WM_MOUSEMOVE:
    {
        if (m_transparency.HandleMessage(m_hwnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }

    }
    return FALSE;
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab4(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        return TRUE;
    }
    case WM_COMMAND:
    {
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::SmudgeChance1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hSmudgeChance[0], buffer, 511);
                CurrentPreset->Smudges[0].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::SmudgeChance2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hSmudgeChance[1], buffer, 511);
                CurrentPreset->Smudges[1].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::SmudgeChance3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hSmudgeChance[2], buffer, 511);
                CurrentPreset->Smudges[2].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::SmudgeChance4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hSmudgeChance[3], buffer, 511);
                CurrentPreset->Smudges[3].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::SmudgeChance5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hSmudgeChance[4], buffer, 511);
                CurrentPreset->Smudges[4].Chance = atof(buffer);
                SaveAndReloadPreset();
            }
            break;
        case Controls::SmudgeGroup1:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeSmudge(0);
            }
            break;
        case Controls::SmudgeGroup2:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeSmudge(1);
            }
            break;
        case Controls::SmudgeGroup3:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeSmudge(2);
            }
            break;
        case Controls::SmudgeGroup4:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeSmudge(3);
            }
            break;
        case Controls::SmudgeGroup5:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                OnEditchangeSmudge(4);
            }
            break;
        default:
            break;
        }
        break;
    }
    break;
    case WM_CLOSE:
    {
        return TRUE;
    }
    case 114514: // used for update
    {
        return TRUE;
    }
    case WM_MOUSEMOVE:
    {
        if (m_transparency.HandleMessage(m_hwnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }

    }
    return FALSE;
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab5(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        return TRUE;
    }
    case WM_COMMAND:
    {
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::RampPercent:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hRampPercent, buffer, 511);
                int delta = STDHelpers::ParseToInt(buffer, -1);
                CurrentPreset->RampPercent = std::clamp(delta, 0, 100);
                SaveAndReloadPreset();
            }
            break;
        case Controls::RampMaxHeight:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hRampMaxHeight, buffer, 511);
                int delta = STDHelpers::ParseToInt(buffer, -1);
                CurrentPreset->RampMaxHeight = std::clamp(delta, 1, 14);
                SaveAndReloadPreset();
            }
            break;
        case Controls::RampMinHeight:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hRampMinHeight, buffer, 511);
                int delta = STDHelpers::ParseToInt(buffer, -1);
                CurrentPreset->RampMinHeight = std::clamp(delta, 0, 13);
                SaveAndReloadPreset();
            }
            break;
        case Controls::RampAnchorHeight:
            if (CODE == EN_CHANGE && CurrentPreset && !ProgrammaticallySettingText)
            {
                char buffer[512]{ 0 };
                GetWindowText(hRampAnchorHeight, buffer, 511);
                int delta = STDHelpers::ParseToInt(buffer, -1);
                CMapDataExt::RampGeneratorAnchorHeight = std::clamp(delta, 0, 14);
                //SaveAndReloadPreset();
            }
            break;
        case Controls::RampPlaceAnchor:
            if (CODE == BN_CLICKED && CurrentPreset && CMapDataExt::RampGeneratorAnchorHeight > -1)
            {
                CIsoView::CurrentCommand->Command = 0x27; // Place Anchor
				CIsoView::CurrentCommand->Type = 0;
			}
            break;
        case Controls::RampDeleteAnchor:
            if (CODE == BN_CLICKED)
            {
                CIsoView::CurrentCommand->Command = 0x27; // Place Anchor
				CIsoView::CurrentCommand->Type = 1;
			}
            break;
        case Controls::RampClearAnchor:
            if (CODE == BN_CLICKED)
            {
                CMapDataExt::RampGeneratorAnchors.clear();
                ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
			}
            break;
        case Controls::RampPreserveAnchorHeights:
            if (CODE == BN_CLICKED && CurrentPreset)
            {
                CurrentPreset->bPreserveAnchorHeights = 
                    SendMessage(hRampPreserveAnchorHeights, BM_GETCHECK, 0, 0);
			}
            break;
        case Controls::AvoidNonmorphableTiles:
            if (CODE == BN_CLICKED && CurrentPreset)
            {
                CurrentPreset->bAvoidNonmorphableTiles = 
                    SendMessage(hAvoidNonmorphableTiles, BM_GETCHECK, 0, 0);
            }
            break;
        default:
            break;
        }
        break;
    }
    break;
    case WM_CLOSE:
    {
        return TRUE;
    }
    case 114514: // used for update
    {
        return TRUE;
    }
    case WM_MOUSEMOVE:
    {
        if (m_transparency.HandleMessage(m_hwnd, Msg, wParam, lParam, "TerrainGeneratorOpacity"))
            return TRUE;
        break;
    }

    }
    return FALSE;
}

void CTerrainGenerator::OnSelchangePreset(bool edited, bool reload)
{
    ProgrammaticallySettingText = true;
    CurrentPresetIndex = SendMessage(hPreset, CB_GETCURSEL, NULL, NULL);
    if (CurrentPresetIndex < 0 || CurrentPresetIndex >= SendMessage(hPreset, CB_GETCOUNT, NULL, NULL))
    {
        CurrentPresetIndex = -1;
        CurrentPreset = nullptr;

        for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
            SendMessage(hTileSet[idx], CB_SETCURSEL, CB_ERR, NULL);
            SendMessage(hOverlay[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hTileIndexes[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hTileChance[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hOverlayData[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hOverlayChance[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hTerrainGroup[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hTerrainChance[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hSmudgeChance[idx], WM_SETTEXT, 0, (LPARAM)"");
            SendMessage(hSmudgeGroup[idx], WM_SETTEXT, 0, (LPARAM)"");
            EnableWindow(hTileSet[idx], FALSE);
            EnableWindow(hTileIndexes[idx], FALSE);
            EnableWindow(hTileChance[idx], FALSE);
            EnableWindow(hOverlay[idx], FALSE);
            EnableWindow(hOverlayData[idx], FALSE);
            EnableWindow(hOverlayChance[idx], FALSE);
            EnableWindow(hTerrainGroup[idx], FALSE);
            EnableWindow(hTerrainChance[idx], FALSE);
            EnableWindow(hSmudgeGroup[idx], FALSE);
            EnableWindow(hSmudgeChance[idx], FALSE);
        }
        SendMessage(hRampPercent, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampMaxHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampMinHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampAnchorHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampPreserveAnchorHeights, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hAvoidNonmorphableTiles, BM_SETCHECK, BST_CHECKED, 0);

        SendMessage(hName, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hScale, WM_SETTEXT, 0, (LPARAM)"");
        ProgrammaticallySettingText = false;
        return;
    }

    FString id = vcbPreset.GetItemText(CurrentPresetIndex);
    FString::TrimIndex(id);
    CurrentPreset = GetPreset(id);
    if (!CurrentPreset) {
        ProgrammaticallySettingText = false;
        return;
    }

    SendMessage(hScale, WM_SETTEXT, 0, (LPARAM)STDHelpers::IntToString(CurrentPreset->Scale).GetString());
    SendMessage(hName, WM_SETTEXT, 0, (LPARAM)CurrentPreset->Name);

    for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        SendMessage(hTileSet[idx], CB_SETCURSEL, CB_ERR, NULL);
        SendMessage(hOverlay[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTileIndexes[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTileChance[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hOverlayData[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hOverlayChance[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTerrainGroup[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hTerrainChance[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hSmudgeChance[idx], WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hSmudgeGroup[idx], WM_SETTEXT, 0, (LPARAM)"");
    }

    for (auto idx = 0; idx < CurrentPreset->TileSets.size() && idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        auto& group = CurrentPreset->TileSets[idx];
        int ccbIdx = ExtraWindow::FindCBStringExactStart(hTileSet[idx], group.Items.front());
        if (ccbIdx != CB_ERR)
        {
            SendMessage(hTileSet[idx], CB_SETCURSEL, ccbIdx, NULL);
        }
        else
        {
            SendMessage(hTileSet[idx], CB_SETCURSEL, -1, NULL);
            SendMessage(hTileSet[idx], WM_SETTEXT, 0, (LPARAM)group.Items.front());
        }
        if (group.HasExtraIndex) {
            SendMessage(hTileIndexes[idx], WM_SETTEXT, 0, (LPARAM)CurrentPreset->TileSetAvailableIndexesText[idx]);
        }
        SendMessage(hTileChance[idx], WM_SETTEXT, 0, (LPARAM)DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
    }
    for (auto idx = 0; idx < CurrentPreset->Overlays.size() && idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        auto& group = CurrentPreset->Overlays[idx];

        FString text = "";
        for (auto& ovr : group.Overlays) {
                text += STDHelpers::IntToString(ovr.Overlay) + ",";
        }
        SendMessage(hOverlay[idx], WM_SETTEXT, 0, (LPARAM)text.Mid(0, text.GetLength() - 1));
        if (group.HasExtraIndex) {
            SendMessage(hOverlayData[idx], WM_SETTEXT, 0, (LPARAM)CurrentPreset->OverlayAvailableDataText[idx]);
        }
        SendMessage(hOverlayChance[idx], WM_SETTEXT, 0, (LPARAM)DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
    }
    for (auto idx = 0; idx < CurrentPreset->TerrainTypes.size() && idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        auto& group = CurrentPreset->TerrainTypes[idx];

        FString text = "";
        for (auto& obj : group.Items) {
                text += obj + ",";
        }
        SendMessage(hTerrainGroup[idx], WM_SETTEXT, 0, (LPARAM)text.Mid(0, text.GetLength() - 1));
        SendMessage(hTerrainChance[idx], WM_SETTEXT, 0, (LPARAM)DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
    }
    for (auto idx = 0; idx < CurrentPreset->Smudges.size() && idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        auto& group = CurrentPreset->Smudges[idx];

        FString text = "";
        for (auto& obj : group.Items) {
                text += obj + ",";
        }
        SendMessage(hSmudgeGroup[idx], WM_SETTEXT, 0, (LPARAM)text.Mid(0, text.GetLength() - 1));
        SendMessage(hSmudgeChance[idx], WM_SETTEXT, 0, (LPARAM)DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
    }
   
    if (CurrentPreset->RampPercent >= 0
        && CurrentPreset->RampMinHeight >= 0
        && CurrentPreset->RampMaxHeight >= 0)
    {
		SendMessage(hRampPercent, WM_SETTEXT, 0, (LPARAM)std::to_string(CurrentPreset->RampPercent).c_str());
        SendMessage(hRampMaxHeight, WM_SETTEXT, 0, (LPARAM)std::to_string(CurrentPreset->RampMaxHeight).c_str());
        SendMessage(hRampMinHeight, WM_SETTEXT, 0, (LPARAM)std::to_string(CurrentPreset->RampMinHeight).c_str());
        SendMessage(hRampAnchorHeight, WM_SETTEXT, 0, (LPARAM)std::to_string(CMapDataExt::RampGeneratorAnchorHeight).c_str());
        SendMessage(hRampPreserveAnchorHeights, BM_SETCHECK, CurrentPreset->bPreserveAnchorHeights, 0);
        SendMessage(hAvoidNonmorphableTiles, BM_SETCHECK, CurrentPreset->bAvoidNonmorphableTiles, 0);
    }
    else
    {
        SendMessage(hRampPercent, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampMaxHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampMinHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampAnchorHeight, WM_SETTEXT, 0, (LPARAM)"");
        SendMessage(hRampPreserveAnchorHeights, BM_SETCHECK, BST_UNCHECKED, 0);
        SendMessage(hAvoidNonmorphableTiles, BM_SETCHECK, BST_CHECKED, 0);
    }

    EnableWindows();
    ProgrammaticallySettingText = false;
}

void CTerrainGenerator::OnSelchangeTileSet(int index, bool edited)
{
    if (index < 0 || TERRAIN_GENERATOR_DISPLAY <= index || !CurrentPreset) return;

    FString text = vcbTileSet[index].GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    if (text == "")
        text = "<none>";

    text.Replace(",", "");

    if (text == "<none>") {
        if (!CurrentPreset->TileSets.empty() && index < CurrentPreset->TileSets.size()) {
            CurrentPreset->TileSets.erase(CurrentPreset->TileSets.begin() + index);
            CurrentPreset->TileSetAvailableIndexesText.erase(CurrentPreset->TileSetAvailableIndexesText.begin() + index);
        }
        SaveAndReloadPreset();
        OnSelchangePreset();
    }
    else
    {
        if (index == CurrentPreset->TileSets.size()) {
            TerrainGeneratorGroup group;
            group.Items.push_back(STDHelpers::IntToString(atoi(text), "%04d"));
            CurrentPreset->TileSets.push_back(group);
            CurrentPreset->TileSetAvailableIndexesText.push_back("");
            SendMessage(hTileChance[index], WM_SETTEXT, NULL, (LPARAM)"0.0");
        }
        else {
            CurrentPreset->TileSets[index].Items[0] = STDHelpers::IntToString(atoi(text), "%04d");
        }
        SaveAndReloadPreset();
    }
}

void CTerrainGenerator::OnEditchangeTerrain(int index)
{
    if (index < 0 || TERRAIN_GENERATOR_DISPLAY <= index || !CurrentPreset) return;
    auto& hwnd = hTerrainGroup[index];
    char buffer[512]{ 0 };
    GetWindowText(hwnd, buffer, 511);
    FString text = buffer;
    text.Trim();
    auto atoms = FString::SplitString(text);
    if (atoms.empty()) {
        if (!CurrentPreset->TerrainTypes.empty() && index < CurrentPreset->TerrainTypes.size()){
            CurrentPreset->TerrainTypes.erase(CurrentPreset->TerrainTypes.begin() + index);
        }
        SaveAndReloadPreset();
        OnSelchangePreset();
    }
    else {
        if (index == CurrentPreset->TerrainTypes.size()) {
            TerrainGeneratorGroup group;
            for (auto& t : atoms) {
                t.Trim();
                group.Items.push_back(t);
            }
            CurrentPreset->TerrainTypes.push_back(group);
            SendMessage(hTerrainChance[index], WM_SETTEXT, NULL, (LPARAM)"0.0");
        }
        else {
            CurrentPreset->TerrainTypes[index].Items.clear();
            for (auto& t : atoms) {
                t.Trim();
                CurrentPreset->TerrainTypes[index].Items.push_back(t);
            } 
        }
        SaveAndReloadPreset();
    }
}

void CTerrainGenerator::OnEditchangeOverlay(int index)
{
    if (index < 0 || TERRAIN_GENERATOR_DISPLAY <= index || !CurrentPreset) return;
    auto& hwnd = hOverlay[index];
    char buffer[512]{ 0 };
    GetWindowText(hwnd, buffer, 511);
    FString text = buffer;
    text.Trim();
    auto atoms = FString::SplitString(text);
    if (atoms.empty()) {
        if (!CurrentPreset->Overlays.empty() && index < CurrentPreset->Overlays.size()) {
            CurrentPreset->Overlays.erase(CurrentPreset->Overlays.begin() + index);
            CurrentPreset->OverlayAvailableDataText.erase(CurrentPreset->OverlayAvailableDataText.begin() + index);
        }
        SaveAndReloadPreset();
        OnSelchangePreset();
    }
    else {
        if (index == CurrentPreset->Overlays.size()) {
            TerrainGeneratorGroup group;
            for (auto& t : atoms) {
                t.Trim();
                TerrainGeneratorOverlay ovr;
                ovr.Overlay = atoi(t);
                group.Overlays.push_back(ovr);
            }
            CurrentPreset->Overlays.push_back(group);
            CurrentPreset->OverlayAvailableDataText.push_back("");
            SendMessage(hOverlayChance[index], WM_SETTEXT, NULL, (LPARAM)"0.0");
        }
        else {
            CurrentPreset->Overlays[index].Overlays.clear();
            for (auto& t : atoms) {
                t.Trim();
                TerrainGeneratorOverlay ovr;
                ovr.Overlay = atoi(t);
                CurrentPreset->Overlays[index].Overlays.push_back(ovr);
            } 
        }
        SaveAndReloadPreset();
    }
}

void CTerrainGenerator::OnEditchangeSmudge(int index)
{
    if (index < 0 || TERRAIN_GENERATOR_DISPLAY <= index || !CurrentPreset) return;
    auto& hwnd = hSmudgeGroup[index];
    char buffer[512]{ 0 };
    GetWindowText(hwnd, buffer, 511);
    FString text = buffer;
    text.Trim();
    auto atoms = FString::SplitString(text);
    if (atoms.empty()) {
        if (!CurrentPreset->Smudges.empty() && index < CurrentPreset->Smudges.size()) {
            CurrentPreset->Smudges.erase(CurrentPreset->Smudges.begin() + index);
        }
        SaveAndReloadPreset();
        OnSelchangePreset();
    }
    else {
        if (index == CurrentPreset->Smudges.size()) {
            TerrainGeneratorGroup group;
            for (auto& t : atoms) {
                t.Trim();
                group.Items.push_back(t);
            }
            CurrentPreset->Smudges.push_back(group);
            SendMessage(hSmudgeChance[index], WM_SETTEXT, NULL, (LPARAM)"0.0");
        }
        else {
            CurrentPreset->Smudges[index].Items.clear();
            for (auto& t : atoms) {
                t.Trim();
                CurrentPreset->Smudges[index].Items.push_back(t);
            } 
        }
        SaveAndReloadPreset();
    }
}

void CTerrainGenerator::OnClickSetRange()
{
    RangeFirstCell.X = -1;
    RangeFirstCell.Y = -1;
    RangeSecondCell.X = -1;
    RangeSecondCell.Y = -1;
    auto pIsoView = CFinalSunDlg::Instance->MyViewFrame.pIsoView;
    if (MultiSelection::SelectedCoords.size() > 0) {
        //UseMultiSelection = true;
        //::RedrawWindow(pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
    }
    else {
        UseMultiSelection = false;
        CIsoView::CurrentCommand->Command = 0x1F;
        CIsoView::CurrentCommand->Type = 0;
        CIsoView::CurrentCommand->Param = 0;
        pIsoView->CurrentCellObjectIndex = -1;
        pIsoView->CurrentCellObjectType = -1;
    }
}

void CTerrainGenerator::OnSetRangeDone()
{
    CIsoView::CurrentCommand->Command = 0x0;
    CIsoView::CurrentCommand->Type = 0;
    CIsoView::CurrentCommand->Param = 0;
    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
}

void CTerrainGenerator::OnClickAdd()
{
    for (int i = 0; i < 9999; i++) {
        FString ID;
        ID.Format("%03d", i);
        if (!ini->SectionExists(ID)) {
            ini->WriteString(ID, "Name", "New Preset");
            ini->WriteString(ID, "Scale", "25");
            ini->WriteString(ID, "Theaters", map.GetString("Map", "Theater"));

            std::shared_ptr<TerrainGeneratorPreset> preset(TerrainGeneratorPreset::create(ID, ini->GetSection(ID)));

            SendMessage(hPreset, CB_SETCURSEL, 
                SendMessage(hPreset, CB_ADDSTRING, 0, 
                    (LPARAM)(LPCSTR)ExtraWindow::FormatTriggerDisplayName(ID, preset->Name))
                , NULL);
            TerrainGeneratorPresets[ID] = std::move(preset);
            CurrentPreset = GetPreset(ID);
            SaveAndReloadPreset();
            SortPresets(ID);
            OnSelchangePreset();
            break;
        }
    }

}

void CTerrainGenerator::OnClickCopy()
{
    if (!CurrentPreset) return;
    for (int i = 0; i < 9999; i++) {
        FString ID;
        ID.Format("%03d", i);
        if (!ini->SectionExists(ID)) {
            std::shared_ptr<TerrainGeneratorPreset> preset(TerrainGeneratorPreset::create(CurrentPreset->ID, ini->GetSection(CurrentPreset->ID)));
            preset->ID = ID;
            preset->Name = ExtraWindow::GetCloneName(preset->Name);
            
            SendMessage(hPreset, CB_SETCURSEL, 
                SendMessage(hPreset, CB_ADDSTRING, 0, 
                    (LPARAM)(LPCSTR)ExtraWindow::FormatTriggerDisplayName(preset->ID, preset->Name))
                , NULL);
            TerrainGeneratorPresets[ID] = std::move(preset);
            CurrentPreset = GetPreset(ID);
            SaveAndReloadPreset();
            SortPresets(ID);
            OnSelchangePreset();
            break;
        }
    }

}

void CTerrainGenerator::OnClickDelete(HWND& hWnd)
{
    if (!CurrentPreset) return;
    int result = MessageBox(hWnd,
        Translations::TranslateOrDefault("CTerrainGeneratorDelWarn", "Are you sure that you want to delete the selected preset?"),
        Translations::TranslateOrDefault("CTerrainGeneratorDelTitle", "Delete preset"), MB_YESNO);

    if (result == IDNO)
        return;

    FString id = CurrentPreset->ID;
    ini->DeleteSection(id);
    CurrentPreset = nullptr;
    RemovePreset(id);
    SendMessage(hPreset, CB_DELETESTRING, CurrentPresetIndex, NULL);
    if (CurrentPresetIndex >= SendMessage(hPreset, CB_GETCOUNT, NULL, NULL))
        CurrentPresetIndex--;
    if (CurrentPresetIndex < 0)
        CurrentPresetIndex = 0;
    SendMessage(hPreset, CB_SETCURSEL, CurrentPresetIndex, NULL);
    FString path = CFinalSunAppExt::ExePathExt();
    path += "\\TerrainGenerator.ini";
    ini->WriteToFile(path);
    OnSelchangePreset();
}

static int lastCoords = 0;
static std::vector<int> lastHeights;
void CTerrainGenerator::OnClickApply(bool onlyClear)
{
    // The map generator page ignores the Clear button - it has no object
    // categories to clear, and regenerating over a cleared range is the same
    // thing as regenerating.
    if (CurrentTabPage == 5)
    {
        if (!onlyClear)
            OnClickGenerateMap();
        return;
    }

    if (!CurrentPreset) return;
    if (!MultiSelection::SelectedCoords.empty()) UseMultiSelection = true;

    if ((RangeFirstCell.X < 0 || RangeSecondCell.X < 0) && !UseMultiSelection) return;
    int x1, x2, y1, y2;
    if (RangeFirstCell.X < RangeSecondCell.X) {
        x1 = RangeFirstCell.X;
        x2 = RangeSecondCell.X;
    }
    else {
        x2 = RangeFirstCell.X;
        x1 = RangeSecondCell.X;
    }
    if (RangeFirstCell.Y < RangeSecondCell.Y) {
        y1 = RangeFirstCell.Y;
        y2 = RangeSecondCell.Y;
    }
    else {
        y2 = RangeFirstCell.Y;
        y1 = RangeSecondCell.Y;
    }

    ApplyPreset(CurrentPreset, x1, y1, x2, y2,
        bOverride, bIgnoreLandtypes, UseMultiSelection, MultiSelection::SelectedCoords,
        onlyClear, CurrentTabPage);

    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
}

void CTerrainGenerator::ApplyPreset(const std::shared_ptr<TerrainGeneratorPreset>& preset,
    int x1, int y1, int x2, int y2,
    bool override, bool ignoreLandtypes,
    bool multiSelection, const std::set<MapCoord>& selectedCoords,
    bool onlyClear, int onlyClearTab)
{
    if (!preset) return;

    if (multiSelection) {
        x1 = INT_MAX;
        y1 = INT_MAX;
        x2 = 0;
        y2 = 0;
        for (const auto& coord : selectedCoords) {
            if (coord.X <= x1)
                x1 = coord.X;
            if (coord.X >= x2)
                x2 = coord.X;
            if (coord.Y <= y1)
                y1 = coord.Y;
            if (coord.Y >= y2)
                y2 = coord.Y;
        }
    }
    std::vector<std::pair<std::vector<FString>, float>> smudges;
    for (const auto& group : preset->Smudges) {
        smudges.push_back(std::make_pair(group.Items, group.Chance));
    }
    std::vector<std::pair<std::vector<FString>, float>> terrains;
    for (const auto& group : preset->TerrainTypes) {
        terrains.push_back(std::make_pair(group.Items, group.Chance));
    }

    auto clearTab = [onlyClear, onlyClearTab](int tab) {
        return onlyClearTab < 0 || onlyClearTab == tab;
    };

    int recordType = 0;
    if (!terrains.empty() && !onlyClear || (onlyClear && clearTab(1)))
        recordType |= ObjectRecord::RecordType::Terrain;
    if (!smudges.empty() && !onlyClear || (onlyClear && clearTab(3)))
        recordType |= ObjectRecord::RecordType::Smudge;

    if (preset->RampPercent >= 0
        && preset->RampMinHeight >= 0
        && preset->RampMaxHeight >= 0
        && !onlyClear)
    {
        CMapDataExt::MakeMixedRecord(x1 - 16, y1 - 16, x2 + 16, y2 + 16, recordType);

        std::set<MapCoord> coords;
        if (multiSelection)
        {
            for (const auto& coord : selectedCoords)
            {
                if (!CMapData::Instance->IsCoordInMap(coord.X, coord.Y)) continue;
                auto cell = CMapData::Instance->GetCellAt(coord.X, coord.Y);
                if (preset->bAvoidNonmorphableTiles)
                {
                    int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
                    if (CMapDataExt::TileData[groundClick].Morphable == 0) continue;
                }
                if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
                    continue;
                coords.insert(coord);
            }
        }
        else
        {
            for (int i = x1; i <= x2; ++i) {
                for (int j = y1; j <= y2; ++j) {
                    if (!CMapData::Instance->IsCoordInMap(i, j)) continue;
                    auto cell = CMapData::Instance->GetCellAt(i, j);
                    if (preset->bAvoidNonmorphableTiles)
                    {
                        int groundClick = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
                        if (CMapDataExt::TileData[groundClick].Morphable == 0) continue;
                    }
                    if (ExtConfigs::PlaceTileSkipHide && CMapDataExt::IsHiddenCell(cell))
                        continue;
                    coords.insert({ i, j });
                }
            }
        }

        int rampMinHeight = std::clamp(preset->RampMinHeight, 0, 13);
        int rampMaxHeight = std::clamp(preset->RampMaxHeight, 1, 14);

        if (rampMinHeight >= rampMaxHeight)
        {
            if (rampMinHeight < 14)
            {
                rampMaxHeight = rampMinHeight + 1;
            }
            else
            {
                rampMinHeight = 13;
                rampMaxHeight = 14;
            }
        }

        auto coordGroups = SplitIntoConnectedCoords(coords);
        for (auto& group : coordGroups)
        {
            auto points = VertexHeight::GetVerticesFromCells(group);
            std::set<VertexHeight> presets;
            auto boundaryPoints = HeightGenerator::GetBoundaryVertices(group);
            for (const auto& p : boundaryPoints)
            {
                presets.insert(p);
            }
            for (const auto& p : CMapDataExt::RampGeneratorAnchors)
            {
                if (points.contains(p))
                {
                    auto& s = presets;
                    auto it = s.find({ p.X, p.Y });
                    if (it != s.end()) {
                        auto node = s.extract(it);
                        node.value() = p; 
                        s.insert(std::move(node));
                    } else {
                        s.insert(p);
                    }
                }
            }      
            HeightGenerator generator;
            auto heights = generator.generateHeights(
                points, 
                preset->RampPercent / 100.0, 
                rampMinHeight, 
                rampMaxHeight, 
                presets, 
                preset->bPreserveAnchorHeights);
            VertexHeight::ApplyRamps(heights, &group);
        }
       
        for (const auto& c : coords)
        {
            CMapData::Instance->UpdateMapPreviewAt(c.X, c.Y);
        }
    }
    else
    {
        CMapDataExt::MakeMixedRecord(x1 - 4, y1 - 4, x2 + 5, y2 + 5, recordType);
    }

    std::vector<std::pair<std::vector<int>, float>> tiles;
    std::vector<MapCoord> processedTiles;
    for (const auto& group : preset->TileSets) {
        tiles.push_back(std::make_pair(group.AvailableTiles, group.Chance));  
    }
    if (!tiles.empty() && !onlyClear || (onlyClear && clearTab(0))) {
        CMapDataExt::CreateRandomGround(x1, y1, x2, y2, preset->Scale, tiles, override, multiSelection, onlyClear, ignoreLandtypes);
    }

    std::vector<std::pair<std::vector<TerrainGeneratorOverlay>, float>> overlays;
    for (const auto& group : preset->Overlays) {
        overlays.push_back(std::make_pair(group.Overlays, group.Chance));
    }
    if (!overlays.empty() && !onlyClear || (onlyClear && clearTab(2))) {
        CMapDataExt::CreateRandomOverlay(x1, y1, x2, y2, overlays, override, multiSelection, processedTiles, onlyClear, ignoreLandtypes);
    }

    if (!terrains.empty() && !onlyClear || (onlyClear && clearTab(1))) {
        CMapDataExt::CreateRandomTerrain(x1, y1, x2, y2, terrains, override, multiSelection, processedTiles, onlyClear, ignoreLandtypes);
    }

    if (!smudges.empty() && !onlyClear || (onlyClear && clearTab(3))) {
        CMapDataExt::CreateRandomSmudge(x1, y1, x2, y2, smudges, override, multiSelection, onlyClear, ignoreLandtypes);
    }
}

void CTerrainGenerator::WritePresetToINI(const std::shared_ptr<TerrainGeneratorPreset>& preset, CINI* ini)
{
    if (!preset || !ini) return;
    FString id = preset->ID;

    auto transed = FinalAlertConfig::Language + "-" + "Name";
    ini->WriteString(id, "Name", preset->Name);
    ini->WriteString(id, transed, preset->Name);
    ini->WriteString(id, "Scale", STDHelpers::IntToString(preset->Scale));
    FString theaters = "";
    for (const auto& t : preset->Theaters) {
        theaters += t + ",";
    }
    ini->WriteString(id, "Theaters", theaters.Mid(0, theaters.GetLength() - 1));
    for (auto idx = 0; idx < TERRAIN_GENERATOR_MAX; idx++) {
        FString key;
        key.Format("TileSet%d", idx);
        if (idx < preset->TileSets.size()) {
            auto& group = preset->TileSets[idx];
            FString value;
            value.Format("%s,%s", DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION), STDHelpers::IntToString(atoi(group.Items[0])));
            ini->WriteString(id, key, value);
            key += "AvailableIndexes";
            if (group.HasExtraIndex) { 
                ini->WriteString(id, key, preset->TileSetAvailableIndexesText[idx]);
            }
            else {
                ini->DeleteKey(id, key);
            }
        }
        else {
            ini->DeleteKey(id, key);
            key += "AvailableIndexes";
            ini->DeleteKey(id, key);
        }

    } 
    for (auto idx = 0; idx < TERRAIN_GENERATOR_MAX; idx++) {
        FString key;
        key.Format("TerrainType%d", idx);
        if (idx < preset->TerrainTypes.size()) {
            auto& group = preset->TerrainTypes[idx];
            FString value;
            value.Format("%s", DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
            for (int i = 0; i < group.Items.size(); i++) {
                value += ",";
                value += group.Items[i];
            }
            ini->WriteString(id, key, value);
        }
        else {
            ini->DeleteKey(id, key);
        }
    }
    for (auto idx = 0; idx < TERRAIN_GENERATOR_MAX; idx++) {
        FString key;
        key.Format("Smudge%d", idx);
        if (idx < preset->Smudges.size()) {
            auto& group = preset->Smudges[idx];
            FString value;
            value.Format("%s", DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
            for (int i = 0; i < group.Items.size(); i++) {
                value += ",";
                value += group.Items[i];
            }
            ini->WriteString(id, key, value);
        }
        else {
            ini->DeleteKey(id, key);
        }
    }
    for (auto idx = 0; idx < TERRAIN_GENERATOR_MAX; idx++) {
        FString key;
        key.Format("Overlay%d", idx);
        if (idx < preset->Overlays.size()) {
            auto& group = preset->Overlays[idx];
            FString value;
            value.Format("%s", DoubleToString(group.Chance, TERRAIN_GENERATOR_PRECISION));
            for (int i = 0; i < group.Overlays.size(); i++) {
                value += ",";
                value += STDHelpers::IntToString(group.Overlays[i].Overlay);
            }
            ini->WriteString(id, key, value);
            key += "AvailableData";
            if (group.HasExtraIndex) {
                ini->WriteString(id, key, preset->OverlayAvailableDataText[idx]);
            }
            else {
                ini->DeleteKey(id, key);
            }
        }
        else {
            ini->DeleteKey(id, key);
            key += "AvailableData";
            ini->DeleteKey(id, key);
        }
    }

    FString value;
    if (preset->RampPercent > -1)
    {
        value.Format("%d", preset->RampPercent);
        ini->WriteString(id, "RampPercent", value);
    }
    else
    {
        ini->DeleteKey(id, "RampPercent");
    }
    if (preset->RampMinHeight > -1)
    {
        value.Format("%d", preset->RampMinHeight);
        ini->WriteString(id, "RampMinHeight", value);

        if (preset->bPreserveAnchorHeights)
        {
            ini->WriteString(id, "RampPreserveAnchorHeights", "true");
        }
        else
        {
            ini->WriteString(id, "RampPreserveAnchorHeights", "false");
        }
        if (preset->bAvoidNonmorphableTiles)
        {
            ini->WriteString(id, "AvoidNonmorphableTiles", "true");
        }
        else
        {
            ini->WriteString(id, "AvoidNonmorphableTiles", "false");
        }
    }
    else
    {
        ini->DeleteKey(id, "RampMinHeight");
    }
    if (preset->RampMaxHeight > -1)
    {
        value.Format("%d", preset->RampMaxHeight);
        ini->WriteString(id, "RampMaxHeight", value);
    }
    else
    {
        ini->DeleteKey(id, "RampMaxHeight");
    }
}

void CTerrainGenerator::SaveAndReloadPreset()
{
    if (!CurrentPreset) return;
    FString id = CurrentPreset->ID;
    FString path = CFinalSunAppExt::ExePathExt();
    path += "\\TerrainGenerator.ini";

    WritePresetToINI(CurrentPreset, ini.get());

    ini->WriteToFile(path);
    CurrentPreset = nullptr;
    RemovePreset(id);
    std::shared_ptr<TerrainGeneratorPreset> preset(TerrainGeneratorPreset::create(id, ini->GetSection(id)));
    TerrainGeneratorPresets[id] = std::move(preset);
    CurrentPreset = GetPreset(id);
    EnableWindows();
}

FString CTerrainGenerator::DoubleToString(double value, int precision)
{
    FString ret;
    std::ostringstream oss;
    oss.precision(precision);
    oss << std::fixed << value;
    std::string result = oss.str();
    size_t dotPos = result.find('.'); 
    if (dotPos != std::string::npos) {
        size_t lastNonZero = result.find_last_not_of('0');
        if (lastNonZero != std::string::npos && lastNonZero > dotPos) {
            result.erase(lastNonZero + 1); 
        }
        if (result.back() == '.') {
            result.pop_back();
        }
    }
    ret = result.c_str();
    return ret;
}

std::vector<std::set<MapCoord>>
CTerrainGenerator::SplitIntoConnectedCoords(const std::set<MapCoord>& input)
{
    std::vector<std::set<MapCoord>> result;
    if (input.empty())
        return result;

    std::set<MapCoord> unvisited = input;

    const int dx[4] = { -1, 1, 0, 0 };
    const int dy[4] = { 0, 0, -1, 1 };

    while (!unvisited.empty())
    {
        MapCoord start = *unvisited.begin();

        std::set<MapCoord> component;
        std::queue<MapCoord> q;

        q.push(start);
        unvisited.erase(start);

        while (!q.empty())
        {
            MapCoord cur = q.front();
            q.pop();

            component.insert(cur);

            for (int d = 0; d < 4; d++)
            {
                MapCoord next{
                    cur.X + dx[d],
                    cur.Y + dy[d]
                };

                auto it = unvisited.find(next);
                if (it == unvisited.end())
                    continue;

                q.push(next);
                unvisited.erase(it);
            }
        }

        result.push_back(std::move(component));
    }

    return result;
}

void CTerrainGenerator::EnableWindows()
{
    for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        if (idx < CurrentPreset->TileSets.size() + 1) {
            EnableWindow(hTileSet[idx], TRUE);
        }
        else {
            EnableWindow(hTileSet[idx], FALSE);
        }
        if (idx < CurrentPreset->TileSets.size()) {
            EnableWindow(hTileIndexes[idx], TRUE);
            EnableWindow(hTileChance[idx], TRUE);
        }
        else {
            EnableWindow(hTileIndexes[idx], FALSE);
            EnableWindow(hTileChance[idx], FALSE);
        }
    }
    for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        if (idx < CurrentPreset->Overlays.size() + 1) {
            EnableWindow(hOverlay[idx], TRUE);
        }
        else {
            EnableWindow(hOverlay[idx], FALSE);
        }
        if (idx < CurrentPreset->Overlays.size()) {
            EnableWindow(hOverlayData[idx], TRUE);
            EnableWindow(hOverlayChance[idx], TRUE);
        }
        else {
            EnableWindow(hOverlayData[idx], FALSE);
            EnableWindow(hOverlayChance[idx], FALSE);
        }
    }
    for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        if (idx < CurrentPreset->TerrainTypes.size() + 1) {
            EnableWindow(hTerrainGroup[idx], TRUE);
        }
        else {
            EnableWindow(hTerrainGroup[idx], FALSE);
        }
        if (idx < CurrentPreset->TerrainTypes.size()) {
            EnableWindow(hTerrainChance[idx], TRUE);
        }
        else {
            EnableWindow(hTerrainChance[idx], FALSE);
        }
    }
    for (auto idx = 0; idx < TERRAIN_GENERATOR_DISPLAY; idx++) {
        if (idx < CurrentPreset->Smudges.size() + 1) {
            EnableWindow(hSmudgeGroup[idx], TRUE);
        }
        else {
            EnableWindow(hSmudgeGroup[idx], FALSE);
        }
        if (idx < CurrentPreset->Smudges.size()) {
            EnableWindow(hSmudgeChance[idx], TRUE);
        }
        else {
            EnableWindow(hSmudgeChance[idx], FALSE);
        }
    }
}

void CTerrainGenerator::ShowTabPage(HWND hWnd, int tabIndex)
{
    CurrentTabPage = tabIndex;

    HWND pages[] = { hTab1Dlg, hTab2Dlg, hTab3Dlg, hTab4Dlg, hTab5Dlg, hTab6Dlg };
    const int pageCount = static_cast<int>(sizeof(pages) / sizeof(pages[0]));

    for (int i = 0; i < pageCount; ++i)
        AdjustTabPagePosition(hTab, pages[i]);

    for (int i = 0; i < pageCount; ++i)
        ShowWindow(pages[i], (i == tabIndex) ? SW_SHOW : SW_HIDE);

    // The preset toolbar only drives the five terrain pages; the map generator
    // page has no preset of its own.
    const BOOL presetPage = (tabIndex != 5) ? TRUE : FALSE;
    const int presetControls[] =
    {
        Controls::Add, Controls::Delete, Controls::Copy, Controls::Name,
        Controls::Preset, Controls::Override, Controls::IgnoreLandtypes,
        Controls::Scale, Controls::Clear,
    };
    for (int id : presetControls)
        EnableWindow(GetDlgItem(hWnd, id), presetPage);
}

void CTerrainGenerator::AdjustTabPagePosition(HWND hTab, HWND hTabPage)
{
    RECT rcTab;
    GetClientRect(hTab, &rcTab);
    
    TabCtrl_AdjustRect(hTab, FALSE, &rcTab);
    
    SetWindowPos(hTabPage, nullptr, rcTab.left, rcTab.top,
        rcTab.right - rcTab.left, rcTab.bottom - rcTab.top,
        SWP_NOZORDER | SWP_NOACTIVATE);
}


void CTerrainGenerator::SortPresets(const char* id)
{
    ExtraWindow::ClearComboKeepText(hPreset);
    std::vector<FString> labels;

    for (const auto& [id, preset] : TerrainGeneratorPresets) {
        labels.push_back(ExtraWindow::FormatTriggerDisplayName(id, preset->Name));
    }
    std::sort(labels.begin(), labels.end());

    for (size_t i = 0; i < labels.size(); ++i) {
        SendMessage(hPreset, CB_INSERTSTRING, i, (LPARAM)(LPCSTR)labels[i]);
    }
    if (strcmp(id, "") != 0) {
        CurrentPresetIndex = ExtraWindow::FindCBStringExactStart(hPreset, id);
        SendMessage(hPreset, CB_SETCURSEL, CurrentPresetIndex, NULL);
    }
}

bool CTerrainGenerator::OnEnterKeyDown(HWND& hWnd)
{
    if (hWnd == hPreset)
        OnSelchangePreset(true);
    else if (hWnd == hTileSet[0])
        OnSelchangeTileSet(0, true);
    else if (hWnd == hTileSet[1])
        OnSelchangeTileSet(1, true);
    else if (hWnd == hTileSet[2])
        OnSelchangeTileSet(2, true);
    else if (hWnd == hTileSet[3])
        OnSelchangeTileSet(3, true);
    else if (hWnd == hTileSet[4])
        OnSelchangeTileSet(4, true);
    else
        return false;
    return true;
}

// ===========================================================================
// ===========================================================================
// Map generator page (tab 5, resource 350)
// ===========================================================================

namespace
{
    FString MapGenIniPath()
    {
        FString path = CFinalSunAppExt::ExePathExt;
        path += "\\TerrainGenerator.ini";
        return path;
    }

    int ComboSelection(HWND hPage, int id, int fallback)
    {
        const int sel = static_cast<int>(
            SendMessage(GetDlgItem(hPage, id), CB_GETCURSEL, 0, 0));
        return (sel == CB_ERR) ? fallback : sel;
    }

    void SetComboSelection(HWND hPage, int id, int index)
    {
        HWND hCombo = GetDlgItem(hPage, id);
        const int count = static_cast<int>(SendMessage(hCombo, CB_GETCOUNT, 0, 0));
        if (count <= 0)
            return;
        if (index < 0) index = 0;
        if (index >= count) index = count - 1;
        SendMessage(hCombo, CB_SETCURSEL, index, 0);
    }

    // Slider + the little number beside it.
    void SetSliderValue(HWND hPage, int sliderId, int labelId, int value)
    {
        if (value < 0) value = 0;
        if (value > 100) value = 100;

        SendMessage(GetDlgItem(hPage, sliderId), TBM_SETPOS, TRUE,
                    static_cast<LPARAM>(value));

        FString text;
        text.Format("%d", value);
        SetDlgItemText(hPage, labelId, text);
    }

    int GetSliderValue(HWND hPage, int sliderId)
    {
        const int value = static_cast<int>(
            SendMessage(GetDlgItem(hPage, sliderId), TBM_GETPOS, 0, 0));
        if (value < 0) return 0;
        if (value > 100) return 100;
        return value;
    }

    void UpdateSeedControls(HWND hPage)
    {
        const BOOL randomOn =
            (IsDlgButtonChecked(hPage, CTerrainGenerator::Controls::MgRandomSeed)
             == BST_CHECKED);
        const BOOL enable = randomOn ? FALSE : TRUE;

        EnableWindow(GetDlgItem(hPage, CTerrainGenerator::Controls::MgSeed), enable);
        EnableWindow(GetDlgItem(hPage, CTerrainGenerator::Controls::MgSeedRoll), enable);
    }

    void UpdateStartingAreaControls(HWND hPage)
    {
        using Controls = CTerrainGenerator::Controls;
        const BOOL enabled = ComboSelection(hPage, Controls::MgPlayers, 2) != 0;
        EnableWindow(GetDlgItem(hPage, Controls::MgStartingArea), enabled);
        EnableWindow(GetDlgItem(hPage, Controls::MgLabelStartingArea), enabled);
    }
}

void CTerrainGenerator::LoadMapGenSettings()
{
    if (hTab6Dlg == nullptr)
        return;

    auto ini = MakeGameUnique<CINI>();
    ini->ClearAndLoad(MapGenIniPath());

    const int landType = ini->GetInteger("MapGen", "LandType", static_cast<int>(RmLandType::Continent));
    SetComboSelection(hTab6Dlg, Controls::MgLandType,
                      landType == static_cast<int>(RmLandType::Mountainous)
                          ? static_cast<int>(RmLandType::Inland) : landType);
    SetComboSelection(hTab6Dlg, Controls::MgPlayers,
                      std::clamp(ini->GetInteger("MapGen", "Players", 2), 0, MapGenControls::MaximumPlayers));
    SetDlgItemInt(hTab6Dlg, Controls::MgStartingArea, std::max(MapGenControls::MinimumStartingArea,
        ini->GetInteger("MapGen", "StartingArea", MapGenControls::DefaultStartingArea)), FALSE);

    const auto seedText = ini->GetString("MapGen", "Seed", "");
    if (seedText.GetLength() != 0)
        SetDlgItemText(hTab6Dlg, Controls::MgSeed, seedText);
    else
        SetDlgItemInt(hTab6Dlg, Controls::MgSeed,
                      static_cast<UINT>(ini->GetInteger("MapGen", "GlobalSeed", 0)), FALSE);

    SetSliderValue(hTab6Dlg, Controls::MgOreSlider, Controls::MgOreValue,
                   ini->GetBool("MapGen", "WithOre", true) ? ini->GetInteger("MapGen", "OreAmount", 50) : 0);
    SetSliderValue(hTab6Dlg, Controls::MgVegetationSlider, Controls::MgVegetationValue,
                   ini->GetBool("MapGen", "WithTrees", true) ? ini->GetInteger("MapGen", "Vegetation", 60) : 0);
    SetSliderValue(hTab6Dlg, Controls::MgWaterSlider, Controls::MgWaterValue,
                   ini->GetInteger("MapGen", "WaterAmount", 50));
    SetSliderValue(hTab6Dlg, Controls::MgCliffSlider, Controls::MgCliffValue,
                   ini->GetInteger("MapGen", "CliffDensity", 50));
    SetSliderValue(hTab6Dlg, Controls::MgConnectivitySlider, Controls::MgConnectivityValue,
                   ini->GetInteger("MapGen", "Connectivity", 100));
    SetSliderValue(hTab6Dlg, Controls::MgSlopeSlider, Controls::MgSlopeValue,
                   ini->GetInteger("MapGen", "SlopeDensity", 50));
    SetSliderValue(hTab6Dlg, Controls::MgRoadSlider, Controls::MgRoadValue,
                   ini->GetInteger("MapGen", "RoadDensity", 70));
    SetSliderValue(hTab6Dlg, Controls::MgHighwaySlider, Controls::MgHighwayValue,
                   ini->GetInteger("MapGen", "HighwayDensity", 0));
    SetSliderValue(hTab6Dlg, Controls::MgSurfaceSlider, Controls::MgSurfaceValue,
                   ini->GetInteger("MapGen", "SurfaceDensity", MapGenControls::DefaultSurfaceDensity));
    SetSliderValue(hTab6Dlg, Controls::MgWetnessSlider, Controls::MgWetnessValue,
                   ini->GetInteger("MapGen", "Wetness", MapGenControls::DefaultWetness));

    CheckDlgButton(hTab6Dlg, Controls::MgRandomSeed,
                   ini->GetBool("MapGen", "RandomSeed", true) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hTab6Dlg, Controls::MgWholeMap,
                   ini->GetBool("MapGen", "WholeMap", false) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hTab6Dlg, Controls::MgWithTech,
                   ini->GetBool("MapGen", "WithTech", true) ? BST_CHECKED : BST_UNCHECKED);

    UpdateSeedControls(hTab6Dlg);
    UpdateStartingAreaControls(hTab6Dlg);
}

void CTerrainGenerator::SaveMapGenSettings()
{
    if (hTab6Dlg == nullptr)
        return;

    auto ini = MakeGameUnique<CINI>();
    ini->ClearAndLoad(MapGenIniPath());

    auto WriteInt = [&ini](const char* key, int value)
    {
        FString text;
        text.Format("%d", value);
        ini->WriteString("MapGen", key, text);
    };

    WriteInt("LandType", ComboSelection(hTab6Dlg, Controls::MgLandType, 1));
    WriteInt("Players", ComboSelection(hTab6Dlg, Controls::MgPlayers, 2));
    WriteInt("StartingArea", GetDlgItemInt(hTab6Dlg, Controls::MgStartingArea, nullptr, FALSE));
    FString seedText;
    seedText.Format("%u", GetDlgItemInt(hTab6Dlg, Controls::MgSeed, nullptr, FALSE));
    ini->WriteString("MapGen", "Seed", seedText);
    WriteInt("OreAmount", GetSliderValue(hTab6Dlg, Controls::MgOreSlider));
    WriteInt("Vegetation", GetSliderValue(hTab6Dlg, Controls::MgVegetationSlider));
    WriteInt("WaterAmount", GetSliderValue(hTab6Dlg, Controls::MgWaterSlider));
    WriteInt("CliffDensity", GetSliderValue(hTab6Dlg, Controls::MgCliffSlider));
    WriteInt("Connectivity", GetSliderValue(hTab6Dlg, Controls::MgConnectivitySlider));
    WriteInt("SlopeDensity", GetSliderValue(hTab6Dlg, Controls::MgSlopeSlider));
    WriteInt("RoadDensity", GetSliderValue(hTab6Dlg, Controls::MgRoadSlider));
    WriteInt("HighwayDensity", GetSliderValue(hTab6Dlg, Controls::MgHighwaySlider));
    WriteInt("SurfaceDensity", GetSliderValue(hTab6Dlg, Controls::MgSurfaceSlider));
    WriteInt("Wetness", GetSliderValue(hTab6Dlg, Controls::MgWetnessSlider));

    ini->WriteBool("MapGen", "RandomSeed", IsDlgButtonChecked(hTab6Dlg, Controls::MgRandomSeed) == BST_CHECKED);
    ini->WriteBool("MapGen", "WholeMap", IsDlgButtonChecked(hTab6Dlg, Controls::MgWholeMap) == BST_CHECKED);
    ini->DeleteKey("MapGen", "WithOre");
    ini->DeleteKey("MapGen", "WithTrees");
    ini->WriteBool("MapGen", "WithTech", IsDlgButtonChecked(hTab6Dlg, Controls::MgWithTech) == BST_CHECKED);

    ini->WriteToFile(MapGenIniPath());
}

void CTerrainGenerator::OnClickGenerateMap()
{
    if (hTab6Dlg == nullptr)
        return;

    if (IsDlgButtonChecked(hTab6Dlg, Controls::MgRandomSeed) == BST_CHECKED)
        SetDlgItemInt(hTab6Dlg, Controls::MgSeed, GetTickCount(), FALSE);
    BOOL valid = FALSE;
    const UINT seed = GetDlgItemInt(hTab6Dlg, Controls::MgSeed, &valid, FALSE);
    if (!valid)
    {
        ::MessageBox(m_hwnd, Translations::TranslateOrDefault("CTerrainGenerator.MgInvalidSeed",
            "Enter a seed from 0 to 4294967295."),
            Translations::TranslateOrDefault("CTerrainGenerator.Title", "Terrain Generator"), MB_ICONWARNING);
        return;
    }
    const int players = ComboSelection(hTab6Dlg, Controls::MgPlayers, 2);
    const UINT area = GetDlgItemInt(hTab6Dlg, Controls::MgStartingArea, &valid, FALSE);
    if (players > 0 && (!valid || area < MapGenControls::MinimumStartingArea || area > INT_MAX)) {
        ::MessageBox(m_hwnd, Translations::TranslateOrDefault("CTerrainGenerator.MgInvalidStartingArea",
            "Enter a starting area of at least 36 cells."),
            Translations::TranslateOrDefault("CTerrainGenerator.Title", "Terrain Generator"), MB_ICONWARNING);
        return;
    }
    SaveMapGenSettings();
    const auto seeds = DeriveMapGenSeeds(seed);
    MapGenRequest req;
    req.landType = static_cast<RmLandType>(ComboSelection(hTab6Dlg, Controls::MgLandType, 1));
    req.globalSeed = seeds.globalSeed;
    req.mapSeed = seeds.mapSeed;
    req.playerCount = players;
    if (valid && area >= MapGenControls::MinimumStartingArea && area <= INT_MAX)
        req.startingArea = static_cast<int>(area);
    req.wholeMap = IsDlgButtonChecked(hTab6Dlg, Controls::MgWholeMap) == BST_CHECKED;
    req.withTech = IsDlgButtonChecked(hTab6Dlg, Controls::MgWithTech) == BST_CHECKED;
    req.oreAmount = GetSliderValue(hTab6Dlg, Controls::MgOreSlider);
    req.vegetation = GetSliderValue(hTab6Dlg, Controls::MgVegetationSlider);
    req.waterAmount = GetSliderValue(hTab6Dlg, Controls::MgWaterSlider);
    req.cliffDensity = GetSliderValue(hTab6Dlg, Controls::MgCliffSlider);
    req.connectivity = GetSliderValue(hTab6Dlg, Controls::MgConnectivitySlider);
    req.slopeDensity = GetSliderValue(hTab6Dlg, Controls::MgSlopeSlider);
    req.roadDensity = GetSliderValue(hTab6Dlg, Controls::MgRoadSlider);
    req.highwayDensity = GetSliderValue(hTab6Dlg, Controls::MgHighwaySlider);
    req.surfaceDensity = GetSliderValue(hTab6Dlg, Controls::MgSurfaceSlider);
    req.wetness = GetSliderValue(hTab6Dlg, Controls::MgWetnessSlider);

    if (!req.wholeMap && (RangeFirstCell.X < 0 || RangeSecondCell.X < 0))
    {
        ::MessageBox(m_hwnd,
                     Translations::TranslateOrDefault(
                         "CTerrainGenerator.MgNoRange",
                         "Select a range on the map first, or check Whole map."),
                     Translations::TranslateOrDefault("CTerrainGenerator.Title", "Terrain Generator"),
                     MB_ICONINFORMATION);
        return;
    }

    HCURSOR hOldCursor = ::SetCursor(::LoadCursor(nullptr, IDC_WAIT));
    EnableWindow(GetDlgItem(m_hwnd, Controls::Apply), FALSE);

    std::string failureDetail;
    std::string shoreWarning;
    const MapGenError result = CMapGenBridge::Run(
        req, RangeFirstCell.X, RangeFirstCell.Y, RangeSecondCell.X, RangeSecondCell.Y, &failureDetail, &shoreWarning);

    EnableWindow(GetDlgItem(m_hwnd, Controls::Apply), TRUE);
    ::SetCursor(hOldCursor);

    if (result != MapGenError::None)
    {
        const char* key = "CTerrainGenerator.MgErrGeneric";
        const char* fallback = "Map generation failed.";
        switch (result)
        {
        case MapGenError::NoMap:
            key = "CTerrainGenerator.MgErrNoMap";
            fallback = "Open a map first.";
            break;
        case MapGenError::Theater:
            key = "CTerrainGenerator.MgErrTheater";
            fallback = "Only Temperate and Snow maps are supported.";
            break;
        case MapGenError::NoTileData:
            key = "CTerrainGenerator.MgErrNoTiles";
            fallback = "The tile table is empty. Reload the map.";
            break;
        case MapGenError::RegionTooSmall:
            key = "CTerrainGenerator.MgErrTooSmall";
            fallback = "The selected range is too small (40 x 40 cells minimum).";
            break;
        case MapGenError::RegionTooLarge:
            key = "CTerrainGenerator.MgErrTooLarge";
            fallback = "The selected range is too large (w + h must stay below 2048).";
            break;
        case MapGenError::PatchRejected:
            key = "CTerrainGenerator.MgErrPatchRejected";
            fallback = "The generated terrain does not fit the map at the selected boundary.";
            break;
        case MapGenError::PatchFailed:
            key = "CTerrainGenerator.MgErrPatchFailed";
            fallback = "The map write failed and was rolled back.";
            break;
        default:
            break;
        }
        FString message = Translations::TranslateOrDefault(key, fallback);
        if (!failureDetail.empty())
        {
            message += "\n";
            message += failureDetail.c_str();
        }
        ::MessageBox(m_hwnd, message,
                     Translations::TranslateOrDefault("CTerrainGenerator.Title", "Terrain Generator"),
                     MB_ICONWARNING);
        return;
    }

    ::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0,
                   RDW_UPDATENOW | RDW_INVALIDATE);
    CFinalSunDlg::Instance->MyViewFrame.Minimap.RedrawWindow(
        nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    if (!failureDetail.empty() || !shoreWarning.empty())
    {
        FString message;
        if (!failureDetail.empty())
        {
            message = Translations::TranslateOrDefault("CTerrainGenerator.MgFallbackApplied", "Applied a fallback map.");
            message += "\n";
            message += failureDetail.c_str();
        }
        if (!shoreWarning.empty())
        {
            if (!failureDetail.empty()) message += "\n\n";
            message += Translations::TranslateOrDefault("CTerrainGenerator.MgShoreRepeat", "Repeated shoreline pieces");
            message += "\n";
            message += shoreWarning.c_str();
        }
        ::MessageBox(m_hwnd, message,
                     Translations::TranslateOrDefault("CTerrainGenerator.Title", "Terrain Generator"),
                     shoreWarning.empty() ? MB_ICONINFORMATION : MB_ICONWARNING);
    }
}

BOOL CALLBACK CTerrainGenerator::DlgProcTab6(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        const HWND players = GetDlgItem(hWnd, Controls::MgPlayers);
        for (int count = 0; count <= MapGenControls::MaximumPlayers; ++count) {
            const auto title = std::to_string(count);
            SendMessage(players, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(title.c_str()));
        }
        // Range of the density sliders, done here so the resource stays plain.
        const int sliders[] = { Controls::MgOreSlider, Controls::MgVegetationSlider,
                                Controls::MgWaterSlider, Controls::MgCliffSlider,
                                Controls::MgConnectivitySlider, Controls::MgSlopeSlider, Controls::MgRoadSlider,
                                Controls::MgHighwaySlider };
        for (int id : sliders)
        {
            HWND hSlider = GetDlgItem(hWnd, id);
            SendMessage(hSlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SendMessage(hSlider, TBM_CLEARTICS, TRUE, 0);
        }
        return TRUE;
    }

    case WM_HSCROLL:
    {
        HWND hSlider = reinterpret_cast<HWND>(lParam);
        if (hSlider == GetDlgItem(hWnd, Controls::MgOreSlider))
            SetSliderValue(hWnd, Controls::MgOreSlider, Controls::MgOreValue,
                           GetSliderValue(hWnd, Controls::MgOreSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgVegetationSlider))
            SetSliderValue(hWnd, Controls::MgVegetationSlider, Controls::MgVegetationValue,
                           GetSliderValue(hWnd, Controls::MgVegetationSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgWaterSlider))
            SetSliderValue(hWnd, Controls::MgWaterSlider, Controls::MgWaterValue,
                           GetSliderValue(hWnd, Controls::MgWaterSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgCliffSlider))
            SetSliderValue(hWnd, Controls::MgCliffSlider, Controls::MgCliffValue,
                           GetSliderValue(hWnd, Controls::MgCliffSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgConnectivitySlider))
            SetSliderValue(hWnd, Controls::MgConnectivitySlider, Controls::MgConnectivityValue,
                           GetSliderValue(hWnd, Controls::MgConnectivitySlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgSlopeSlider))
            SetSliderValue(hWnd, Controls::MgSlopeSlider, Controls::MgSlopeValue,
                           GetSliderValue(hWnd, Controls::MgSlopeSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgRoadSlider))
            SetSliderValue(hWnd, Controls::MgRoadSlider, Controls::MgRoadValue,
                           GetSliderValue(hWnd, Controls::MgRoadSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgHighwaySlider))
            SetSliderValue(hWnd, Controls::MgHighwaySlider, Controls::MgHighwayValue,
                           GetSliderValue(hWnd, Controls::MgHighwaySlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgSurfaceSlider))
            SetSliderValue(hWnd, Controls::MgSurfaceSlider, Controls::MgSurfaceValue,
                           GetSliderValue(hWnd, Controls::MgSurfaceSlider));
        else if (hSlider == GetDlgItem(hWnd, Controls::MgWetnessSlider))
            SetSliderValue(hWnd, Controls::MgWetnessSlider, Controls::MgWetnessValue,
                           GetSliderValue(hWnd, Controls::MgWetnessSlider));
        break;
    }

    case WM_COMMAND:
    {
        const int ID = LOWORD(wParam);
        const int CODE = HIWORD(wParam);

        if (CODE == CBN_SELCHANGE && ID == Controls::MgPlayers)
        {
            UpdateStartingAreaControls(hWnd);
            return TRUE;
        }
        if (CODE == BN_CLICKED && ID == Controls::MgRandomSeed)
        {
            UpdateSeedControls(hWnd);
            return TRUE;
        }
        if (CODE == BN_CLICKED && ID == Controls::MgSeedRoll)
        {
            SetDlgItemInt(hWnd, Controls::MgSeed, GetTickCount(), FALSE);
            return TRUE;
        }
        break;
    }
    default:
        break;
    }
    return FALSE;
}
