#pragma once

#include <FA2PP.h>

#include <CIsoView.h>
#include "../../Miscs/RemapColor.h"
#include "../FA2Expand.h"
#include "SoftwareShadow.h"
#include "../../FA2sp.h"
#include "../CFinalSunDlg/Body.h"
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <ddraw.h>
#include <gdiplus.h>
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ddraw.lib")

using namespace Gdiplus;

struct CellData;
struct CellDataExt;
struct TileBlockExt;
struct ImageDataView;
struct TextureResource;
class ImageDataClassSafe;
class DirectXCore;
class DrawShapes;
class TextRenderer;

namespace Renderer
{
    class OverlayType;
    class ObjectType;
}

enum class PathfindingMoveType : int;
enum class PathfindingObjectType : int;

struct EditedMarks
{
    short X;
    short Y;
    short subPos;
};

struct Cell3DLocation
{
    short X;
    short Y;
    short Height;
};

struct DDBoundary
{
    unsigned dwWidth{};
    unsigned dwHeight{};
    long dpitch{};
};

struct DrawBuildings
{
    short index;
    short x;
    short y;
    short buildingIndex;
};

struct Veterancy
{
    int X;
    int Y;
    int VP;
    FString ID;
    bool Transp = false;
};

struct TilePlacement
{
    short X;
    short Y;
    short SubtileIndex;
};

struct TextCacheKey {
    std::wstring text;
    COLORREF textColor;
    COLORREF bgColor;
    int fontSize;
    bool bold;

    bool operator==(const TextCacheKey& other) const {
        return text == other.text &&
            textColor == other.textColor &&
            bgColor == other.bgColor &&
            fontSize == other.fontSize &&
            bold == other.bold;
    }
};

struct TextCacheEntry {
    int width;
    int height;
    std::vector<BGRStruct> pixels; 
};

struct TextCacheHasher {
    std::size_t operator()(const TextCacheKey& key) const {
        std::hash<std::wstring> whash;
        size_t h = whash(key.text);
        h ^= std::hash<int>()(key.fontSize) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>()((int)key.textColor ^ (int)key.bgColor) + (h << 6);
        h ^= std::hash<bool>()(key.bold) + (h << 7);
        return h;
    }
};

enum RendererLighting : int
{
    Current = 0,
    None,
    Normal,
    LightningStorm,
    Dominator,
};

enum MeasurementTypes : int
{
    TwoPointDistance = 0,
    SetSymmetryAxis,
    PlaceSymmetricPoint,
    SetCentralSymmetryCenter,
    PlaceCentralSymmetricPoint,
    PlaceCircleCenter,
    PlaceCircle,
    LineSegment,
    //ArrowSegment,
    PlaceCircle_Annotation,
    LineSegment_Annotation,
    ArrowSegment_Annotation,
    PathDistance,
};

struct TwoPointStruct
{
    MapCoord Point1;
    MapCoord Point2;
    bool drawText;
    bool hasArrow;
};

struct PathDistanceStruct
{
    MapCoord Point1{ 0, 0 };
    MapCoord Point2{ 0, 0 };
    std::vector<MapCoord> Path;
    std::vector<unsigned char> Levels;
    std::vector<unsigned char> Heights;
    bool Reachable = true;
};

struct HighBridgeLineStruct
{
    MapCoord Point;
    int Direction;
};

struct MouseCommandRecord
{
    int Command;
    int Type;
    int Param;
    bool calculateType = true;
    bool calculateParam = true;

    bool operator==(const MouseCommandRecord& other) const
    {
        return Command == other.Command
            && Type == other.Type
            && Param == other.Param;
    }
};

struct MouseCommandRecordHash
{
    std::size_t operator()(const MouseCommandRecord& r) const
    {
        std::size_t h1 = std::hash<int>{}(r.Command);
        std::size_t h2 = std::hash<int>{}(r.Type);
        std::size_t h3 = std::hash<int>{}(r.Param);
        std::size_t seed = h1;
        seed ^= h2 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        seed ^= h3 + 0x9e3779b9 + (seed << 6) + (seed >> 2);

        return seed;
    }
};

struct MouseCommandBrush
{
	int BrushSizeX;
	int BrushSizeY;
	int BrushSizeIndex;
};

// Animation preview playback (implemented in Body.AnimPreview.cpp).
// Overlays an SHP animation on the already rendered iso view; playback is
// interrupted by any mouse move or canvas redraw.
namespace AnimPreview
{
    // Plays the animation registered in art.ini, anchored to the map cell coord.
   // Loops until interrupted.
    bool Play(const FString& animId, MapCoord coord);
    // Stops playback and erases the remaining frame.
    void Stop();
    bool IsPlaying();
    // True when animId is the animation currently being played.
    bool IsSame(const FString& animId);

    // Used by CFinalSunDlgExt::PreTranslateMessageExt to detect and drive the timer.
    bool IsTimerMessage(UINT_PTR timerId);
    void OnTimer();
    // Called from SpecialDraw / SpecialDrawDirectX to interrupt on user interaction.
    void OnUserInterrupt();

    // Ends any playback and drops the cached frames. Must be called when the game
    // resources are reloaded (CLoadingExt::ClearItemTypes): the cached frames are
    // copies of the released SHP data, and the DirectX texture cache is keyed by
    // their addresses.
    void ClearCache();
}

class NOVTABLE CIsoViewExt : public CIsoView
{
public:
    static void ProgramStartupInit();
    static CIsoViewExt* GetExtension()
    {
        return (CIsoViewExt*)CIsoView::GetInstance();
    }

    BOOL PreTranslateMessageExt(MSG* pMsg);

    BOOL OnMouseWheelExt(UINT Flags, short zDelta, CPoint pt);

    void DrawLockedCellOutline(int X, int Y, int W, int H, COLORREF color, bool bUseDot, bool bUsePrimary, LPDDSURFACEDESC2 lpDesc, bool s1 = true, bool s2 = true, bool s3 = true, bool s4 = true);
    void DrawLockedCellOutlineX(int X, int Y, int W, int H, COLORREF color, COLORREF colorX, bool bUseDot, bool bUsePrimary, LPDDSURFACEDESC2 lpDesc, bool onlyX = false);
    void DrawLine(int x1, int y1, int x2, int y2, 
        COLORREF color, bool bUseDot, bool bUsePrimary, 
        LPDDSURFACEDESC2 lpDesc, const RECT& rect, bool bDashed = false, int nThickness = 1);
    void DrawLineRawDirectX(int x1, int y1, int x2, int y2, COLORREF color, bool bUseDot, bool bDashed = false, int nThickness = 1, bool bScreenSpace = true);
    void DrawLockedLines(const std::vector<std::pair<MapCoord, MapCoord>>& lines, int X, int Y, COLORREF color, bool bUseDot, bool bUsePrimary, LPDDSURFACEDESC2 lpDesc);
    void DirectXDrawLockedLines(const std::vector<std::pair<MapCoord, MapCoord>>& lines, int X, int Y, COLORREF color, bool bUseDot, bool bScreenSpace = false); 
    void DirectXDrawLockedCellOutline(int X, int Y, int W, int H, COLORREF color, bool bUseDot, bool s1 = true, bool s2 = true, bool s3 = true, bool s4 = true, bool bScreenSpace = false);
    void DirectXDrawLockedCellOutlineX(int X, int Y, int W, int H, COLORREF color, COLORREF colorX, bool bUseDot, bool onlyX = false);
    void DrawCelltag(int X, int Y, LPDDSURFACEDESC2 lpDesc);
    void DrawBitmap(FString filename, int X, int Y, LPDDSURFACEDESC2 lpDesc);
    void DrawWaypointFlag(int X, int Y, LPDDSURFACEDESC2 lpDesc);

    void ConfirmTube(bool addReverse = true);

    static void DrawEllipsePaint(int X, int Y, int majorRadius, COLORREF color, HDC hdc, const RECT& rect, int width = 2);
    static void DrawEllipseDirectX(int X, int Y, int majorRadius, COLORREF color, int width = 2, bool bScreenSpace = true);
    static void DrawLockedCellOutlinePaint(int X, int Y, int W, int H, COLORREF color, bool bUseDot, HDC hdc, HWND hwnd, bool s1 = true, bool s2 = true, bool s3 = true, bool s4 = true);
    static void DrawLockedCellOutlinePaintCursor(int X, int Y, int height, COLORREF color, HDC hdc, HWND hwnd, bool useHeightColor);
    static void DrawLockedCellOutlinePaintNewRaiseGroundCursor(
        int X, int Y, int height, COLORREF color, HDC hdc, HWND hwnd, bool useHeightColor, bool oneLine = false);
    static int GetSelectedSubcellInfantryIdx(int X = -1, int Y = -1, bool getSubcell = false);
    static void FillArea(int X, int Y, int ID, int Subtile, int oriX, int oriY);
    static void GetSameConnectedCells(int X, int Y, int oriX, int oriY, std::set<MapCoord>* selectedCoords = nullptr);
    static IDirectDrawSurface7* BitmapToSurface(IDirectDraw7* pDD, const CBitmap& bitmap);
    static void BlitTransparent(LPDIRECTDRAWSURFACE7 pic, int x, int y, int width = -1, int height = -1, BYTE alpha = 255, LPDIRECTDRAWSURFACE7 surface = nullptr);
    static void BlitTransparentDesc(LPDIRECTDRAWSURFACE7 pic, LPDIRECTDRAWSURFACE7 surface, DDSURFACEDESC2* pDestDesc,
        int x, int y, int width = -1, int height = -1, BYTE alpha = 255);
    static void BlitTransparentDescNoLock(LPDIRECTDRAWSURFACE7 pic, LPDIRECTDRAWSURFACE7 surface, DDSURFACEDESC2* pDestDesc,
        DDSURFACEDESC2& srcDesc, DDCOLORKEY& srcColorKey, int x, int y, int width = -1, int height = -1, BYTE alpha = 255);
    static void BlitSHPTransparent(LPDDSURFACEDESC2 lpDesc, int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL, BYTE alpha = 255, RemapColor houseColor = -1);
    static bool SaveImageDataToBMP(ImageDataClassSafe* pd, const char* outputPath);
    static void BlitSHPTransparent(CIsoView* pThis, void* dst, const RECT& window,
        const DDBoundary& boundary, int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL, 
        BYTE alpha = 255, RemapColor houseColor = -1, int extraLightType = -1, bool remap = false,
        std::vector<char>* objectOverlapMask = nullptr);
    static void DirectXOverlay(int x, int y, ImageDataClassSafe * pd, Renderer::OverlayType* pType,
         CellData* cell, CellDataExt* cellExt, bool isAroundRedrawCell);
    static void DirectXNormal(int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL,
        float alpha = 1.0f, RemapColor houseColor = -1, int extraLightType = -1, bool remap = false,
        byte stencilHeight = 0xFF, bool useStencilLogic = true);
    static void DirectXBitmap(int x, int y, FString_view name, float alpha = 1.0f, bool isScreenSpace = false);
    static void DirectXFlagOrCelltag(int x, int y, TextureResource* pTexture, float alpha = 1.0f);
    static void DirectXAlphaImage(int x, int y, ImageDataClassSafe* pd);
    static void BlitSHPTransparent_Building(CIsoView* pThis, void* dst, const RECT& window,
        const DDBoundary& boundary, int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL,
        BYTE alpha = 255, RemapColor houseColor = -1, bool isRubble = false, bool isTerrain = false);
    static void DirectXBuilding(int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL,
        float alpha = 1.0f, RemapColor houseColor = -1, bool isRubble = false, bool isTerrain = false,
        byte stencilHeight = 0xFF);       
    static void DirectXBaseNode(int x, int y, ImageDataClassSafe* pd, Palette* newPal = NULL,
        float alpha = 0.5f, RemapColor houseColor = -1, bool isTerrain = false);
    static void DirectXShadow(int x, int y, ImageDataClassSafe* pd, byte stencilHeight = 0xFF, bool overlap = false);
    static void BlitSHPTransparent_AlphaImage(CIsoView* pThis, void* dst, const RECT& window,
        const DDBoundary& boundary, int x, int y, ImageDataClassSafe* pd);
    static void BlitTerrain(CIsoView* pThis, void* dst, const RECT& window,
        const DDBoundary& boundary, int x, int y, CTileBlockClass* subTile, Palette* pal, BYTE alpha = 255,
        std::vector<byte>* mask = nullptr, std::vector<byte>* heightMask = nullptr, byte height = 0,
        std::vector<SoftwareShadow::CellHeight>* cellHeightMask = nullptr, int tileSet = -1, std::vector<char>* objectOverlapMask = nullptr);
    static void DirectXTerrain(int x, int y, CTileBlockClass* subTile, const TileBlockExt& dataExt, float alpha = 1.0f, char height = -1, bool onlyExtra = false);
    static void BlitCellHeightMask(std::vector<SoftwareShadow::CellHeight>& cellHeightMask, const RECT* window,
        int x, int y, CTileBlockClass* subTile, int height);
    static void BlitText(const std::wstring& text, COLORREF textColor, COLORREF bgColor,
        CIsoView* pThis, void* dst, const RECT& window, const DDBoundary& boundary,
        int x, int y, int fontSize = 20, BYTE alpha = 255, bool bold = false);
    static void MaskShadowPixels(const RECT& window, int x, int y, ImageDataClassSafe* pd,
        SoftwareShadow::Layer layer, std::vector<byte>& mask, std::vector<byte>& heightMask, byte height);
    static void DrawShadowMask(void* dst, const DDBoundary& boundary, const RECT& window, 
        const std::vector<byte>& mask, const std::vector<byte>& shadowHeightMask, const std::vector<SoftwareShadow::CellHeight>& cellHeightMask);
    static void ScaleBitmap(CBitmap* pBitmap, int maxSize, COLORREF bgColor, bool removeHalo = true, bool trim = true);
    static HRESULT ScaleSurface(LPDIRECTDRAWSURFACE7* lpSurface, float scaleFactor);
    static bool LoadAndScaleToBitmap(const ImageDataView* pData,
        CBitmap& outBitmap,
        int maxSize,
        COLORREF bgColor,
        bool trim = true,
        bool removeHalo = true);
    static std::vector<MapCoord> GetTubePath(int x1, int y1, int x2, int y2, bool first = true);
    static std::vector<int> GetTubeDirections(const std::vector<MapCoord>& path);
    static std::vector<MapCoord> GetPathFromDirections(int x0, int y0, const std::vector<int>& directions);
    static RECT GetScaledWindowRect();
    static void ReduceBrightness(IDirectDrawSurface7* pSurface, const RECT& rc);
    static int GetRandomTileIndex();

    // Last known good window rect, used when the window is minimized: Windows
    // reports a position around (-32000,-32000) for minimized windows, which
    // breaks every map<->screen coordinate conversion. GetValidWindowRect
    // substitutes the cached position while keeping the current size.
    static RECT LastValidWindowRect;
    static void GetValidWindowRect(HWND hwnd, RECT* rc);

    // flatMode 0 = auto, 1 = flat, 2 = height
    static void MapCoord2ScreenCoord(int& X, int& Y, int flatMode = 0);
    static bool ClipLineToRect(int& x1, int& y1, int& x2, int& y2, const RECT& rect);
    static void DrawMouseMove(HDC hDC, const RECT& rect);
    static void DrawCopyBound(HDC hDC);
    static void DrawBridgeLine(HDC hDC);
    static void DrawLineHDC(HDC hDC, int x1, int y1, int x2, int y2, int color, const RECT& rect, int size = 0);
    static void DrawArrowHDC(HDC hDC, int x1, int y1, int x2, int y2, int color, const RECT& rect, int size = 0);
    static void DrawDashLineHDC(HDC hDC, int x1, int y1, int x2, int y2, int color, const RECT& rect, int size = 0);
    static void DrawLineDirectX(int x1, int y1, int x2, int y2, int color, int size = 1, bool bScreenSpace = true);
    static void DrawArrowDirectX(int x1, int y1, int x2, int y2, int color, int size = 1, bool bScreenSpace = true);
    static void DrawDashLineDirectX(int x1, int y1, int x2, int y2, int color, int size = 1, bool bScreenSpace = true);
	static void DrawMultiMapCoordBorders(HDC hDC, const std::vector<MapCoord>& coords, COLORREF color, int offsetX = 0, int offsetY = 0, bool allowFullMap = false);
	static void DrawMultiMapCoordBorders(LPDDSURFACEDESC2 lpDesc, const std::vector<MapCoord>& coords, COLORREF color, bool allowFullMap = false);
	static void DrawMultiMapCoordBorders(LPDDSURFACEDESC2 lpDesc, const std::set<MapCoord>& coords, COLORREF color, bool allowFullMap = false);
	static void DirectXDrawMultiMapCoordBorders(const std::set<MapCoord>& coords, COLORREF color, bool bScreenSpace = true, bool allowFullMap = false);
	static void DirectXDrawMultiMapCoordBorders(const std::vector<MapCoord>& coords, COLORREF color, int offsetX = 0, int offsetY = 0, bool bScreenSpace = true, bool allowFullMap = false);
	static void TextOutClipped(HDC hdc, int x, int y, const char* text, int len, const RECT& rect);
	static void TextOutDirectX(int x, int y, const FString& text, int fontsize, bool bScreenSpace = true, int texAlign = 0);
    static void TextOutDirectX(int x, int y, const FString& text, int fontsize, COLORREF colorText, COLORREF colorBg, bool bScreenSpace = true, int texAlign = 0);
    static void TextOutDirectX(int x, int y, const FString& text, int fontsize, COLORREF colorText, bool bScreenSpace = true, int texAlign = 0);
    static bool StretchCopySurfaceBilinear(LPDIRECTDRAWSURFACE7 srcSurface, CRect srcRect, LPDIRECTDRAWSURFACE7 dstSurface, CRect dstRect);
    static void SpecialDraw(LPDIRECTDRAWSURFACE7 surface, int specialDraw);
    static void SpecialDrawDirectX(int specialDraw);
    static void DirectXMouseCursor(int x, int y, int height);
    static void DirectXMouseNewRaiseGroundCursor(int x, int y, int height, bool oneLine = false);
    static CRect GetVisibleIsoViewRect();
    static void DrawCreditOnMap(HDC hDC, bool bScreenSpace = true);
    static void DrawDistanceRuler(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void DrawOtherMeasurementTools(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void DrawRampAnchors(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void DrawGeometricAnnotations(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void DrawScriptPaths(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void DrawHighBridgeLines(HDC hDC, const RECT& rect, bool bScreenSpace = true);
    static void MoveToMapCoord(int X, int Y);
    static void Zoom(double offset, bool bForce = false);
    static std::vector<MapCoord> GetLinePoints(MapCoord mc1, MapCoord mc2);
    static std::vector<MapCoord> GetLineRectangles(MapCoord start, MapCoord end, int width, int height);
    static void InitAlphaTable();
    static void InitGdiplus();
    static bool BlitDDSurfaceRectToBitmap(HDC hDC, const DDBoundary& boundary, const RECT& srcRect, int dstX, int dstY);
    static int GetOverlayDrawOffset(WORD nOverlay, BYTE nOverlayData = 0);
    static void SetStatusBarText(const char* text);
    void PlaceTileOnMouse(int x, int y, int nFlags, bool recordHistory);
    static ImageDataView MakeImageDataView(ImageDataClassSafe* p, Palette* pPal = nullptr);
    static ImageDataView MakeImageDataView(ImageDataClass* p, Palette* pPal = nullptr);
    static ImageDataView MakeImageDataView(CTileBlockClass* p, Palette* pPal);
    static void BltToWindow(HWND hwnd, LPDIRECTDRAWSURFACE7 src, const RECT* rcSrc, const RECT* rcDst);
    static void inline AdaptRectForSecondScreen(LPRECT lpRect)
    {
        if (ExtConfigs::SecondScreenSupport)
            ::OffsetRect(lpRect, -GetSystemMetrics(SM_XVIRTUALSCREEN), -GetSystemMetrics(SM_YVIRTUALSCREEN));
    }
    inline MapCoord GetCurrentMapCoord(const CPoint& point)
    {
        RECT rect;
        GetValidWindowRect(this->GetSafeHwnd(), &rect);
        //AdaptRectForSecondScreen(&rect);
        int x = point.x + rect.left + this->ViewPosition.x;
        int y = point.y + rect.top + this->ViewPosition.y;
        ScreenCoord2MapCoord(x, y);
        return MapCoord{ x,y };
    }
    static bool DirectXReady();

    static bool SkipMapScreenConvert;
    static Bitmap* pFullBitmap;
    inline static int RenderBitmapOffsetY = 0;
    inline static Microsoft::WRL::ComPtr<ID3D11Texture2D> RenderStagingTexture;
    static bool DrawStructures;
    static bool DrawInfantries;
    static bool DrawUnits;
    static bool DrawAircrafts;
    static bool DrawBasenodes;
    static bool DrawWaypoints;
    static bool DrawCelltags;
    static bool DrawMoneyOnMap;
    static bool DrawOverlays;
    static bool DrawTerrains;
    static bool DrawSmudges;
    static bool DrawTubes;
    static bool DrawBounds;
    static bool DrawVeterancy;
    static bool DrawShadows;
    static bool DrawAlphaImages;
    static bool DrawBaseNodeIndex;
    static bool DrawAnnotations;
    static bool DrawFires;
    static bool RockCells;
    static bool DrawPropertyBrushMark;

    static bool PasteStructures;
    static bool PasteInfantries;
    static bool PasteUnits;
    static bool PasteAircrafts;
    static bool PasteOverlays;
    static bool PasteTerrains;
    static bool PasteSmudges;
    static bool PasteGround;
    static bool PasteOverriding;
    static bool PasteShowOutline;

    static bool DrawStructuresFilter;
    static bool DrawInfantriesFilter;
    static bool DrawUnitsFilter;
    static bool DrawAircraftsFilter;
    static bool DrawBasenodesFilter;
    static bool DrawCellTagsFilter;
    static bool RenderingMap;
    static bool RenderFullMap;
    static bool RenderingScreenshot;
    static int RenderingScreenshotBaseX;
    static int RenderingScreenshotBaseY;
    static bool RenderCurrentLayers;
    static bool RenderTileSuccess;
    static bool RenderInvisibleInGame;
    static bool RenderEmphasizeOres;
    static bool RenderMarkStartings;
    static bool RenderIgnoreObjects;
    static bool RenderSaveAsPNG;
    static RendererLighting RenderLighing;
    static bool EnableAutoTrack;

    static bool AutoPropertyBrush[4];
    static int AutoPropertyBrushFacing[4]; // [0]=Aircraft [1]=Building [2]=Infantry [3]=Vehicle

    static COLORREF CellHilightColors[16];
    static int drawOffsetX;
    static int drawOffsetY;
    static Cell3DLocation CurrentDrawCellLocation;

    static FHashSet MapRendererIgnoreObjects;
    static std::vector<EditedMarks> DrawEditedMarks;
    
    static bool IsPressingALT;
    static bool IsPressingTube;
    static std::vector<MapCoord> TubeNodes;
    static FString CurrentCellObjectHouse;
    static int EXTRA_BORDER_BOTTOM;

    static LPDIRECTDRAWSURFACE7 lpDDBackBufferZoomSurface;
    static std::unique_ptr<DirectXCore> g_pDX;
    static std::unique_ptr<DrawShapes> g_pSP;
    static std::unique_ptr<TextRenderer> g_pTR;
    static double ScaledFactor;
    static double ScaledMax;
    static double ScaledMin;

    static UINT nFlagsMove;

    static std::vector<MapCoord> LiveDistanceRuler;
    static bool EnableLiveDistanceRuler;
    static bool EnableOtherMeasurementTools;
    static std::vector<TwoPointStruct> TwoPointDistance;
    static std::vector<TwoPointStruct> TwoPointDistance_Annotation;
    static std::vector<PathDistanceStruct> PathDistances;
    static PathfindingMoveType SelectedPathfindingType;
    static PathfindingObjectType SelectedPathfindingObjectType;
    static bool EnableDestroyOverlay;
    static bool EnableIgnoreBuilding;
    static bool EnableIgnoreTree;
    static bool PathPreviewValid;
    static MapCoord PathPreviewStart;
    static MapCoord PathPreviewEnd;
    static PathfindingMoveType PathPreviewType;
    static PathfindingObjectType PathPreviewObjectType;
    static bool PathPreviewDestroyOverlay;
    static bool PathPreviewIgnoreBuilding;
    static bool PathPreviewIgnoreTree;
    static std::vector<MapCoord> PathPreviewPath;
    static std::vector<unsigned char> PathPreviewLevels;
    static std::vector<unsigned char> PathPreviewHeights;
    static bool PathPreviewReachable;
    static MapCoord AxialSymmetryLine[2];
    static MapCoord TempCircle[2];
    static MapCoord TempCircle_Annotation[2];
    static MapCoord CentralSymmetryCenter;
    static std::vector<HighBridgeLineStruct> HighBridgeLines;
    static MapCoord DragCell;
    static std::vector<std::pair<MapCoord, MapCoord>> AxialSymmetricPoints;
    static std::vector<std::pair<MapCoord, MapCoord>> CentralSymmetricPoints;
    static std::vector<std::pair<MapCoord, float>> Circles;
    static std::vector<std::pair<MapCoord, float>> Circles_Annotation;
    static float CircleRadius;
    static bool DrawScriptPath;
    static std::vector<MapCoord> ScriptPath;
    static bool OnLButtonDown_CalledFromOnMouseMove;
    static bool OnMouseMove_CalledFromOnLButtonDown;
    static bool UsingNewRaiseGround;
    static std::unordered_map<MouseCommandRecord, MouseCommandBrush, MouseCommandRecordHash> MouseCommandBrushSizeRecords;
    static MouseCommandRecord LastMouseCommand;
	static void ChangeBrushSize_OnMouseMove();

    static constexpr int PlaceMorePlayerLocationCommand = 0x28;
    static void SelectMorePlayerLocation();
    static void PlaceMorePlayerLocation(int x, int y);
    static bool CheckPackedCell(int x, int y);

    static void BackupCurrentCommand();
    static bool RestoreCurrentCommand();

	static bool ReInitializingDDraw;

    static bool CliffBackAlt;
    static bool HistoryRecord_IsHoldingLButton;
    static POINT MouseCenterPosition;
    static std::unordered_map<TextCacheKey, TextCacheEntry, TextCacheHasher> textCache;

    static __forceinline LPDIRECTDRAWSURFACE7 GetBackBuffer()
    {
        if (CIsoViewExt::ScaledFactor == 1.0)
            return CIsoViewExt::lpDDBackBufferZoomSurface;
        else
            return CIsoView::GetInstance()->lpDDBackBufferSurface;
    };

    struct LastCommand
    {
        int Command = -1;
        int Type;
        int Param;
        int Overlay;
        int OverlayData;
        int Height;
        FString ObjectID;
        int X;
        int Y;
        int Subpos;
        static bool requestSubpos;

        void reset()
        {
            Command = -1;
        }

        void record(int x, int y)
        {
            Command = CIsoView::CurrentCommand->Command;
            Type = CIsoView::CurrentCommand->Type;
            Param = CIsoView::CurrentCommand->Param;
            Overlay = CIsoView::CurrentCommand->Overlay;
            OverlayData = CIsoView::CurrentCommand->OverlayData;
            Height = CIsoView::CurrentCommand->Height;
            ObjectID = CIsoView::CurrentCommand->ObjectID;
            X = x;
            Y = y;
            requestSubpos = false;
            Subpos = CIsoViewExt::GetSelectedSubcellInfantryIdx(x, y, true);
        }

        bool isValidCommand()
        {
            return
                Command == 1 || Command == 10 || Command == 22 || Command == 4;
        }

        bool isSame()
        {
            if (CViewObjectsExt::PlacingRandomRock >= 0)
            {
                return
                    isValidCommand() &&
                    Command == CIsoView::CurrentCommand->Command &&
                    Type == CIsoView::CurrentCommand->Type &&
                    Param == CIsoView::CurrentCommand->Param &&
                    OverlayData == CIsoView::CurrentCommand->OverlayData &&
                    Height == CIsoView::CurrentCommand->Height &&
                    ObjectID == CIsoView::CurrentCommand->ObjectID;
            }
            else if (CViewObjectsExt::PlacingRandomSmudge >= 0 
                || CViewObjectsExt::PlacingRandomTerrain >= 0
                || CViewObjectsExt::PlacingRandomInfantry >= 0
                || CViewObjectsExt::PlacingRandomVehicle >= 0
                || CViewObjectsExt::PlacingRandomStructure >= 0
                || CViewObjectsExt::PlacingRandomAircraft >= 0
                )
            {
                return
                    isValidCommand() &&
                    Command == CIsoView::CurrentCommand->Command &&
                    Type == CIsoView::CurrentCommand->Type &&
                    Param == CIsoView::CurrentCommand->Param &&
                    Overlay == CIsoView::CurrentCommand->Overlay &&
                    OverlayData == CIsoView::CurrentCommand->OverlayData &&
                    Height == CIsoView::CurrentCommand->Height;
            }
            return
                isValidCommand() &&
                Command == CIsoView::CurrentCommand->Command &&
                Type == CIsoView::CurrentCommand->Type &&
                Param == CIsoView::CurrentCommand->Param &&
                Overlay == CIsoView::CurrentCommand->Overlay &&
                OverlayData == CIsoView::CurrentCommand->OverlayData &&
                Height == CIsoView::CurrentCommand->Height &&
                ObjectID == CIsoView::CurrentCommand->ObjectID;
        }
    };

    static LastCommand LastAltCommand;
    static bool TilePixels[1800];
};