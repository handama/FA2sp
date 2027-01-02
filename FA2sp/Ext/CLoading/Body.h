#pragma once

#include <CLoading.h>
#include "../../Miscs/RemapColor.h"
#include "../FA2Expand.h"
#include "Body.Cipher.h"
#include "../../FA2sp/Helpers/FString.h"
#include "../../FA2sp/Helpers/TheaterHelpers.h"
#include <CShpFile.h>
#include <CMapData.h>
#include <vector>
#include <span>
#include <array>
#include <algorithm>
#include <mutex>
#include <string>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <CPalette.h>
#include <Drawing.h>
#include <fstream>
#include <functional>
#include <set>

namespace BuildingAnimation { class Loader; }
class ImageDataClass;
class Palette;
struct TextureResource;

class ImageDataClassSafe
{
public:
	std::unique_ptr<unsigned char[]> pImageBuffer; // draw from here, size = FullWidth*FullHeight
	std::unique_ptr<unsigned char[]> pOpacity;

	struct ValidRangeData
	{
		short First;
		short Last;
	};
	std::unique_ptr<ValidRangeData[]> pPixelValidRanges;
	// size = FullHeight, stores the valid pixel from where to begin and end for each row
	// If it's an invalid row, then first = FullWidth - 1, second = 0 

	Palette* pPalette;
	short ValidX; // negative value for vxl, dunno why
	short ValidY; // negative value for vxl, dunno why
	short ValidWidth; // same as full for vxl, dunno why
	short ValidHeight; // same as full for vxl, dunno why
	short FullWidth;
	short FullHeight;
	//ImageDataFlag Flag;
	//BuildingImageFlag BuildingFlag; // see BuildingData
	//BOOL IsOverlay; // Only OVRLXX_XX will set this true
	struct BuildingClipOffset
	{
		short FullWidth;
		short LeftOffset;
	};
	BuildingClipOffset ClipOffsets;
	bool IsEmptyImage;
	short BuildingAnchorOffset = 0; // vertical displacement of the origin after cropping
	static inline bool IsVisibleImage(const ImageDataClassSafe* pData)
	{
		return pData && pData->pImageBuffer && !pData->IsEmptyImage;
	}
	static inline bool IsValidImage(const ImageDataClassSafe* pData)
	{
		return pData && pData->pImageBuffer;
	}
	TextureResource* GetTexture(Palette* newPal = nullptr, bool isAlphaImage = false);
	TextureResource* GetColoredTexture(Palette* newPal, RemapColor color);

	// Building horizontal slice texture (30px strips, aligned so FullHeight/2 is a cut line)
	struct BuildingTextureSlice
	{
		TextureResource* pTexture;
		int deltaY;		// Y offset from image top (add to y when rendering)
		int indexOffset;	// 0 = slice with bottom at FullHeight/2, positive = below, negative = above
	};
	std::span<const BuildingTextureSlice> GetBuildingColoredTextures(Palette* palette, RemapColor color, bool remap);

	void ReleaseCachedTextures();

private:
	struct BuildingSliceCacheEntry {
		std::vector<BuildingTextureSlice> slices;
		std::vector<std::unique_ptr<int>> sliceKeys;
	};
	// Only building clips need this table. Keep the last hit with the table
	// so moving an image or releasing all its textures cannot leave a stale hit.
	struct BuildingSliceCache {
		using Entries = std::unordered_map<RemapColor, BuildingSliceCacheEntry>;
		Entries entries;
		const Entries::value_type* last = nullptr;
	};
	std::unique_ptr<BuildingSliceCache> m_buildingSliceCache;

private:
	std::unique_ptr<unsigned char[]> m_opacityExtractBuffer;
};

class ImageDataClassSurface
{
public:
	LPDIRECTDRAWSURFACE7 lpSurface; // Only available for flag = 0, if this is used, only ValidWidth and ValidHeight are set
	short FullWidth;
	short FullHeight;
	ImageDataFlag Flag;
};

struct InsigniaGrid
{
	FString Rookie;
	FString Veteran;
	FString Elite;
};

struct TiltType
{
	float angle;
	float direction;
	int slopeIndex;
};

class NOVTABLE CLoadingExt : public CLoading
{
public:
	enum
	{
		GBIN_NORMAL,
		GBIN_RUBBLE,
		GBIN_DAMAGED,
		GBIN_GARRISONDAMAGED,
	};
	enum class GameObjectType {
		Unknown = -1,
		Infantry = 0,
		Vehicle = 1,
		Aircraft = 2,
		Building = 3,
		Terrain = 4,
		Smudge = 5,
		Overlay = 6
	};
	//hook function to replace in virtual function map
	//BOOL PreTranslateMessageExt(MSG* pMsg);

	//static void ProgramStartupInit();

	static CLoadingExt* GetExtension()
	{
		return (CLoadingExt*)CLoading::Instance();
	}

	static bool HasFile_ReadyToReadFromFolder;

	bool InitMixFilesFix();
	static bool IsObjectLoaded(const FString& pRegName);
	static bool IsObjectPreviewLoaded(const FString& pRegName);
	static bool IsSurfaceObjectLoaded(const FString& pRegName);
	static bool IsOverlayLoaded(const FString& pRegName);

	void LoadObjects(const FString& pRegName, GameObjectType eItemType = GameObjectType::Unknown);
	bool ReLoadObjectOrOverlay(const FString& pRegName);
	void LoadOverlay(const FString& pRegName, int nIndex);
	
	static FString GetImageName(const FString& ID, int nFacing, 
		bool bShadow = false, bool bDeploy = false, bool bWater = false, int tiltType = -1);
	static FString GetAlphaImageName(const FString& ID, int nRawFacing, int nAvaFacing);
	static FString GetOverlayName(WORD ovr, BYTE ovrd, bool bShadow = false);
	static FString GetBuildingImageName(FString ID, int nFacing, int state, bool bShadow = false);
	
	static void ClearItemTypes(bool releaseNonsurfaces = true);
	void GetFullPaletteName(FString& PaletteName);
	static void LoadFires(const ppmfc::CString& ImageID);
	static void LoadShp(FString ImageID, FString FileName, FString PalName, int nFrame);
	static void LoadShp(FString ImageID, FString FileName, Palette* pPal, int nFrame);
	static void LoadShpToSurface(FString ImageID, FString FileName, FString PalName, int nFrame);
	static void LoadShpToSurface(FString ImageID, unsigned char* pBuffer, int Width, int Height, Palette* pPal);
	static bool LoadShpToBitmap(ImageDataClassSafe* pData, CBitmap& outBitmap);
	static bool LoadShpToBitmap(ImageDataClass* pData, CBitmap& outBitmap);
	static void LoadSHPFrameSafe(int nFrame, int nFrameCount, unsigned char** ppBuffer, const ShapeHeader& header);
	static void LoadBitMap(FString ImageID, CBitmap& cBitmap);
	static bool ReplaceBitmapColor(CBitmap& bitmap,COLORREF oldColor,COLORREF newColor);
	void SetImageDataSafe(unsigned char* pBuffer, FString NameInDict,
		int FullWidth, int FullHeight, Palette* pPal, bool clip = true, bool outline = false);
	void SetImageDataSafe(unsigned char* pBuffer, ImageDataClassSafe* pData, int FullWidth, int FullHeight, Palette* pPal);
	ImageDataClassSafe* SetBuildingImageDataSafe(unsigned char* pBuffer, FString NameInDict,
		int FullWidth, int FullHeight, Palette* pPal, unsigned char* pAlphaBuffer);
	void SetImageData(unsigned char* pBuffer, FString NameInDict, int FullWidth, int FullHeight, Palette* pPal);
	// returns the mix index, -1 for in folder / pack, -2 for not found
	int HasFileMix(FString filename, int nMix = -114);
	int SearchFileExt(const FString& filename, bool debugLog = true);
	// 0 1 2
	static InsigniaGrid GetInsignia(const FString& ID);

	static int GetITheaterIndex()
	{
		switch (CLoading::Instance->TheaterIdentifier)
		{
		case 'A':
			return 1;
		case 'U':
			return 2;
		case 'D':
			return 5;
		case 'L':
			return 4;
		case 'N':
			return 3;
		case 'T':
		default:
			return 0;
		}
	}
	ppmfc::CString GetFileExtension()
	{
		auto& list = TheaterHelpers::GetFileTheaterSuffix();
		ppmfc::CString ret = ".";
		ret += list[this->TheaterIdentifier];
		if (ret != ".")
		{
			return ret;
		}

		switch (this->TheaterIdentifier)
		{
		case 'A':
			return ".sno";
		case 'U':
			return ".urb";
		case 'N':
			return ".ubn";
		case 'D':
			return ".des";
		case 'L':
			return ".lun";
		case 'T':
		default:
			return ".tem";
		}
	}
	ppmfc::CString GetTheaterSuffix()
	{
		auto& list = TheaterHelpers::GetFileTheaterSuffix();
		ppmfc::CString ret = list[this->TheaterIdentifier];
		if (!ret.IsEmpty())
		{
			return ret;
		}

		switch (this->TheaterIdentifier)
		{
		case 'A':
			return "SNO";
		case 'U':
			return "URB";
		case 'N':
			return "UBN";
		case 'D':
			return "DES";
		case 'L':
			return "LUN";
		case 'T':
		default:
			return "TEM";
		}
	}
	// mode 0 = vanilla YR, mode 1 = Ares
	void SetTheaterLetter(FString& string, int mode = 1);
	void SetGenericTheaterLetter(FString& string);
private:
	static FString* __cdecl GetDictName(FString* ret, const char* ID, int nFacing) { JMP_STD(0x475450); }
	static FString GetDictName(const FString& ID, int nFacing)
	{
		FString buffer;
		GetDictName(&buffer, ID, nFacing);
		return buffer;
	}
	static bool IsBarrelInFront(int curFacing, int totFacing);

	void LoadBuilding(const FString& ID);
	void LoadBuilding_Normal(const FString& ID, bool loadAsGarrisonDamaged = false);
	void LoadBuilding_Rubble(const FString& ID);
	void LoadBuilding_Damaged(const FString& ID, bool loadAsRubble = false);
	void ClipAndLoadBuilding(const FString& ID, const FString& ImageID, unsigned char* pBuffer,
		int width, int height, Palette* palette, unsigned char*& pAlphaBuffer);
	static unsigned char* ClipImageHorizontal(const unsigned char* pBuffer, int width, int height, int cutLeft, int cutRight, int& outWidth);

	void LoadInfantry(const FString& ID);
	void LoadTerrainOrSmudge(const FString& ID, bool terrain);
	void LoadInsignia(const FString& ID);
	void LoadAlphaImage(const FString& ID, CLoadingExt::GameObjectType type);

	void SetImageData(unsigned char* pBuffer, ImageDataClass* pData, int FullWidth, int FullHeight, Palette* pPal);
	void ShrinkSHP(unsigned char* pIn, int InWidth, int InHeight, unsigned char*& pOut, int* OutWidth, int* OutHeight);
	void UnionSHP_Add(unsigned char* pBuffer, int Width, int Height, int DeltaX = 0, int DeltaY = 0,
		bool UseTemp = false, bool bShadow = false, int ZAdjust = 0, int YSort = 0, bool MainBody = false,
		unsigned char Opacity = 255, bool Remapable = true);
	friend class BuildingAnimation::Loader;
	void UnionSHP_GetAndClear(unsigned char*& pOutBuffer, int* OutWidth, int* OutHeight,
		bool UseTemp = false, bool bShadow = false, bool bSort = false, unsigned char** pOutAlphaBuffer = nullptr,
		Palette* pPal = nullptr, BuildingAnimation::Loader* animation = nullptr);
	void VXL_Add(unsigned char* pCache, int X, int Y, int Width, int Height, bool shadow = false);
	void VXL_GetAndClear(unsigned char*& pBuffer, int* OutWidth, int* OutHeight, bool shadow = false);
	
	void SetValidBuffer(ImageDataClass* pData, int Width, int Height);
	void SetValidBufferSafe(ImageDataClassSafe* pData, int Width, int Height);
	void TrimImageEdges(ImageDataClassSafe* pData, bool shadow, bool outline = false);
	void ScaleImageHalf(ImageDataClassSafe* pData);
	void TrimImageEdges(unsigned char*& pBuffer, int& width, int& height, unsigned char** pSecondBuffer = nullptr, Palette* pPal = nullptr, bool outline = false);

	int ColorDistance(const ColorStruct& color1, const ColorStruct& color2); 
	int ColorDistance(const BGRStruct& color1, const BGRStruct& color2);
	std::vector<int> GeneratePalLookupTable(Palette* first, Palette* second);
	bool AreColorsVeryClose(const BGRStruct& a, const BGRStruct& b);
	Palette* CreateBalancedPalette(const Palette* palA, const Palette* palB);
	void RemapImagePalette(unsigned char* pBuffer, int width, int height,
		const Palette* oldPalette, const Palette* newPalette, bool remapable);

public:
	static FString GetArtID(const FString& ID);
	FString GetVehicleOrAircraftFileID(const FString& ID);
	FString GetTerrainOrSmudgeFileID(const FString& ID);
	FString GetBuildingFileID(const FString& ID);
	FString GetInfantryFileID(const FString& ID);
	static int GetIFVTurretIndex(const FString& ID);
	static int GetIFVWeaponIndex(const FString& ID);
	static bool IsPreOccupiedBunker(const FString& ID);
	static bool IsBioReactor(const FString& ID);
	static FHashSet LoadedOverlays;
	static FHashMap<InsigniaGrid> LoadedInsignias;
	static Palette TempISOPalette;
	static bool IsLoadingObjectView;
	static FHashSet SwimableInfantries;
	GameObjectType GetItemType(FString ID);
	static bool SaveCBitmapToFile(CBitmap* pBitmap, const FString& filePath, COLORREF bgColor);
	static bool LoadBMPToCBitmap(const FString& filePath, CBitmap& outBitmap);
	void LoadVehicleOrAircraft(const FString& ID, int tiltType = -1);
	static std::unique_ptr<ImageDataClassSafe> BindClippedImages(const std::vector<std::unique_ptr<ImageDataClassSafe>>& imgs, bool keepOpacity = false);
	static std::unordered_map<WORD, WORD> OverlayDataLimits;

	static FHashMap<int> AvailableFacings;
	static FHashMap<BOOL> ExtTilts;
	static FHashMap<std::set<int>> LoadedTilts;
	static FHashMap<int> AlphaImageFacings;
	static FHashSet LoadedObjects;
	static FHashSet LoadedPreviewObjects;
	static FHashSet LoadedSurfaceObjects;
	static FHashSet CustomPaletteTerrains;
	static FHashMap<int> IFVTurrets;
	static FHashSet InitialOccupiedBuildings;
	static FHashMap<int> BioReactors;
	static std::unordered_set<int> Ra2dotMixes;
	// One-based archive indices in the current editor mount set.
	inline static std::unordered_map<int, char> TheaterMixes;
	static void TrackMix(int index, const char* name, int parent = 0);
	static bool VisibleMix(int index);
	static int TallestBuildingHeight;
	static bool ObjectsNeedReloaded;
private:

	void DumpFrameToFile(unsigned char* pBuffer, Palette* pPal, int Width, int Height, FString name);

	struct SHPUnionData
	{
		unsigned char* pBuffer;
		int Width;
		int Height;
		int DeltaX;
		int DeltaY;
		int ZAdjust = 0;
		int YSort = 0;
		bool MainBody = false; 
		unsigned char Opacity = 255; 
		bool Remapable = true; 
	};

	static std::vector<SHPUnionData> UnionSHP_Data[2];
	static std::vector<SHPUnionData> UnionSHPShadow_Data[2];
	static FHashMap<GameObjectType> ObjectTypes;
	static unsigned char VXL_Data[0x10000];
	static unsigned char VXL_Shadow_Data[0x10000];

public:
	static bool DrawTurretShadow;
	static FHashMap<std::unique_ptr<ImageDataClassSafe>> CurrentFrameImageDataMap;
	static FHashMap<std::unique_ptr<ImageDataClassSafe>> ImageDataMap;
	static FHashMap<std::vector<std::unique_ptr<ImageDataClassSafe>>> BuildingClipsImageDataMap;
	static FHashMap<std::unique_ptr<ImageDataClassSurface>> SurfaceImageDataMap;
	static std::unordered_map<COLORREF, std::unique_ptr<ImageDataClassSurface>> CustomFlagMap;
	static std::unordered_map<COLORREF, std::unique_ptr<ImageDataClassSurface>> CustomCelltagMap;
	static std::unordered_map<COLORREF, TextureResource*> DirectXCustomFlagMap;
	static std::unordered_map<COLORREF, TextureResource*> DirectXCustomCelltagMap;
	static std::vector<std::unique_ptr<ImageDataClassSafe>> DamageFires;
	static std::vector<TiltType> TiltTypes;

	static bool IsImageLoaded(const FString& name);
	static ImageDataClassSafe* GetImageDataFromMap(const FString& name);
	static std::vector<std::unique_ptr<ImageDataClassSafe>>& GetBuildingClipImageDataFromMap(const FString& name);
	static bool IsSurfaceImageLoaded(const FString& name);
	static ImageDataClassSurface* GetSurfaceImageDataFromMap(const FString& name);
	static ImageDataClassSurface* GetOrLoadFlagOrCelltagFromMap(COLORREF newColor, bool IsFlag);
	static TextureResource* DirectXGetOrLoadFlagOrCelltagFromMap(COLORREF newColor, bool IsFlag);
	static int GetAvailableFacing(const FString& ID);
	static int GetAlphaImageFacing(const FString& ID);
	static void* ReadWholeFile(const char* filename, DWORD* pDwSize = nullptr, bool fa2path = false, bool useCache = true);
	static bool HasFileExt(ppmfc::CString filename, int nMix = -114);

	// [ExtraDirectories] Custom resource directories, read in registration order.
	// Priority: lower than Resources\HighPriority\, higher than CFinalSunApp::FilePath()
	static const std::vector<FString>& GetExtraDirectories();
	static FHashSet NotFoundFiles;
	static std::vector<FString> s_extraDirectories;
	static bool s_extraDirectoriesLoaded;
};

using NameTag = std::array<uint8_t, ResourceCipher::kNameTagLen>;
// Random per entry id. The name table pairs a token with one of these, so the token never
// has to be stored next to the entry it belongs to.
using EntryId = std::array<uint8_t, ResourceCipher::kEntryIdLen>;

template <size_t N>
struct ArrayHash
{
	size_t operator()(const std::array<uint8_t, N>& key) const
	{
		size_t h = 2166136261u;
		for (uint8_t b : key)
		{
			h ^= b;
			h *= 16777619u;
		}
		return h;
	}
};

struct PackIndexEntry
{
	uint32_t tailOffset;   // offset of salt/prevChain/params/mac inside the decrypted index
	uint32_t dataOffset;   // offset of the entry key part inside the data region
	uint32_t entryIndex;   // ordinal inside the pack
	uint32_t encSize;
	uint32_t rawSize;
	uint64_t parentInfo;
	uint16_t slot;
	uint16_t saltLen;
	uint16_t prevChainLen;
	uint16_t paramsLen;
	uint16_t macLen;
};

class ResourcePack 
{
public:
	bool load(const FString& filename);
	// The token is the key; name is the name the entry was packed under and is needed again
	// only because the content key is derived from it.
	std::unique_ptr<uint8_t[]> getFileData(const uint8_t nameTag[ResourceCipher::kNameTagLen],
		const char* name, size_t nameLen, size_t* out_size = nullptr, bool debugLog = false);
	bool hasFile(const uint8_t nameTag[ResourceCipher::kNameTagLen]) const;
	// Nonce of this pack. The token is derived from it, so it is needed to look anything up
	// in this pack and cannot be shared between packs.
	const uint8_t* packNonce() const { return pack_nonce.data(); }

private:
	std::unordered_map<NameTag, PackIndexEntry, ArrayHash<ResourceCipher::kNameTagLen>> index_map;
	std::vector<uint8_t> index_plain;
	std::vector<uint8_t> pack_key_part;
	std::vector<uint8_t> index_key_part;
	std::array<uint8_t, ResourceCipher::kMacLen> index_mac{};
	std::array<uint8_t, ResourceCipher::kPackIdLen> pack_id{};
	std::array<uint8_t, ResourceCipher::kPackNonceLen> pack_nonce{};
	ResourceCipher::PackContext pack_ctx{};
	ResourceCipher::LayoutInfo layout{};
	size_t data_region_offset = 0;
	uint64_t data_region_size = 0;
	FString file_path;
	std::ifstream file_stream; 

	bool parseIndex(const uint8_t* data, size_t len);
	const uint8_t* tailPtr(const PackIndexEntry& entry) const { return index_plain.data() + entry.tailOffset; }
};

class ResourcePackManager 
{
public:

	static ResourcePackManager& instance();
	bool loadPack(const FString& packPath);
	std::unique_ptr<uint8_t[]> getFileData(const FString& filename, size_t* out_size = nullptr);
	bool hasFile(const FString& filename);
	void clear();

private:
	std::vector<std::unique_ptr<ResourcePack>> packs;

	// A token costs a memory hard KDF, so it is computed once per distinct name and reused
	// for every pack that gets asked about it.
	std::mutex name_tag_mutex;
	// One table per pack: the token depends on that pack's nonce, so a single name maps to a
	// different token in every pack.
	std::unordered_map<size_t, std::unordered_map<std::string, NameTag>> name_tag_cache;

	bool nameTagFor(size_t packIndex, const FString& filename, std::string& name, uint8_t* out);
};

struct MixEntry {
	uint32_t id;
	uint32_t offset;
	uint32_t size;
};

struct MixFile {
	std::string path;
	FILE* fp = nullptr;
	std::vector<MixEntry> entries;
	bool isNested = false; 
	uint32_t baseOffset = 0;
};

struct FindFileHelper {
	uint32_t mixIndex;
	uint32_t entryIndex;
};

class MixLoader {
public:
	static MixLoader& Instance();
	static MixLoader& MMXHolder();

	MixLoader(const MixLoader&) = delete;
	MixLoader& operator=(const MixLoader&) = delete;

	std::string ArchivePath(int index) const { return index >= 0 && index < static_cast<int>(mixFiles.size()) ? mixFiles[index].path : ""; }
	bool LoadTopMix(const std::string& path);
	bool LoadNestedMix(MixFile& parent, const MixEntry& entry);
	int LoadMixFile(const std::string& path, int* parentIndex = nullptr);
	int LoadMixFile(const std::string& path, int specificParent);
	int QueryFileIndex(const std::string& fileName, int mixIdx = -1);
	std::unique_ptr<uint8_t[]> LoadFile(const std::string& fileName, size_t* outSize, int mixIdx = -1);
	// The caller owns the supplied allocation even if a short read fails.
	bool LoadFileInto(const std::string& fileName, const std::function<uint8_t*(size_t)>& allocate, int mixIdx = -1);
	bool ExtractFile(const std::string& fileName, const std::string& outPath, int mixIdx = -1);
	void Clear();

	static uint32_t GetFileID(const std::string& fileName);

private:
	MixLoader() = default;
	~MixLoader() { Clear(); }

	int OpenNested(uint32_t id, int parent, int* parentIndex);
	bool SeekFile64(FILE* f, int64_t offset);

	std::vector<MixFile> mixFiles;
	const FindFileHelper* FindVisible(uint32_t id) const;
	std::unordered_map<uint32_t, std::vector<FindFileHelper>> fileMap;
};

struct FileInfo {
	std::string name;
	char* data;
	uint32_t size;

	FileInfo(const std::string& n, char* buf, size_t len)
		: name(n), data(buf), size(static_cast<uint32_t>(len)) {}
};

class MixPacker {
public:
	bool Add(const std::string& fileName, char* buffer, size_t size);
	bool Pack(const std::string& outPath);

private:
	std::vector<FileInfo> files;
};
