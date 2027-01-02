#include "FA2sp.h"
#include "FA2sp.Constants.h"
#include "Helpers/MapThumbnails.h"
#include "Logger.h"

#include "Helpers/MutexHelper.h"
#include "Helpers/InstructionSet.h"
#include "Helpers/STDHelpers.h"
#include "Helpers/WinVer.h"
#include "Miscs/Palettes.h"
#include "Miscs/VoxelDrawer.h"
#include "Miscs/Exception.h"

#include "Ext/CFinalSunApp/Body.h"
#include "Ext/CIsoView/DirectXCore.h"
#include "Ext/CTileSetBrowserFrame/Body.h"

#include <CINI.h>

#include <clocale>
#include <algorithm>
#include <bit>
#include "Helpers/Translations.h"
#include "Miscs/DialogStyle.h"
#include "Miscs/Hooks.INI.h"
#include "Helpers/TheaterHelpers.h"

#define ENABLE_VISUAL_STYLE
static ULONG_PTR ulCookie;

HANDLE FA2sp::hInstance;
std::string FA2sp::STDBuffer;
ppmfc::CString FA2sp::Buffer;
void *FA2sp::pExceptionHandler = nullptr;
thread_local bool FA2sp::g_VEH_Enabled = true;
WindowsOSInfo FA2sp::WinInfo = {};

bool ExtConfigs::IsQuitingProgram = false;
bool ExtConfigs::BrowserRedraw;
int ExtConfigs::ObjectBrowser_GuessMode;
int ExtConfigs::ObjectBrowser_GuessMax;
bool ExtConfigs::ObjectBrowser_CleanUp;
bool ExtConfigs::ObjectBrowser_SafeHouses;
bool ExtConfigs::ObjectBrowser_Foundation;
bool ExtConfigs::LoadCivilianStringtable;
bool ExtConfigs::PasteShowOutlineDefault;
bool ExtConfigs::AllowIncludes;
bool ExtConfigs::AllowInherits;
bool ExtConfigs::AllowPlusEqual;
bool ExtConfigs::TutorialTexts_Hide;
bool ExtConfigs::TutorialTexts_Fix;
bool ExtConfigs::TutorialTexts_Viewer;
bool ExtConfigs::SkipTipsOfTheDay;
bool ExtConfigs::NewTriggerPlusID;
bool ExtConfigs::DisplayTriggerEnableInfo;
bool ExtConfigs::AttachedTriggerIsSelfCheck;
bool ExtConfigs::UseSequentialIndexing;
bool ExtConfigs::UseSeparateIndexing;
bool ExtConfigs::AdjustDropdownWidth;
int ExtConfigs::AdjustDropdownWidth_Factor;
int ExtConfigs::AdjustDropdownWidth_Max;
int ExtConfigs::CopySelectionBound_Color;
int ExtConfigs::CursorSelectionBound_Color;
int ExtConfigs::DistanceRuler_Color;
int ExtConfigs::DeathWeaponRangeBound_Color;
int ExtConfigs::WeaponRangeBound_Color;
int ExtConfigs::WeaponRangeMinimumBound_Color;
int ExtConfigs::SecondaryWeaponRangeBound_Color;
int ExtConfigs::SecondaryWeaponRangeMinimumBound_Color;
bool ExtConfigs::WeaponRangeBound_SubjectToElevation;
int ExtConfigs::GapRangeBound_Color;
int ExtConfigs::SensorsRangeBound_Color;
int ExtConfigs::CloakRangeBound_Color;
int ExtConfigs::PsychicRangeBound_Color;
int ExtConfigs::DesignatorRangeBound_Color;
int ExtConfigs::InhibitorRangeBound_Color;
int ExtConfigs::GuardRangeBound_Color;
int ExtConfigs::SightRangeBound_Color;
int ExtConfigs::CursorSelectionBound_HeightColor;
int ExtConfigs::Waypoint_Color;
bool ExtConfigs::Waypoint_Background;
int ExtConfigs::Waypoint_Background_Color;
CPoint ExtConfigs::Waypoint_Text_ExtraOffset;
int ExtConfigs::BaseNodeIndex_Color;
int ExtConfigs::PlayerLocation_Color;
bool ExtConfigs::BaseNodeIndex_Background;
bool ExtConfigs::BaseNodeIndex;
int ExtConfigs::BaseNodeIndex_Background_Color;
int ExtConfigs::DisplayColor_Waypoint;
int ExtConfigs::DisplayColor_Celltag;
bool ExtConfigs::ForceNeutralSpecialColor;
bool ExtConfigs::DrawCelltagTranslucent;
bool ExtConfigs::ExtWaypoints;
bool ExtConfigs::Vera20kPlayerLocations;
bool ExtConfigs::ExtFacings;
bool ExtConfigs::ExtTilts;
bool ExtConfigs::ExtFacings_Drag;
bool ExtConfigs::ExtFacings_Scroll;
bool ExtConfigs::ExtFacings_DragPreview;
int ExtConfigs::SHPVehicle_FacingOffset = 1;
int ExtConfigs::UndoRedoLimit;
bool ExtConfigs::UndoRedo_ShiftPlaceTile;
bool ExtConfigs::UndoRedo_RecordObjects;
bool ExtConfigs::UndoRedo_HoldPlaceOverlay;
bool ExtConfigs::UseRGBHouseColor;
bool ExtConfigs::UnifyHouseColors;
bool ExtConfigs::SaveMap_AutoSave;
int ExtConfigs::SaveMap_AutoSave_Interval;
int ExtConfigs::SaveMap_AutoSave_Interval_Real;
int ExtConfigs::SaveMap_AutoSave_MaxCount;
bool ExtConfigs::SaveMap_OnlySaveMAP;
bool ExtConfigs::SaveMap_KeepComments;
// bool ExtConfigs::SaveMap_MultiPlayOnlySaveYRM;
// bool ExtConfigs::SaveMap_SinglePlayOnlySaveMAP;
int ExtConfigs::SaveMap_DefaultPreviewOptionMP;
int ExtConfigs::SaveMap_DefaultPreviewOptionSP;
bool ExtConfigs::SaveMap_FileEncodingComment;
bool ExtConfigs::DisableLuaConsoleSafetyCheck;
bool ExtConfigs::VerticalLayout;
bool ExtConfigs::TileSetBrowserFloating;
bool ExtConfigs::TileSetBrowserMultiLineTabs;
bool ExtConfigs::ViewObjectsFloating;
int ExtConfigs::RecentFileLimit;
int ExtConfigs::MultiSelectionColor;
int ExtConfigs::TerrainGeneratorColor;
bool ExtConfigs::MultiSelectionShiftDeselect;
bool ExtConfigs::RandomTerrainObjects;
unsigned int ExtConfigs::MaxVoxelFacing;
bool ExtConfigs::DDrawInVideoMem;
bool ExtConfigs::DDrawEmulation;
bool ExtConfigs::SecondScreenSupport;
bool ExtConfigs::SecondScreenSupport_INI;
bool ExtConfigs::NoHouseNameTranslation;
bool ExtConfigs::BetterHouseNameTranslation;
bool ExtConfigs::EnableMultiSelection;
bool ExtConfigs::StrictExceptionFilter;
bool ExtConfigs::ExtendedValidationNoError;
bool ExtConfigs::HideNoRubbleBuilding;
bool ExtConfigs::ModernObjectBrowser;
bool ExtConfigs::PlayerAtXForTechnos;
bool ExtConfigs::PlayerAtXForTriggers;
bool ExtConfigs::FileWatcher;
bool ExtConfigs::LoadRA2MixFilesOnly;
bool ExtConfigs::ExtVariables;
bool ExtConfigs::TestNotLoaded;
bool ExtConfigs::CloneWithOrderedID;
bool ExtConfigs::ConfirmDeleteSubEntries;
bool ExtConfigs::InfantrySubCell_GameDefault;
bool ExtConfigs::InfantrySubCell_Edit;
bool ExtConfigs::InfantrySubCell_Edit_Single;
bool ExtConfigs::InfantrySubCell_Edit_Drag;
bool ExtConfigs::InfantrySubCell_Edit_Place;
bool ExtConfigs::InfantrySubCell_Edit_FixCenter;
bool ExtConfigs::InfantrySubCell_OccupationBits;
bool ExtConfigs::PlaceStructureOverlappingCheck;
bool ExtConfigs::PlaceStructureUpgrades;
bool ExtConfigs::PlaceStructureUpgradeStrength;
bool ExtConfigs::PlaceStructurePlaceUpgrade;
bool ExtConfigs::PlaceTileSkipHide;
bool ExtConfigs::EnableVeinholeLogic;
bool ExtConfigs::InitializeMap;
bool ExtConfigs::ReloadGameFromMapFolder;
bool ExtConfigs::ReloadIniWhenOpeningMap;
bool ExtConfigs::LoadGameFromMapFolder_OnInit;
bool ExtConfigs::ArtImageSwap;
bool ExtConfigs::ExtraRaiseGroundTerrainSupport;
bool ExtConfigs::AresIniCompatibility;
bool ExtConfigs::PhobosNumberParsing;
bool ExtConfigs::AresRegistryOrder;
bool ExtConfigs::PhobosDefaultProjectile;
bool ExtConfigs::AresMixOrder;
bool ExtConfigs::AIRepairDefaultYes;
bool ExtConfigs::AISellableDefaultYes;
bool ExtConfigs::SaveMaps_BetterMapPreview;
bool ExtConfigs::ShowMapBoundInMiniMap;
bool ExtConfigs::CursorSelectionBound_AutoColor;
bool ExtConfigs::MultiSelect_ConsiderLAT;
float ExtConfigs::MultiSelect_Opacity;
bool ExtConfigs::FillArea_ConsiderLAT;
bool ExtConfigs::FillArea_ConsiderWater;
bool ExtConfigs::FillArea_ConsiderWholeTile;
bool ExtConfigs::DPIAware;
bool ExtConfigs::SkipBrushSizeChangeOnTools;
bool ExtConfigs::RecordBrushSizeHistory;
bool ExtConfigs::INIEditor_IgnoreTeams;
bool ExtConfigs::StringBufferStackAllocation = true;
int ExtConfigs::RangeBound_MaxRange;
bool ExtConfigs::RangeBound_DrawEllipse;
bool ExtConfigs::SearchCombobox_Waypoint;
bool ExtConfigs::SearchCombobox_Disabled;
bool ExtConfigs::SearchCombobox_AllowNonParams;
bool ExtConfigs::NewTheaterType;
bool ExtConfigs::IncludeType;
bool ExtConfigs::InheritType;
int ExtConfigs::TreeViewCameo_Size;
bool ExtConfigs::TreeViewCameo_Display;
bool ExtConfigs::UseStrictNewTheater;
bool ExtConfigs::UseDefaultUnitImage;
bool ExtConfigs::UseDefaultUnitImage_TechnoAttachment;
bool ExtConfigs::InGameDisplay_Shadow;
bool ExtConfigs::InGameDisplay_Shadow_OnGround;
bool ExtConfigs::InGameDisplay_Deploy;
bool ExtConfigs::InGameDisplay_Water;
bool ExtConfigs::InGameDisplay_Damage;
bool ExtConfigs::InGameDisplay_Hover;
bool ExtConfigs::InGameDisplay_AlphaImage;
bool ExtConfigs::InGameDisplay_Bridge;
bool ExtConfigs::InGameDisplay_AnimAdjust;
bool ExtConfigs::InGameDisplay_BuildingAnimations;
bool ExtConfigs::InGameDisplay_Cloakable;
bool ExtConfigs::InGameDisplay_RemapableOverlay;
bool ExtConfigs::DisplayBridgeOverlay;
bool ExtConfigs::ObjectBrowser_Ore_RandomPlacement;
bool ExtConfigs::ObjectBrowser_Ore_ExtraSupport;
bool ExtConfigs::FlatToGroundHideExtra;
bool ExtConfigs::LightingPreview_MultUnitColor;
bool ExtConfigs::LightingPreview_TintTileSetBrowserView;
bool ExtConfigs::TileSetBrowserViewCompactArrange;
bool ExtConfigs::DDrawScalingBilinear;
bool ExtConfigs::DDrawScalingBilinear_OnlyShrink;
bool ExtConfigs::DirectXRendering;
bool ExtConfigs::DirectXRendering_INI;
bool ExtConfigs::OpenGLRendering;
bool ExtConfigs::OpenGLRendering_INI;
bool ExtConfigs::PreciseDepthCalculation;
bool ExtConfigs::DisableDirectoryCheck;
bool ExtConfigs::ExtOverlays;
bool ExtConfigs::SaveMap_PreserveINISorting;
bool ExtConfigs::SaveMap_AdaptiveSorting;
bool ExtConfigs::ExtMixLoader;
int ExtConfigs::DisplayTextSize;
int ExtConfigs::DistanceRuler_Records;
bool ExtConfigs::DisplayObjectsOutside;
bool ExtConfigs::LoadObjectsOnInit;
bool ExtConfigs::AVX2_Support;
bool ExtConfigs::AutoDarkMode;
double ExtConfigs::AutoDarkMode_SwitchTimeA;
double ExtConfigs::AutoDarkMode_SwitchTimeB;
bool ExtConfigs::EnableDarkMode;
bool ExtConfigs::EnableDarkMode_Init;
bool ExtConfigs::EnableDarkMode_DimMap;
bool ExtConfigs::DisableAutoConnectWall;
bool ExtConfigs::UTF8Support_InferEncoding = true;
bool ExtConfigs::UTF8Support_AlwaysSaveAsUTF8;
bool ExtConfigs::GridObjectViewer_LoadEditorCategory;
bool ExtConfigs::GridObjectViewer_LoadForceSides;
bool ExtConfigs::GridObjectViewer_LoadObjectBrowserCategory;
bool ExtConfigs::HiDPIAwareness;
bool ExtConfigs::HiDPIAwareness_ScaleIsoView;
bool ExtConfigs::DisplayRealHPinTechnoDlg;

CInfantryData ExtConfigs::DefaultInfantryProperty;
CUnitData ExtConfigs::DefaultUnitProperty;
CAircraftData ExtConfigs::DefaultAircraftProperty;
CBuildingData ExtConfigs::DefaultBuildingProperty;
FMap<bool> ExtConfigs::SupportedFormats;
int ExtConfigs::OverlayDataLimit;
bool ExtConfigs::MCP_Enable;
int ExtConfigs::MCP_Port = 19198;
float ExtConfigs::IsoViewWidthPercentage = 0.625f;
float ExtConfigs::IsoViewHeightPercentage = 0.5f;

std::vector<ExtConfigs::DynamicOptions> ExtConfigs::Options;

MultimapHelper Variables::RulesMap = {&CINI::Rules(), &CINIExt::CurrentDocument()};
MultimapHelper Variables::Rules = {&CINI::Rules()};
MultimapHelper Variables::FAData = {&CINI::FAData()};
MultimapHelper Variables::Rules_FAData = {&CINI::Rules(), &CINIExt::CurrentDocument(), &CINI::FAData()};

void FA2sp::ExtConfigsInitialize()
{
	ExtConfigs::BrowserRedraw = CINI::FAData->GetBool("ExtConfigs", "BrowserRedraw");
	ExtConfigs::ModernObjectBrowser = CINI::FAData->GetBool("ExtConfigs", "ModernObjectBrowser");
	ExtConfigs::ObjectBrowser_GuessMode = CINI::FAData->GetInteger("ExtConfigs", "ObjectBrowser.GuessMode", 0);
	ExtConfigs::ObjectBrowser_GuessMax = CINI::FAData->GetInteger("ExtConfigs", "ObjectBrowser.GuessMax", 15);
	ExtConfigs::ObjectBrowser_CleanUp = CINI::FAData->GetBool("ExtConfigs", "ObjectBrowser.CleanUp");
	ExtConfigs::ObjectBrowser_SafeHouses = CINI::FAData->GetBool("ExtConfigs", "ObjectBrowser.SafeHouses");
	ExtConfigs::ObjectBrowser_Foundation = CINI::FAData->GetBool("ExtConfigs", "ObjectBrowser.Foundation");
	ExtConfigs::ObjectBrowser_Ore_RandomPlacement = CINI::FAData->GetBool("ExtConfigs", "ObjectBrowser.Ore.RandomPlacement");
	ExtConfigs::ObjectBrowser_Ore_ExtraSupport = CINI::FAData->GetBool("ExtConfigs", "ObjectBrowser.Ore.ExtraSupport");
	ExtConfigs::GridObjectViewer_LoadEditorCategory = CINI::FAData->GetBool("ExtConfigs", "GridObjectViewer.LoadEditorCategory", true);
	ExtConfigs::GridObjectViewer_LoadForceSides = CINI::FAData->GetBool("ExtConfigs", "GridObjectViewer.LoadForceSides", true);
	ExtConfigs::GridObjectViewer_LoadObjectBrowserCategory = CINI::FAData->GetBool("ExtConfigs", "GridObjectViewer.LoadObjectBrowserCategory", true);
	ExtConfigs::LoadCivilianStringtable = CINI::FAData->GetBool("ExtConfigs", "LoadCivilianStringtable");
	ExtConfigs::PasteShowOutlineDefault = CINI::FAData->GetBool("ExtConfigs", "PasteShowOutline");

	ExtConfigs::AllowIncludes = CINI::FAData->GetBool("ExtConfigs", "AllowIncludes");
	ExtConfigs::AllowInherits = CINI::FAData->GetBool("ExtConfigs", "AllowInherits");
	ExtConfigs::AllowPlusEqual = CINI::FAData->GetBool("ExtConfigs", "AllowPlusEqual");

	ExtConfigs::TutorialTexts_Hide = CINI::FAData->GetBool("ExtConfigs", "TutorialTexts.Hide");
	ExtConfigs::TutorialTexts_Fix = CINI::FAData->GetBool("ExtConfigs", "TutorialTexts.Fix");
	ExtConfigs::TutorialTexts_Viewer = CINI::FAData->GetBool("ExtConfigs", "TutorialTexts.Viewer");
	ExtConfigs::CloneWithOrderedID = CINI::FAData->GetBool("ExtConfigs", "CloneWithOrderedID", true);
	ExtConfigs::ConfirmDeleteSubEntries = CINI::FAData->GetBool("ExtConfigs", "ConfirmDelete.SubEntries");

	ExtConfigs::SkipTipsOfTheDay = CINI::FAData->GetBool("ExtConfigs", "SkipTipsOfTheDay", false);


	ExtConfigs::NewTriggerPlusID = CINI::FAData->GetBool("ExtConfigs", "NewTriggerPlusID");
	ExtConfigs::DisplayTriggerEnableInfo = CINI::FAData->GetBool("ExtConfigs", "DisplayTriggerEnableInfo", true);
	ExtConfigs::AttachedTriggerIsSelfCheck = CINI::FAData->GetBool("ExtConfigs", "AttachedTriggerIsSelfCheck", true);
	ExtConfigs::UseSequentialIndexing = CINI::FAData->GetBool("ExtConfigs", "UseSequentialIndexing");
	ExtConfigs::UseSeparateIndexing = CINI::FAData->GetBool("ExtConfigs", "UseSeparateIndexing");

	ExtConfigs::AdjustDropdownWidth = CINI::FAData->GetBool("ExtConfigs", "AdjustDropdownWidth");
	ExtConfigs::AdjustDropdownWidth_Factor = CINI::FAData->GetInteger("ExtConfigs", "AdjustDropdownWidth.Factor", 8);
	ExtConfigs::AdjustDropdownWidth_Max = CINI::FAData->GetInteger("ExtConfigs", "AdjustDropdownWidth.Max", 360);

	ExtConfigs::CopySelectionBound_Color =
		CINI::FAData->GetColor("ExtConfigs", "CopySelectionBound.Color", 0x0000FF);
	ExtConfigs::CursorSelectionBound_Color =
		CINI::FAData->GetColor("ExtConfigs", "CursorSelectionBound.Color", 0x3CA03C);
	ExtConfigs::CursorSelectionBound_HeightColor =
		CINI::FAData->GetColor("ExtConfigs", "CursorSelectionBound.HeightIndicatorColor", 0x3C3C3C);
	ExtConfigs::CursorSelectionBound_AutoColor = CINI::FAData->GetBool("ExtConfigs", "CursorSelectionBound.AutoHeightColor");
	ExtConfigs::MultiSelect_ConsiderLAT = CINI::FAData->GetBool("ExtConfigs", "MultiSelect.ConsiderLAT", true);
	ExtConfigs::MultiSelect_Opacity = CINI::FAData->GetSingle("ExtConfigs", "MultiSelect.Opacity", 0.33f);
	ExtConfigs::FillArea_ConsiderLAT = CINI::FAData->GetBool("ExtConfigs", "FillArea.ConsiderLAT", true);
	ExtConfigs::FillArea_ConsiderWater = CINI::FAData->GetBool("ExtConfigs", "FillArea.ConsiderWater", true);
	ExtConfigs::FillArea_ConsiderWholeTile = CINI::FAData->GetBool("ExtConfigs", "FillArea.ConsiderWholeTile", true);
	ExtConfigs::ForceNeutralSpecialColor = CINI::FAData->GetBool("ExtConfigs", "ForceNeutralSpecialColor", true);

	ExtConfigs::DPIAware = CINI::FAData->GetBool("ExtConfigs", "DPIAware");

	ExtConfigs::Waypoint_Color = CINI::FAData->GetColor("ExtConfigs", "Waypoint.Color", 0xFF0000);
	ExtConfigs::Waypoint_Background = CINI::FAData->GetBool("ExtConfigs", "Waypoint.Background");
	ExtConfigs::Waypoint_Background_Color = CINI::FAData->GetColor("ExtConfigs", "Waypoint.Background.Color", 0xFFFFFF);

	ExtConfigs::DeathWeaponRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "DeathWeaponRangeBound.Color", 0x277FFF);
	ExtConfigs::WeaponRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "WeaponRangeBound.Color", 0xFFFF00);
	ExtConfigs::WeaponRangeMinimumBound_Color = CINI::FAData->GetColor("ExtConfigs", "WeaponRangeMinimumBound.Color", 0xC8C800);
	ExtConfigs::SecondaryWeaponRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "SecondaryWeaponRangeBound.Color", 0x82FF00);
	ExtConfigs::SecondaryWeaponRangeMinimumBound_Color = CINI::FAData->GetColor("ExtConfigs", "SecondaryWeaponRangeMinimumBound.Color", 0x64C800);

	ExtConfigs::GapRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "GapRangeBound.Color", 0xFF0000);
	ExtConfigs::SensorsRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "SensorsRangeBound.Color", 0xFF00FF);
	ExtConfigs::CloakRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "CloakRangeBound.Color", 0x0000FF);
	ExtConfigs::PsychicRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "PsychicRangeBound.Color", 0x00FFFF);
	ExtConfigs::GuardRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "GuardRangeBound.Color", 0x00FF00);
	ExtConfigs::SightRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "SightRangeBound.Color", 0xFFFFFF);
	ExtConfigs::DesignatorRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "DesignatorRangeBound.Color", 0x4CB122);
	ExtConfigs::InhibitorRangeBound_Color = CINI::FAData->GetColor("ExtConfigs", "InhibitorRangeBound.Color", 0x302ECC);

	ExtConfigs::WeaponRangeBound_SubjectToElevation = CINI::FAData->GetBool("ExtConfigs", "WeaponRangeBound.SubjectToElevation");

	ExtConfigs::Waypoint_Color = CINI::FAData->GetColor("ExtConfigs", "Waypoint.Color", 0x0000FF);
	ExtConfigs::Waypoint_Background = CINI::FAData->GetBool("ExtConfigs", "Waypoint.Background");
	ExtConfigs::Waypoint_Background_Color = CINI::FAData->GetColor("ExtConfigs", "Waypoint.Background.Color", 0xFFFFFF);

	ExtConfigs::BaseNodeIndex_Color = CINI::FAData->GetColor("ExtConfigs", "BaseNodeIndex.Color", 0x00FFFF);
	ExtConfigs::PlayerLocation_Color = CINI::FAData->GetColor("ExtConfigs", "PlayerLocation.Color", 0x0000FF);
	ExtConfigs::BaseNodeIndex_Background = CINI::FAData->GetBool("ExtConfigs", "BaseNodeIndex.Background");
	ExtConfigs::BaseNodeIndex = CINI::FAData->GetBool("ExtConfigs", "BaseNodeIndex");
	ExtConfigs::BaseNodeIndex_Background_Color = CINI::FAData->GetColor("ExtConfigs", "BaseNodeIndex.Background.Color", 0x3C3C3C);

	ExtConfigs::DisplayColor_Waypoint = CINI::FAData->GetColor("ExtConfigs", "DisplayColor.Waypoint", 0x00FF00);
	ExtConfigs::DisplayColor_Celltag = CINI::FAData->GetColor("ExtConfigs", "DisplayColor.Celltag", 0x0000FF);

	ExtConfigs::Waypoint_Text_ExtraOffset = CINI::FAData->GetPoint("ExtConfigs", "Waypoint.Text.ExtraOffset");

	ExtConfigs::DrawCelltagTranslucent = CINI::FAData->GetBool("ExtConfigs", "DrawCelltagTranslucent");
	ExtConfigs::ExtWaypoints = CINI::FAData->GetBool("ExtConfigs", "ExtWaypoints");
	ExtConfigs::Vera20kPlayerLocations = CINI::FAData->GetBool("ExtConfigs", "Vera20kPlayerLocations");
	ExtConfigs::ExtFacings = CINI::FAData->GetBool("ExtConfigs", "ExtFacings");
	ExtConfigs::ExtTilts = CINI::FAData->GetBool("ExtConfigs", "ExtTilts");
	ExtConfigs::ExtFacings_Drag = CINI::FAData->GetBool("ExtConfigs", "ExtFacings.Drag");
	ExtConfigs::ExtFacings_Scroll = CINI::FAData->GetBool("ExtConfigs", "ExtFacings.Scroll");
	ExtConfigs::ExtFacings_DragPreview = CINI::FAData->GetBool("ExtConfigs", "ExtFacings.DragPreview", true);
	ExtConfigs::SHPVehicle_FacingOffset = CINI::FAData->GetInteger("ExtConfigs", "SHPVehicle.FacingOffset", 1);
	ExtConfigs::ExtVariables = CINI::FAData->GetBool("ExtConfigs", "ExtVariables");
	ExtConfigs::AIRepairDefaultYes = CINI::FAData->GetBool("ExtConfigs", "AIRepairDefaultYes");
	ExtConfigs::AISellableDefaultYes = CINI::FAData->GetBool("ExtConfigs", "AISellableDefaultYes");

	ExtConfigs::OverlayDataLimit = CINI::FAData->GetInteger("ExtConfigs", "OverlayDataLimit", 60);
	ExtConfigs::OverlayDataLimit = std::clamp(ExtConfigs::OverlayDataLimit, 1, 256);
	ExtConfigs::MCP_Enable = CINI::FAData->GetBool("ExtConfigs", "MCP.Enable");
	ExtConfigs::MCP_Port = CINI::FAData->GetInteger("ExtConfigs", "MCP.Port", 19198);
	ExtConfigs::UTF8Support_InferEncoding = CINI::FAData->GetBool("ExtConfigs", "UTF8Support.InferEncoding", true);
	ExtConfigs::UTF8Support_AlwaysSaveAsUTF8 = CINI::FAData->GetBool("ExtConfigs", "UTF8Support.AlwaysSaveAsUTF8");

	ExtConfigs::EnableDarkMode_DimMap = CINI::FAData->GetBool("ExtConfigs", "EnableDarkMode.DimMap");
	ExtConfigs::DisplayObjectsOutside = CINI::FAData->GetBool("ExtConfigs", "DisplayObjectsOutside");
	ExtConfigs::DDrawScalingBilinear = CINI::FAData->GetBool("ExtConfigs", "DDrawScalingBilinear", true);
	ExtConfigs::DDrawScalingBilinear_OnlyShrink = CINI::FAData->GetBool("ExtConfigs", "DDrawScalingBilinear.OnlyShrink");
	ExtConfigs::DirectXRendering_INI = CINI::FAData->GetBool("ExtConfigs", "DirectXRendering", true);
	ExtConfigs::OpenGLRendering_INI = CINI::FAData->GetBool("ExtConfigs", "OpenGLRendering", true);
	ExtConfigs::PreciseDepthCalculation = CINI::FAData->GetBool("ExtConfigs", "PreciseDepthCalculation", true);
	ExtConfigs::HiDPIAwareness_ScaleIsoView = CINI::FAData->GetBool("ExtConfigs", "HiDPIAwareness.ScaleIsoView", true);
	ExtConfigs::HiDPIAwareness = CINI::FAData->GetBool("ExtConfigs", "HiDPIAwareness", true);

	ExtConfigs::LightingPreview_MultUnitColor = CINI::FAData->GetBool("ExtConfigs", "LightingPreview.MultUnitColor");
	ExtConfigs::LightingPreview_TintTileSetBrowserView = CINI::FAData->GetBool("ExtConfigs", "LightingPreview.TintTileSetBrowserView");
	ExtConfigs::TileSetBrowserViewCompactArrange = CINI::FAData->GetBool("ExtConfigs", "TileSetBrowserViewCompactArrange", true);
	ExtConfigs::UseDefaultUnitImage = CINI::FAData->GetBool("ExtConfigs", "UseDefaultUnitImage");
	ExtConfigs::UseDefaultUnitImage_TechnoAttachment = CINI::FAData->GetBool("ExtConfigs", "UseDefaultUnitImage.TechnoAttachment");
	ExtConfigs::UseStrictNewTheater = CINI::FAData->GetBool("ExtConfigs", "UseStrictNewTheater");
	ExtConfigs::DisableDirectoryCheck = CINI::FAData->GetBool("ExtConfigs", "DisableDirectoryCheck");
	ExtConfigs::InGameDisplay_Shadow = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Shadow", true);
	ExtConfigs::InGameDisplay_Shadow_OnGround = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Shadow.OnGround");
	ExtConfigs::InGameDisplay_Deploy = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Deploy", true);
	ExtConfigs::InGameDisplay_Water = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Water", true);
	ExtConfigs::InGameDisplay_Damage = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Damage", true);
	ExtConfigs::InGameDisplay_Hover = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Hover", true);
	ExtConfigs::InGameDisplay_AlphaImage = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.AlphaImage", true);
	ExtConfigs::InGameDisplay_Bridge = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Bridge", true);
	ExtConfigs::InGameDisplay_AnimAdjust = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.AnimAdjust", true);
	ExtConfigs::InGameDisplay_BuildingAnimations = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.BuildingAnimations", false);
	ExtConfigs::InGameDisplay_Cloakable = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.Cloakable");
	ExtConfigs::InGameDisplay_RemapableOverlay = CINI::FAData->GetBool("ExtConfigs", "InGameDisplay.RemapableOverlay");
	ExtConfigs::DisplayBridgeOverlay = CINI::FAData->GetBool("ExtConfigs", "DisplayBridgeOverlay");
	ExtConfigs::FlatToGroundHideExtra = CINI::FAData->GetBool("ExtConfigs", "FlatToGroundHideExtra");
	ExtConfigs::ExtOverlays = CINI::FAData->GetBool("ExtConfigs", "ExtOverlays");
	ExtConfigs::LoadObjectsOnInit = CINI::FAData->GetBool("ExtConfigs", "LoadObjectsOnInit");
	ExtConfigs::DisplayRealHPinTechnoDlg = CINI::FAData->GetBool("ExtConfigs", "DisplayRealHPinTechnoDlg", true);

	ExtConfigs::DistanceRuler_Records = CINI::FAData->GetInteger("ExtConfigs", "DistanceRuler.Records", 5);
	ExtConfigs::DisplayTextSize = CINI::FAData->GetInteger("ExtConfigs", "DisplayTextSize", 18);
	ExtConfigs::TreeViewCameo_Size = CINI::FAData->GetInteger("ExtConfigs", "TreeViewCameo.Size", 32);
	if (ExtConfigs::TreeViewCameo_Size > 64)
		ExtConfigs::TreeViewCameo_Size = 64;
	if (ExtConfigs::TreeViewCameo_Size < 16)
		ExtConfigs::TreeViewCameo_Size = 16;

	ExtConfigs::NewTheaterType = CINI::FAData->GetBool("ExtConfigs", "NewTheaterType", true);
	ExtConfigs::InheritType = CINI::FAData->GetBool("ExtConfigs", "InheritType");
	ExtConfigs::IncludeType = CINI::FAData->GetBool("ExtConfigs", "IncludeType");
	ExtConfigs::SearchCombobox_Waypoint = CINI::FAData->GetBool("ExtConfigs", "SearchCombobox.Waypoint");
	ExtConfigs::SearchCombobox_Disabled = CINI::FAData->GetBool("ExtConfigs", "SearchCombobox.Disabled");
	ExtConfigs::SearchCombobox_AllowNonParams = CINI::FAData->GetBool("ExtConfigs", "SearchCombobox.AllowNonParams", true);

	ExtConfigs::RangeBound_MaxRange = CINI::FAData->GetInteger("ExtConfigs", "RangeBound.MaxRange", 50);
	ExtConfigs::UndoRedoLimit = CINI::FAData->GetInteger("ExtConfigs", "UndoRedoLimit", 64);
	ExtConfigs::UndoRedo_ShiftPlaceTile = CINI::FAData->GetBool("ExtConfigs", "UndoRedo.ShiftPlaceTile", true);
	ExtConfigs::RangeBound_DrawEllipse = CINI::FAData->GetBool("ExtConfigs", "RangeBound.DrawEllipse", true);
	ExtConfigs::UndoRedo_HoldPlaceOverlay = CINI::FAData->GetBool("ExtConfigs", "UndoRedo.HoldPlaceOverlay", true);
	ExtConfigs::UndoRedo_RecordObjects = CINI::FAData->GetBool("ExtConfigs", "UndoRedo.RecordObjects", true);

	ExtConfigs::UseRGBHouseColor = CINI::FAData->GetBool("ExtConfigs", "UseRGBHouseColor");
	ExtConfigs::UnifyHouseColors = CINI::FAData->GetBool("ExtConfigs", "UnifyHouseColors");
	ExtConfigs::INIEditor_IgnoreTeams = CINI::FAData->GetBool("ExtConfigs", "INIEditor.IgnoreTeams");
	// ExtConfigs::StringBufferStackAllocation = CINI::FAData->GetBool("ExtConfigs", "StringBufferStackAllocation", true);

	ExtConfigs::SaveMap_AutoSave = CINI::FAData->GetBool("ExtConfigs", "SaveMap.AutoSave");
	ExtConfigs::SaveMap_AutoSave_Interval = CINI::FAData->GetInteger("ExtConfigs", "SaveMap.AutoSave.Interval", 300);
	ExtConfigs::SaveMap_AutoSave_Interval_Real = CINI::FAData->GetInteger("ExtConfigs", "SaveMap.AutoSave.Interval", 300);
	ExtConfigs::SaveMap_AutoSave_MaxCount = CINI::FAData->GetInteger("ExtConfigs", "SaveMap.AutoSave.MaxCount", 10);
	if (ExtConfigs::SaveMap_AutoSave_Interval < 30)
	{
		ExtConfigs::SaveMap_AutoSave_Interval_Real = 30;
		ExtConfigs::SaveMap_AutoSave_Interval = 30;
	}

	ExtConfigs::DisableLuaConsoleSafetyCheck = CINI::FAData->GetBool("ExtConfigs", "DisableLuaConsoleSafetyCheck");
	ExtConfigs::SaveMap_FileEncodingComment = CINI::FAData->GetBool("ExtConfigs", "SaveMap.FileEncodingComment");
	ExtConfigs::SaveMap_OnlySaveMAP = CINI::FAData->GetBool("ExtConfigs", "SaveMap.OnlySaveMAP");
	ExtConfigs::SaveMap_KeepComments = CINI::FAData->GetBool("ExtConfigs", "SaveMap.KeepComments");
	ExtConfigs::SaveMap_PreserveINISorting = CINI::FAData->GetBool("ExtConfigs", "SaveMap.PreserveINISorting");
	ExtConfigs::SaveMap_AdaptiveSorting = CINI::FAData->GetBool("ExtConfigs", "SaveMap.AdaptiveSorting");

	// ExtConfigs::SaveMap_MultiPlayOnlySaveYRM = CINI::FAData->GetBool("ExtConfigs", "SaveMap.OnlySaveYRM.MultiPlay");
	// ExtConfigs::SaveMap_SinglePlayOnlySaveMAP = CINI::FAData->GetBool("ExtConfigs", "SaveMap.OnlySaveMAP.SinglePlay");
	ExtConfigs::SaveMap_DefaultPreviewOptionMP = CINI::FAData->GetInteger("ExtConfigs", "SaveMap.DefaultPreviewOptionMP", 0);
	ExtConfigs::SaveMap_DefaultPreviewOptionSP = CINI::FAData->GetInteger("ExtConfigs", "SaveMap.DefaultPreviewOptionSP", 1);

	ExtConfigs::VerticalLayout = CINI::FAData->GetBool("ExtConfigs", "VerticalLayout");
	ExtConfigs::TileSetBrowserFloating = CINI::FAData->GetBool("ExtConfigs", "TileSetBrowserFloating");
	ExtConfigs::TileSetBrowserMultiLineTabs = CINI::FAData->GetBool("ExtConfigs", "TileSetBrowserMultiLineTabs");
	ExtConfigs::ViewObjectsFloating = CINI::FAData->GetBool("ExtConfigs", "ViewObjectsFloating");

	ExtConfigs::RecentFileLimit = std::clamp(CINI::FAData->GetInteger("ExtConfigs", "RecentFileLimit"), 4, 9);

	ExtConfigs::MultiSelectionColor = CINI::FAData->GetColor("ExtConfigs", "MultiSelectionColor", 0x00FF00);
	ExtConfigs::TerrainGeneratorColor = CINI::FAData->GetColor("ExtConfigs", "TerrainGeneratorColor", 0x00FFFF);
	ExtConfigs::DistanceRuler_Color = CINI::FAData->GetColor("ExtConfigs", "DistanceRuler.Color", 0x0000FF);
	ExtConfigs::MultiSelectionShiftDeselect = CINI::FAData->GetBool("ExtConfigs", "MultiSelectionShiftDeselect");
	ExtConfigs::ExtMixLoader = CINI::FAData->GetBool("ExtConfigs", "ExtMixLoader", true);

	ExtConfigs::RandomTerrainObjects = CINI::FAData->GetBool("ExtConfigs", "RandomTerrainObjects");

	ExtConfigs::MaxVoxelFacing = CINI::FAData->GetInteger("ExtConfigs", "MaxVoxelFacing", 8);
	ExtConfigs::MaxVoxelFacing = std::clamp(
		1 << (std::bit_width(ExtConfigs::MaxVoxelFacing) - 1), 8, 256);
	// Disable it for now
	ExtConfigs::MaxVoxelFacing = 8;

	ExtConfigs::DDrawInVideoMem = CINI::FAData->GetBool("ExtConfigs", "DDrawInVideoMem", true);
	ExtConfigs::DDrawEmulation = CINI::FAData->GetBool("ExtConfigs", "DDrawEmulation");
	ExtConfigs::SecondScreenSupport_INI = CINI::FAData->GetBool("ExtConfigs", "SecondScreenSupport", true);

	ExtConfigs::NoHouseNameTranslation = CINI::FAData->GetBool("ExtConfigs", "NoHouseNameTranslation");
	ExtConfigs::BetterHouseNameTranslation = CINI::FAData->GetBool("ExtConfigs", "BetterHouseNameTranslation");

	ExtConfigs::EnableMultiSelection = true; // CINI::FAData->GetBool("ExtConfigs", "EnableMultiSelection");

	ExtConfigs::StrictExceptionFilter = CINI::FAData->GetBool("ExtConfigs", "StrictExceptionFilter");
	ExtConfigs::ExtendedValidationNoError = CINI::FAData->GetBool("ExtConfigs", "ExtendedValidationNoError");
	ExtConfigs::HideNoRubbleBuilding = CINI::FAData->GetBool("ExtConfigs", "HideNoRubbleBuilding");

	ExtConfigs::PlayerAtXForTechnos = CINI::FAData->GetBool("ExtConfigs", "PlayerAtXForTechnos");
	ExtConfigs::PlayerAtXForTriggers = CINI::FAData->GetBool("ExtConfigs", "PlayerAtXForTriggers");
	ExtConfigs::FileWatcher = CINI::FAData->GetBool("ExtConfigs", "FileWatcher", true);
	ExtConfigs::LoadRA2MixFilesOnly = CINI::FAData->GetBool("ExtConfigs", "LoadRA2MixFilesOnly");
	ExtConfigs::InfantrySubCell_GameDefault = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.GameDefault");
	ExtConfigs::InfantrySubCell_Edit = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.Edit");
	ExtConfigs::InfantrySubCell_Edit_Single = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.Edit.Single");
	ExtConfigs::InfantrySubCell_Edit_Drag = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.Edit.Drag");
	ExtConfigs::InfantrySubCell_Edit_Place = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.Edit.Place");
	ExtConfigs::InfantrySubCell_Edit_FixCenter = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.Edit.FixCenter");
	ExtConfigs::InfantrySubCell_OccupationBits = CINI::FAData->GetBool("ExtConfigs", "InfantrySubCell.OccupationBits");
	ExtConfigs::PlaceStructureOverlappingCheck = CINI::FAData->GetBool("ExtConfigs", "PlaceStructure.OverlappingCheck", true);
	ExtConfigs::PlaceStructureUpgrades = CINI::FAData->GetBool("ExtConfigs", "PlaceStructure.AutoUpgrade");
	ExtConfigs::PlaceStructureUpgradeStrength = CINI::FAData->GetBool("ExtConfigs", "PlaceStructure.UpgradeStrength");
	ExtConfigs::PlaceStructurePlaceUpgrade = CINI::FAData->GetBool("ExtConfigs", "PlaceStructure.PlaceUpgrade");
	ExtConfigs::PlaceTileSkipHide = CINI::FAData->GetBool("ExtConfigs", "PlaceTileSkipHide");
	ExtConfigs::EnableVeinholeLogic = CINI::FAData->GetBool("ExtConfigs", "EnableVeinholeLogic");
	ExtConfigs::ReloadGameFromMapFolder = CINI::FAData->GetBool("ExtConfigs", "ReloadGameFromMapFolder");
	ExtConfigs::ReloadIniWhenOpeningMap = CINI::FAData->GetBool("ExtConfigs", "ReloadIniWhenOpeningMap");
	ExtConfigs::LoadGameFromMapFolder_OnInit = CINI::FAData->GetBool("ExtConfigs", "LoadGameFromMapFolder.OnInit");
	// ExtConfigs::ArtImageSwap = CINI::FAData->GetBool("ExtConfigs", "ArtImageSwap");
	ExtConfigs::ExtraRaiseGroundTerrainSupport = CINI::FAData->GetBool("ExtConfigs", "ExtraRaiseGroundTerrainSupport");
	ExtConfigs::AresIniCompatibility = CINI::FAData->GetBool("ExtConfigs", "AresIniCompatibility");
	ExtConfigs::PhobosNumberParsing = CINI::FAData->GetBool("ExtConfigs", "PhobosNumberParsing");
	ExtConfigs::AresRegistryOrder = CINI::FAData->GetBool("ExtConfigs", "AresRegistryOrder");
	ExtConfigs::PhobosDefaultProjectile = CINI::FAData->GetBool("ExtConfigs", "PhobosDefaultProjectile");
	ExtConfigs::AresMixOrder = CINI::FAData->GetBool("ExtConfigs", "AresMixOrder");
	ExtConfigs::SaveMaps_BetterMapPreview = CINI::FAData->GetBool("ExtConfigs", "SaveMap.BetterMapPreview");
	ExtConfigs::ShowMapBoundInMiniMap = CINI::FAData->GetBool("ExtConfigs", "ShowMapBoundInMiniMap");

	ExtConfigs::SkipBrushSizeChangeOnTools = CINI::FAData->GetBool("ExtConfigs", "SkipBrushSizeChangeOnTools");
	ExtConfigs::RecordBrushSizeHistory = CINI::FAData->GetBool("ExtConfigs", "RecordBrushSizeHistory");
	CIsoViewExt::ScaledMax = CINI::FAData->GetDouble("ExtConfigs", "DDrawScalingMaximum", 1.5);
	if (CIsoViewExt::ScaledMax < 1.0)
		CIsoViewExt::ScaledMax = 1.0;

	auto infantry = STDHelpers::SplitString(CINI::FAData->GetString("ExtConfigs", "DefaultInfantryProperty",
																	"House,ID,256,X,Y,Subcell,Guard,64,None,0,-1,0,0,0"),
											13);
	ExtConfigs::DefaultInfantryProperty.Health = infantry[2];
	ExtConfigs::DefaultInfantryProperty.Status = infantry[6];
	ExtConfigs::DefaultInfantryProperty.Facing = infantry[7];
	ExtConfigs::DefaultInfantryProperty.Tag = infantry[8];
	ExtConfigs::DefaultInfantryProperty.VeterancyPercentage = infantry[9];
	ExtConfigs::DefaultInfantryProperty.Group = infantry[10];
	ExtConfigs::DefaultInfantryProperty.IsAboveGround = infantry[11];
	ExtConfigs::DefaultInfantryProperty.AutoNORecruitType = infantry[12];
	ExtConfigs::DefaultInfantryProperty.AutoYESRecruitType = infantry[13];

	auto unit = STDHelpers::SplitString(CINI::FAData->GetString("ExtConfigs", "DefaultUnitProperty",
																"House,ID,256,X,Y,64,Guard,None,0,-1,0,-1,0,0"),
										13);
	ExtConfigs::DefaultUnitProperty.Health = unit[2];
	ExtConfigs::DefaultUnitProperty.Facing = unit[5];
	ExtConfigs::DefaultUnitProperty.Status = unit[6];
	ExtConfigs::DefaultUnitProperty.Tag = unit[7];
	ExtConfigs::DefaultUnitProperty.VeterancyPercentage = unit[8];
	ExtConfigs::DefaultUnitProperty.Group = unit[9];
	ExtConfigs::DefaultUnitProperty.IsAboveGround = unit[10];
	ExtConfigs::DefaultUnitProperty.FollowsIndex = unit[11];
	ExtConfigs::DefaultUnitProperty.AutoNORecruitType = unit[12];
	ExtConfigs::DefaultUnitProperty.AutoYESRecruitType = unit[13];

	auto aircraft = STDHelpers::SplitString(CINI::FAData->GetString("ExtConfigs", "DefaultAircraftProperty",
																	"House,ID,256,X,Y,64,Guard,None,0,-1,0,0"),
											11);
	ExtConfigs::DefaultAircraftProperty.Health = aircraft[2];
	ExtConfigs::DefaultAircraftProperty.Facing = aircraft[5];
	ExtConfigs::DefaultAircraftProperty.Status = aircraft[6];
	ExtConfigs::DefaultAircraftProperty.Tag = aircraft[7];
	ExtConfigs::DefaultAircraftProperty.VeterancyPercentage = aircraft[8];
	ExtConfigs::DefaultAircraftProperty.Group = aircraft[9];
	ExtConfigs::DefaultAircraftProperty.AutoNORecruitType = aircraft[10];
	ExtConfigs::DefaultAircraftProperty.AutoYESRecruitType = aircraft[11];

	auto building = STDHelpers::SplitString(CINI::FAData->GetString("ExtConfigs", "DefaultBuildingProperty",
																	"House,ID,256,X,Y,0,None,0,0,1,0,0,None,None,None,1,0"),
											16);
	ExtConfigs::DefaultBuildingProperty.Health = building[2];
	ExtConfigs::DefaultBuildingProperty.Facing = building[5];
	ExtConfigs::DefaultBuildingProperty.Tag = building[6];
	ExtConfigs::DefaultBuildingProperty.AISellable = building[7];
	ExtConfigs::DefaultBuildingProperty.AIRebuildable = building[8];
	ExtConfigs::DefaultBuildingProperty.PoweredOn = building[9];
	ExtConfigs::DefaultBuildingProperty.Upgrades = building[10];
	ExtConfigs::DefaultBuildingProperty.SpotLight = building[11];
	ExtConfigs::DefaultBuildingProperty.Upgrade1 = building[12];
	ExtConfigs::DefaultBuildingProperty.Upgrade2 = building[13];
	ExtConfigs::DefaultBuildingProperty.Upgrade3 = building[14];
	ExtConfigs::DefaultBuildingProperty.AIRepairable = building[15];
	ExtConfigs::DefaultBuildingProperty.Nominal = building[16];

	// Initialize per-type placement facings on a preset grid (step depends on ExtFacings;
	// infantry always stays at 8 directions => step 32). Snapping to the nearest preset so
	// values changed at runtime by the mouse wheel stay valid.
	{
		auto SnapFacing = [](const ppmfc::CString& str, int step) -> int
		{
			int v = atoi(str);
			v = ((v + step / 2) / step) * step;
			v %= 256;
			if (v < 0)
				v += 256;
			return v;
		};
		const int step = ExtConfigs::ExtFacings_Scroll ? 8 : 32;
		CIsoViewExt::AutoPropertyBrushFacing[0] = SnapFacing(ExtConfigs::DefaultAircraftProperty.Facing, step);
		CIsoViewExt::AutoPropertyBrushFacing[1] = SnapFacing(ExtConfigs::DefaultBuildingProperty.Facing, step);
		CIsoViewExt::AutoPropertyBrushFacing[2] = SnapFacing(ExtConfigs::DefaultInfantryProperty.Facing, 32);
		CIsoViewExt::AutoPropertyBrushFacing[3] = SnapFacing(ExtConfigs::DefaultUnitProperty.Facing, step);
	}

	auto formats = STDHelpers::SplitString(CINI::FAData->GetString("ExtConfigs", "SupportedFormats", "map,mpr,yrm,mmx,yro"));
	for (auto &f : formats)
	{
		f.MakeLower();
		ExtConfigs::SupportedFormats[f] = false;
	}

	ExtConfigs::InitializeMap = false;
	ExtConfigs::TestNotLoaded = false;

	ExtConfigs::UpdateOptionTranslations();

	CINI fa2;
	std::string path;
	path = CFinalSunAppExt::ExePathExt;
	path += "\\FinalAlert.ini";
	fa2.ClearAndLoad(path.c_str());

	for (const auto &opt : ExtConfigs::Options)
	{
		if (!opt.IniKey.IsEmpty())
			*opt.Value = fa2.GetBool("Options", opt.IniKey, *opt.Value);
	}


	// Only migrate legacy profiles. A length check alone must not enable byte trimming.
	const auto missing = [&](const char* key) {
		return fa2.GetString("Options", key).IsEmpty() && CINI::FAData->GetString("ExtConfigs", key).IsEmpty();
	};
	const bool legacyAres = ExtConfigs::AllowIncludes ? !ExtConfigs::IncludeType :
		ExtConfigs::AllowInherits && !ExtConfigs::InheritType;
	if (missing("AresRegistryOrder"))
	{
		ExtConfigs::AresRegistryOrder = legacyAres;
		WritePrivateProfileStringA("Options", "AresRegistryOrder", legacyAres ? "yes" : "no", path.c_str());
	}
	if (missing("PhobosNumberParsing"))
	{
		ExtConfigs::PhobosNumberParsing = !legacyAres && (ExtConfigs::AllowIncludes || ExtConfigs::AllowInherits);
		WritePrivateProfileStringA("Options", "PhobosNumberParsing", ExtConfigs::PhobosNumberParsing ? "yes" : "no", path.c_str());
	}
	if (fa2.GetString("Options", "AresIniCompatibility").IsEmpty() &&
		((missing("AresIniCompatibility") && legacyAres) ||
		fa2.GetBool("Options", "ExtendedValidationAres", CINI::FAData->GetBool("ExtConfigs", "ExtendedValidationAres"))))
	{
		auto prompt = Translations::TranslateOrDefault("Options.AresIniMigration", "Combine Ares duplicate lookup, string trimming and length checks? Enabling this can truncate Chinese references. No selects standard lookup and length checks.");
		ExtConfigs::AresIniCompatibility = MessageBoxA(nullptr, prompt, "FA2sp", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES;
		WritePrivateProfileStringA("Options", "AresIniCompatibility", ExtConfigs::AresIniCompatibility ? "yes" : "no", path.c_str());
	}

	CINIExt::SetKeepSectionSorting(ExtConfigs::SaveMap_PreserveINISorting);
	CINIExt::SetAdaptiveSorting(ExtConfigs::SaveMap_AdaptiveSorting);

	CTileSetBrowserFrameExt::TileSetBrowserViewScaledFactor = fa2.GetDouble("UserInterface", "TileSetBrowserViewScaledFactor", 1.0);
	CTileSetBrowserFrameExt::OverlayBrowserViewScaledFactor = fa2.GetDouble("UserInterface", "OverlayBrowserViewScaledFactor", 1.0);
	CTileSetBrowserFrameExt::GridObjectViewerScaledFactor = fa2.GetDouble("UserInterface", "GridObjectViewerScaledFactor", 1.0);

	CIsoViewExt::PasteShowOutline = ExtConfigs::PasteShowOutlineDefault;

	TheaterHelpers::InitTheaterSuffix();

	ExtConfigs::SecondScreenSupport =
		ExtConfigs::SecondScreenSupport_INI && (GetSystemMetrics(SM_CMONITORS) > 1);

	ExtConfigs::OpenGLRendering = ExtConfigs::OpenGLRendering_INI;
	ExtConfigs::DirectXRendering = ExtConfigs::DirectXRendering_INI;
	if (ExtConfigs::DirectXRendering)
	{
		ExtConfigs::SecondScreenSupport = true;
		ExtConfigs::DisplayTextSize -= 2;
	}

	ExtConfigs::IsoViewWidthPercentage = fa2.GetDouble("UserInterface", "IsoViewWidthPercentage", 0.625f);
	ExtConfigs::IsoViewHeightPercentage = fa2.GetDouble("UserInterface", "IsoViewHeightPercentage", 0.5f);
}

void ExtConfigs::UpdateOptionTranslations()
{
	ExtConfigs::Options.clear();

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DirectXRendering", "Enable GPU-Accelerated Rendering (Recommended)"),
		.IniKey = "DirectXRendering",
		.Value = &ExtConfigs::DirectXRendering_INI,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.OpenGLRendering", "Set graphics API (Y = OpenGL 3.3, N = Direct3D 11)"),
		.IniKey = "OpenGLRendering",
		.Value = &ExtConfigs::OpenGLRendering_INI,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	// MCP Server
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.MCP.Enable", "Enable MCP Server for LLMs"),
		.IniKey = "MCP.Enable",
		.Value = &ExtConfigs::MCP_Enable,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	// Editor Interface and Behavior
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.VerticalLayout", "Move tile browser to right"),
		.IniKey = "VerticalLayout",
		.Value = &ExtConfigs::VerticalLayout,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ViewObjectsFloating", "Object browser as floating window"),
		.IniKey = "ViewObjectsFloating",
		.Value = &ExtConfigs::ViewObjectsFloating,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.TileSetBrowserFloating", "Tile browser as floating window"),
		.IniKey = "TileSetBrowserFloating",
		.Value = &ExtConfigs::TileSetBrowserFloating,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.EnableDarkMode", "Enable dark mode (requires Auto-switch dark mode to be disabled)"),
		.IniKey = "EnableDarkMode",
		.Value = &ExtConfigs::EnableDarkMode_Init,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AutoDarkMode", "Auto-switch dark mode by system setting or time"),
		.IniKey = "AutoDarkMode",
		.Value = &ExtConfigs::AutoDarkMode,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.EnableDarkMode.DimMap", "make map view dim in drak mode"),
		.IniKey = "EnableDarkMode.DimMap",
		.Value = &ExtConfigs::EnableDarkMode_DimMap,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.HiDPIAwareness", "Enable high-DPI awareness"),
		.IniKey = "HiDPIAwareness",
		.Value = &ExtConfigs::HiDPIAwareness,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.HiDPIAwareness.ScaleIsoView", "Match IsoView default zoom to system scaling when high-DPI awareness is enabled"),
		.IniKey = "HiDPIAwareness.ScaleIsoView",
		.Value = &ExtConfigs::HiDPIAwareness_ScaleIsoView,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.TutorialTexts.Viewer", "Open CSF Editor when editing CSF params in Trigger editor"),
		.IniKey = "TutorialTexts.Viewer",
		.Value = &ExtConfigs::TutorialTexts_Viewer,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.CloneWithOrderedID", "Clone triggers (teams) with increasing number instead of 'Clone'"),
		.IniKey = "CloneWithOrderedID",
		.Value = &ExtConfigs::CloneWithOrderedID,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ConfirmDelete.SubEntries", "Ask for confirmation when deleting sub-entries of triggers/scripts, etc."),
		.IniKey = "ConfirmDelete.SubEntries",
		.Value = &ExtConfigs::ConfirmDeleteSubEntries,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UseSequentialIndexing", "Always assign the next incremental index when creating triggers and teams"),
		.IniKey = "UseSequentialIndexing",
		.Value = &ExtConfigs::UseSequentialIndexing,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UseSeparateIndexing", "Assign independent suffixes to different types (triggers, teams...)"),
		.IniKey = "UseSeparateIndexing",
		.Value = &ExtConfigs::UseSeparateIndexing,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AdjustDropdownWidth", "Auto-adjust label width for editors"),
		.IniKey = "AdjustDropdownWidth",
		.Value = &ExtConfigs::AdjustDropdownWidth,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DisplayTriggerEnableInfo", "Display whether triggers are disabled in the dropdown menu"),
		.IniKey = "DisplayTriggerEnableInfo",
		.Value = &ExtConfigs::DisplayTriggerEnableInfo,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AttachedTriggerIsSelfCheck", "Check whether attached trigger is itself"),
		.IniKey = "AttachedTriggerIsSelfCheck",
		.Value = &ExtConfigs::AttachedTriggerIsSelfCheck,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SearchCombobox.Disabled", "Disable automatic search for dropdown menus; search only when pressing Enter"),
		.IniKey = "SearchCombobox.Disabled",
		.Value = &ExtConfigs::SearchCombobox_Disabled,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SearchCombobox.Waypoint", "Automatically perform search when editing waypoint params"),
		.IniKey = "SearchCombobox.Waypoint",
		.Value = &ExtConfigs::SearchCombobox_Waypoint,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SearchCombobox.AllowNonParams", "Allow automatic search for non-parameter dropdown menus"),
		.IniKey = "SearchCombobox.AllowNonParams",
		.Value = &ExtConfigs::SearchCombobox_AllowNonParams,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DisableLuaConsoleSafetyCheck", "Disable Lua console safety check"),
		.IniKey = "DisableLuaConsoleSafetyCheck",
		.Value = &ExtConfigs::DisableLuaConsoleSafetyCheck,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DisplayRealHPinTechnoDlg", "Display real HP in techno dialogs"),
		.IniKey = "DisplayRealHPinTechnoDlg",
		.Value = &ExtConfigs::DisplayRealHPinTechnoDlg,
		.Type = ExtConfigs::SpecialOptionType::None});

	// Object Browser Settings
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ObjectBrowser.SafeHouses", "Block invalid houses"),
		.IniKey = "ObjectBrowser.SafeHouses",
		.Value = &ExtConfigs::ObjectBrowser_SafeHouses,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectBrowser});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ObjectBrowser.Foundation", "Group buildings by foundation"),
		.IniKey = "ObjectBrowser.Foundation",
		.Value = &ExtConfigs::ObjectBrowser_Foundation,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectBrowser});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ObjectBrowser.Ore.RandomPlacement", "Random choose ores when placing"),
		.IniKey = "ObjectBrowser.Ore.RandomPlacement",
		.Value = &ExtConfigs::ObjectBrowser_Ore_RandomPlacement,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ObjectBrowser.Ore.ExtraSupport", "Support vinifera and aboreus ores"),
		.IniKey = "ObjectBrowser.Ore.ExtraSupport",
		.Value = &ExtConfigs::ObjectBrowser_Ore_ExtraSupport,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectBrowser});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.GridObjectViewer.LoadEditorCategory", "Classify objects in the object viewer based on their EditCategory"),
		.IniKey = "GridObjectViewer.LoadEditorCategory",
		.Value = &ExtConfigs::GridObjectViewer_LoadEditorCategory,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectViewer});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.GridObjectViewer.LoadForceSides", "Classify objects in the object viewer based on their ForceSides"),
		.IniKey = "GridObjectViewer.LoadForceSides",
		.Value = &ExtConfigs::GridObjectViewer_LoadForceSides,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectViewer});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.GridObjectViewer.LoadObjectBrowserCategory", "Classify smudges/terrains/overlays in the object viewer based on their ObjectBrowser group"),
		.IniKey = "GridObjectViewer.LoadObjectBrowserCategory",
		.Value = &ExtConfigs::GridObjectViewer_LoadObjectBrowserCategory,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectViewer});
		
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.TileSetBrowserMultiLineTabs", "Display tile browser tabs in multiple rows"),
		.IniKey = "TileSetBrowserMultiLineTabs",
		.Value = &ExtConfigs::TileSetBrowserMultiLineTabs,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	// Map Display and Rendering
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Shadow", "Load and show shadows"),
		.IniKey = "InGameDisplay.Shadow",
		.Value = &ExtConfigs::InGameDisplay_Shadow,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Shadow.OnGround", "Display voxel shadow on the ground instead of bottom"),
		.IniKey = "InGameDisplay.Shadow.OnGround",
		.Value = &ExtConfigs::InGameDisplay_Shadow_OnGround,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Deploy", "Load and show deploy-swap images"),
		.IniKey = "InGameDisplay.Deploy",
		.Value = &ExtConfigs::InGameDisplay_Deploy,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Water", "Load and show water-swap images"),
		.IniKey = "InGameDisplay.Water",
		.Value = &ExtConfigs::InGameDisplay_Water,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Damage", "Load and show damage-swap images (Phobos B47+)"),
		.IniKey = "InGameDisplay.Damage",
		.Value = &ExtConfigs::InGameDisplay_Damage,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.AlphaImage", "Load and show AlphaImage"),
		.IniKey = "InGameDisplay.AlphaImage",
		.Value = &ExtConfigs::InGameDisplay_AlphaImage,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Hover", "Display hovering units higher"),
		.IniKey = "InGameDisplay.Hover",
		.Value = &ExtConfigs::InGameDisplay_Hover,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Bridge", "Display on-bridge units higher"),
		.IniKey = "InGameDisplay.Bridge",
		.Value = &ExtConfigs::InGameDisplay_Bridge,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.AnimAdjust", "Adjust building animation layer, may not be consistent with in-game"),
		.IniKey = "InGameDisplay.AnimAdjust",
		.Value = &ExtConfigs::InGameDisplay_AnimAdjust,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.BuildingAnimations", "Show a random still frame for each building animation"),
		.IniKey = "InGameDisplay.BuildingAnimations",
		.Value = &ExtConfigs::InGameDisplay_BuildingAnimations,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.Cloakable", "Display cloakable units translucently"),
		.IniKey = "InGameDisplay.Cloakable",
		.Value = &ExtConfigs::InGameDisplay_Cloakable,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InGameDisplay.RemapableOverlay", "Display remapble colors of overlays"),
		.IniKey = "InGameDisplay.RemapableOverlay",
		.Value = &ExtConfigs::InGameDisplay_RemapableOverlay,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DisplayBridgeOverlay", "Display invisible bridge overlays in numbers"),
		.IniKey = "DisplayBridgeOverlay",
		.Value = &ExtConfigs::DisplayBridgeOverlay,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UseDefaultUnitImage", "Display default images for vehicles, infantry, aircraft without images"),
		.IniKey = "UseDefaultUnitImage",
		.Value = &ExtConfigs::UseDefaultUnitImage,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UseDefaultUnitImage.TechnoAttachment", "Display default images for techno attachments without images"),
		.IniKey = "UseDefaultUnitImage.TechnoAttachment",
		.Value = &ExtConfigs::UseDefaultUnitImage_TechnoAttachment,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.FlatToGroundHideExtra", "Hide extra image when flat-to-ground is enabled"),
		.IniKey = "FlatToGroundHideExtra",
		.Value = &ExtConfigs::FlatToGroundHideExtra,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DisplayObjectsOutside", "Display objects outside map"),
		.IniKey = "DisplayObjectsOutside",
		.Value = &ExtConfigs::DisplayObjectsOutside,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ShowMapBoundInMiniMap", "Show map bound in mini-map"),
		.IniKey = "ShowMapBoundInMiniMap",
		.Value = &ExtConfigs::ShowMapBoundInMiniMap,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.Waypoint.Background", "Draw background for waypoint texts"),
		.IniKey = "Waypoint.Background",
		.Value = &ExtConfigs::Waypoint_Background,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.BaseNodeIndex.Background", "Draw background for base node texts"),
		.IniKey = "BaseNodeIndex.Background",
		.Value = &ExtConfigs::BaseNodeIndex_Background,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DrawCelltagTranslucent", "Draw Celltags translucently"),
		.IniKey = "DrawCelltagTranslucent",
		.Value = &ExtConfigs::DrawCelltagTranslucent,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ForceNeutralSpecialColor", "Force Neutral and Special houses to use the light gray color in skirmish"),
		.IniKey = "ForceNeutralSpecialColor",
		.Value = &ExtConfigs::ForceNeutralSpecialColor,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UnifyHouseColors", "Map house color variants to their corresponding solid colors"),
		.IniKey = "UnifyHouseColors",
		.Value = &ExtConfigs::UnifyHouseColors,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.RandomTerrainObjects", "Show all terrain objects in random tree dialog"),
		.IniKey = "RandomTerrainObjects",
		.Value = &ExtConfigs::RandomTerrainObjects,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.LightingPreview.MultUnitColor", "Mult unit color when using 'Normal' lighting"),
		.IniKey = "LightingPreview.MultUnitColor",
		.Value = &ExtConfigs::LightingPreview_MultUnitColor,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.LightingPreview.TintTileSetBrowserView", "Mult tile set browser images when changing lighting"),
		.IniKey = "LightingPreview.TintTileSetBrowserView",
		.Value = &ExtConfigs::LightingPreview_TintTileSetBrowserView,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.TileSetBrowserViewCompactArrange", "Make the arrangement of images in tileset browser more compact"),
		.IniKey = "TileSetBrowserViewCompactArrange",
		.Value = &ExtConfigs::TileSetBrowserViewCompactArrange,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.CursorSelectionBound.AutoHeightColor", "Adjust cursor color by height"),
		.IniKey = "CursorSelectionBound.AutoHeightColor",
		.Value = &ExtConfigs::CursorSelectionBound_AutoColor,
		.Type = ExtConfigs::SpecialOptionType::None});

	// Map Saving and File Management
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UTF8Support.InferEncoding", "Auto-infer encoding when loading ini and map files"),
		.IniKey = "UTF8Support.InferEncoding",
		.Value = &ExtConfigs::UTF8Support_InferEncoding,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UTF8Support.AlwaysSaveAsUTF8", "Always save maps in UTF8 encoding"),
		.IniKey = "UTF8Support.AlwaysSaveAsUTF8",
		.Value = &ExtConfigs::UTF8Support_AlwaysSaveAsUTF8,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.AutoSave", "Auto-save map"),
		.IniKey = "SaveMap.AutoSave",
		.Value = &ExtConfigs::SaveMap_AutoSave,
		.Type = ExtConfigs::SpecialOptionType::SaveMap_Timer});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.OnlySaveMAP", "Only save map in .map format"),
		.IniKey = "SaveMap.OnlySaveMAP",
		.Value = &ExtConfigs::SaveMap_OnlySaveMAP,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.BetterMapPreview", "Generate better map preview for MP maps"),
		.IniKey = "SaveMap.BetterMapPreview",
		.Value = &ExtConfigs::SaveMaps_BetterMapPreview,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.FileEncodingComment", "Add file encoding comment in the beginning of map"),
		.IniKey = "SaveMap.FileEncodingComment",
		.Value = &ExtConfigs::SaveMap_FileEncodingComment,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.KeepComments", "Keep existing map comments"),
		.IniKey = "SaveMap.KeepComments",
		.Value = &ExtConfigs::SaveMap_KeepComments,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.PreserveINISorting", "Preserve existing INI section sorting when saving"),
		.IniKey = "SaveMap.PreserveINISorting",
		.Value = &ExtConfigs::SaveMap_PreserveINISorting,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SaveMap.AdaptiveSorting", "Adaptive INI key sorting when saving"),
		.IniKey = "SaveMap.AdaptiveSorting",
		.Value = &ExtConfigs::SaveMap_AdaptiveSorting,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.FileWatcher", "Enable file watcher"),
		.IniKey = "FileWatcher",
		.Value = &ExtConfigs::FileWatcher,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ReloadGameFromMapFolder", "Reload game resources from map folder"),
		.IniKey = "ReloadGameFromMapFolder",
		.Value = &ExtConfigs::ReloadGameFromMapFolder,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ReloadIniWhenOpeningMap", "Reload game INIs when opening map file"),
		.IniKey = "ReloadIniWhenOpeningMap",
		.Value = &ExtConfigs::ReloadIniWhenOpeningMap,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.LoadGameFromMapFolder.OnInit", "Load game resources from map folder when directly open map"),
		.IniKey = "LoadGameFromMapFolder.OnInit",
		.Value = &ExtConfigs::LoadGameFromMapFolder_OnInit,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SkipTipsOfTheDay", "Skip tips of the day"),
		.IniKey = "SkipTipsOfTheDay",
		.Value = &ExtConfigs::SkipTipsOfTheDay,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SkipBrushSizeChangeOnTools", "Skip brush size change when changing tools"),
		.IniKey = "SkipBrushSizeChangeOnTools",
		.Value = &ExtConfigs::SkipBrushSizeChangeOnTools,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.RecordBrushSizeHistory", "Remember brush sizes for mouse commands"),
		.IniKey = "RecordBrushSizeHistory",
		.Value = &ExtConfigs::RecordBrushSizeHistory,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PasteShowOutline", "The default value of showing outline when pasting"),
		.IniKey = "PasteShowOutline",
		.Value = &ExtConfigs::PasteShowOutlineDefault,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlaceTileSkipHide", "Skip hidden tiles when placing tiles"),
		.IniKey = "PlaceTileSkipHide",
		.Value = &ExtConfigs::PlaceTileSkipHide,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.EnableVeinholeLogic", "Enable veinhole logic"),
		.IniKey = "EnableVeinholeLogic",
		.Value = &ExtConfigs::EnableVeinholeLogic,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.INIEditor.IgnoreTeams", "Ignore team sections in INI editor"),
		.IniKey = "INIEditor.IgnoreTeams",
		.Value = &ExtConfigs::INIEditor_IgnoreTeams,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.FillArea.ConsiderLAT", "Also fill LAT tiles when ctrl-filling areas"),
		.IniKey = "FillArea.ConsiderLAT",
		.Value = &ExtConfigs::FillArea_ConsiderLAT,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.FillArea.ConsiderWater", "Consider all water tiles the same when ctrl-filling areas"),
		.IniKey = "FillArea.ConsiderWater",
		.Value = &ExtConfigs::FillArea_ConsiderWater,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.FillArea.ConsiderWholeTile", "Consider sub tile blocks as identical when ctrl-filling areas"),
		.IniKey = "FillArea.ConsiderWholeTile",
		.Value = &ExtConfigs::FillArea_ConsiderWholeTile,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UndoRedo.ShiftPlaceTile", "Only record one history when shift placing tiles"),
		.IniKey = "UndoRedo.ShiftPlaceTile",
		.Value = &ExtConfigs::UndoRedo_ShiftPlaceTile,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UndoRedo.HoldPlaceOverlay", "Only record one history when shift placing overlays"),
		.IniKey = "UndoRedo.HoldPlaceOverlay",
		.Value = &ExtConfigs::UndoRedo_HoldPlaceOverlay,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UndoRedo.RecordObjects", "Record editing history of objects"),
		.IniKey = "UndoRedo.RecordObjects",
		.Value = &ExtConfigs::UndoRedo_RecordObjects,
		.Type = ExtConfigs::SpecialOptionType::None});

	// Game Logic and Validation
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.LoadCivilianStringtable", "Load extra civilian stringtable"),
		.IniKey = "LoadCivilianStringtable",
		.Value = &ExtConfigs::LoadCivilianStringtable,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.NoHouseNameTranslation", "Not to translate house names"),
		.IniKey = "NoHouseNameTranslation",
		.Value = &ExtConfigs::NoHouseNameTranslation,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.BetterHouseNameTranslation", "Translate house names in a better way"),
		.IniKey = "BetterHouseNameTranslation",
		.Value = &ExtConfigs::BetterHouseNameTranslation,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	// ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
	//	.DisplayName = Translations::TranslateOrDefault("Options.ArtImageSwap", "Use Image= in art(md).ini (Phobos B25+)"),
	//	.IniKey = "ArtImageSwap",
	//	.Value = &ExtConfigs::ArtImageSwap,
	//	.Type = ExtConfigs::SpecialOptionType::ReloadMap
	//	});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AllowIncludes", "Load include INIs (Ares/Phobos B34+)"),
		.IniKey = "AllowIncludes",
		.Value = &ExtConfigs::AllowIncludes,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AllowInherits", "Load inherited INI sections (Ares/Phobos B34+)"),
		.IniKey = "AllowInherits",
		.Value = &ExtConfigs::AllowInherits,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AllowPlusEqual", "Load += registries (Ares)"),
		.IniKey = "AllowPlusEqual",
		.Value = &ExtConfigs::AllowPlusEqual,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.IncludeType", "Set include type (Y = Phobos, N = Ares)"),
		.IniKey = "IncludeType",
		.Value = &ExtConfigs::IncludeType,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InheritType", "Set inherit type (Y = Phobos, N = Ares)"),
		.IniKey = "InheritType",
		.Value = &ExtConfigs::InheritType,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtWaypoints", "Enable infinite waypoints (Phobos B16+)"),
		.IniKey = "ExtWaypoints",
		.Value = &ExtConfigs::ExtWaypoints,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.Vera20kPlayerLocations", "Enable 120 player locations (VERA20k)"),
		.IniKey = "Vera20kPlayerLocations",
		.Value = &ExtConfigs::Vera20kPlayerLocations,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectBrowser});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtVariables", "Enable infinite local variables (Phobos B22+)"),
		.IniKey = "ExtVariables",
		.Value = &ExtConfigs::ExtVariables,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtOverlays", "Enable infinite overlay support (Phobos B48+)"),
		.IniKey = "ExtOverlays",
		.Value = &ExtConfigs::ExtOverlays,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtFacings", "Enable 32 facings support"),
		.IniKey = "ExtFacings",
		.Value = &ExtConfigs::ExtFacings,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtFacings.Drag", "Allow drag units into 32 facings"),
		.IniKey = "ExtFacings.Drag",
		.Value = &ExtConfigs::ExtFacings_Drag,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtFacings.DragPreview", "Preview facing while draging"),
		.IniKey = "ExtFacings.DragPreview",
		.Value = &ExtConfigs::ExtFacings_DragPreview,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtFacings.Scroll", "Allow scroll units into 32 facings when placing"),
		.IniKey = "ExtFacings.Scroll",
		.Value = &ExtConfigs::ExtFacings_Scroll,
		.Type = ExtConfigs::SpecialOptionType::None});
		
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtTilts", "Allow vehicles and aircraft to tilt on slopes"),
		.IniKey = "ExtTilts",
		.Value = &ExtConfigs::ExtTilts,

		.Type = ExtConfigs::SpecialOptionType::ReloadMap});
	
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtMixLoader", "Enable new mix loader"),
		.IniKey = "ExtMixLoader",
		.Value = &ExtConfigs::ExtMixLoader,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.LoadObjectsOnInit", "Load all in-map objects during map initialization"),
		.IniKey = "LoadObjectsOnInit",
		.Value = &ExtConfigs::LoadObjectsOnInit,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.ExtendedValidationNoError", "Extended map validators only show warning instead of error"),
		.IniKey = "ExtendedValidationNoError",
		.Value = &ExtConfigs::ExtendedValidationNoError,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AresIniCompatibility", "Use Ares INI lookup, byte trimming and length checks (may truncate Chinese references)"),
		.IniKey = "AresIniCompatibility",
		.Value = &ExtConfigs::AresIniCompatibility,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PhobosNumberParsing", "Read INI numbers using Phobos rules (Phobos)"),
		.IniKey = "PhobosNumberParsing",
		.Value = &ExtConfigs::PhobosNumberParsing,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AresRegistryOrder", "Use Ares type registration order (Ares)"),
		.IniKey = "AresRegistryOrder",
		.Value = &ExtConfigs::AresRegistryOrder,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PhobosDefaultProjectile", "Initialize the default projectile (Phobos B48+)"),
		.IniKey = "PhobosDefaultProjectile",
		.Value = &ExtConfigs::PhobosDefaultProjectile,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.AresMixOrder", "Use Ares MIX loading order (Ares)"),
		.IniKey = "AresMixOrder",
		.Value = &ExtConfigs::AresMixOrder,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.UseStrictNewTheater", "Use strict NewTheater rule when loading images"),
		.IniKey = "UseStrictNewTheater",
		.Value = &ExtConfigs::UseStrictNewTheater,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.NewTheaterType", "Set NewTheater type (Y = Ares, N = YR)"),
		.IniKey = "NewTheaterType",
		.Value = &ExtConfigs::NewTheaterType,
		.Type = ExtConfigs::SpecialOptionType::ReloadMap});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlayerAtXForTechnos", "Show <Player @ X> options in unit property dialog (Phobos B37+)"),
		.IniKey = "PlayerAtXForTechnos",
		.Value = &ExtConfigs::PlayerAtXForTechnos,
		.Type = ExtConfigs::SpecialOptionType::ReloadObjectBrowser});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlayerAtXForTriggers", "Show <Player @ X> options in trigger editor (Phobos B49+)"),
		.IniKey = "PlayerAtXForTriggers",
		.Value = &ExtConfigs::PlayerAtXForTriggers,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlaceStructure.OverlappingCheck", "Cannot place overlapped buildings"),
		.IniKey = "PlaceStructure.OverlappingCheck",
		.Value = &ExtConfigs::PlaceStructureOverlappingCheck,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlaceStructure.AutoUpgrade", "Auto calculate upgrade count"),
		.IniKey = "PlaceStructure.AutoUpgrade",
		.Value = &ExtConfigs::PlaceStructureUpgrades,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlaceStructure.UpgradeStrength", "Set buildings with upgrades to full health (for its appearance in game)"),
		.IniKey = "PlaceStructure.UpgradeStrength",
		.Value = &ExtConfigs::PlaceStructureUpgradeStrength,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PlaceStructure.PlaceUpgrade", "Upgrades can be directly placed onto buildings"),
		.IniKey = "PlaceStructure.PlaceUpgrade",
		.Value = &ExtConfigs::PlaceStructurePlaceUpgrade,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.WeaponRangeBound.SubjectToElevation", "Consider effect of cliff when showing weapon range"),
		.IniKey = "WeaponRangeBound.SubjectToElevation",
		.Value = &ExtConfigs::WeaponRangeBound_SubjectToElevation,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.RangeBound.DrawEllipse", "Draw all ranges except for weapons subject to elevation using ellipses"),
		.IniKey = "RangeBound.DrawEllipse",
		.Value = &ExtConfigs::RangeBound_DrawEllipse,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.HideNoRubbleBuilding", "Hide buildings with zero health and LeaveRubble=no"),
		.IniKey = "HideNoRubbleBuilding",
		.Value = &ExtConfigs::HideNoRubbleBuilding,
		.Type = ExtConfigs::SpecialOptionType::None});

	// Infantry Placement
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.GameDefault", "Always place the middle infantry in bottom like in-game"),
		.IniKey = "InfantrySubCell.GameDefault",
		.Value = &ExtConfigs::InfantrySubCell_GameDefault,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.Edit", "Edit infantry based on sub-position of mouse"),
		.IniKey = "InfantrySubCell.Edit",
		.Value = &ExtConfigs::InfantrySubCell_Edit,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.Edit.Single", "Edit infantry based on sub-position of mouse in one-infantry-cells"),
		.IniKey = "InfantrySubCell.Edit.Single",
		.Value = &ExtConfigs::InfantrySubCell_Edit_Single,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.Edit.Drag", "Drag infantry based on sub-position of mouse"),
		.IniKey = "InfantrySubCell.Edit.Drag",
		.Value = &ExtConfigs::InfantrySubCell_Edit_Drag,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.Edit.Place", "Place infantry based on sub-position of mouse"),
		.IniKey = "InfantrySubCell.Edit.Place",
		.Value = &ExtConfigs::InfantrySubCell_Edit_Place,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.Edit.FixCenter", "Fix middle infantry with InfantrySubCell.GameDefault"),
		.IniKey = "InfantrySubCell.Edit.FixCenter",
		.Value = &ExtConfigs::InfantrySubCell_Edit_FixCenter,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.InfantrySubCell.OccupationBits", "Consider terrain objects when placing infantry"),
		.IniKey = "InfantrySubCell.OccupationBits",
		.Value = &ExtConfigs::InfantrySubCell_OccupationBits,
		.Type = ExtConfigs::SpecialOptionType::None});

	// Performance and System Settings
	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DDrawInVideoMem", "Arrange DirectDraw surface in video memory"),
		.IniKey = "DDrawInVideoMem",
		.Value = &ExtConfigs::DDrawInVideoMem,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DDrawEmulation", "Use emulation mode in DirectDrawCreate"),
		.IniKey = "DDrawEmulation",
		.Value = &ExtConfigs::DDrawEmulation,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.SecondScreenSupport", "Support displaying IsoView on non-primary screens (slower)"),
		.IniKey = "SecondScreenSupport",
		.Value = &ExtConfigs::SecondScreenSupport_INI,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.PreciseDepthCalculation", "Precisely calculate the depth relationship of game objects (slower)"),
		.IniKey = "PreciseDepthCalculation",
		.Value = &ExtConfigs::PreciseDepthCalculation,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DDrawScalingBilinear", "Use bilinear scaling (smoother, but slower)"),
		.IniKey = "DDrawScalingBilinear",
		.Value = &ExtConfigs::DDrawScalingBilinear,
		.Type = ExtConfigs::SpecialOptionType::None});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.DDrawScalingBilinear.OnlyShrink", "Use bilinear scaling only in shrinking"),
		.IniKey = "DDrawScalingBilinear.OnlyShrink",
		.Value = &ExtConfigs::DDrawScalingBilinear_OnlyShrink,
		.Type = ExtConfigs::SpecialOptionType::None});

	// ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
	//	.DisplayName = Translations::TranslateOrDefault("Options.StringBufferStackAllocation", "Always allocate CString memory in stack"),
	//	.IniKey = "StringBufferStackAllocation",
	//	.Value = &ExtConfigs::StringBufferStackAllocation,
	//	.Type = ExtConfigs::SpecialOptionType::None
	//	});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.StrictExceptionFilter", "Use strict exception filter (catch C++ EH exceptions)"),
		.IniKey = "StrictExceptionFilter",
		.Value = &ExtConfigs::StrictExceptionFilter,
		.Type = ExtConfigs::SpecialOptionType::Restart});

	ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
		.DisplayName = Translations::TranslateOrDefault("Options.MapThumbnails",
			"Show thumbnails for FA2-associated maps in File Explorer"),
		.IniKey = "",
		.Value = &MapThumbnails::Checked});

	for (auto &f : ExtConfigs::SupportedFormats)
	{
		FString foramt = Translations::TranslateOrDefault("Options.BindFormat", "Set FA2 as the default program for %s files");
		FString text;
		text.Format(foramt, f.first);
		ExtConfigs::Options.push_back(ExtConfigs::DynamicOptions{
			.DisplayName = text,
			.IniKey = "",
			.Value = &f.second,
			.Type = ExtConfigs::SpecialOptionType::BindFormat});
	}
}

bool FA2sp::IsDarkMode()
{
	double tA = ExtConfigs::AutoDarkMode_SwitchTimeA;
	double tB = ExtConfigs::AutoDarkMode_SwitchTimeB;

	if (tA < 0 || tB < 0)
	{
		DWORD value = 1;
		DWORD size = sizeof(value);
		HKEY hKey;

		if (RegOpenKeyExW(
				HKEY_CURRENT_USER,
				L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
				0,
				KEY_READ,
				&hKey) == ERROR_SUCCESS)
		{
			RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&value, &size);
			RegCloseKey(hKey);
		}

		return value == 0;
	}

	tA = fmod(tA, 24.0);
	tB = fmod(tB, 24.0);

	SYSTEMTIME st;
	GetLocalTime(&st);
	double now = st.wHour + st.wMinute / 60.0 + st.wSecond / 3600.0;

	if (tA < tB)
	{
		return (now >= tA && now < tB);
	}
	else if (tA > tB)
	{
		return (now >= tA || now < tB);
	}
	else
	{
		DWORD value = 1;
		DWORD size = sizeof(value);
		HKEY hKey;

		if (RegOpenKeyExW(
				HKEY_CURRENT_USER,
				L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
				0,
				KEY_READ,
				&hKey) == ERROR_SUCCESS)
		{
			RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&value, &size);
			RegCloseKey(hKey);
		}

		return value == 0;
	}
}

// DllMain
BOOL APIENTRY DllMain(HANDLE hInstance, DWORD dwReason, LPVOID v)
{
	switch (dwReason)
	{
	case DLL_PROCESS_ATTACH:
		FA2sp::hInstance = hInstance;
		break;
	case DLL_PROCESS_DETACH:
		break;
	}
	return TRUE;
}

bool DetachFromDebugger();
DEFINE_HOOK(537129, ExeRun, 9)
{
	Logger::Initialize();
	Logger::Info(APPLY_INFO);
	Logger::Wrap(1);

	FA2sp::WinInfo = WindowsOSInfo::GetDetailedWindowsVersion();

	if (!FA2sp::WinInfo.isValid)
	{
		Logger::Raw("Failed to get Windows version information\n");
	}
	std::string output = FA2sp::WinInfo.friendlyName + " Build " + std::to_string(FA2sp::WinInfo.buildNumber);
	if (FA2sp::WinInfo.revision > 0)
	{
		output += "." + std::to_string(FA2sp::WinInfo.revision);
	}
	if (!FA2sp::WinInfo.csdVersion.empty())
	{
		output += " " + FA2sp::WinInfo.csdVersion;
	}
	Logger::Raw("[Info] Windows version: %s\n", output.c_str());

	Logger::Raw("==============================\nCPU Report:\n%s==============================\n",
				InstructionSet::Report().c_str());

	ExtConfigs::AVX2_Support = InstructionSet::AVX2() && InstructionSet::OSXSAVE();

	if (DetachFromDebugger())
		Logger::Info("Syringe detached!\n");
	else
		Logger::Warn("Failed to detach Syringe!\n");

#ifndef NDEBUG
	MessageBox(NULL, APPLY_INFO, PRODUCT_NAME, MB_OK);

#endif
	bool bMutexResult = MutexHelper::Attach(MUTEX_HASH_VAL);
	if (!bMutexResult)
	{
		if (MessageBoxW(nullptr, MUTEX_INIT_ERROR_MSG, MUTEX_INIT_ERROR_TIT, MB_YESNO | MB_ICONQUESTION) != IDYES)
			ExitProcess(114514);
	}

	FA2Expand::ExeRun();

#ifdef ENABLE_VISUAL_STYLE

#if defined _M_IX86
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")
#elif defined _M_X64
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#else
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
	// GetModuleName
	char ModuleNameBuffer[MAX_PATH];
	GetModuleFileName(static_cast<HMODULE>(FA2sp::hInstance), ModuleNameBuffer, MAX_PATH);
	int nLength = strlen(ModuleNameBuffer);
	int i = nLength - 1;
	for (; i >= 0; --i)
	{
		if (ModuleNameBuffer[i] == '\\')
			break;
	}
	++i;
	int nModuleNameLen = nLength - i;
	memcpy(ModuleNameBuffer, ModuleNameBuffer + i, nModuleNameLen);
	ModuleNameBuffer[nModuleNameLen] = '\0';

	// Codes from
	// https://referencesource.microsoft.com/#System.Windows.Forms/winforms/Managed/System/WinForms/UnsafeNativeMethods.cs,8197
	ACTCTX enableThemingActivationContext;
	enableThemingActivationContext.cbSize = sizeof ACTCTX;
	enableThemingActivationContext.lpSource = ModuleNameBuffer; // "FA2sp.dll"
	enableThemingActivationContext.lpResourceName = (LPCSTR)101;
	enableThemingActivationContext.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID;
	auto hActCtx = ::CreateActCtx(&enableThemingActivationContext);
	if (hActCtx != INVALID_HANDLE_VALUE)
	{
		if (::ActivateActCtx(hActCtx, &ulCookie))
			Logger::Put("Visual Style Enabled!\n");
	}
#endif

	DarkTheme::ExeStart_DrakThemeHooks();

	const char *MapImporterFilter = "All files|*.yrm;*.mpr;*.map;*.bmp|Multi maps|*.yrm;*.mpr|Single maps|*.map|Windows bitmaps|*.bmp|";
	RunTime::ResetStaticCharAt(0x5D026C, MapImporterFilter);

	return 0;
}

#include <CLoading.h>

DEFINE_HOOK(47FACE, CLoading_OnInitDialog_ProgramInfo, 7)
{
	GET(CLoading *, pThis, ESI);

	pThis->CSCVersion.SetWindowText(LOADING_VERSION);
	pThis->CSCBuiltby.SetWindowText(LOADING_AUTHOR);
	DarkTheme::ApplyNativeControlTheme(::GetDlgItem(pThis->GetSafeHwnd(), 1101));
	pThis->SetDlgItemText(1300, LOADING_WEBSITE);

	return 0;
}

#include "Ext/CFinalSunDlg/Body.h"

DEFINE_HOOK(537208, ExeTerminate, 9)
{
	MutexHelper::Detach();
	Logger::Info("FA2sp Terminating...\n");
	VoxelDrawer::Finalize();

	// Destruct static ppmfc stuffs here
	CViewObjectsExt::OnExeTerminate();

	if (CIsoViewExt::g_pDX)
	{
		CIsoViewExt::g_pSP.reset();
		CIsoViewExt::g_pTR.reset();
		CIsoViewExt::g_pDX.reset();
	}

#ifdef ENABLE_VISUAL_STYLE
	::DeactivateActCtx(NULL, ulCookie);
#endif

	Logger::Close();
	GET(UINT, result, EAX);
	ExitProcess(result);
}

#ifdef _DEBUG
// Just for test, lol
// DEFINE_HOOK(43273B, ExitMessageBox, 8)
//{
//	R->EAX(MB_OK);
//	return 0x432743;
//}
#endif

#include <tlhelp32.h>
// https://stackoverflow.com/questions/70458828
bool DetachFromDebugger()
{
	using NTSTATUS = LONG;

	auto GetDebuggerProcessId = [](DWORD dwSelfProcessId) -> DWORD
	{
		DWORD dwParentProcessId = -1;
		HANDLE hSnapshot = CreateToolhelp32Snapshot(2, 0);
		PROCESSENTRY32 pe32;
		pe32.dwSize = sizeof(PROCESSENTRY32);
		Process32First(hSnapshot, &pe32);
		do
		{
			if (pe32.th32ProcessID == dwSelfProcessId)
			{
				dwParentProcessId = pe32.th32ParentProcessID;
				break;
			}
		} while (Process32Next(hSnapshot, &pe32));
		CloseHandle(hSnapshot);
		return dwParentProcessId;
	};

	HMODULE hModule = LoadLibrary("ntdll.dll");
	if (hModule != NULL)
	{
		auto const NtRemoveProcessDebug =
			(NTSTATUS(__stdcall *)(HANDLE, HANDLE))GetProcAddress(hModule, "NtRemoveProcessDebug");
		auto const NtSetInformationDebugObject =
			(NTSTATUS(__stdcall *)(HANDLE, ULONG, PVOID, ULONG, PULONG))GetProcAddress(hModule, "NtSetInformationDebugObject");
		auto const NtQueryInformationProcess =
			(NTSTATUS(__stdcall *)(HANDLE, ULONG, PVOID, ULONG, PULONG))GetProcAddress(hModule, "NtQueryInformationProcess");
		auto const NtClose =
			(NTSTATUS(__stdcall *)(HANDLE))GetProcAddress(hModule, "NtClose");

		HANDLE hDebug;
		HANDLE hCurrentProcess = GetCurrentProcess();
		NTSTATUS status = NtQueryInformationProcess(hCurrentProcess, 30, &hDebug, sizeof(HANDLE), 0);
		if (0 <= status)
		{
			ULONG killProcessOnExit = FALSE;
			status = NtSetInformationDebugObject(
				hDebug,
				1,
				&killProcessOnExit,
				sizeof(ULONG),
				NULL);
			if (0 <= status)
			{
				const auto pid = GetDebuggerProcessId(GetProcessId(hCurrentProcess));
				status = NtRemoveProcessDebug(hCurrentProcess, hDebug);
				if (0 <= status)
				{
					HANDLE hDbgProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
					if (INVALID_HANDLE_VALUE != hDbgProcess)
					{
						BOOL ret = TerminateProcess(hDbgProcess, EXIT_SUCCESS);
						CloseHandle(hDbgProcess);
						return ret;
					}
				}
			}
			NtClose(hDebug);
		}
		FreeLibrary(hModule);
	}

	return false;
}
