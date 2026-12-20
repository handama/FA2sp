#pragma once

#include <CMapData.h>
#include "..\Ext\CMapData\Body.h"
#include <set>
#include <concepts>

#include "ClipboardRows.h"

#pragma pack(push, 1)
struct MyClipboardData
{
    int X;
    int Y;
    unsigned short Overlay;
    unsigned char OverlayData;
    unsigned short TileIndex;
    unsigned short TileIndexHiPart;
    unsigned char TileSubIndex;
    unsigned char Height;
    unsigned char IceGrowth;
    unsigned short TileSet;
    unsigned short TileSetSubIndex;
    CellData::CellDataFlag Flag;

    StringField TerrainData;
    StringField SmudgeData;
    StringField BuildingData;
    // for overlapped buildings
    StringField BuildingData_2;
    StringField BuildingData_3;
    StringField AircraftData;
    StringField InfantryData_1;
    StringField InfantryData_2;
    StringField InfantryData_3;
    StringField UnitData;
};
#pragma pack(pop)

struct TileRule {
    std::vector<int> sourceTiles;
    std::vector<int> destinationTiles;
    bool isRandom = false;
    bool hasHeightOverride = false;
    int heightOverride = -1; 
    bool hasSubIndexOverride = false;
    int subIndexOverride = -1; 
    bool reverse = false;
};

namespace ClipboardUnits { struct Links; }

// Row offsets survive clipboard relocking, placement sorting and map-edge clipping.
class ClipboardBuildingPreview
{
    std::unordered_map<size_t, uint32_t> seeds;
    uint32_t sequence = 0;

public:
    uint32_t Seed(uint32_t clipboardSequence, size_t rowOffset)
    {
        if (sequence != clipboardSequence)
        {
            seeds.clear();
            sequence = clipboardSequence;
        }
        auto& seed = seeds[rowOffset];
        if (!seed) seed = MapObjects::NewBuildingSeed();
        return seed;
    }

    void Finish() { seeds.clear(); }
};

class CopyPaste
{
public:
    static std::set<MapCoord> PastedCoords;
    static bool CopyWholeMap;
    static bool OnLButtonDownPasted;
    static bool IsCutting;
    static std::vector<TileRule> TileConvertRules;
	static char CurrentTileConvertTheaters[2];
	static void Copy(const std::set<MapCoord>& coords);
    static void Paste(int X, int Y, int nBaseHeight, MyClipboardData* data, size_t length, int recordType,
        const std::set<MapCoord>* validCoords = nullptr, ClipboardUnits::Links* areaLinks = nullptr, bool usePreview = true);
    static void PasteArea(int X, int Y, int nBaseHeight, MyClipboardData* data, size_t length, int recordType);
    static void LoadTileConvertRule(char sourceTheater, char currentTheater);
    static void ConvertTile(CellData& cell);
private:
    static const char* GetString(const MyClipboardData& cell, const StringField& field, MyClipboardData* pBufferBase);
};