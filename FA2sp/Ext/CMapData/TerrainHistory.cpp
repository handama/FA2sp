#include <afxwin.h>

#include "Body.h"
#include "../../Algorithms/lzo.h"
#include "../../Logger.h"

#include <algorithm>
#include <cstring>

namespace
{
	// A cell is only skipped when every field captured by a TerrainRecord equals
	// its empty value. Legacy edits allow implicit and explicit clear land.
	inline bool IsDefaultTerrainCell(const CellData* cell, WORD newOverlay, bool exactGround)
	{
		return cell->Height == 0
			&& cell->TileIndexHiPart == 0
			&& cell->TileSubIndex == 0
			&& cell->IceGrowth == 0
			&& (cell->TileIndex == 0xFFFF || (!exactGround && cell->TileIndex == 0))
			&& newOverlay == 0xFFFF
			&& cell->OverlayData == 0
			&& cell->Flag.AltIndex == 0;
	}

	inline int PopCountByte(BYTE value)
	{
		int count = 0;
		while (value)
		{
			count += value & 1;
			value >>= 1;
		}
		return count;
	}
}

void TerrainRecord::record(const TerrainRecordView& view, int left, int top, int right, int bottom, bool exactGround)
{
	auto& map = view.map;

	if (left < 0) left = 0;
	if (top < 0) top = 0;
	if (right > map.MapWidthPlusHeight) right = map.MapWidthPlusHeight;
	if (bottom > map.MapWidthPlusHeight) bottom = map.MapWidthPlusHeight;

	if (right == 0) right = map.MapWidthPlusHeight;
	if (bottom == 0) bottom = map.MapWidthPlusHeight;

	const int width = right - left;
	const int height = bottom - top;

	this->left = left;
	this->top = top;
	this->right = right;
	this->bottom = bottom;

	this->data.clear();
	this->compressed = false;

	if (width <= 0 || height <= 0)
		return;

	const int size = width * height;
	const int bitmapBytes = (size + 7) / 8;

	// Pass 1: mark the non-default cells that have to be stored.
	std::vector<BYTE> bitmap(bitmapBytes, 0);
	int defaultCount = 0;
	int outOfMapCount = 0;
	for (int i = 0; i < width; i++)
	{
		for (int e = 0; e < height; e++)
		{
			const int x = left + i;
			const int y = top + e;
			// Cells outside the map are neither recorded nor restored.
			if (!map.IsCoordInMap(x, y))
			{
				++outOfMapCount;
				continue;
			}

			const int pos_w = i + e * width;
			const int pos_r = x + y * map.MapWidthPlusHeight;
			const auto cell = map.GetCellAt(pos_r);
			const auto& cellExt = view.cells[pos_r];
			if (IsDefaultTerrainCell(cell, cellExt.NewOverlay, exactGround))
				++defaultCount;
			else
				bitmap[pos_w >> 3] |= static_cast<BYTE>(1u << (pos_w & 7));
		}
	}

	const int storedCount = size - defaultCount - outOfMapCount;

	// Pass 2: gather the stored cells into structure-of-arrays planes.
	std::vector<BYTE> packed(static_cast<size_t>(bitmapBytes) + static_cast<size_t>(storedCount) * 11);
	if (bitmapBytes > 0)
		memcpy(packed.data(), bitmap.data(), static_cast<size_t>(bitmapBytes));

	BYTE* pHeight = packed.data() + bitmapBytes;
	BYTE* pMapData = pHeight + storedCount;                                  // WORD
	BYTE* pSubTile = pMapData + static_cast<size_t>(storedCount) * 2;
	BYTE* pMapData2 = pSubTile + storedCount;
	BYTE* pGround = pMapData2 + storedCount;                                 // WORD
	BYTE* pOverlay = pGround + static_cast<size_t>(storedCount) * 2;         // WORD
	BYTE* pOverlayData = pOverlay + static_cast<size_t>(storedCount) * 2;
	BYTE* pRND = pOverlayData + storedCount;

	int k = 0;
	for (int i = 0; i < width; i++)
	{
		for (int e = 0; e < height; e++)
		{
			const int pos_w = i + e * width;
			if (!(bitmap[pos_w >> 3] & (1u << (pos_w & 7))))
				continue;

			const int pos_r = left + i + (top + e) * map.MapWidthPlusHeight;
			const auto cell = map.GetCellAt(pos_r);
			const auto& cellExt = view.cells[pos_r];

			const WORD mapData = cell->TileIndexHiPart;
			const WORD ground = cell->TileIndex;
			const WORD overlay = cellExt.NewOverlay;

			pHeight[k] = cell->Height;
			memcpy(pMapData + static_cast<size_t>(k) * 2, &mapData, 2);
			pSubTile[k] = cell->TileSubIndex;
			pMapData2[k] = cell->IceGrowth;
			memcpy(pGround + static_cast<size_t>(k) * 2, &ground, 2);
			memcpy(pOverlay + static_cast<size_t>(k) * 2, &overlay, 2);
			pOverlayData[k] = cell->OverlayData;
			pRND[k] = static_cast<BYTE>(cell->Flag.AltIndex);
			++k;
		}
	}

	// Keep the raw packing when compression would not shrink it.
	const int packedSize = static_cast<int>(packed.size());
	std::string compressedData = lzo::compress(packed.data(), packedSize);
	if (static_cast<int>(compressedData.size()) < packedSize)
	{
		this->data.assign(compressedData.begin(), compressedData.end());
		this->compressed = true;
	}
	else
	{
		this->data = std::move(packed);
		this->compressed = false;
	}
}

void TerrainRecord::recover(const TerrainRecordView& view)
{
	auto& map = view.map;
	const bool live = &map == &CMapData::Instance() && !CMapData::MapNotLoaded();

	const int left = this->left;
	const int top = this->top;
	const int width = this->right - left;
	const int height = this->bottom - top;

	if (width <= 0 || height <= 0)
		return;

	const int size = width * height;
	const int bitmapBytes = (size + 7) / 8;

	// Reuse a thread-local buffer to avoid a large allocation on every undo/redo.
	static thread_local std::vector<BYTE> decompressBuffer;
	const BYTE* blob = nullptr;
	int blobSize = 0;

	if (this->compressed)
	{
		const int maxSize = bitmapBytes + size * 11;
		decompressBuffer.resize(maxSize);
		const int written = lzo::decompressTo(decompressBuffer.data(), maxSize,
			this->data.data(), static_cast<int>(this->data.size()));
		if (written < 0)
		{
			Logger::Error("[History] TerrainRecord::recover failed to decompress %d bytes\n",
				static_cast<int>(this->data.size()));
			return;
		}
		blob = decompressBuffer.data();
		blobSize = written;
	}
	else
	{
		blob = this->data.data();
		blobSize = static_cast<int>(this->data.size());
	}

	if (blobSize < bitmapBytes)
	{
		Logger::Error("[History] TerrainRecord::recover corrupted record (%d < %d)\n",
			blobSize, bitmapBytes);
		return;
	}

	const BYTE* bitmap = blob;
	int storedCount = 0;
	for (int b = 0; b < bitmapBytes; ++b)
		storedCount += PopCountByte(bitmap[b]);

	const int expectedSize = bitmapBytes + storedCount * 11;
	if (blobSize != expectedSize)
	{
		Logger::Error("[History] TerrainRecord::recover size mismatch (%d != %d)\n",
			blobSize, expectedSize);
		return;
	}

	const BYTE* pHeight = blob + bitmapBytes;
	const BYTE* pMapData = pHeight + storedCount;                            // WORD
	const BYTE* pSubTile = pMapData + static_cast<size_t>(storedCount) * 2;
	const BYTE* pMapData2 = pSubTile + storedCount;
	const BYTE* pGround = pMapData2 + storedCount;                           // WORD
	const BYTE* pOverlay = pGround + static_cast<size_t>(storedCount) * 2;   // WORD
	const BYTE* pOverlayData = pOverlay + static_cast<size_t>(storedCount) * 2;
	const BYTE* pRND = pOverlayData + storedCount;

	int k = 0;
	for (int i = 0; i < width; i++)
	{
		for (int e = 0; e < height; e++)
		{
			const int x = left + i;
			const int y = top + e;
			// Cells outside the map were never recorded, so leave them untouched.
			if (!map.IsCoordInMap(x, y))
				continue;

			const int pos_r = i + e * width;
			const int pos_w = x + y * map.MapWidthPlusHeight;
			auto cell = map.GetCellAt(pos_w);
			auto& cellExt = view.cells[pos_w];

			BYTE cellHeight, cellSubTile, cellMapData2, cellOverlayData, cellRnd;
			WORD cellMapData, cellGround, cellOverlay;

			if (bitmap[pos_r >> 3] & (1u << (pos_r & 7)))
			{
				cellHeight = pHeight[k];
				memcpy(&cellMapData, pMapData + static_cast<size_t>(k) * 2, 2);
				cellSubTile = pSubTile[k];
				cellMapData2 = pMapData2[k];
				memcpy(&cellGround, pGround + static_cast<size_t>(k) * 2, 2);
				memcpy(&cellOverlay, pOverlay + static_cast<size_t>(k) * 2, 2);
				cellOverlayData = pOverlayData[k];
				cellRnd = pRND[k];
				++k;
			}
			else
			{
				cellHeight = 0;
				cellMapData = 0;
				cellSubTile = 0;
				cellMapData2 = 0;
				cellGround = 0xFFFF;
				cellOverlay = 0xFFFF;
				cellOverlayData = 0;
				cellRnd = 0;
			}

			if (view.forceBaseTile && view.forceBaseTile(cellGround))
				cellRnd = 0;

			const bool overlayChanged = cellExt.NewOverlay != cellOverlay || cell->OverlayData != cellOverlayData;
			const bool terrainChanged =
				cell->Height != cellHeight
				|| cell->TileIndexHiPart != cellMapData
				|| cell->TileSubIndex != cellSubTile
				|| cell->IceGrowth != cellMapData2
				|| cell->TileIndex != cellGround
				|| static_cast<BYTE>(cell->Flag.AltIndex) != cellRnd;

			cell->Height = cellHeight;
			cell->TileIndexHiPart = cellMapData;
			cell->TileSubIndex = cellSubTile;
			cell->IceGrowth = cellMapData2;
			cell->TileIndex = cellGround;

			if (overlayChanged)
			{
                if (live)
                    map.DeleteTiberium(std::min(cellExt.NewOverlay, static_cast<WORD>(0xFF)), cell->OverlayData);
				cellExt.NewOverlay = cellOverlay;
				cell->Overlay = std::min(cellOverlay, (word)0xFF);
				cell->OverlayData = cellOverlayData;
                const int overlayIndex = y + x * view.overlayStride;
                view.overlays[overlayIndex] = cellOverlay;
                view.overlayFrames[overlayIndex] = cellOverlayData;
                if (live)
                    map.AddTiberium(std::min(cellExt.NewOverlay, static_cast<WORD>(0xFF)), cell->OverlayData);
			}

			cell->Flag.AltIndex = cellRnd;

			if (live && (terrainChanged || overlayChanged))
				map.UpdateMapPreviewAt(left + i, top + e);
		}
	}
}

