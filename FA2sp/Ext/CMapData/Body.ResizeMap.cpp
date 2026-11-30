#include "Body.h"
#include "../../Miscs/Hooks.INI.h"
#include <CUpdateProgress.h>
#include "../../Helpers/Translations.h"
#include "../../ExtraWindow/CMeasurementToolbox/CMeasurementToolbox.h"
#include "../../Helpers/Helper.h"
#include "../../Miscs/Hooks.PreviewFix.h"

bool CMapDataExt::ResizeMapExt(MapRect* const pRect)
{
	const int x_move = pRect->Width - Size.Width + pRect->Top - pRect->Left;
	const int y_move = pRect->Top + pRect->Left;
	if (pRect->Width + pRect->Height > MapFormat::PackedCellBase)
	{
		const auto conflicts = [&](int x, int y) {
			x += x_move;
			y += y_move;
			return y >= MapFormat::PackedCellBase && x > 0 && x + y > pRect->Width
				&& x + y <= pRect->Width + 2 * pRect->Height && std::abs(x - y) < pRect->Width;
		};
		const auto sectionConflicts = [&](const char* name, bool coordinateInKey) {
			if (auto* section = INI.GetSection(name))
			{
				for (const auto& [key, value] : section->GetEntities())
				{
					const int cell = atoi(coordinateInKey ? key : value);
					if (cell > 0 && conflicts(cell / MapFormat::PackedCellBase, cell % MapFormat::PackedCellBase))
						return true;
				}
			}
			return false;
		};
		if (sectionConflicts("Waypoints", false) || sectionConflicts("CellTags", true)
			|| std::any_of(TerrainDatas.begin(), TerrainDatas.end(),
				[&](const auto& terrain) { return !terrain.Flag && conflicts(terrain.Y, terrain.X); }))
		{
			::MessageBoxA(CFinalSunDlg::Instance->GetSafeHwnd(),
				Translations::TranslateOrDefault("Vera20k.ResizePackedCell",
					"Resizing would move a waypoint, terrain object or cell tag to a cell whose low coordinate is 1000 or higher."),
				Translations::TranslateOrDefault("Error", "Error"), MB_OK | MB_ICONWARNING);
			return false;
		}
	}

	CMeasurementToolbox::CancelPendingMeasurements();
	TempValueHolder tmp(CIsoViewExt::SkipMapScreenConvert, true);
	std::vector<FString> BuildingList;
	std::vector<FString> UnitList;
	std::vector<FString> AircraftList;
	std::vector<FString> InfantryList;
	FMap<FString> WaypointList;
	FMap<FString> CelltagList;
	CellData* oldCellDatas = CellDatas;

	int os = MapWidthPlusHeight;

	auto recordIniValue = [this](const char* lpName, std::vector<FString>& list)
	{
		if (auto pSection = INI.GetSection(lpName))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				list.push_back(value);
			}
		}
	};
	auto recordIniMap = [this](const char* lpName, FMap<FString>& list)
	{
		if (auto pSection = INI.GetSection(lpName))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				list[key] = value;
			}
		}
	};

	recordIniValue("Structures", BuildingList);
	recordIniValue("Units", UnitList);
	recordIniValue("Aircraft", AircraftList);
	recordIniValue("Infantry", InfantryList);
	recordIniMap("Waypoints", WaypointList);
	recordIniMap("CellTags", CelltagList);

	CellDatas = NULL;
	CellDataCount = 0;
	CMapDataExt::UndoRedoDatas.clear();
	CMapDataExt::UndoRedoDataIndex = -1;

	ppmfc::CString mapSize;
	mapSize.Format("0,0,%d,%d", pRect->Width, pRect->Height);
	INI.WriteString("Map", "Size", mapSize);

	MapRect newLocalSize = LocalSize;
	newLocalSize.Width += pRect->Width - Size.Width;
	newLocalSize.Height += pRect->Height - Size.Height;

	mapSize.Format("%d,%d,%d,%d", newLocalSize.Left, newLocalSize.Top, newLocalSize.Width, newLocalSize.Height);
	INI.WriteString("Map", "LocalSize", mapSize);

	Size.Width = pRect->Width;
	Size.Height = pRect->Height;
	LocalSize = newLocalSize;
	MapWidthPlusHeight = Size.Width + Size.Height;

	CellDatas = GameCreateVector<CellData>((MapWidthPlusHeight + 1) * (MapWidthPlusHeight + 1));
	CellDataCount = (MapWidthPlusHeight + 1) * (MapWidthPlusHeight + 1);
	// Re-allocate instead of resize: opening / creating / resizing a map is a rare operation,
	// and keeping the capacity of the biggest map that was ever opened wastes hundreds of MB.
	CellDataExts = std::vector<CellDataExt>(CellDataCount);
	// Cold data is keyed by the CellDataExts index, so it must not survive a re-allocation.
	CMapDataExt::ClearColds();

	if (IsoPackData != NULL) GameDeleteArray(IsoPackData, IsoPackDataCount);
	IsoPackData = NULL;
	IsoPackDataCount = 0;

	// Copy tiles at the offset checked above.
	for (int x = 0; x < os; x++)
	{
		for (int y = 0; y < os; y++)
		{
			int new_x = x + x_move;
			int new_y = y + y_move;

			if (!IsCoordInMap(new_x, new_y)) continue;

			CellData& fdd = CellDatas[new_x + new_y * MapWidthPlusHeight];
			CellData& fdo = oldCellDatas[x + y * os];

			AssignCellData(fdd, fdo);
		}
	}

	GameDeleteVector(oldCellDatas);
	oldCellDatas = NULL;

	// overlay
	int oldLimit = GetXPlusYLimit(os);
	if (NewOverlay.size() != oldLimit * oldLimit)
	{
		NewOverlay.assign(oldLimit * oldLimit, 0xFFFF);
		NewOverlayData.assign(oldLimit * oldLimit, 0);
	}

	auto oldOverlay = new WORD[oldLimit * oldLimit];
	auto oldOverlayData = new BYTE[oldLimit * oldLimit];
	std::copy(NewOverlay.begin(), NewOverlay.end(), oldOverlay);
	std::copy(NewOverlayData.begin(), NewOverlayData.end(), oldOverlayData);

	X_PLUS_Y_LIMIT = GetXPlusYLimit(MapWidthPlusHeight);
	NewOverlay = std::vector<WORD>(X_PLUS_Y_LIMIT * X_PLUS_Y_LIMIT, 0xFFFF);
	NewOverlayData = std::vector<BYTE>(X_PLUS_Y_LIMIT * X_PLUS_Y_LIMIT, 0);

	MapPreviewFix::UpdateBuffer(Size.Width, Size.Height);

	for (int y = 0; y < oldLimit; ++y)
	{
		for (int x = 0; x < oldLimit; ++x)
		{
			int new_x = x + x_move;
			int new_y = y + y_move;

			if (IsCoordInMap(new_x, new_y))
			{
				NewOverlay[new_x * X_PLUS_Y_LIMIT + new_y] = oldOverlay[x * oldLimit + y];
				NewOverlayData[new_x * X_PLUS_Y_LIMIT + new_y] = oldOverlayData[x * oldLimit + y];
			}
		}
	}
	delete[] oldOverlay;
	delete[] oldOverlayData;

	FString buffer;
	auto recoverIniValue = [&x_move, &y_move, &buffer, this](const char* lpName, std::vector<FString>& list, int x_pos, int y_pos)
	{
		INI.DeleteSection(lpName);
		if (list.empty())
			return;
		auto pSection = INI.AddSection(lpName);
		int index = 0;
		FString key;
		for (auto& value : list)
		{
			key.Format("%d", index++);
			std::vector<FString> tokens = FString::SplitString(value);
			if (x_pos < tokens.size() && y_pos < tokens.size())
			{
				int x = atoi(tokens[x_pos]);
				int y = atoi(tokens[y_pos]);
				x += x_move;
				y += y_move;
				if (!IsCoordInMap(x, y))
					continue;
				buffer.Format("%d", x);
				tokens[x_pos] = buffer;
				buffer.Format("%d", y);
				tokens[y_pos] = buffer;
				INI.WriteString(pSection, key, FString::Join(tokens));
			}
		}
	};
	recoverIniValue("Structures", BuildingList, 4, 3);
	recoverIniValue("Units", UnitList, 4, 3);
	recoverIniValue("Aircraft", AircraftList, 4, 3);
	recoverIniValue("Infantry", InfantryList, 4, 3);

	UpdateFieldStructureData_Optimized();
	UpdateFieldUnitData(false);
	UpdateFieldAircraftData(false);
	UpdateFieldInfantryData(false);

	INI.DeleteSection("CellTags");
	if (auto pSection = INI.AddSection("CellTags"))
	{
		for (const auto& [key, value] : CelltagList)
		{
			int number = atoi(key);
			int x = number / 1000 + x_move;
			int y = number % 1000 + y_move;
			if (!IsCoordInMap(x, y))
				continue;
			int keyn = x * 1000 + y;
			INI.WriteString(pSection, STDHelpers::IntToString(keyn), value);
		}
	}
	UpdateFieldCelltagData(false);

	INI.DeleteSection("Waypoints");
	if (auto pSection = INI.AddSection("Waypoints"))
	{
		for (const auto& [key, value] : WaypointList)
		{
			int number = atoi(value);
			int x = number / 1000 + x_move;
			int y = number % 1000 + y_move;
			if (!IsCoordInMap(x, y))
				continue;
			int valuen = x * 1000 + y;
			INI.WriteString(pSection, key, STDHelpers::IntToString(valuen));
		}
	}
	UpdateFieldWaypointData(false);

	std::vector<std::tuple<FString, FString, int, int>> smudges;
	for (size_t i = 0; i < SmudgeDatas.size(); ++i)
	{
		const auto& data = SmudgeDatas[i];
		if (!data.Flag)
		{
			buffer.Format("%d", i);
			smudges.emplace_back(buffer, data.TypeID, data.X + y_move, data.Y + x_move);
		}
	}
	INI.DeleteSection("Smudge");
	if (auto pSection = INI.AddSection("Smudge"))
	{
		for (const auto& [key, id, x, y] : smudges)
		{
			if (!IsCoordInMap(x, y))
				continue;

			buffer.Format("%s,%d,%d,0", id, x, y);
			INI.WriteString(pSection, key, buffer);
		}
	}
	UpdateFieldSmudgeData(false);

	std::vector<std::tuple<FString , int, int>> terrains;
	for (size_t i = 0; i < TerrainDatas.size(); ++i)
	{
		const auto& data = TerrainDatas[i];
		if(!data.Flag)
			terrains.emplace_back(data.TypeID, data.Y + x_move, data.X + y_move);
	}
	INI.DeleteSection("Terrain");
	if (auto pSection = INI.AddSection("Terrain"))
	{
		for (const auto& [id, x, y] : terrains)
		{
			if (!IsCoordInMap(x, y))
				continue;
			int key = x * 1000 + y;
			INI.WriteString(pSection, STDHelpers::IntToString(key), id);
		}
	}
	UpdateFieldTerrainData(false);

	for (const auto& [_, house] : Variables::RulesMap.GetSection("Houses"))
	{
		if (auto pSection = INI.GetSection(house))
		{
			const int nodeCount = INI.GetInteger(pSection, "NodeCount");

			std::vector<std::tuple<FString, int, int>> nodes;
			for (int i = 0; i < nodeCount; ++i)
			{
				buffer.Format("%03d", i);
				const auto value = INI.GetString(pSection, buffer);
				const auto splits = FString::SplitString(value);
				if (splits.size() > 2)
					nodes.emplace_back(splits[0], atoi(splits[1]) + y_move, atoi(splits[2]) + x_move);

				INI.DeleteKey(pSection, buffer);
			}

			int i = 0;
			for (auto& [id, y, x] : nodes)
			{
				if (!IsCoordInMap(x, y))
					continue;

				FString key;
				buffer.Format("%s,%d,%d", id, y, x);
				key.Format("%03d", i);
				INI.WriteString(pSection, key, buffer);
				i++;
			}
			INI.WriteString(pSection, "NodeCount", STDHelpers::IntToString(i));
		}
	}
	UpdateFieldBasenodeData(false);

	if (auto pSection = CINIExt::CurrentDocument->GetSection("Tubes"))
	{
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto atoms = FString::SplitString(value, 5);

			MapCoord StartCoord = { atoi(atoms[1]),atoi(atoms[0]) };
			MapCoord EndCoord = { atoi(atoms[4]),atoi(atoms[3]) };
			StartCoord += {x_move, y_move};
			EndCoord += {x_move, y_move};
			if (!IsCoordInMap(StartCoord.X, StartCoord.Y)
				|| !IsCoordInMap(EndCoord.X, EndCoord.Y))
				continue;

			atoms[1].Format("%d", StartCoord.X);
			atoms[0].Format("%d", StartCoord.Y);
			atoms[4].Format("%d", EndCoord.X);
			atoms[3].Format("%d", EndCoord.Y);
			FString val;
			for (auto& atom : atoms)
			{
				val += atom;
				val += ",";
			}
			val.Delete(val.GetLength() - 1, 1);
			CINIExt::CurrentDocument->WriteString(pSection, key, val);
		}
	}
	UpdateFieldTubeData(false);

	if (auto pSection = CINIExt::CurrentDocument->GetSection("Annotations"))
	{
		std::vector<std::pair<FString, FString>> annotations;
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto pos = atoi(key);
			int x = pos / 1000 + x_move;
			int y = pos % 1000 + y_move;
			if (!IsCoordInMap(x, y))
				continue;
			buffer.Format("%d", y + x * 1000);
			annotations.push_back(std::make_pair(FString(buffer), FString(value)));
		}
		CINIExt::CurrentDocument->DeleteSection("Annotations");
		pSection = CINIExt::CurrentDocument->AddSection("Annotations");
		for (const auto& [key, value] : annotations)
		{
			CINIExt::CurrentDocument->WriteString(pSection, key, value);
		}
	}
	CMapDataExt::UpdateAnnotation();

	if (auto pSection = CINIExt::CurrentDocument->GetSection("GeometricAnnotations"))
	{
		std::vector<FString> keysToDelete;
		for (auto& [key, value] : pSection->GetEntities())
		{			
			auto atoms = STDHelpers::SplitString(value, 4);
			auto& type = atoms[0];
			MapCoord point1{ atoi(atoms[1]), atoi(atoms[2]) };
			MapCoord point2{ atoi(atoms[3]), atoi(atoms[4]) };

			point1.X += x_move;
			point1.Y += y_move;
			point2.X += x_move;
			point2.Y += y_move;
			if (!IsCoordInMap(point1.X, point1.Y) || !IsCoordInMap(point2.X, point2.Y))
			{
				keysToDelete.push_back(key);
				continue;
			}
			value.Format("%s,%d,%d,%d,%d", type, point1.X, point1.Y, point2.X, point2.Y);
		}
		for (auto& key : keysToDelete)
		{
			CINIExt::CurrentDocument->DeleteKey(pSection, key);
		}
	}
	CMapDataExt::UpdateGeometricAnnotation();

	for (auto& twoPoints : CIsoViewExt::TwoPointDistance)
	{
		if (twoPoints.Point1 == MapCoord{ 0,0 })
			continue;
		twoPoints.Point1.X += x_move;
		twoPoints.Point1.Y += y_move;
		if (twoPoints.Point2 != MapCoord{ 0,0 })
		{
			twoPoints.Point2.X += x_move;
			twoPoints.Point2.Y += y_move;
		}
	}
	for (auto& pathDist : CIsoViewExt::PathDistances)
	{
		if (pathDist.Point1 == MapCoord{ 0,0 })
			continue;
		pathDist.Point1.X += x_move;
		pathDist.Point1.Y += y_move;
		if (pathDist.Point2 != MapCoord{ 0,0 })
		{
			pathDist.Point2.X += x_move;
			pathDist.Point2.Y += y_move;
			for (auto& coord : pathDist.Path)
			{
				coord.X += x_move;
				coord.Y += y_move;
			}
		}
	}
	CIsoViewExt::PathPreviewValid = false;
	CIsoViewExt::PathPreviewPath.clear();
	CIsoViewExt::PathPreviewLevels.clear();
	CIsoViewExt::PathPreviewHeights.clear();
	for (auto& [mc, radius] : CIsoViewExt::Circles)
	{
		mc.X += x_move;
		mc.Y += y_move;
	}
	if (CIsoViewExt::AxialSymmetryLine[0] != MapCoord{ 0,0 })
	{
		CIsoViewExt::AxialSymmetryLine[0].X += x_move;
		CIsoViewExt::AxialSymmetryLine[0].Y += y_move;
		CIsoViewExt::AxialSymmetryLine[1].X += x_move;
		CIsoViewExt::AxialSymmetryLine[1].Y += y_move;
	}
	for (auto& [mc1, mc2] : CIsoViewExt::AxialSymmetricPoints)
	{
		mc1.X += x_move;
		mc1.Y += y_move;
		mc2.X += x_move;
		mc2.Y += y_move;
	}
	for (auto& [mc1, mc2] : CIsoViewExt::CentralSymmetricPoints)
	{
		mc1.X += x_move;
		mc1.Y += y_move;
		mc2.X += x_move;
		mc2.Y += y_move;
	}
	if (CIsoViewExt::CentralSymmetryCenter != MapCoord{ 0,0 })
	{
		CIsoViewExt::CentralSymmetryCenter.X += x_move;
		CIsoViewExt::CentralSymmetryCenter.Y += y_move;
	}

	InitMinimap();

	for (int y = 0; y < MapWidthPlusHeight; ++y)
	{
		for (int x = 0; x < MapWidthPlusHeight; ++x)
		{
			CellDataExts[x + y * MapWidthPlusHeight].NewOverlay = NewOverlay[x * X_PLUS_Y_LIMIT + y];
			UpdateMapPreviewAt(x, y);
		}
	}

	CIsoViewExt::MoveToMapCoord(MapWidthPlusHeight / 2, MapWidthPlusHeight / 2);
	CIsoViewExt::GetInstance()->Drag = FALSE;
	CIsoViewExt::GetInstance()->CurrentCellObjectIndex = -1;
	CIsoViewExt::GetInstance()->CurrentCellObjectType = -1;

	return true;
}

bool CMapDataExt::ResizeMap_AllocCellData(MapRect* const pRect)
{
	TempValueHolder tmp(CIsoViewExt::SkipMapScreenConvert, true);
	GameDeleteVector(CellDatas);
	CellDatas = NULL;
	CellDataCount = 0;
	CMapDataExt::UndoRedoDatas.clear();
	CMapDataExt::UndoRedoDataIndex = -1;

	ppmfc::CString mapSize;
	mapSize.Format("0,0,%d,%d", pRect->Width, pRect->Height);
	INI.WriteString("Map", "Size", mapSize);

	MapRect newLocalSize = LocalSize;
	newLocalSize.Width += pRect->Width - Size.Width;
	newLocalSize.Height += pRect->Height - Size.Height;

	mapSize.Format("%d,%d,%d,%d", newLocalSize.Left, newLocalSize.Top, newLocalSize.Width, newLocalSize.Height);
	INI.WriteString("Map", "LocalSize", mapSize);

	Size.Width = pRect->Width;
	Size.Height = pRect->Height;
	LocalSize = newLocalSize;
	MapWidthPlusHeight = Size.Width + Size.Height;

	MapPreviewFix::UpdateBuffer(Size.Width, Size.Height);

	CellDatas = GameCreateVector<CellData>((MapWidthPlusHeight + 1) * (MapWidthPlusHeight + 1));
	CellDataCount = (MapWidthPlusHeight + 1) * (MapWidthPlusHeight + 1);
	// Re-allocate instead of resize: opening / creating / resizing a map is a rare operation,
	// and keeping the capacity of the biggest map that was ever opened wastes hundreds of MB.
	CellDataExts = std::vector<CellDataExt>(CellDataCount);
	// Cold data is keyed by the CellDataExts index, so it must not survive a re-allocation.
	CMapDataExt::ClearColds();

	if (IsoPackData != NULL) GameDeleteArray(IsoPackData, IsoPackDataCount);
	IsoPackData = NULL;
	IsoPackDataCount = 0;

	CMeasurementToolbox::ClearStatus();

	CIsoViewExt::GetInstance()->Drag = FALSE;
	CIsoViewExt::GetInstance()->CurrentCellObjectIndex = -1;
	CIsoViewExt::GetInstance()->CurrentCellObjectType = -1;

	return true;
}

DEFINE_HOOK(4C45F0, CMapData_ResizeMap, 6)
{
	GET(CMapDataExt*, pThis, ECX);
	GET_STACK(int, left, 0x4);
	GET_STACK(int, top, 0x8);
	GET_STACK(int, width, 0xC);
	GET_STACK(int, height, 0x10);

	MapRect rect{ left, top, width, height };
	pThis->ResizeMapExt(&rect);

	return 0x4C7DC7;
}
