#pragma once

#include <CFinalSunDlg.h>
#include "../FA2Expand.h"

#include <array>
#include <set>
#include <map>
#include <memory>
#include <variant>

#include "../../ExtraWindow/CNewPropertyBuilding/CNewPropertyBuilding.h"
#include "../../ExtraWindow/CNewPropertyAircraft/CNewPropertyAircraft.h"
#include "../../ExtraWindow/CNewPropertyInfantry/CNewPropertyInfantry.h"
#include "../../ExtraWindow/CNewPropertyUnit/CNewPropertyUnit.h"

#include <CObjectDatas.h>
#include <CMapData.h>
#include <unordered_set>
#include <unordered_map>
class CTechnoDialog;

struct CheckButtonInfo
{
    HWND hParent{};
    UINT cmdID{};
    int index{};
    bool isChecked{};
    std::variant<bool*, BOOL*> pExternalBool{};

    bool GetExternalValue() const
    {
        return std::visit([](auto p)
        {
            return p && (*p != 0);
        }, pExternalBool);
    }

    void SetExternalValue(bool value)
    {
        std::visit([value](auto p)
        {
            if (!p)
                return;

            using T = std::remove_pointer_t<decltype(p)>;

            if constexpr (std::is_same_v<T, bool>)
                *p = value;
            else
                *p = value ? TRUE : FALSE;
        }, pExternalBool);
    }

    void ToggleExternalValue()
    {
        SetExternalValue(!GetExternalValue());
    }
};

class NOVTABLE CFinalSunDlgExt : public CFinalSunDlg
{
public:
    static CFinalSunDlgExt* GetExtension()
    {
        return reinterpret_cast<CFinalSunDlgExt*>(&CFinalSunDlg::Instance());
    }
    static void ProgramStartupInit();

    static bool HasMinimap;
    static bool HasViewObjectsFloating;
    static bool HasTileSetBrowserFloating;
    static float SavedViewObjectsWidthPercentage;
    static float SavedTileSetBrowserSizePercentage;
    static bool MapValidatorAlive;
    static int CurrentLighting;
    static int SearchObjectType;
    static std::pair<FString, int> SearchObjectIndex;
    static std::map<UINT, CheckButtonInfo> CheckButtonMap;
    static int CurrentToolbarIconSize;
    static std::unique_ptr<CTechnoDialog> TechnoDialog;

    static bool CheckProperty_Vehicle(CUnitData data);
    static bool CheckProperty_Aircraft(CAircraftData data);
    static bool CheckProperty_Building(CBuildingData data);
    static bool CheckProperty_Infantry(CInfantryData data);
    static bool DeleteMousePointedObjects(int X, int Y);
    static void InitToolbar();

    BOOL PreTranslateMessageExt(MSG* pMsg);
    BOOL OnCommandExt(WPARAM wParam, LPARAM lParam);
    void CheckToolBarButton(UINT dwID, bool check);
};

class ConnectedTiles
{
    public:
        MapCoord ConnectionPoint0; // in its image
        MapCoord ConnectionPoint1;
        bool Side0; //0 for front, 1 for back
        bool Side1; //0 for front, 1 for back
        int Direction0; // 0 for north (top-right), and clockwise
        int Direction1; // 0 for north (top-right), and clockwise

        int AdditionalOffset;
        int HeightAdjust;
        std::vector<int> TileIndices;
        int Index;

        bool Opposite;

        bool GetNextSide(bool opposite) const
        {
            if (opposite)
                return Side0;
            else
                return Side1;
        }
        bool GetNextSide() const
        {
            if (Opposite)
                return Side0;
            else
                return Side1;
        }
        int GetNextDirection(bool opposite) const
        {
            if (opposite)
                return Direction0;
            else
                return Direction1;
        }
        int GetThisDirection(bool opposite) const
        {
            if (opposite)
                return Direction1;
            else
                return Direction0;
        }
        int GetNextDirection() const
        {
            if (Opposite)
                return Direction0;
            else
                return Direction1;
        }
        MapCoord GetNextConnectionPoint(bool opposite) const
        {
            if (opposite)
                return ConnectionPoint0;
            else
                return ConnectionPoint1;
        }
        int GetNextHeightOffset(bool opposite) const
        {
            if (opposite)
                return -HeightAdjust;
            else
                return HeightAdjust;
        }
        int GetNextHeightOffset() const
        {
            if (Opposite)
                return -HeightAdjust;
            else
                return HeightAdjust;
        }
};
class ConnectedTileSet
{
public:
    int StartTile;
    bool Allowed;
    std::vector<ConnectedTiles> ConnectedTile;
    FString Name;
    FString SetName;
    int Type;
    int SpecialType;
    bool WaterCliff;
    bool IsTXCityCliff;
    int ToSetPress[10];
    // AutoConnect planning parameters (defaults per Type, INI-overridable)
    double AutoWeaveAmplitude;      // soft lateral limit base; hard limit = 2x
    bool AutoSingleVariantPenalty;  // prefer varied shapes and variants when auto-placing
    int AutoBacktrackSteps;         // segments to drop when planning dead-ends
};
struct ConnectedTileInfo
{
    int Index;
    bool Front;
};
struct MoveBaseNode
{
    FString House;
    FString Key;
    FString ID;
    int X = -1;
    int Y = -1;
};

class CViewObjectsExt : public CViewObjects
{
public:
    enum {
        Root_Nothing = 0, Root_Ground, Root_Owner, Root_Infantry, Root_Vehicle,
        Root_Aircraft, Root_Building, Root_Terrain, Root_Smudge, Root_Overlay,
        Root_Waypoint, Root_Celltag, Root_Basenode, Root_Tunnel, Root_PlayerLocation,
        Root_PropertyBrush, Root_Annotation, Root_InfantrySubCell, Root_View,
        Root_MultiSelection, Root_Cliff, Root_Delete, Root_Count
    };
    
    enum ConnectedTileSetTypes{
        Cliff = 0, CityCliff, IceCliff, DirtRoad, CityDirtRoad, Highway, Shore, PaveShore, RailRoad, SpecialPaveShore
    };
    enum ConnectedTileSetSpecialTypes{
        SnowSnow = 0, SnowStone, StoneStone, StoneSnow, SnowWater, StoneWater
    };

    enum PropertyBrushTypes{
        Set_Building = 0, Set_Infantry, Set_Vehicle, Set_Aircraft, Set_Count
    };
    enum{
        RandomRock = 6000, Wall = 6500, WallEnd = 6990, AddOre , ReduceOre
    };
    enum{
        RandomTechno = 9900
    };

    enum {
        RandomTree = 9500
    };
    
    enum {
        MoveUp = 0, MoveDown, Move
    };
    
    enum {
        AnnotationsAdd = 0, AnnotationsRemove
    };

    enum {
        i1_2_3 = 0, i1_3_2, i2_1_3, i2_3_1, i3_1_2, i3_2_1, i4_2_3, i4_3_2, i2_4_3, i2_3_4, i3_4_2, i3_2_4, changeOrder
    };

    enum randomCrater {
        random1x1crater = 2000, randomBIGcrater, randomcrater, random1x1burn, randomBIGburn, randomburn, random1x1smudge, randomBIGsmudge, randomsmudge
    };

    enum randomTile {
        RandomTileStart = 100, RandomTileEnd = 200
    };


    enum {
        Add = 0, Delete, AllDelete, batchAdd, batchDelete, TileSetAdd, TileSetDelete,
        ConnectedAdd, ConnectedDelete, ReplaceHide, squareBatchAdd, squareBatchDelete, InvertSelection,
        PolygonAdd, PolygonDelete
    };

    enum
    {
        Const_Infantry = 10000, Const_Building = 20000, Const_Aircraft = 30000,
        Const_Vehicle = 40000, Const_Terrain = 50000, Const_Overlay = 63000,
        Const_House = 70000, Const_Smudge = 80000, Const_PropertyBrush = 90000,
        Const_InfantrySubCell = 100000, Const_BaseNode = 110000, Const_ViewObjectInfo = 120000,
        Const_MultiSelection = 130000, Const_ConnectedTile = 140000, Const_Annotation = 150000,
        Const_WPColor = 160001, Const_TagColor = 160002, Const_RemoveWPColor = 160003, Const_RemoveTagColor = 160004,
        Const_Track = 160005, Const_MorePlayerLocations = 160006, Const_ExtraBridge = 170000
    };
    static std::unordered_map<int, ConnectedTileInfo> TreeView_ConnectedTileMap;
    static int CurrentConnectedTileType;
    static int RedrawCalledCount;
    // The native load path can request the same populated browser twice
    // synchronously. A new document or message ends the coalescing window.
    inline static bool LoadingBrowser = false;
    inline static HWND LoadedBrowser = nullptr;
    static void SetBrowserLoad(bool loading)
    {
        LoadingBrowser = loading;
        LoadedBrowser = nullptr;
    }
    static bool IsOpeningAnnotationDlg;
    static int InsertingOverlayData;
    static FHashSet IgnoreSet;
    static FHashSet IgnoreOverlaySet;

private:
    static std::array<HTREEITEM, Root_Count> ExtNodes;
    static FHashSet ForceName;
    static FHashMap<FString> RenameString;
    static FHashSet ExtSets[Set_Count];
    static FHashMap<int[10]> KnownItem;
    static FHashMap<std::vector<int>[10]> MultiLayerItem;
    static FHashMap<int> Owners;
    static FHashSet AddOnceSet;
    static std::vector<int> WallIndices;
    static int AddedItemCount;
    static CImageList m_ImageList;
    static int InsertingTileIndex;
    static int InsertingOverlay;
    static bool InsertingSpecialBitmap;
    static FString InsertingObjectID;
    static CBitmap SpecialBitmap;
    static std::set<int> InsertedTileIndices;

    HTREEITEM InsertString(const char* pString, DWORD dwItemData = 0, 
        HTREEITEM hParent = TVI_ROOT, HTREEITEM hInsertAfter = TVI_LAST, const char* pOriString = nullptr);
    HTREEITEM InsertTranslatedString(const char* pOriginString, DWORD dwItemData = 0,
        HTREEITEM hParent = TVI_ROOT, HTREEITEM hInsertAfter = TVI_LAST);
    void LoadMultiLayers(
        std::vector<int>& layers,
        std::map<int, HTREEITEM>& subNodes,
        std::map<int, FString>& subNodeNames,
        std::map<std::array<int, 10>, HTREEITEM>& multiSubNodes,
        int index, int sideLimit, const FString& display);
    void Redraw_MainList();
    void Redraw_Ground();
    void Redraw_Infantry();
    void Redraw_Vehicle();
    void Redraw_Aircraft();
    void Redraw_Building();
    void Redraw_Terrain();
    void Redraw_Smudge();
    void Redraw_Overlay();
    void Redraw_Waypoint();
    void Redraw_Celltag();
    void Redraw_Basenode();
    void Redraw_Tunnel();
    void Redraw_PlayerLocation();
    void Redraw_PropertyBrush();
    void Redraw_InfantrySubCell();

    void Redraw_ViewObjectInfo();
    void Redraw_MultiSelection();
    void Redraw_Annotation();

    int PropagateFirstNonZeroIcon(HTREEITEM hItem);

    void SnapshotTreeState();
    void RebuildTreeFromState();

public:
    enum ObjectTerrainType
    {
        Infantry = 0,
        Building,
        Aircraft,
        Vehicle,
        BaseNode,
        Overlay,
        Celltag,
        Waypoints,
        Tile,
        Terrain,
        Smudge,
        Object,
        All,
        AllTerrain,
        House,
        WeaponRange,
        SecondaryWeaponRange,
        DeathWeaponRange,
        GapRange,
        SensorsRange,
        CloakRange,
        PsychicRange,
        GuardRange,
        DesignatorRange,
        InhibitorRange,
        SightRange,
        
        AllRange,
    };


    static MapCoord CliffConnectionCoord;
    static int CliffConnectionTile;
    static int CliffConnectionHeight;
    static int CliffConnectionHeightAdjust;
    static int LastSuccessfulIndex;
    static bool LastSuccessfulOpposite;
    static int LastSuccessfulHeightOffset;
    static bool IsUsingTXCliff;
    static bool HeightChanged;
    static bool IsInPlaceCliff_OnMouseMove;
    static bool PlaceConnectedTile_Start;
    static bool PlaceConnectedTile_AutoConnect;

    static int NextCTHeightOffset;
    static void LowerNextCT()
    {
        NextCTHeightOffset--;
        if (NextCTHeightOffset < -1)
            NextCTHeightOffset = -1;
    }
    static void RaiseNextCT()
    {
        NextCTHeightOffset++;
        if (NextCTHeightOffset > 1)
            NextCTHeightOffset = 1;
    }

    static std::vector<ConnectedTileSet> ConnectedTileSets;
    static ConnectedTiles LastPlacedCT;
    static ConnectedTiles ThisPlacedCT;
    static int LastTempPlacedCTIndex;
    static int LastTempFacing;

    static int LastCTTile;

    //static CINI ConnectedTileDrawer;

    static bool BuildingBrushBools[14];
    static bool InfantryBrushBools[10];
    static bool VehicleBrushBools[11];
    static bool AircraftBrushBools[9];

    static bool BuildingBrushBoolsBF[14];
    static bool InfantryBrushBoolsF[10];
    static bool VehicleBrushBoolsF[11];
    static bool AircraftBrushBoolsF[9];
    static bool BuildingBrushBoolsBNF[14];

    static std::vector<FString> ObjectFilterB;
    static std::vector<FString> ObjectFilterI;
    static std::vector<FString> ObjectFilterA;
    static std::vector<FString> ObjectFilterV;
    static std::vector<FString> ObjectFilterBN;
    static FHashSet ObjectFilterCT;

    static std::map<int, int> WallDamageStages;

    static bool InitPropertyDlgFromProperty;
    static int PlacingWall;
    static int PlacingExtraBridge;
    static int PlacingRandomRock;
    static int PlacingRandomSmudge;
    static int PlacingRandomTerrain;
    static int PlacingRandomInfantry;
    static int PlacingRandomVehicle;
    static int PlacingRandomStructure;
    static int PlacingRandomAircraft;
    static int PlacingRandomTile;
    static bool PlacingRandomRandomFacing;
    static bool PlacingRandomStructureAIRepairs;
    static MoveBaseNode MoveBaseNode_SelectedObj;
    static bool NeedChangeTreeViewSelect;
    static bool Initialized;

    static FString SearchText;
    void ApplySearchFilter();

    enum class ViewObjectsMenuItem : UINT
    {
        CollapseAll = 0x4001,
        ExpandAll = 0x4002,
        ScrollTop = 0x4003,
        ScrollBottom = 0x4004
    };

    void ShowContextMenu(POINT pt);
    void Menu_CollapseAll();
    void Menu_ExpandAll();
    void Menu_ScrollToTop();
    void Menu_ScrollToBottom();

    static std::unique_ptr<CNewPropertyBuilding> BuildingBrushDlg;
    static std::unique_ptr<CNewPropertyInfantry> InfantryBrushDlg;
    static std::unique_ptr<CNewPropertyUnit> VehicleBrushDlg;
    static std::unique_ptr<CNewPropertyAircraft> AircraftBrushDlg;

    static std::unique_ptr<CNewPropertyBuilding> BuildingBrushDlgBF;
    static std::unique_ptr<CNewPropertyInfantry> InfantryBrushDlgF;
    static std::unique_ptr<CNewPropertyUnit> VehicleBrushDlgF;
    static std::unique_ptr<CNewPropertyAircraft> AircraftBrushDlgF;
    static std::unique_ptr<CNewPropertyBuilding> BuildingBrushDlgBNF;
    static COLORREF WpColor;
    static COLORREF TagColor;

    static std::map<int, FString> TreeViewIndex_Building;
    static std::map<int, FString> TreeViewIndex_Infantry;
    static std::map<int, FString> TreeViewIndex_Vehicle;
    static std::map<int, FString> TreeViewIndex_Aircraft;
    static std::map<int, FString> TreeViewIndex_Terrain;
    static std::map<int, FString> TreeViewIndex_Smudge;
    static std::map<int, FString> TreeViewIndex_House;

    void Redraw();
    void Redraw_Owner();
    bool UpdateEngine(int nData);
    static void Redraw_Initialize();
    static void OnExeTerminate();
    static void InitializeOnUpdateEngine();
    static void ApplyDragFacing(int X, int Y);
    static void ApplyChangeOwner(int X, int Y);
    static void ApplyTag(int X, int Y, FString tag);
    static void ApplyPropertyBrush(int X, int Y);
    static void ApplyPropertyBrush_Building(int nIndex, bool useTechnoDlg = false);
    static void ApplyPropertyBrush_Infantry(int nIndex, bool useTechnoDlg = false);
    static void ApplyPropertyBrush_Aircraft(int nIndex, bool useTechnoDlg = false);
    static void ApplyPropertyBrush_Vehicle(int nIndex, bool useTechnoDlg = false);
    static void ApplyPropertyBrush_Building(CBuildingData& data);
    static void ApplyPropertyBrush_Infantry(CInfantryData& data);
    static void ApplyPropertyBrush_Aircraft(CAircraftData& data);
    static void ApplyPropertyBrush_Vehicle(CUnitData& data);
    static void ApplyInfantrySubCell(int X, int Y);
    static void PlaceConnectedTile_OnMouseMove(int X, int Y, bool place = false);
    static void PlaceConnectedTile_OnLButtonDown(int X, int Y);
    // AutoConnect (virtual placement) session entry points
    static void AutoConnect_UpdatePreview(int X, int Y);
    static void AutoConnect_OnClick(int X, int Y);
    static void AutoConnect_Cancel();
    static void AutoConnect_UndoLastBatch();
    static void AutoConnect_ResetHistory();
    static bool AutoConnect_PreviewActive();
    static void ConnectedTile_Initialize();
    static void MoveBaseNodeOrder(int X, int Y);
    static void MoveBaseNode(int X, int Y);
    static void ModifyOre(int X, int Y);
    static void AddAnnotation(int X, int Y);
    static void RemoveAnnotation(int X, int Y);
    static void DeleteTube(int X, int Y);
    static void DeleteCelltag(int X, int Y);
    static void SetWpTagColor(int X, int Y, bool isWp);
    static void RemoveWpTagColor(int X, int Y, bool isWp);
    static void OpenWpTagColorDlg(bool isWp);
    static void BatchAddMultiSelection(int X, int Y, bool add);
    static void SquareBatchAddMultiSelection(int X, int Y, bool add);
    static void PlaceRampAnchor(int X, int Y);
    static void Redraw_ConnectedTile(CViewObjectsExt* pThis);

    static bool DoPropertyBrush_Building();
    static bool DoPropertyBrush_Infantry();
    static bool DoPropertyBrush_Vehicle();
    static bool DoPropertyBrush_Aircraft();
    
    static bool IsIgnored(const char* pItem);

    static FString QueryUIName(const char* pRegName, bool bOnlyOneLine = true);

public:

    static std::vector<std::vector<int>> GetMultiLayers(const char* pRegName);
    /// <summary>
    /// Guess which type does the item belongs to.
    /// </summary>
    /// <param name="pRegName">Reg name of the given item.</param>
    /// <returns>
    /// The index of type guessed. -1 if cannot be guessed.
    /// 0 = Building, 1 = Infantry, 2 = Vehicle, 3 = Aircraft
    /// </returns>
    static int GuessType(const char* pRegName);
    /// <summary>
    /// Guess which side does the item belongs to.
    /// </summary>
    /// <param name="pRegName">Reg name of the given item.</param>
    /// <param name="nType">
    /// Which type does this item belongs to.
    /// 0 = Building, 1 = Infantry, 2 = Vehicle, 3 = Aircraft
    /// </param>
    /// <returns>The index of side guessed. -1 if cannot be guessed.</returns>
    static std::vector<int> GuessSide(const char* pRegName, int nType);
    /// <summary>
    /// Guess which side does the item belongs to.
    /// </summary>
    /// <param name="pRegName">Reg name of the given item.</param>
    /// <returns>The index of side guessed. -1 if cannot be guessed.</returns>
    static int GuessBuildingSide(const char* pRegName);
    /// <summary>
    /// Guess which side does the item belongs to.
    /// </summary>
    /// <param name="pRegName">Reg name of the given item.</param>
    /// <param name="nType">
    /// Which type does this item belongs to.
    /// 0 = Building, 1 = Infantry, 2 = Vehicle, 3 = Aircraft
    /// </param>
    /// <returns>The index of side guessed. -1 if cannot be guessed.</returns>
    static int GuessGenericSide(const char* pRegName, int nType);
};
