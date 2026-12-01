#pragma once

#include "MapFormat.h"

#include <CMapData.h>

#include <unordered_map>
#include <vector>
#include <limits>
#include <set>
#include "../../ExtraWindow/CNewTrigger/CNewTrigger.h"
#include "../../Miscs/Palettes.h"
#include "../../Helpers/FString.h"
#include "../../Helpers/CINIOrderTracker.h"
#include <span>

#define CUSTOM_TILE_START 100000

struct TwoPointStruct;
struct TextureResource;
namespace Renderer {
    class BuildingType;
    class Building;
    class Infantry;
    class Unit;
    class Aircraft;
}

struct RampInfo
{
	char top;
	char right;
	char bottom;
	char left;
};

static constexpr std::array<RampInfo,20> RampTypes = 
{
    RampInfo{0,1,1,0},
    RampInfo{0,0,1,1},
    RampInfo{1,0,0,1},
    RampInfo{1,1,0,0},
    RampInfo{0,0,1,0},
    RampInfo{0,0,0,1},
    RampInfo{1,0,0,0},
    RampInfo{0,1,0,0},
    RampInfo{0,1,1,1},
    RampInfo{1,0,1,1},
    RampInfo{1,1,0,1},
    RampInfo{1,1,1,0},
    RampInfo{0,1,2,1},
    RampInfo{1,0,1,2},
    RampInfo{2,1,0,1},
    RampInfo{1,2,1,0},
    RampInfo{0,1,0,1},
    RampInfo{1,0,1,0},
    RampInfo{0,1,0,1},
    RampInfo{1,0,1,0}
};  

struct TileBlockExt
{
    std::vector<char> HeightMask{};
    ImageDataClassSafe* pExtraImage = nullptr;
    POINT ExtraOffset{};
    POINT ExtraSize{};
    TextureResource* pTexture = nullptr;
    TextureResource* pExtraTexture = nullptr;
};

enum VertexType : int
{
    VertexType_Top = 0,
    VertexType_Right = 1,
    VertexType_Bottom = 2,
    VertexType_Left = 3,
};

struct VertexHeight
{
    int X;
    int Y;
    int Height;

    bool operator<(const VertexHeight& other) const {
        return X < other.X || (X == other.X && Y < other.Y);
    }
  
    static VertexHeight GetCoordVertexHeight(const MapCoord& coord, VertexType type, bool IgnoreMorphable, bool considerRamp);
    void GetVertexHeight(bool IgnoreMorphable, bool considerRamp);
    std::array<CellData*, 4> GetVertexCells();
    bool IsVertexInMap() const;
    bool IsVertexInFullMap() const;
    static std::array<int, 4> GetRelativeHeights(const std::array<VertexHeight, 4>& vertexHeights);
    static int GetBasicHeight(const std::array<VertexHeight, 4>& vertexHeights);
    // returns -1 if cell is flat, -2 if invalid
	static int GetRampType(const std::array<VertexHeight, 4>& vertexHeights, bool strict = false);
    static void ApplyRamps(const std::set<VertexHeight>& vertexHeights, 
        std::set<MapCoord>* restrictedCoords = nullptr, bool ignoreBoundary = false, bool IgnoreMorphable = false);
    static void ApplyRampToCell(const MapCoord& coord, const std::array<VertexHeight, 4>& cellVertexHeights, bool IgnoreMorphable);
	static std::set<MapCoord> GetCellsFromVertices(const std::set<VertexHeight>& points);
	static std::set<VertexHeight> GetVerticesFromCells(const std::set<MapCoord>& coords);
};

class CBuildingDataFS
{
public:

    FString House;
    FString TypeID;
    FString Health;
    FString Y;
    FString X;
    FString Facing;
    FString Tag;
    FString AISellable;
    FString AIRebuildable;
    FString PoweredOn;
    FString Upgrades;
    FString SpotLight;
    FString Upgrade1;
    FString Upgrade2;
    FString Upgrade3;
    FString AIRepairable;
    FString Nominal;
    bool Deleted = false;
};

class CUnitDataFS
{
public:
    FString House;
    FString TypeID;
    FString Health;
    FString Y;
    FString X;
    FString Facing;
    FString Status;
    FString Tag;
    FString VeterancyPercentage;
    FString Group;
    FString IsAboveGround;
    FString FollowsIndex;
    FString AutoNORecruitType;
    FString AutoYESRecruitType;
    bool Deleted = false;
};

class CAircraftDataFS
{
public:
    FString House;
    FString TypeID;
    FString Health;
    FString Y;
    FString X;
    FString Facing;
    FString Status;
    FString Tag;
    FString VeterancyPercentage;
    FString Group;
    FString AutoNORecruitType;
    FString AutoYESRecruitType;
    bool Deleted = false;
};

struct LatInfo
{
    int SmoothSet;
    int ClearSet;
    int LatSet;
    std::vector<int> IgnoredSets;
};

struct TerrainGeneratorOverlay
{
    WORD Overlay;
    std::vector<int> AvailableOverlayData;
};

struct TerrainGeneratorGroup
{
    double Chance = 0.0;
    std::vector<FString> Items;
    std::vector<int> AvailableTiles;
    bool HasExtraIndex = false;
    std::vector<TerrainGeneratorOverlay> Overlays;
    std::vector<FString> OverlayItems;
};

struct BuildingPowers
{
    int TotalPower;
    int Output;
    int Drain;
};

struct OverlayTypeData
{
    bool Rock;
    bool Crate;
    bool Veins;
    bool Wall;
    bool Crushable;
    bool Tiberium;
    bool Rubble;
    bool TerrainRock;
    bool RailRoad;
    bool Overrides;
    bool Road;
    FString CustomPaletteName;
    RGBClass RadarColor;
};

struct TubeData
{
    MapCoord StartCoord;
    int StartFacing;
    MapCoord EndCoord;
    std::vector<int> Facings;
    std::vector<MapCoord> PathCoords;
    bool PositiveFacing;
    FString key;
};

struct ExtraImageInfo
{
    int TileIndex;
    int TileSubIndex;
    int AltType;

    bool operator==(const ExtraImageInfo& other) const {
        return TileIndex == other.TileIndex &&
            TileSubIndex == other.TileSubIndex &&
            AltType == other.AltType;
    }

    bool operator<(const ExtraImageInfo& other) const {
        if (TileIndex != other.TileIndex)
            return TileIndex < other.TileIndex;
        if (TileSubIndex != other.TileSubIndex)
            return TileSubIndex < other.TileSubIndex;
        return AltType < other.AltType;
    }
};

struct BuildingDataExt
{
    ~BuildingDataExt()
    {
        if (Foundations)
            delete Foundations;
        if (LinesToDraw)
            delete LinesToDraw;
    }

    bool IsCustomFoundation() const
    {
        return Foundations != nullptr;
    }

    int Width{ 0 };
    int Height{ 0 };
    int RealWidth{ 0 };
    int RealHeight{ 0 };
    std::vector<MapCoord>* Foundations{ nullptr };
    std::vector<std::pair<MapCoord, MapCoord>>* LinesToDraw{ nullptr };
    std::vector<POINT> DamageFireOffsets;
    std::vector<MapCoord> BottomCoords;
};

struct BuildingRenderData
{
    RemapColor HouseColor;
    FString ID;
    short X;
    short Y;
    short Facing;
    short Strength;
    unsigned char PowerUpCount;
    FString PowerUp1;
    FString PowerUp2;
    FString PowerUp3;
    bool poweredOn;
};

struct BaseNodeDataExt
{
    int BuildingID;
    int BasenodeID;
    FString House;
    int X;
    int Y;
    FString ID;

    bool operator==(const BaseNodeDataExt& another) const
    {
        return
            BuildingID == another.BuildingID &&
            BasenodeID == another.BasenodeID &&
            X == another.X &&
            Y == another.Y &&
            House == another.House &&
            ID == another.ID;
    }
};

struct TileAnimation
{
    int TileIndex;
    int AttachedSubTile;
    int XOffset;
    int YOffset;
    int ZAdjust;
    FString AnimName;
    FString ImageName;
};

struct TechnoAttachment
{
    FString ID;
    enum YSortPosition : char
    {
        Default = 0,
        Top = 1,
        Bottom = 2,
    };
    YSortPosition YSortPosition;
    int F;
    int L;
    int H;
    int DeltaX;
    int DeltaY;
    unsigned char RotationAdjust;
    bool IsOnTurret;
};

struct CellDataExtColdData
{
    std::vector<BaseNodeDataExt> BaseNodes;
    // first = index of StructureIndexMap, second = index in GetBuildingTypeID 
    std::vector<std::pair<short, short>> Structures;

    // first = index, second = type 
    std::vector<std::pair<short, short>> Terrains;
    std::vector<std::pair<short, short>> Smudges;
    // stores smudge index for dragging
    std::vector<short> SmudgeParts;

    struct BuildingRenderPart
    {
        short Part;
        bool IsBottom;
        bool hasFire;
        int DrawX;
        int DrawY;
        int Status;
        ImageDataClassSafe* pData;
        Palette* pPal;
        Renderer::Building* pBuilding;
    };
    struct BaseNodeRenderPart
    {
        short Part;
        int DrawX;
        int DrawY;
        int INIIndex;
        ImageDataClassSafe* pData;
        Palette* pPal;
        BaseNodeDataExt* Data;
        Renderer::BuildingType* pType;
        RemapColor HouseColor;
    };
    std::vector<BuildingRenderPart> BuildingRenderParts;
    std::vector<BaseNodeRenderPart> BaseNodeRenderParts;

    // paste preview, only valid while a paste operation is previewed
    const char* PasteInfantry[3] = { nullptr, nullptr, nullptr };
    const char* PasteBuilding = nullptr;
    const char* PasteUnit = nullptr;
    const char* PasteAircraft = nullptr;
    const char* PasteSmudge = nullptr;
    const char* PasteTerrain = nullptr;

    // true when nothing is stored, so the entry can be dropped from the cold table
    bool IsEmpty() const
    {
        return BaseNodes.empty() && Structures.empty() && Terrains.empty()
            && Smudges.empty() && SmudgeParts.empty()
            && BuildingRenderParts.empty() && BaseNodeRenderParts.empty()
            && PasteInfantry[0] == nullptr && PasteInfantry[1] == nullptr
            && PasteInfantry[2] == nullptr && PasteBuilding == nullptr
            && PasteUnit == nullptr && PasteAircraft == nullptr
            && PasteSmudge == nullptr && PasteTerrain == nullptr;
    }

    void Structures_insert(short key, short value)
    {
        for (auto& p : Structures) {
            if (p.first == key) {
                p.second = value;
                return;
            }
        }
        Structures.emplace_back(key, value);
    }

    short Structures_find(short key)
    {
        for (auto& p : Structures) {
            if (p.first == key)
                return p.second;
        }
        return -1;
    }

    void Structures_erase(short key)
    {
        for (auto it = Structures.begin(); it != Structures.end(); ++it) {
            if (it->first == key) {
                Structures.erase(it);
                return;
            }
        }
    }

    void Terrains_insert(short key, short value)
    {
        for (auto& p : Terrains) {
            if (p.first == key) {
                p.second = value;
                return;
            }
        }
        Terrains.emplace_back(key, value);
    }

    short Terrains_find(short key)
    {
        for (auto& p : Terrains) {
            if (p.first == key)
                return p.second;
        }
        return -1;
    }

    void Terrains_erase(short key)
    {
        for (auto it = Terrains.begin(); it != Terrains.end(); ++it) {
            if (it->first == key) {
                Terrains.erase(it);
                return;
            }
        }
    }

    void Smudges_insert(short key, short value)
    {
        for (auto& p : Smudges) {
            if (p.first == key) {
                p.second = value;
                return;
            }
        }
        Smudges.emplace_back(key, value);
    }

    short Smudges_find(short key)
    {
        for (auto& p : Smudges) {
            if (p.first == key)
                return p.second;
        }
        return -1;
    }

    void Smudges_erase(short key)
    {
        for (auto it = Smudges.begin(); it != Smudges.end(); ++it) {
            if (it->first == key) {
                Smudges.erase(it);
                return;
            }
        }
    }

    void SmudgeParts_insert(short value)
    {
        for (auto& v : SmudgeParts) {
            if (v == value) {
                return;
            }
        }
        SmudgeParts.push_back(value);
    }

    short SmudgeParts_find(short value)
    {
        for (auto& v : SmudgeParts) {
            if (v == value)
                return 1;
        }
        return -1;
    }

    void SmudgeParts_erase(short value)
    {
        for (auto it = SmudgeParts.begin(); it != SmudgeParts.end(); ++it) {
            if (*it == value) {
                SmudgeParts.erase(it);
                return;
            }
        }
    }
};

struct CellDataExt
{
    WORD X;
    WORD Y;

    WORD NewOverlay = 0xFFFF;

    bool AroundPlayerLocation : 1 = false;
    bool AroundHighBridge : 1 = false;

    // for locate cell
    bool drawCell : 1 = false;

    // for smooth water
    bool IsWater : 1 = false;
    bool Processed : 1 = false;

    // for raise ground
    bool Adjusted : 1 = false;
    bool CreateSlope : 1 = false;

    // for create shore
    bool ShoreProcessed : 1 = false;
    bool ShoreLATNeeded : 1 = false;

    // for terrain generation
    bool AddRandomTile : 1 = false;

    // for line tool
    bool LineToolProcessed : 1 = false;

    // for paste
    bool IsPasteCell : 1 = false;

	// for lighting preview
    LightingSourceTint Lighting = { 0.0f , 0.0f , 0.0f , 0.0f };

    bool HasAnim : 1 = false;
    bool HasAnnotation : 1 = false;

    // short is enough: every value written here comes from a CellData short field
    short RecordMinimapUpdateIndex[3] = { -1 } ;
    char DamagedFires[8] = { -1 };

    // remapable overlay
    RemapColor RemapableColor = RGB(255, 0, 0);
    int CenterBuildingIndex = -1; 
    int NearestCenterCellIndex = -1;

    CellDataExt();
};

enum class EIndexType : int {
    Trigger = 0,
    Tag,
    Team,
    Script,
    TaskForce,
    AITrigger,
    Generic
};

class HistoryRecord {
public:
    virtual ~HistoryRecord() = default;
};

struct TerrainRecordView
{
    CMapData& map;
    std::span<CellDataExt> cells;
    std::span<WORD> overlays;
    std::span<BYTE> overlayFrames;
    int overlayStride;
    bool (*forceBaseTile)(int) = nullptr;
};

class TerrainRecord : public HistoryRecord {
public:
    int left = 0;
    int top = 0;
    int bottom = 0;
    int right = 0;


    std::vector<BYTE> data;
    bool compressed = false;

    void record(int left, int top, int right, int bottom, bool exactGround = false);
    void record(const TerrainRecordView& view, int left, int top, int right, int bottom, bool exactGround);
    void recover();
    void recover(const TerrainRecordView& view);
};

struct MeasurementRecord
{
    std::vector<TwoPointStruct> TwoPointDistance;
    MapCoord AxialSymmetryLine[2];
    MapCoord CentralSymmetryCenter;
    std::vector<std::pair<MapCoord, MapCoord>> AxialSymmetricPoints;
    std::vector<std::pair<MapCoord, MapCoord>> CentralSymmetricPoints;
    std::vector<std::pair<MapCoord, float>> Circles;
    std::vector<PathDistanceStruct> PathDistances;
};

class ObjectRecord : public HistoryRecord {
public:
    enum RecordType : int
    {
        Building = 0x00000001,
        Unit = 0x00000002,
        Aircraft = 0x00000004,
        Infantry = 0x00000008,
        Terrain = 0x00000010,
        Smudge = 0x00000020,
        Basenode = 0x00000040,
        Tunnel = 0x00000080,
        Waypoint = 0x00000100,
        Celltag = 0x00000200,
        Annotation = 0x00000400,
        Measurements = 0x00000800,
        GeometricAnnotation = 0x00001000,
        LocalSize = 0x00002000,
        MaxPlayers = 0x00004000,
    };
    int recordFlags = 0;
    int recordedFlages = 0;
    bool exactObjectSections = false;
    INISectionSnapshot objectSections;
    std::vector<FString> BuildingList;
    std::vector<FString> UnitList;
    std::vector<FString> AircraftList;
    std::vector<FString> InfantryList;
    FMap<FString> TerrainList;
    std::vector<FString> SmudgeList;
    FMap<std::vector<FString>> BasenodeList;
    std::vector<FString> TunnelList;
    FMap<FString> WaypointList;
    std::optional<FString> MaxPlayersValue;
    FMap<FString> CelltagList;
    FMap<FString> AnnotationList;
    FMap<FString> GeometricAnnotationList;
    std::vector<EditedMarks> DrawEditedMarkList;
    std::unique_ptr<MeasurementRecord> MeasurementRecords;
    struct bounds
    {
		short left;
		short top;
		short width;
		short height;
	} bound;

	void record(int recordType, bool exactObjects = false);
    void appendRecord(int recordType);
    void recover();

    static ObjectRecord* ObjectRecord_HoldingPtr;

private:
    struct TerrainSlot
    {
        CTerrainData object;
        int cellIndex = -1;
        short terrainIndex = -1;
        int terrainType = -1;
    };
    std::vector<TerrainSlot> terrainSlots;
};

class MixedRecord : public HistoryRecord {
public:
    TerrainRecord terrain;
    ObjectRecord object;

    void record(int left, int top, int right, int bottom, int recordType, bool exactObjects = false);
    void recover();
};

class HistoryList {
public:
    void add(std::unique_ptr<HistoryRecord> rec) {
        records.emplace_back(std::move(rec));
    }

    void add(int recordType) {
        auto data = std::make_unique<ObjectRecord>();
        data->record(recordType);
        records.emplace_back(std::move(data));
    }

    void add(int left, int top, int right, int bottom, int recordType) {
        auto data = std::make_unique<MixedRecord>();
        data->record(left, top, right, bottom, recordType);
        records.emplace_back(std::move(data));
    }

    void insert(size_t index, std::unique_ptr<HistoryRecord> rec) {
        if (index > records.size()) {
            index = records.size();
        }
        records.insert(records.begin() + index, std::move(rec));
    }

    void insert(size_t index, int recordType) {
        auto data = std::make_unique<ObjectRecord>();
        data->record(recordType);
        if (index > records.size()) {
            index = records.size();
        }
        records.insert(records.begin() + index, std::move(data));
    }

    void insert(size_t index, int left, int top, int right, int bottom, int recordType, bool exactObjects = false) {
        auto data = std::make_unique<MixedRecord>();
        data->record(left, top, right, bottom, recordType, exactObjects);
        if (index > records.size()) {
            index = records.size();
        }
        records.insert(records.begin() + index, std::move(data));
    }

    void erase(size_t index) {
        if (index < records.size()) {
            records.erase(records.begin() + index);
        }
    }

    void resize(size_t newSize) {
        records.resize(newSize);
    }

    void reserve(size_t capacity) {
        records.reserve(capacity);
    }

    void clear() {
        records.clear();
    }

    HistoryRecord* get(size_t index) {
        if (index >= records.size()) return nullptr;
        return records[index].get();
    }

    size_t size() const { return records.size(); }

private:
    std::vector<std::unique_ptr<HistoryRecord>> records;
};

struct CustomTileBlock
{
    int TileIndex;
    int FrameTileIndex;
    int SubTileIndex;
    int Height;
    bool HasTileBlock = false;
    bool HasFrameTileBlock = false;
    void SetTileBlock(int tile, int subtile, int height);
    int GetHeight() const;
    CTileBlockClass* GetDisplayTileBlock();
    CTileBlockClass* GetTileBlock();
    int GetDisplayTileIndex() const;
};

struct CustomTile
{
    int Width;
    int Height;
    std::unique_ptr<CustomTileBlock[]> TileBlockDatas;
    void Initialize(int witdh, int height);
};

enum class PathfindingMoveType : int
{
    NormalLand = 0,
    DestructiveLand,
    NormalSea,
    DestructiveSea,
    NormalAmphibian,
    DestructiveAmphibian,
    Train,
};

enum class PathfindingObjectType : int
{
    Vehicle = 0,
    Infantry
};

class CMapDataExt : public CMapData
{
public:
    static CMapDataExt* GetExtension()
    {
        return reinterpret_cast<CMapDataExt*>(&CMapData::Instance());
    }
    enum OverlayCreditsType
    {
        OverlayCredits_Riparius = 0,
        OverlayCredits_Cruentus = 1,
        OverlayCredits_Vinifera = 2,
        OverlayCredits_Aboreus = 3,
        OverlayCredits_NumOf
    };

    void PackExt(bool UpdatePreview, bool Description);
    static void UnPackExt(CINI& ini, std::vector<IsoMapPack5Entry>& entry);
    // just alter CellData size for lua.restore_snapshot
    bool ResizeMap_AllocCellData(MapRect* const pRect);
    bool ResizeMapExt(MapRect* const pRect);
    
    enum OreType { Riparius = 0, Cruentus, Vinifera, Aboreus };
    int GetOreValue(unsigned short nOverlay, unsigned char nOverlayData);
    int GetOreValueAt(CellData& cell);
    void InitOreValue();
    static bool IsOre(unsigned short nOverlay);
    void ProcessBuildingType(const char* ID);

    bool IsTileIntact(int x, int y, int startX = -1, int startY = -1, int right = -1, int bottom = -1);
    std::vector<MapCoord> GetIntactTileCoords(int x, int y, bool oriIntact);
    static LandType GetAltLandType(int tileIndex, int TileSubIndex);
    static LandType GetLandType(int tileIndex, int TileSubIndex);
    void PlaceTileAt(int X, int Y, int index, int callType = -1,
        int clipMinX = std::numeric_limits<int>::min(), int clipMinY = std::numeric_limits<int>::min(),
        int clipMaxX = std::numeric_limits<int>::max(), int clipMaxY = std::numeric_limits<int>::max(),
        const std::set<MapCoord>* clipCells = nullptr);
    void SetHeightAt(int X, int Y, int height);
    static void ReplaceRampWithFlat(int X, int Y);

    //void InitializeBuildingTypesExt(const char* ID);
    static void InitializeAllHdmEdition(bool updateMinimap = true,
        bool reloadCellDataExt = true,
        bool reloadImages = true);
    static void InitializeTileData();
    static void InitializeTileDataInfo();
    static void UpdateTriggers();
    static FString AddTrigger(std::shared_ptr<Trigger> trigger);
    static FString AddTrigger(FString id);
    static std::shared_ptr<Trigger> GetTrigger(FString id);
    static void DeleteTrigger(FString id);
    static void ReloadTrigger(const FString& id);
    static void CreateRandomGround(int TopX, int TopY, int BottomX, int BottomY, 
        int scale, std::vector<std::pair<std::vector<int>, float>> tiles,
        bool override, bool multiSelection, bool onlyClear = false, bool ignoreLandType = false);
    static void CreateRandomOverlay(int TopX, int TopY, int BottomX, int BottomY,
        std::vector<std::pair<std::vector<TerrainGeneratorOverlay>, float>> overlays,
        bool override, bool multiSelection, std::vector<MapCoord>& processedTiles, bool onlyClear = false, bool ignoreLandType = false);
    static void CreateRandomTerrain(int TopX, int TopY, int BottomX, int BottomY,
        std::vector<std::pair<std::vector<FString>, float>> terrains, 
        bool override, bool multiSelection, std::vector<MapCoord>& processedTiles, bool onlyClear = false, bool ignoreLandType = false);
    static void CreateRandomSmudge(int TopX, int TopY, int BottomX, int BottomY,
        std::vector<std::pair<std::vector<FString>, float>> smudges,
        bool override, bool multiSelection, bool onlyClear = false, bool ignoreLandType = false);

    static unsigned short CurrentRenderBuildingStrength;
    static std::unordered_map<int, BuildingDataExt> BuildingDataExts;
    static FHashMap<int> BuildingTypes;
    static std::vector<BuildingRenderData> BuildingRenderDatasFix;
    static std::vector<OverlayTypeData> OverlayTypeDatas;
    static void UpdateFieldStructureData_Optimized();
    static void UpdateFieldStructureData_Index(int iniIndex, ppmfc::CString value = "", bool refreshCenter = true);
    static void SmoothAll();
    static void SmoothTileAt(int X, int Y, bool gameLAT = false);
    static bool CreateSlopeAt(int x, int y, bool IgnoreMorphable = false, bool considerRamp = false);
    static int GetRampIndex(int tileIndex, int rampType);
    static void SmoothWater();
    static BuildingPowers GetStructurePower(CBuildingData object);
    static BuildingPowers GetStructurePower(ppmfc::CString value);
    static void GetBuildingDataByIniID(int bldID, CBuildingData& data);
    static int GetSafeTileIndex(int idx);
    static bool IsBridgeTerrainTile(int tile);
    static bool IsBridgeTileSet(int tileSet);
    static bool IsExtraBridgeOverlay(WORD overlay);
    static int GetSafeSubTileIndex(int tile, int idx);
	static void AddCellTagExt(const char* lpTag, int dwPos);

	// damageStage = -1 means read the target cell overlayData to determine
    static void PlaceWallAt(int dwPos, int overlay, int damageStage = -1, bool firstRun = true);
    static int GetInfantryAt(int dwPos, int dwSubPos = -1);
    static std::vector<int> GetStructureSize(ppmfc::CString structure);
    static ppmfc::CString GetFacing(MapCoord oldMapCoord, MapCoord newMapCoord, ppmfc::CString currentFacing, int numFacings = 8);
    static int GetFacing(MapCoord oldMapCoord, MapCoord newMapCoord, int numFacings = 8);
    static int GetFacing4(MapCoord oldMapCoord, MapCoord newMapCoord);
    static std::vector<MapCoord> FindPath(MapCoord from, MapCoord to, PathfindingMoveType type, PathfindingObjectType objectType,
        bool destroyOverlay = false, bool ignoreBuilding = false, bool ignoreTree = false,
        std::vector<unsigned char>* outLevels = nullptr,
        bool noCliffBack = true,
        std::vector<unsigned char>* outHeights = nullptr,
        bool* outReachable = nullptr);
    static bool IsValidTileSet(int tileset, bool allowToPlace = true);
    static ppmfc::CString GetAvailableIndex(EIndexType type = EIndexType::Generic);
    static void UpdateMapSectionIndicies(const ppmfc::CString& lpSection);
    inline static bool HasAnnotation(int pos)
    {
        return CMapDataExt::CellDataExts[pos].HasAnnotation;
    }
    static void UpdateAnnotation();
    static void UpdateGeometricAnnotation();
    inline static bool IsCoordInFullMap(int X, int Y)
        {
            return X >= 0 && Y >= 0 &&
                X < CMapData::Instance->MapWidthPlusHeight &&
                Y < CMapData::Instance->MapWidthPlusHeight;
        };
    inline static bool IsCoordInFullMap(int CoordIndex)
    {
        return IsCoordInFullMap(CMapData::Instance->GetXFromCoordIndex(CoordIndex), CMapData::Instance->GetYFromCoordIndex(CoordIndex));
    }
    inline static bool IsCoordInFullMap(MapCoord coord)
    {
        return IsCoordInFullMap(coord.X, coord.Y);
    }
    static CellData ExtTempCellData;
    inline static CellData* TryGetCellAt(int X, int Y)
    {
        if (IsCoordInFullMap(X, Y))
            return CMapData::Instance->GetCellAt(X, Y);
        else
        {
            ExtTempCellData.Infantry[0] = -1;
            ExtTempCellData.Infantry[1] = -1;
            ExtTempCellData.Infantry[2] = -1;
            ExtTempCellData.Unit = -1;
            ExtTempCellData.Aircraft = -1;
            ExtTempCellData.Structure = -1;
            ExtTempCellData.BaseNode.BasenodeID = -1;
            ExtTempCellData.BaseNode.BuildingID = -1;
            ExtTempCellData.Terrain = -1;
            ExtTempCellData.Smudge = -1;
            ExtTempCellData.Height = 0;
            ExtTempCellData.TileIndex = 0;
            ExtTempCellData.TileSubIndex = 0;
            ExtTempCellData.Flag.NotAValidCell = 1;
            return &ExtTempCellData;
        }
    }
    inline static CellData* TryGetCellAt(int nIndex)
    {
        return TryGetCellAt(CMapData::Instance->GetXFromCoordIndex(nIndex), CMapData::Instance->GetYFromCoordIndex(nIndex));
    }

    static void CheckCellLow(bool steep, int loopCount = 0, bool IgnoreMorphable = false, std::vector<int>* ignoreList = nullptr);
    static void CheckCellRise(bool steep, int loopCount = 0, bool IgnoreMorphable = false, std::vector<int>* ignoreList = nullptr);
    static std::set<VertexHeight> GetSmoothedVertexHeight(const std::set<VertexHeight>& initVertices,
         bool steep, bool IgnoreMorphable = false, bool usePathfinding = false);
    static void RefreshAllWindows();
    static void GenerateNoiseSlopeTerrain(
        const std::set<MapCoord>& region,
        int minHeight,
        int baseHeight,
        int maxHeight,
        int minMarcoHeight,
        int maxMarcoHeight,
        bool steep,
        float frequency,
        float macroFrequency,
        int relaxIterations,
        MapCoord start,
        MapCoord end,
        int startHeight,
        int endHeight,
        bool avoidEdges);

    std::string convertToExtendedOverlayPack(const std::string& input);
    std::string convertFromExtendedOverlayPack(const std::string& input);

    void SetNewOverlayAt(int x, int y, WORD ovr, bool smoothOre = true);
    void SetNewOverlayAt(int pos, WORD ovr, bool smoothOre = true);
    void SetNewOverlayDataAt(int x, int y, byte ovrd, bool smoothOre = true);
    void SetNewOverlayDataAt(int pos, byte ovrd, bool smoothOre = true);
    WORD GetOverlayAt(int x, int y);
    WORD GetOverlayAt(int pos);
    static OverlayTypeData GetOverlayTypeData(WORD index);
    static void AssignCellData(CellData& dst, const CellData& src);
    std::unique_ptr<TerrainRecord> MakeTerrainRecord(int left, int top, int right, int bottom);
    static ObjectRecord* MakeObjectRecord(int recordType, bool recordOnce = false);
    static void MakeMixedRecord(int left, int top, int right, int bottom, int recordType);
    static void CommitMixedRecord(std::unique_ptr<MixedRecord> record);
    static void MakePreviewRecord(int left, int top, int right, int bottom);
    static void RestorePreviewRecord();

    static void UpdateFieldStructureData_RedrawMinimap();
    static void UpdateFieldUnitData_RedrawMinimap();
    static void UpdateFieldInfantryData_RedrawMinimap();
    static void UpdateFieldAircraftData_RedrawMinimap();

    static int GetPlayerLocationCountAtCell(int x, int y);
    static MapFormat::PlayerStartCells ReadPlayerWaypointCells(CINI& ini);
    static int GetPlayerWaypointLimit();
    static int FirstOrdinaryWaypoint();
    static void RedrawWaypointAt(int packedCell);
    static void RedrawPlayerWaypoints(const MapFormat::PlayerStartCells* previous = nullptr);
    static int GetBuildingTypeIndex(const FString& ID);
	static CustomTile* GetCustomTile(int tileIndex);
	static int GetCustomTileSet(int tileIndex);
    static int GetCustomTileIndex(int tileSet, int tileIndex);
    static std::vector<TechnoAttachment>* GetTechnoAttachmentInfo(const FString& ID);

    static std::map<int, MapCoord> BuildingCenterCoords;
    static void RemapableOverlay_RefreshBuildingIndices();
    static void RemapableOverlay_CheckNeighbor(int currentIdx,
        int neighborIdx,
        int& bestCenterCellIdx,
        int& bestDistSqr);
    static void RemapableOverlay_AddBuilding(int buildingIndex, const MapCoord& center);
    static void RemapableOverlay_RemoveBuilding(int buildingIndex);

    static void GetBuildingDataFS(const char* str, CBuildingDataFS& data);
    static void GetUnitDataFS(const char* str, CUnitDataFS& data);
    static void GetAircraftDataFS(const char* str, CAircraftDataFS& data);
	static void GetInfantryData(const char* str, CInfantryData& data);
	static CBuildingDataFS& GetBuildingDataFsFromMap(size_t index);
    static CUnitDataFS& GetUnitDadaFsFromMap(size_t index);
    static CAircraftDataFS& GetAircraftDataFsFromMap(size_t index);
    static CInfantryData& GetInfantryDataFromMap(size_t index);

    static int OreValue[4];
    static std::vector<LatInfo> Tile_to_lat;
    static std::set<int> Lat_releated_sets;
    static std::map<int, std::vector<int>> Same_Smooth_tile_lats;
    static std::vector<int> TileSet_starts;

    static CellDataExt CellDataExt_FindCell;
    static std::vector<CellDataExt> CellDataExts;

    static CellDataExtColdData& GetCold(int index);
    static CellDataExtColdData* GetColdOrNull(int index);
    static void PruneColdIfEmpty(int index);
    static void ClearColdFields(void (*clearFields)(CellDataExtColdData&));
    static void ClearColds();
    static CellDataExtColdData EmptyCold;
    static const std::unordered_map<int, CellDataExtColdData>& GetColdEntries();
    //static MapCoord CurrentMapCoord;
    static MapCoord CurrentMapCoordPaste;
    static std::unordered_map<CTileBlockClass*, TileBlockExt> TileBlockDataExt;
    static void BuildBaseHeightMask(CTileBlockClass* subTile);
    // 0 = not bound, 1 = left, 2 = top, 3 = right, 4 = bottom
    // 5 = top-left, 6 = top-right, 7 = bottom-left, 8 = bottom-right
	static int IsBlueMapBound(int x, int y);
	static int IsBlueMapBound();
	static bool CellCannotDrag(int x, int y);
    static bool IsHiddenCell(CellData* pCell);
    static void RaiseVertices(int X, int Y, bool raise, bool IgnoreMorphable = false, bool steep = false);
    static void RaiseGrounds(int X, int Y, bool raise, UINT nFlags); 
	static void AdjustHeightAt(int x, int y, int offset);
	static void SetHeightForSameTileSet(int x, int y, int height, std::vector<int> tilesets);
	static void SetHeightForSameTileIndex(int x, int y, int height, int tileindex);
	static void FindConnectedTiles(std::unordered_map<int, bool>& process, int startX, int startY);

	static CTileTypeClass* TileData;
    static int TileDataCount;
    static int CurrentTheaterIndex;

    static int PaveTile;
    static int GreenTile;
    static int MiscPaveTile;
    static int Medians;
    static int PavedRoads;
    static int ShorePieces;
    static int WaterBridge;
    static int BridgeSet;
    static int WoodBridgeSet;
    struct ExtraBridgeSet
    {
        int TileSet;
        WORD OverlayY;
        WORD OverlayX;
        FString Name;
    };
    static std::vector<ExtraBridgeSet> ExtraBridgeSets;
    static int HeightBase;
    static int ClearSet;
    static int RampBase;
    static Palette Palette_ISO;
    static Palette Palette_ISO_NoTint;
    static Palette Palette_Shadow;
    static Palette Palette_AlphaImage;
    static FHashSet LightingBuildingTypes;
    static int AutoShore_ShoreTileSet;
    static int AutoShore_GreenTileSet;
    static std::unordered_set<int> ShoreTileSets;
    static std::unordered_map<int, bool> SoftTileSets; // soft = affected by shore logic
    static FString BitmapImporterTheater;
    static int BitmapImporterWidth;
    static int BitmapImporterHeight;
    static float ConditionYellow;
    static float ConditionRed;
    static bool DeleteBuildingByIniID;
    static FHashMap<std::shared_ptr<Trigger>> Triggers;
    static std::vector<short> StructureIndexMap;
    static std::vector<TubeData> Tubes;
    static RemapColor GetHouseRemapColor(const char* house, const char* colorName = nullptr);
    static void LoadHouseColors();
    static FHashMap<RemapColor> Colors;
    static FHashMap<COLORREF> WAETriggerColors;
    static std::unordered_map<int, TileAnimation> TileAnimations;
    // 0 = tem, 1 = sno, 2 = urban, 3 = newurban, 4 = lunar, 5 = desert
    static std::unordered_map<int, FString> TileSetOriginSetNames[6];
    static FHashSet TerrainPaletteBuildings;
    static FHashSet DamagedAsRubbleBuildings;
    static std::unordered_set<int> RedrawExtraTileSets;
    static std::unordered_set<int> TunnelTileSets;
    static std::unordered_set<int> NoHeightRedrawTileSets;
    static std::unordered_map<int, Palette*> TileSetPalettes;
    static int NewINIFormat;
    static int X_PLUS_Y_LIMIT;

    static constexpr int MAX_MAP_WIDTH_PLUS_HEIGHT = 2048;
    static int GetXPlusYLimit(int mapWidthPlusHeight);
    static bool IsInMapPreviewRect(int x, int y)
    {
        auto pThis = GetExtension();
        return x >= 0 && y >= 0 && x < pThis->Size.Width && y < pThis->Size.Height;
    }

    static std::vector<WORD> NewOverlay;
    static std::vector<BYTE> NewOverlayData;
    static HistoryList UndoRedoDatas;
    static HistoryList PreviewHistoryData;
    static bool RecordingPreviewHistory;
    static int UndoRedoDataIndex;
    static bool IsLoadingMapFile;
    static bool IsMMXFile;
    static bool IsUTF8File;
    static bool SkipBuildingOverlappingCheck;
    static FMap<FSet> PowersUpBuildings;
    static FSet PowersUpBuildingSet;
    static bool PlaceStructure_Preview;
    static std::map<int, BuildingRenderData> PlaceStructure_OldData;
    static FMap<std::pair<byte, byte>> SmudgeSizes;
	static std::array<std::set<int>, 20> RampTileIndices;

	static std::map<ExtraImageInfo, std::pair<POINT, POINT>> TileBlockExtraOffsets;
    static std::map<int, std::vector<CustomTile>> CustomTiles;
    static FMap<COLORREF> CustomWaypointColors;
    static FMap<COLORREF> CustomCelltagColors;
    static FMap<std::vector<TechnoAttachment>> TechnoAttachments;
    static FMap<FMap<FString>> MapInlineComments;
    static FMap<FMap<FString>> MapFrontlineComments;
    static FMap<FString> MapInsectionComments;
    static FMap<FString> MapFrontsectionComments;
    const static std::vector<FString> TechnoStates;
    static bool IsNewMap;
    static bool SkipUpdateMinimap;
    static bool IsImportingMap;
    static bool Init_OpenMinimap;
    static void UpdateExtraLighting();
    static float ExtraUnitLight;
    static float ExtraInfantryLight;
    static float ExtraAircraftLight;
    static bool IsInitingPropertyDialog;
    static std::set<VertexHeight> RampGeneratorAnchors;
    static int RampGeneratorAnchorHeight;

    static std::vector<CUnitDataFS> UnitDatasExt;
    static std::vector<CAircraftDataFS> AircraftDatasExt;
    static std::vector<CBuildingDataFS> BuildingDatasExt;

private:
    using ColdCellMap = std::unordered_map<int, CellDataExtColdData>;
    static ColdCellMap CellDataExtColds;
    static ColdCellMap::iterator EraseCold(ColdCellMap::iterator entry);
};
