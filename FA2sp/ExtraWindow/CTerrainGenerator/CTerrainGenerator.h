#pragma once

#include <FA2PP.h>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/FString.h"
#include "../../Helpers/MultimapHelper.h"
#include "../Common.h"
#include <CLoading.h>
#include <Drawing.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CMapData/Body.h"
#include "../../Ext/CLoading/Body.h"

#define TERRAIN_GENERATOR_MAX 10
#define TERRAIN_GENERATOR_DISPLAY 5
#define TERRAIN_GENERATOR_PRECISION 6

class VirtualComboBoxEx;

class TerrainGeneratorPreset
{
public:
    FString Name;
    FString ID;
    std::vector <FString> Theaters;
    std::vector<TerrainGeneratorGroup> TileSets;
    std::vector<TerrainGeneratorGroup> TerrainTypes;
    std::vector<TerrainGeneratorGroup> Overlays;
    std::vector<TerrainGeneratorGroup> Smudges;
    std::vector<FString> TileSetAvailableIndexesText;
    std::vector<FString> OverlayAvailableDataText;
    int Scale;
    int RampPercent = -1;
    int RampMinHeight = -1;
    int RampMaxHeight = -1;
    bool bPreserveAnchorHeights = false;
    bool bAvoidNonmorphableTiles = true;

    static TerrainGeneratorPreset* create(FString sectionName, INISection* pSection)
    {
        return new TerrainGeneratorPreset(sectionName, pSection);
    }

    TerrainGeneratorPreset(FString sectionName, INISection* pSection)
    {
        ID = sectionName;
        auto transed = FinalAlertConfig::Language + "-" + "Name";
        if (auto pName = pSection->TryGetString(transed))
            Name = *pName;
        else
            Name = pSection->GetString("Name");

        for (auto& t : FString::SplitString(pSection->GetString("Theaters"))) {
            Theaters.push_back(t);
        }
        Scale = pSection->GetInteger("Scale", 25);
        FString key;
        for (auto i = 0; i < TERRAIN_GENERATOR_MAX; i++) {
            key.Format("%s%d", "TileSet", i);
            auto atoms = FString::SplitString(pSection->GetString(key));
            if (atoms.size() > 1) {
                TerrainGeneratorGroup group;
                group.Chance = std::atof(atoms[0]);
                int tileSet = atoi(atoms[1]);
                group.Items.push_back(STDHelpers::IntToString(tileSet, "%04d"));
                if (tileSet < 10000)
                {
                    if (tileSet + 1 < CMapDataExt::TileSet_starts.size())
                    {
                        int start = CMapDataExt::TileSet_starts[tileSet];
                        int end = CMapDataExt::TileSet_starts[tileSet + 1];

                        key += "AvailableIndexes";
                        TileSetAvailableIndexesText.push_back(pSection->GetString(key));
                        auto atomsIdx = FString::SplitString(TileSetAvailableIndexesText.back());
                        if (atomsIdx.empty()) {
                            group.HasExtraIndex = false;
                            for (auto j = start; j < end; j++) {
                                group.AvailableTiles.push_back(j);
                            }
                        }
                        else {
                            group.HasExtraIndex = true;
                            for (auto& idx : atomsIdx) {
                                if (start + atoi(idx) < end) {
                                    group.AvailableTiles.push_back(start + atoi(idx));
                                }
                            }
                        }
                        TileSets.push_back(group);
                    }
                }
                else
                {
                    int start = CMapDataExt::GetCustomTileIndex(tileSet, 0);
                    int end = start;
                    for (auto& [tileset, ct] : CMapDataExt::CustomTiles)
                    {
                        if (tileset == tileSet)
                        {
                            end = start + ct.size();
                        }
                    }

                    key += "AvailableIndexes";
                    TileSetAvailableIndexesText.push_back(pSection->GetString(key));
                    auto atomsIdx = FString::SplitString(TileSetAvailableIndexesText.back());
                    if (atomsIdx.empty()) {
                        group.HasExtraIndex = false;
                        for (auto j = start; j < end; j++) {
                            group.AvailableTiles.push_back(j);
                        }
                    }
                    else {
                        group.HasExtraIndex = true;
                        for (auto& idx : atomsIdx) {
                            if (start + atoi(idx) < end) {
                                group.AvailableTiles.push_back(start + atoi(idx));
                            }
                        }
                    }
                    TileSets.push_back(group);
                }
            }
        }
        for (auto i = 0; i < TERRAIN_GENERATOR_MAX; i++) {
            key.Format("%s%d", "TerrainType", i);
            auto atoms = FString::SplitString(pSection->GetString(key));
            if (atoms.size() > 1) {
                TerrainGeneratorGroup group;
                group.Chance = std::atof(atoms[0]);
                for (int j = 1; j < atoms.size(); j++) {
                    group.Items.push_back(atoms[j]);
                }
                TerrainTypes.push_back(group);
            }
        }
        for (auto i = 0; i < TERRAIN_GENERATOR_MAX; i++) {
            key.Format("%s%d", "Smudge", i);
            auto atoms = FString::SplitString(pSection->GetString(key));
            if (atoms.size() > 1) {
                TerrainGeneratorGroup group;
                group.Chance = std::atof(atoms[0]);
                for (int j = 1; j < atoms.size(); j++) {
                    group.Items.push_back(atoms[j]);
                }
                Smudges.push_back(group);
            }
        }
        for (auto i = 0; i < TERRAIN_GENERATOR_MAX; i++) {
            key.Format("%s%d", "Overlay", i);
            auto atoms = FString::SplitString(pSection->GetString(key));
            key += "AvailableData";
            OverlayAvailableDataText.push_back(pSection->GetString(key));
            auto atomsData = FString::SplitString(OverlayAvailableDataText.back());

            if (atoms.size() > 1) {
                TerrainGeneratorGroup group;
                for (auto& d : atomsData) {
                    group.OverlayItems.push_back(d);
                }
                group.Chance = std::atof(atoms[0]);
                for (int j = 1; j < atoms.size(); j++) {
                    TerrainGeneratorOverlay overlays;
                    overlays.Overlay = atoi(atoms[j]);
                    group.Items.push_back(STDHelpers::IntToString(overlays.Overlay));
                    if (overlays.Overlay < 0xFFFF)
                    {
                        CLoadingExt::GetExtension()->LoadOverlay(Variables::RulesMap.GetValueAt("OverlayTypes", overlays.Overlay), overlays.Overlay);

                        if (atomsData.empty()) {
                            group.HasExtraIndex = false;
                            for (int idx = 0; idx < ExtConfigs::OverlayDataLimit; idx++)
                            {
                                auto imageName = CLoadingExt::GetOverlayName(overlays.Overlay, idx);
                                auto pic = CLoadingExt::GetImageDataFromMap(imageName);
                                if (pic && pic->pImageBuffer) {
                                    overlays.AvailableOverlayData.push_back(idx);
                                }
                            }
                        }
                        else {
                            group.HasExtraIndex = true;
                            for (int idx = 0; idx < ExtConfigs::OverlayDataLimit; idx++)
                            {
                                auto imageName = CLoadingExt::GetOverlayName(overlays.Overlay, idx);
                                auto pic = CLoadingExt::GetImageDataFromMap(imageName);
                                if (pic && pic->pImageBuffer) {
                                    for (auto& data : atomsData) {
                                        if (idx == atoi(data)) {
                                            overlays.AvailableOverlayData.push_back(idx);
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    else
                    {
                        group.HasExtraIndex = false;
                        overlays.AvailableOverlayData.push_back(0);
                    }
                    group.Overlays.push_back(overlays);
                }
                Overlays.push_back(group);
            }
        }

        RampPercent = pSection->GetInteger("RampPercent", -1);
        RampMinHeight = pSection->GetInteger("RampMinHeight", -1);
        RampMaxHeight = pSection->GetInteger("RampMaxHeight", -1);
        bPreserveAnchorHeights = STDHelpers::IsTrue(pSection->GetString("RampPreserveAnchorHeights", "false"));
        bAvoidNonmorphableTiles = STDHelpers::IsTrue(pSection->GetString("AvoidNonmorphableTiles", "true"));
    }
};

// A static window class
class CTerrainGenerator
{
public:
    enum Controls {
        Tab = 1000,
        Add = 1001,
        Name = 1003,
        Preset = 1005,
        Delete = 1006,
        SetRange = 1007,
        Apply = 1008,
        Clear = 1009,
        Override = 1010,
        Scale = 1013,
        Copy = 1014,
        IgnoreLandtypes = 1015,
        TileSet1 = 2001,
        TileSet2 = 2007,
        TileSet3 = 2013,
        TileSet4 = 2019,
        TileSet5 = 2025,
        TileIndexes1 = 2003,
        TileIndexes2 = 2009,
        TileIndexes3 = 2015,
        TileIndexes4 = 2021,
        TileIndexes5 = 2027,
        TileChance1 = 2005,
        TileChance2 = 2011,
        TileChance3 = 2017,
        TileChance4 = 2023,
        TileChance5 = 2029,
        Overlay1 = 4001,
        Overlay2 = 4007,
        Overlay3 = 4013,
        Overlay4 = 4019,
        Overlay5 = 4025,
        OverlayData1 = 4003,
        OverlayData2 = 4009,
        OverlayData3 = 4015,
        OverlayData4 = 4021,
        OverlayData5 = 4027,
        OverlayChance1 = 4005,
        OverlayChance2 = 4011,
        OverlayChance3 = 4017,
        OverlayChance4 = 4023,
        OverlayChance5 = 4029,
        TerrainGroup1 = 3001,
        TerrainGroup2 = 3005,
        TerrainGroup3 = 3009,
        TerrainGroup4 = 3013,
        TerrainGroup5 = 3017,
        TerrainChance1 = 3003,
        TerrainChance2 = 3007,
        TerrainChance3 = 3011,
        TerrainChance4 = 3015,
        TerrainChance5 = 3019,
        SmudgeGroup1 = 5001,
        SmudgeGroup2 = 5005,
        SmudgeGroup3 = 5009,
        SmudgeGroup4 = 5013,
        SmudgeGroup5 = 5017,
        SmudgeChance1 = 5003,
        SmudgeChance2 = 5007,
        SmudgeChance3 = 5011,
        SmudgeChance4 = 5015,
        SmudgeChance5 = 5019,
        RampPercent = 6005,
        RampMinHeight = 6001,
        RampMaxHeight = 6003,
        RampPlaceAnchor = 6008,
        RampAnchorHeight = 6007,
        RampDeleteAnchor = 6010,
        RampClearAnchor = 6011,
        RampDescription = 6012,
        RampPreserveAnchorHeights = 6013,
        AvoidNonmorphableTiles = 6014,

        // ---- Map generator page (resource 350) ----
        MgSeed = 7004,
        MgSeedRoll = 7005,
        MgWholeMap = 7008,
        MgWithTech = 7017,
        MgLabelSeed = 7024,
        MgRandomSeed = 7029,
        MgOreSlider = 7030,
        MgVegetationSlider = 7031,
        MgLabelOre = 7033,
        MgLabelVegetation = 7034,
        MgOreValue = 7035,
        MgVegetationValue = 7036,
        MgWaterSlider = 7037,
        MgCliffSlider = 7038,
        MgLabelWater = 7039,
        MgLabelCliff = 7040,
        MgWaterValue = 7041,
        MgCliffValue = 7042,
        MgConnectivitySlider = 7043,
        MgLabelConnectivity = 7044,
        MgConnectivityValue = 7045,
        MgSlopeSlider = 7046,
        MgLabelSlope = 7047,
        MgSlopeValue = 7048,
        MgRoadSlider = 7049,
        MgLabelRoad = 7050,
        MgRoadValue = 7051,
        MgHighwaySlider = 7052,
        MgLabelHighway = 7053,
        MgHighwayValue = 7054,
        MgSurfaceSlider = 7059,
        MgLabelSurface = 7060,
        MgSurfaceValue = 7061,
        MgWetnessSlider = 7062,
        MgLabelWetness = 7063,
        MgWetnessValue = 7064,
        MgLabelTerrainWave = 7065,
        MgTerrainWaveSlider = 7066,
        MgTerrainWaveValue = 7067,
        MgAllRandom = 7068,
        MgRandomFirst = 7070,
        MgRandomHint = 7081,
        MgSelectionHelp = 7082,
        MgWholeMapHelp = 7083,
        CurvePick = 8001,
        CurveClear = 8002,
        CurveStatus = 8003,
        CurveLabelWave = 8004,
        CurveSlider = 8005,
        CurveValue = 8006,
        CurveWaveHelp = 8007,
        CurveAuto = 8008,
        CurveRange = 8009,
        CurveRangeHelp = 8010,
    };

    static void Create(CFinalSunDlg* pWnd);

    static HWND GetHandle()
    {
        return CTerrainGenerator::m_hwnd;
    }
    static bool OnEnterKeyDown(HWND& hWnd);
    static void OnSetRangeDone();
    static constexpr int PickCurveCommand = 0x29;
    static void PickCurve(MapCoord click);
    static void ClearCurveSelection();
    static void RestoreCurveSelection(const class HistoryRecord* record, bool redo);
    static bool IsCurveSelected(int x, int y);
    static std::shared_ptr<TerrainGeneratorPreset> CurrentPreset;
    static HWND hRampAnchorHeight;

    // Apply a preset to a rectangular range (or multi-selection) without touching the window state.
    // onlyClearTab < 0 means clear all categories; otherwise it is the tab index (0-3) to clear.
    static void ApplyPreset(const std::shared_ptr<TerrainGeneratorPreset>& preset,
        int x1, int y1, int x2, int y2,
        bool override, bool ignoreLandtypes,
        bool multiSelection, const std::set<MapCoord>& selectedCoords,
        bool onlyClear = false, int onlyClearTab = -1);

    // Write all fields of a preset into an ini object (does not write to file nor rebuild).
    static void WritePresetToINI(const std::shared_ptr<TerrainGeneratorPreset>& preset, CINI* ini);

protected:
    static void Initialize(HWND& hWnd);
    static void Update(HWND& hWnd);
    static void Close(HWND& hWnd);

    static BOOL CALLBACK DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab1(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab2(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab3(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab4(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab5(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static BOOL CALLBACK DlgProcTab6(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static void ShowTabPage(HWND hWnd, int tabIndex);

    // ---- map generator page ----
    static void OnClickGenerateMap();
    static void LoadMapGenSettings();
    static void SaveMapGenSettings();
    static void AdjustTabPagePosition(HWND hTab, HWND hTabPage);

    static void OnSelchangePreset(bool edited = false, bool reload = true);
    static void OnSelchangeTileSet(int index, bool edited = false);
    static void OnEditchangeTerrain(int index);
    static void OnEditchangeSmudge(int index);
    static void OnEditchangeOverlay(int index);

    static void OnClickSetRange();
    static void EnableWindows();
    static void OnClickApply(bool onlyClear = false);
    static void OnClickAdd();
    static void OnClickCopy();
    static void OnClickDelete(HWND& hWnd);
    static void SortPresets(const char* id = "");

    static void SaveAndReloadPreset();
    static FString DoubleToString(double value, int precision);

    static std::vector<std::set<MapCoord>>
        SplitIntoConnectedCoords(const std::set<MapCoord>& input);

    static std::shared_ptr<TerrainGeneratorPreset> GetPreset(FString id) {
        auto it = TerrainGeneratorPresets.find(id);
        if (it != TerrainGeneratorPresets.end()) {
            return std::shared_ptr<TerrainGeneratorPreset>(it->second.get(), [](TerrainGeneratorPreset*) {});
        }
        return nullptr;
    }
    static void RemovePreset(FString id) {
        auto it = TerrainGeneratorPresets.find(id);
        if (it != TerrainGeneratorPresets.end()) {
            TerrainGeneratorPresets.erase(id);
        }
    }

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;
    static HWND hTab;
    static HWND hTab1Dlg;
    static HWND hTab2Dlg;
    static HWND hTab3Dlg;
    static HWND hTab4Dlg;
    static HWND hTab5Dlg;
    static HWND hTab6Dlg;
    static HWND hTab7Dlg;
    static BOOL CALLBACK DlgProcTab7(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static void UpdateCurveSelection();
    static void OnClickRedrawCurve();
    static HWND hAdd;
    static HWND hName;
    static HWND hPreset;
    static HWND hDelete;
    static HWND hCopy;
    static HWND hOverride;
    static HWND hIgnoreLandtypes;
    static HWND hSetRange;
    static HWND hApply;
    static HWND hClear;
    static HWND hScale;
    static HWND hTileSet[TERRAIN_GENERATOR_DISPLAY];
    static HWND hTileIndexes[TERRAIN_GENERATOR_DISPLAY];
    static HWND hTileChance[TERRAIN_GENERATOR_DISPLAY];
    static HWND hOverlay[TERRAIN_GENERATOR_DISPLAY];
    static HWND hOverlayData[TERRAIN_GENERATOR_DISPLAY];
    static HWND hOverlayChance[TERRAIN_GENERATOR_DISPLAY];
    static HWND hTerrainGroup[TERRAIN_GENERATOR_DISPLAY];
    static HWND hTerrainChance[TERRAIN_GENERATOR_DISPLAY];
    static HWND hSmudgeGroup[TERRAIN_GENERATOR_DISPLAY];
    static HWND hSmudgeChance[TERRAIN_GENERATOR_DISPLAY];
    static HWND hRampPercent;
    static HWND hRampMinHeight;
    static HWND hRampMaxHeight;
    static HWND hRampPlaceAnchor;
    static HWND hRampDeleteAnchor;
    static HWND hRampClearAnchor;
    static HWND hRampDescription;
    static HWND hRampPreserveAnchorHeights;
    static HWND hAvoidNonmorphableTiles;

    static VirtualComboBoxEx vcbTileSet[TERRAIN_GENERATOR_DISPLAY];
    static VirtualComboBoxEx vcbPreset;

    static int CurrentPresetIndex;
    static int CurrentTabPage;
    static bool bOverride;
    static bool bIgnoreLandtypes;
    static bool ProgrammaticallySettingText;

    static CINIExt& map;
    static MultimapHelper& rules;
    static FMap<std::shared_ptr<TerrainGeneratorPreset>> TerrainGeneratorPresets;
    static TransparencyHelper m_transparency;

public:
    static std::unique_ptr<CINI, GameUniqueDeleter<CINI>> ini;
    static MapCoord RangeFirstCell;
    static MapCoord RangeSecondCell;
    static bool UseMultiSelection;
};
