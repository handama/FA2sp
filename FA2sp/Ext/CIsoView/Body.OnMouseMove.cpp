#include "Body.h"
#include "../../Miscs/Hooks.INI.h"
#include "../../FA2sp.h"

#include <Drawing.h>
#include <CINI.h>
#include <CMapData.h>

#include "../../Miscs/MultiSelection.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/FString.h"

#include "../CLoading/Body.h"
#include "../CMapData/Body.h"
#include "../CFinalSunApp/Body.h"

#include "../../Source/CIsoView.h"
#include "../../Helpers/Translations.h"
#include "../CFinalSunDlg/Body.h"
#include <Miscs/Miscs.h>
#include "../../ExtraWindow/CNewTrigger/CNewTrigger.h"
#include "../../ExtraWindow/CNewTag/CNewTag.h"
#include "../../ExtraWindow/CTerrainGenerator/CTerrainGenerator.h"
#include "../../Miscs/StringtableLoader.h"
#include "../../Helpers/Helper.h"
#include "../../ExtraWindow/CMeasurementToolbox/CMeasurementToolbox.h"
#include "../../ExtraWindow/CTechnoDialog/CTechnoDialog.h"
#include "DirectXCore.h"

constexpr float cellLength = 42.426407f;

void CIsoViewExt::DrawBridgeLine(HDC hDC)
{
    auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
    auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
    // Boundary safety: an off-map cursor coordinate would reach the engine's
    // height-aware MapCoord2ScreenCoord and index CellData out of bounds.
    if (!CMapDataExt::IsCoordInFullMap(point.X, point.Y))
        return;

    int x1, y1, x2, y2, startx, starty, width, height;
    x1 = pIsoView->StartCell.X;
    y1 = pIsoView->StartCell.Y;
    x2 = point.X;
    y2 = point.Y;
    if (abs(x2 - x1) < 1 && abs(y2 - y1) < 1)
        return;

    if (x1 > x2)
    {
        int tmp = x1;
        x1 = x2;
        x2 = tmp;
    }
    if (y1 > y2)
    {
        int tmp = y1;
        y1 = y2;
        y2 = tmp;
    }
    if (x2 - x1 >= y2 - y1)
    {
        startx = x1;
        starty = pIsoView->StartCell.Y - 1;
        width = 3;
        height = x2 - x1 + 1;
    }
    else
    {
        startx = pIsoView->StartCell.X - 1;
        starty = y1;
        width = y2 - y1 + 1;
        height = 3;
    }

    CIsoViewExt::MapCoord2ScreenCoord(startx, starty);

    if (ExtConfigs::DirectXRendering)
    {
        pIsoView->DirectXDrawLockedCellOutline(startx - CIsoViewExt::drawOffsetX, starty - CIsoViewExt::drawOffsetY,
                                               width, height, ExtConfigs::CursorSelectionBound_Color, false, true, true, true, true, true);
    }
    else
    {
        pIsoView->DrawLockedCellOutlinePaint(startx - CIsoViewExt::drawOffsetX, starty - CIsoViewExt::drawOffsetY,
                                             width, height, ExtConfigs::CursorSelectionBound_Color, false, hDC, pIsoView->m_hWnd);
    }
}

void CIsoViewExt::DrawCopyBound(HDC hDC)
{
    auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
    auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
    // Boundary safety: an off-map cursor coordinate would build a huge/negative
    // bound rectangle and reach the height-aware coordinate conversion.
    if (!CMapDataExt::IsCoordInFullMap(point.X, point.Y))
        return;

    int x1, y1, x2, y2;
    x1 = pIsoView->StartCell.X;
    y1 = pIsoView->StartCell.Y;
    x2 = point.X;
    y2 = point.Y;
    if (x1 > x2)
    {
        int tmp = x1;
        x1 = x2;
        x2 = tmp;
    }
    if (y1 > y2)
    {
        int tmp = y1;
        y1 = y2;
        y2 = tmp;
    }

    std::vector<MapCoord> coords;
    for (int x = x1; x <= x2; ++x)
    {
        for (int y = y1; y <= y2; ++y)
        {
            coords.push_back({x, y});
        }
    }
    if (ExtConfigs::DirectXRendering)
    {
		DirectXDrawMultiMapCoordBorders(coords, ExtConfigs::CopySelectionBound_Color, 0, 0, true, true);
	}
	else
	{
		CIsoViewExt::DrawMultiMapCoordBorders(hDC, coords, ExtConfigs::CopySelectionBound_Color, 0, 0, true);
	}
}

void CIsoViewExt::DrawMouseMove(HDC hDC, const RECT &rect)
{
    int fontSize = ExtConfigs::DisplayTextSize;
    if (CIsoViewExt::ScaledFactor < 0.75)
        fontSize += 2;
    if (CIsoViewExt::ScaledFactor < 0.5)
        fontSize += 2;
    if (CIsoViewExt::ScaledFactor < 0.3)
        fontSize += 2;
    int lineHeight = fontSize + (ExtConfigs::DirectXRendering ? 4 : 2);
    auto pIsoView = (CIsoViewExt *)CIsoView::GetInstance();
    auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
    // Boundary safety: when the cursor leaves the map, GetCurrentMapCoord returns
    // an out-of-map coordinate. MapCoord2ScreenCoord below uses the height-aware
    // engine conversion, which indexes CellData with the coordinate and crashes on
    // an out-of-range value. There is no cursor cell to draw off the map either,
    // so bail out (this is the same guard the border drawing code uses).
    if (!CMapDataExt::IsCoordInFullMap(point.X, point.Y))
        return;
    int X = point.X, Y = point.Y;
    CIsoViewExt::MapCoord2ScreenCoord(X, Y);
    auto cell = CMapData::Instance->TryGetCellAt(point.X + point.Y * CMapData::Instance().MapWidthPlusHeight);
	int cellpos = std::min(CMapDataExt::CellDataExts.size() - 1, (UINT)point.X + point.Y * CMapData::Instance().MapWidthPlusHeight);
	auto& cellExt = CMapDataExt::CellDataExts[cellpos];

	// property brush && delete objects && change owner && delete overlay && delete celltag && modify ore
	if (pIsoView->BrushSizeX != 1 || pIsoView->BrushSizeY != 1)
    {
        if (CIsoView::CurrentCommand->Command == 0x17 
            || CIsoView::CurrentCommand->Command == 0x2 
            || (CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 7) 
            || (CIsoView::CurrentCommand->Command == 1 && CIsoView::CurrentCommand->Type == 6 && CIsoView::CurrentCommand->Param == 1) 
            || (CIsoView::CurrentCommand->Command == 4 && CIsoView::CurrentCommand->Type == 1) 
            || (CIsoView::CurrentCommand->Command == 4 && CIsoView::CurrentCommand->Type == 4) 
            || CIsoView::CurrentCommand->Command == 11 
            || CIsoView::CurrentCommand->Command == 12 
            || CIsoView::CurrentCommand->Command == 13 
            || CIsoView::CurrentCommand->Command == 14 
            || CIsoView::CurrentCommand->Command == 15
            || CIsoView::CurrentCommand->Command == 0x20
            || CIsoView::CurrentCommand->Command == 0x27 && CIsoView::CurrentCommand->Type == 1)
        {
            std::vector<MapCoord> cells;

            if (CIsoViewExt::UsingNewRaiseGround && (CIsoView::CurrentCommand->Command == 11 
                    || CIsoView::CurrentCommand->Command == 12 
                    || CIsoView::CurrentCommand->Command == 15
                )
                || CIsoView::CurrentCommand->Command == 0x27
            )
            {
                for (int gx = point.X - pIsoView->BrushSizeX / 2; gx <= point.X + pIsoView->BrushSizeX / 2 - 1; gx++)
                {
                    for (int gy = point.Y - pIsoView->BrushSizeY / 2; gy <= point.Y + pIsoView->BrushSizeY / 2 - 1; gy++)
                    {
                        cells.push_back({gx, gy});
                    }
                }
            }
            else
            {
                for (int gx = point.X - pIsoView->BrushSizeX / 2; gx <= point.X + pIsoView->BrushSizeX / 2; gx++)
                {
                    for (int gy = point.Y - pIsoView->BrushSizeY / 2; gy <= point.Y + pIsoView->BrushSizeY / 2; gy++)
                    {
                        cells.push_back({gx, gy});
                    }
                }
            }
            if (ExtConfigs::DirectXRendering)
            {
				DirectXDrawMultiMapCoordBorders(cells, ExtConfigs::CursorSelectionBound_Color, 0, 0, true, true);
			}
			else
			{
				CIsoViewExt::DrawMultiMapCoordBorders(hDC, cells, ExtConfigs::CursorSelectionBound_Color, 0, 0, true);
			}
		}
	}

	if (CIsoView::CurrentCommand->Command == 0 && pIsoView->Drag && pIsoView->CurrentCellObjectType >= 0)
	{
        int x1, x2, y1, y2;
		x1 = pIsoView->DragCell.X;
		y1 = pIsoView->DragCell.Y;
		x2 = point.X;
        y2 = point.Y;
        CIsoViewExt::MapCoord2ScreenCoord(x1, y1);
        CIsoViewExt::MapCoord2ScreenCoord(x2, y2);
        if (pIsoView->CurrentCellObjectType == 0)
        {
            CInfantryData infData;
            CMapData::Instance->GetInfantryData(pIsoView->CurrentCellObjectIndex, infData);
            switch (atoi(infData.SubCell))
            {
            case 2:
                x1 += 15 / CIsoViewExt::ScaledFactor;
                break;
            case 3:
                x1 -= 15 / CIsoViewExt::ScaledFactor;
                break;
            case 0:
            case 1:
                break;
            case 4:
                y1 += 8 / CIsoViewExt::ScaledFactor;
                break;
            }

            if (ExtConfigs::InfantrySubCell_Edit && ExtConfigs::InfantrySubCell_Edit_Drag)
            {
                auto point = pIsoView->GetCurrentMapCoord(CIsoView::GetInstance()->MouseCurrentPosition);

                switch (CIsoViewExt::GetSelectedSubcellInfantryIdx(point.X, point.Y, true))
                {
                case 2:
                    x2 += 15 / CIsoViewExt::ScaledFactor;
                    break;
                case 3:
                    x2 -= 15 / CIsoViewExt::ScaledFactor;
                    break;
                case 0:
                case 1:
                    break;
                case 4:
                    y2 += 8 / CIsoViewExt::ScaledFactor;
                    break;
                }
            }
        }
		else if (pIsoView->CurrentCellObjectType > 10)
        {
			const int& mapwidth = CMapData::Instance->Size.Width;
			const int& mapheight = CMapData::Instance->Size.Height;

			const int& mpL = CMapData::Instance->LocalSize.Left;
			const int& mpT = CMapData::Instance->LocalSize.Top;
			const int& mpW = CMapData::Instance->LocalSize.Width;
			const int& mpH = CMapData::Instance->LocalSize.Height;

			int yb1 = mpT + mpL - 2;
			int xb1 = mapwidth + mpT - mpL - 3;

			int yb4 = mpT + mpL + mpW - 2 + mpH + 4;
			int xb4 = mapwidth - mpL - mpW + mpT - 3 + mpH + 4;

			CIsoViewExt::MapCoord2ScreenCoord(xb1, yb1, 1);
			CIsoViewExt::MapCoord2ScreenCoord(xb4, yb4, 1);

			xb1 -= 30 / CIsoViewExt::ScaledFactor;
			xb4 -= 30 / CIsoViewExt::ScaledFactor;

			if (pIsoView->CurrentCellObjectType == 11)
			{
				x1 = xb1;
			}
			else if (pIsoView->CurrentCellObjectType == 12)
            {
				y1 = yb1;
			}
			else if (pIsoView->CurrentCellObjectType == 13)
            {
				x1 = xb4;
			}
			else if (pIsoView->CurrentCellObjectType == 14)
            {
				y1 = yb4;
			}
			else if (pIsoView->CurrentCellObjectType == 15)
            {
                x1 = xb1;
				y1 = yb1;
			}
			else if (pIsoView->CurrentCellObjectType == 16)
            {
                x1 = xb4;
				y1 = yb1;
			}
			else if (pIsoView->CurrentCellObjectType == 17)
            {
                x1 = xb1;
				y1 = yb4;
			}
			else if (pIsoView->CurrentCellObjectType == 18)
            {
                x1 = xb4;
				y1 = yb4;
			}
		}

    if (ExtConfigs::DirectXRendering)
    {
        CIsoViewExt::DrawLineDirectX(x1, y1 + 1, x2, y2 + 1, RGB(128, 128, 128), 2);
    }
    else
    {
        SetROP2(hDC, R2_NOT);
        CIsoViewExt::DrawLineHDC(hDC, x1, y1, x2, y2, RGB(255, 0, 0), rect);
        SetROP2(hDC, R2_COPYPEN);
    }
    }
    if (CIsoView::CurrentCommand->Command == 0x1D && MultiSelection::LastAddedCoord.X > -1)
    {
        if (MultiSelection::IsSquareSelecting)
        {
            int &x1 = point.X;
            int &x2 = MultiSelection::LastAddedCoord.X;
            int &y1 = point.Y;
            int &y2 = MultiSelection::LastAddedCoord.Y;

            int top, bottom, left, right;
            top = x1 + y1;
            bottom = x2 + y2;
            left = y1 - x1;
            right = y2 - x2;
            if (top > bottom)
            {
                int tmp = top;
                top = bottom;
                bottom = tmp;
            }
            if (left > right)
            {
                int tmp = left;
                left = right;
                right = tmp;
            }
            auto IsCoordInSelect = [&](int X, int Y)
            {
                return X + Y >= top &&
                       X + Y <= bottom &&
                       Y - X >= left &&
                       Y - X <= right;
            };
            std::vector<MapCoord> coords;
            for (int i = 0; i <= CMapData::Instance->MapWidthPlusHeight; i++)
            {
                for (int j = 0; j <= CMapData::Instance->MapWidthPlusHeight; j++)
                {
                    if (IsCoordInSelect(i, j))
                    {
                        coords.push_back({i, j});
                    }
                }
            }
            if (ExtConfigs::DirectXRendering)
            {
				DirectXDrawMultiMapCoordBorders(coords, ExtConfigs::MultiSelectionColor, 0, 0, true, true);
			}
			else
			{
				CIsoViewExt::DrawMultiMapCoordBorders(hDC, coords, ExtConfigs::MultiSelectionColor, 0, 0, true);
			}
		}
		else
		{
			int X = MultiSelection::LastAddedCoord.X, Y = MultiSelection::LastAddedCoord.Y;
			int XW = abs(point.X - MultiSelection::LastAddedCoord.X);
			int YW = abs(point.Y - MultiSelection::LastAddedCoord.Y);
			if (X > point.X)
				X = point.X;
			if (Y > point.Y)
				Y = point.Y;

			std::vector<MapCoord> coords;
			for (int i = X; i <= X + XW; i++)
			{
				for (int j = Y; j <= Y + YW; j++)
				{
					coords.push_back({i, j});
				}
			}

			if (ExtConfigs::DirectXRendering)
			{
				DirectXDrawMultiMapCoordBorders(coords, ExtConfigs::MultiSelectionColor, 0, 0, true, true);
			}
			else
			{
				CIsoViewExt::DrawMultiMapCoordBorders(hDC, coords, ExtConfigs::MultiSelectionColor, 0, 0, true);
			}
		}
	}
	if (CIsoView::CurrentCommand->Command == 0x1F && CTerrainGenerator::RangeFirstCell.X > -1)
    {
        int X = CTerrainGenerator::RangeFirstCell.X, Y = CTerrainGenerator::RangeFirstCell.Y;
        int XW = abs(point.X - CTerrainGenerator::RangeFirstCell.X);
        int YW = abs(point.Y - CTerrainGenerator::RangeFirstCell.Y);
        if (X > point.X)
            X = point.X;
        if (Y > point.Y)
            Y = point.Y;

        std::vector<MapCoord> coords;
        for (int i = X; i <= X + XW; i++)
        {
            for (int j = Y; j <= Y + YW; j++)
            {
                coords.push_back({i, j});
            }
        }

        if (ExtConfigs::DirectXRendering)
        {
            DirectXDrawMultiMapCoordBorders(coords, ExtConfigs::TerrainGeneratorColor);
        }
        else
        {
            CIsoViewExt::DrawMultiMapCoordBorders(hDC, coords, ExtConfigs::TerrainGeneratorColor);
        }
    }
    if (CIsoView::CurrentCommand->Command == 0x22 && CIsoViewExt::IsPressingTube && !CIsoViewExt::TubeNodes.empty())
    {
        int pos_start = CIsoViewExt::TubeNodes[0].X * 1000 + CIsoViewExt::TubeNodes[0].Y;
        int pos_end = point.X * 1000 + point.Y;
        int height = std::min(CMapData::Instance->TryGetCellAt(CIsoViewExt::TubeNodes[0].X, CIsoViewExt::TubeNodes[0].Y)->Height,
                              CMapData::Instance->TryGetCellAt(point.X, point.Y)->Height);
        height *= 15 / CIsoViewExt::ScaledFactor;
        if (CFinalSunApp::Instance->FlatToGround)
            height = 0;
        int color = pos_end > pos_start ? RGB(255, 0, 0) : RGB(0, 0, 255);
        int pathCount = 2;
        for (int j = 0; j < CIsoViewExt::TubeNodes.size(); ++j)
        {
            int x1, x2, y1, y2;
            x1 = CIsoViewExt::TubeNodes[j].X;
            y1 = CIsoViewExt::TubeNodes[j].Y;
            if (j == CIsoViewExt::TubeNodes.size() - 1)
            {
                x2 = point.X;
                y2 = point.Y;
            }
            else
            {
                x2 = CIsoViewExt::TubeNodes[j + 1].X;
                y2 = CIsoViewExt::TubeNodes[j + 1].Y;
            }
            auto path = CIsoViewExt::GetTubePath(x1, y1, x2, y2, j == 0);
            for (int i = 0; i < path.size() - 1; ++i)
            {
                int x1, x2, y1, y2;
                x1 = path[i].X;
                y1 = path[i].Y;
                x2 = path[i + 1].X;
                y2 = path[i + 1].Y;
                CIsoViewExt::MapCoord2ScreenCoord(x1, y1, 1);
                CIsoViewExt::MapCoord2ScreenCoord(x2, y2, 1);

                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::DrawLineDirectX(x1, y1 - height, x2, y2 - height, color, 2);
                }
                else
                {
                    CIsoViewExt::DrawLineHDC(hDC, x1,
                                             y1 - height,
                                             x2,
                                             y2 - height, color, rect);
                }
            }
            if (ExtConfigs::DirectXRendering)
            {
                for (int i = 0; i < path.size(); ++i)
                {
                    if (i == 0)
                        pathCount--;
                    FString count;
                    count.Format("%d", pathCount);
                    int x1, y1;
                    x1 = path[i].X;
                    y1 = path[i].Y;
                    CIsoViewExt::MapCoord2ScreenCoord(x1, y1, 1);
                    CIsoViewExt::TextOutDirectX(
                        x1 + 30 / CIsoViewExt::ScaledFactor - CIsoViewExt::drawOffsetX,
                        y1 - 15 / CIsoViewExt::ScaledFactor - CIsoViewExt::drawOffsetY - height,
                        count, fontSize, RGB(0, 0, 0), true);
                    pathCount++;
                }
            }
            else
            {
                ::SetBkMode(hDC, TRANSPARENT);
                for (int i = 0; i < path.size(); ++i)
                {
                    if (i == 0)
                        pathCount--;
                    FString count;
                    count.Format("%d", pathCount);
                    int x1, y1;
                    x1 = path[i].X;
                    y1 = path[i].Y;
                    CIsoViewExt::MapCoord2ScreenCoord(x1, y1, 1);
                    TextOut(hDC, x1 + 30 / CIsoViewExt::ScaledFactor - CIsoViewExt::drawOffsetX,
                            y1 - 15 / CIsoViewExt::ScaledFactor - CIsoViewExt::drawOffsetY - height, count, strlen(count));
                    pathCount++;
                }
                ::SetBkMode(hDC, OPAQUE);
            }
        }
    }
    if (CIsoView::CurrentCommand->Command == 0x1B)
    {
        RECT rect{0, 0, 0, 0};
        if (!ExtConfigs::DirectXRendering)
        {
            ::GetWindowRect(pIsoView->m_hWnd, &rect);
            pIsoView->AdaptRectForSecondScreen(&rect);
        }

        int leftIndex = 0;

        if (CIsoViewExt::DrawMoneyOnMap)
        {
            leftIndex++;

            if (ExtConfigs::EnableMultiSelection)
                if (!MultiSelection::SelectedCoords.empty())
                    leftIndex++;
            if (CFinalSunApp::Instance().FlatToGround)
                leftIndex++;
            double defaultScaledFactor = ExtConfigs::HiDPIAwareness_ScaleIsoView ? (1.0 / CFinalSunAppExt::ProgramScaleFactor) : 1.0;
            if (fabs(CIsoViewExt::ScaledFactor - defaultScaledFactor) > 0.01)
                leftIndex++;
            if (CIsoView::CurrentCommand->Command == 11 
                || CIsoView::CurrentCommand->Command == 12 
                || CIsoView::CurrentCommand->Command == 15)
                leftIndex++;
            if (CIsoView::CurrentCommand->Command == 0x1E)
                leftIndex++;
        }

        SetTextAlign(hDC, TA_LEFT);

        int i = 1;
        int tab = 10;
        auto Map = &CMapData::Instance();
        auto &mapIni = CINIExt::CurrentDocument();
        MultimapHelper mmh;
        mmh.AddINI(&CINI::Rules());
        mmh.AddINI(&CINIExt::CurrentDocument());

        if (!CMapDataExt::IsCoordInFullMap(point.X, point.Y))
        {
            SetTextAlign(hDC, TA_LEFT);
            return;
        }
        int drawX = X - CIsoViewExt::drawOffsetX + 30;
        int drawY = Y - CIsoViewExt::drawOffsetY - 15;

        FString buffer2;
        buffer2.Format(Translations::TranslateOrDefault("ObjectInfo.CurrentCoord",
                                                        "Coordinates: %d, %d, Height: %d"),
                       point.Y, point.X, cell->Height);
        if (ExtConfigs::DirectXRendering)
        {
            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, buffer2, fontSize);
            i++;
        }
        else
        {
            ::TextOut(hDC, drawX, drawY + lineHeight * i++, buffer2, buffer2.GetLength());
        }

        bool bDrawRange = false;
        if ((CIsoView::CurrentCommand->Type >= CViewObjectsExt::ObjectTerrainType::WeaponRange && CIsoView::CurrentCommand->Type <= CViewObjectsExt::ObjectTerrainType::AllRange) || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
            bDrawRange = true;

        auto drawRange = [&](float XCenter, float YCenter, float range, COLORREF color,
                             bool isBuilding, FString objectX, FString objectY, bool calculateElevation = false,
                             int subcell = 0)
        {
            if (range <= 0)
                return;
            range = range > ExtConfigs::RangeBound_MaxRange ? ExtConfigs::RangeBound_MaxRange : range;
            std::vector<MapCoord> mapCoordsInRange;

            struct ColorEntry
            {
                COLORREF color;
                POINT offset;
            };

            bool defaultColors = false;
            static const ColorEntry colorOffsets[] = {
                {RGB(255, 255, 0), {0, 0}},
                {RGB(0, 255, 255), {1, 0}},
                {RGB(0, 200, 200), {-1, 0}},
                {RGB(0, 255, 255), {0, 1}},
                {RGB(0, 200, 200), {0, -1}},
                {RGB(0, 0, 255), {1, 1}},
                {RGB(255, 0, 255), {-1, 1}},
                {RGB(255, 0, 0), {1, -1}},
                {RGB(255, 255, 0), {-1, -1}},
                {RGB(0, 255, 0), {2, 0}},
                {RGB(128, 128, 128), {0, 2}},
            };

            int offsetX;
            int offsetY;
            for (const auto &entry : colorOffsets)
            {
                if (entry.color == color)
                {
                    defaultColors = true;
                    offsetX = entry.offset.x;
                    offsetY = entry.offset.y;
                }
            }
            if (!defaultColors)
            {
                BYTE r = GetRValue(color);
                BYTE g = GetGValue(color);
                BYTE b = GetBValue(color);

                uint32_t hash = r * 73236093 ^ g * 19349663 ^ b * 83492791;

                offsetX = static_cast<int>((hash >> 1) % 5) - 2;
                offsetY = static_cast<int>((hash >> 3) % 5) - 2;
            }

            if (!ExtConfigs::RangeBound_DrawEllipse || ExtConfigs::WeaponRangeBound_SubjectToElevation && calculateElevation)
            {
                float ElevationIncrement = mmh.GetSingle("ElevationModel", "ElevationIncrement");
                float ElevationIncrementBonus = mmh.GetSingle("ElevationModel", "ElevationIncrementBonus");
                float ElevationBonusCap = mmh.GetSingle("ElevationModel", "ElevationBonusCap");
                if (!isBuilding)
                    ElevationBonusCap = 1.0f;

                for (int x = XCenter - range - 1 - ElevationBonusCap * ElevationIncrementBonus; x < XCenter + range + 1 + ElevationBonusCap * ElevationIncrementBonus; x++)
                {
                    for (int y = YCenter - range - 1 - ElevationBonusCap * ElevationIncrementBonus; y < YCenter + range + 1 + ElevationBonusCap * ElevationIncrementBonus; y++)
                    {
                        if (x > 0 && x < Map->MapWidthPlusHeight && y > 0 && y < Map->MapWidthPlusHeight)
                        {
                            float RangeBonus = 0;
                            if (ExtConfigs::WeaponRangeBound_SubjectToElevation && calculateElevation)
                            {
                                float NumberOfBonuses = (Map->GetCellAt(atoi(objectX), atoi(objectY))->Height - Map->GetCellAt(x, y)->Height) / ElevationIncrement;
                                if (NumberOfBonuses > ElevationBonusCap)
                                    NumberOfBonuses = ElevationBonusCap;
                                if (NumberOfBonuses < -ElevationBonusCap)
                                    NumberOfBonuses = -ElevationBonusCap;
                                RangeBonus = NumberOfBonuses * ElevationIncrementBonus;
                                if (RangeBonus + 2 < 0)
                                    RangeBonus += 2;
                            }

                            float distance = sqrt(((float)y - YCenter) * ((float)y - YCenter) + ((float)x - XCenter) * ((float)x - XCenter));
                            if (range + RangeBonus >= distance)
                            {
                                MapCoord mc;
                                mc.X = x;
                                mc.Y = y;
                                mapCoordsInRange.push_back(mc);
                            }
                        }
                    }
                }
                if (ExtConfigs::DirectXRendering)
                {
					DirectXDrawMultiMapCoordBorders(mapCoordsInRange, color, offsetX, offsetY, true, true);
				}
				else
                {
					CIsoViewExt::DrawMultiMapCoordBorders(hDC, mapCoordsInRange, color, offsetX, offsetY, true);
				}
			}
            else
            {
                switch (subcell)
                {
                case 2:
                    offsetX += 15 / CIsoViewExt::ScaledFactor;
                    break;
                case 3:
                    offsetX -= 15 / CIsoViewExt::ScaledFactor;
                    break;
                case 4:
                    offsetY += 7 / CIsoViewExt::ScaledFactor;
                    break;
                default:
                    break;
                }

                int drawX = XCenter;
                int drawY = YCenter;
                float extraX = XCenter - drawX;
                float extraY = YCenter - drawY;
                CIsoViewExt::MapCoord2ScreenCoord(drawX, drawY);
                drawX += (extraY - extraX) * 30 / CIsoViewExt::ScaledFactor + offsetX;
                drawY += (extraX + extraY) * 15 / CIsoViewExt::ScaledFactor + offsetY;

                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::DrawEllipseDirectX(drawX, drawY, (int)(range * cellLength), color, 2);
                }
                else
                {
                    pIsoView->DrawEllipsePaint(drawX, drawY, range * cellLength, color, hDC, rect, 2);
                }
            }
        };

        auto drawWeaponRange = [&](FString ID, FString objectX, FString objectY, bool isBuilding = false,
                                   bool secondary = false, bool elite = false, bool deathWeapon = false, int subcell = 0)
        {
            auto weapon = mmh.GetString(ID, elite && mmh.GetString(ID, "ElitePrimary") != "" ? "ElitePrimary" : "Primary");
            int color = 0xFFFFFF;
            FString leftLine;
            if (weapon == "")
            {
                weapon = mmh.GetString(ID, elite && mmh.GetString(ID, "EliteWeapon1") != "" ? "EliteWeapon1" : "Weapon1");
            }
            if (secondary)
            {
                weapon = mmh.GetString(ID, elite && mmh.GetString(ID, "EliteSecondary") != "" ? "EliteSecondary" : "Secondary");

                if (weapon == "" && !mmh.GetBool(ID, "Gunner"))
                {
                    weapon = mmh.GetString(ID, elite && mmh.GetString(ID, "EliteWeapon2") != "" ? "EliteWeapon2" : "Weapon2");
                }
            }
            bool explodes = mmh.GetBool(ID, "Explodes");
            if (deathWeapon && explodes)
            {
                weapon = mmh.GetString(ID, "DeathWeapon");
                if (weapon == "")
                    weapon = mmh.GetString(ID, elite && mmh.GetString(ID, "ElitePrimary") != "" ? "ElitePrimary" : "Primary");
            }

            float range = 0.0f;
            float minimumRange = 0.0f;

            bool occupiedBuilding = false;
            if (mmh.GetBool(ID, "CanOccupyFire") && isBuilding && !secondary)
            {
                range = mmh.GetSingle("CombatDamage", "OccupyWeaponRange");
                occupiedBuilding = true;
            }
            else
            {
                range = mmh.GetSingle(weapon, "Range");
                minimumRange = mmh.GetSingle(weapon, "MinimumRange");
                if (deathWeapon)
                {
                    auto warHead = mmh.GetString(weapon, "Warhead");
                    range = mmh.GetSingle(warHead, "CellSpread");
                    if (mmh.GetBool(warHead, "IvanBomb"))
                    {
                        warHead = mmh.GetString("CombatDamage", "IvanWarhead");
                        range = mmh.GetSingle(warHead, "CellSpread");
                    }
                    minimumRange = 0.0f;
                }
            }
            if (range > 0)
            {
                float XCenter;
                float YCenter;
                if (isBuilding)
                {
                    const int Index = CMapDataExt::GetBuildingTypeIndex(ID);
                    const auto &DataExt = CMapDataExt::BuildingDataExts[Index];
                    XCenter = atoi(objectX) + (DataExt.Height - 1) / 2.0;
                    YCenter = atoi(objectY) + (DataExt.Width - 1) / 2.0;
                    if (occupiedBuilding)
                    {
                        int smallSide = 0;
                        if (DataExt.Height > DataExt.Width)
                            smallSide = DataExt.Width;
                        else
                            smallSide = DataExt.Height;
                        range += (int)(smallSide / 2.0f);
                    }
                }
                else
                {
                    XCenter = atoi(objectX);
                    YCenter = atoi(objectY);
                }

                bool useElevation = mmh.GetBool(mmh.GetString(weapon, "Projectile"), "SubjectToElevation");
                if (deathWeapon)
                {
                    if (explodes)
                    {
                        if (ExtConfigs::DirectXRendering)
                        {
                            leftLine = Translations::TranslateOrDefault("ViewDeathWeaponRangeInfo", "Death Weapon Range");
                            CIsoViewExt::TextOutDirectX(rect.left + tab, rect.top + 10 + lineHeight * leftIndex, leftLine,
                                                        fontSize, RGB(0, 0, 0), (COLORREF)ExtConfigs::DeathWeaponRangeBound_Color);
                            leftIndex++;
                        }
                        else
                        {
                            SetBkColor(hDC, ExtConfigs::DeathWeaponRangeBound_Color);
                            leftLine = Translations::TranslateOrDefault("ViewDeathWeaponRangeInfo", "Death Weapon Range");
                            ::TextOut(hDC, rect.left + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());
                        }

                        drawRange(XCenter, YCenter, range, ExtConfigs::DeathWeaponRangeBound_Color, isBuilding, objectX, objectY, useElevation, subcell);
                    }
                }
                else if (!secondary)
                {
                    if (ExtConfigs::DirectXRendering)
                    {
                        leftLine = Translations::TranslateOrDefault("ViewWeaponRangeInfo", "Primary Range");
                        CIsoViewExt::TextOutDirectX(rect.left + tab, rect.top + 10 + lineHeight * leftIndex,
                                                    leftLine, fontSize, RGB(0, 0, 0), (COLORREF)ExtConfigs::WeaponRangeBound_Color);
                        leftIndex++;

                        if (minimumRange > 0)
                        {
                            leftLine = Translations::TranslateOrDefault("WeaponMinimumRangeInfo", "Minimum Range");
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex,
                                                        leftLine, fontSize, RGB(0, 0, 0), (COLORREF)ExtConfigs::WeaponRangeMinimumBound_Color);
                            leftIndex++;
                        }
                    }
                    else
                    {
                        SetBkColor(hDC, ExtConfigs::WeaponRangeBound_Color);
                        leftLine = Translations::TranslateOrDefault("ViewWeaponRangeInfo", "Primary Range");
                        ::TextOut(hDC, rect.left + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());

                        if (minimumRange > 0)
                        {
                            SetBkColor(hDC, ExtConfigs::WeaponRangeMinimumBound_Color);
                            leftLine = Translations::TranslateOrDefault("WeaponMinimumRangeInfo", "Minimum Range");
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());
                        }
                    }

                    drawRange(XCenter, YCenter, range, ExtConfigs::WeaponRangeBound_Color, isBuilding, objectX, objectY, useElevation, subcell);
                    drawRange(XCenter, YCenter, minimumRange, ExtConfigs::WeaponRangeMinimumBound_Color, isBuilding, objectX, objectY, false, subcell);
                }
                else
                {
                    if (ExtConfigs::DirectXRendering)
                    {
                        leftLine = Translations::TranslateOrDefault("ViewSecondaryWeaponRangeInfo", "Secondary Range");
                        CIsoViewExt::TextOutDirectX(rect.left + tab, rect.top + 10 + lineHeight * leftIndex,
                                                    leftLine, fontSize, RGB(0, 0, 0), (COLORREF)ExtConfigs::SecondaryWeaponRangeBound_Color);
                        leftIndex++;

                        if (minimumRange > 0)
                        {
                            leftLine = Translations::TranslateOrDefault("WeaponMinimumRangeInfo", "Minimum Range");
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex,
                                                        leftLine, fontSize, RGB(0, 0, 0), (COLORREF)ExtConfigs::SecondaryWeaponRangeMinimumBound_Color);
                            leftIndex++;
                        }
                    }
                    else
                    {
                        SetBkColor(hDC, ExtConfigs::SecondaryWeaponRangeBound_Color);
                        leftLine = Translations::TranslateOrDefault("ViewSecondaryWeaponRangeInfo", "Secondary Range");
                        ::TextOut(hDC, rect.left + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());

                        if (minimumRange > 0)
                        {
                            SetBkColor(hDC, ExtConfigs::SecondaryWeaponRangeMinimumBound_Color);
                            leftLine = Translations::TranslateOrDefault("WeaponMinimumRangeInfo", "Minimum Range");
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());
                        }
                    }

                    drawRange(XCenter, YCenter, range, ExtConfigs::SecondaryWeaponRangeBound_Color, isBuilding, objectX, objectY, useElevation, subcell);
                    drawRange(XCenter, YCenter, minimumRange, ExtConfigs::SecondaryWeaponRangeMinimumBound_Color, isBuilding, objectX, objectY, false, subcell);
                }
            }
        };

        auto drawRangeLabel = [&](const FString& leftLine, COLORREF color)
        {
            if (ExtConfigs::DirectXRendering)
            {
                CIsoViewExt::TextOutDirectX(rect.left + tab, rect.top + 10 + lineHeight * leftIndex,
                                            leftLine, fontSize, RGB(0, 0, 0), (COLORREF)color);
                leftIndex++;
            }
            else
            {
                SetBkColor(hDC, color);
                ::TextOut(hDC, rect.left + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine, leftLine.GetLength());
                SetBkColor(hDC, 0xFFFFFF);
            }
        };

        auto drawOtherRange = [&](FString ID, FString objectX, FString objectY, int drawCase, bool isBuilding = false, bool elite = false)
        {
            float range = 0.0f;
            int color = 0xFFFFFF;
            FString leftLine;

            if (drawCase == CViewObjectsExt::ObjectTerrainType::GapRange)
            {
                range = mmh.GetSingle(ID, "GapRadiusInCells");
                color = ExtConfigs::GapRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewGapRangeInfo", "Gap Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::SensorsRange)
            {
                range = mmh.GetSingle(ID, "SensorsSight");
                color = ExtConfigs::SensorsRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewSensorsRangeInfo", "Sensors Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::CloakRange)
            {
                range = mmh.GetSingle(ID, "CloakRadiusInCells");
                color = ExtConfigs::CloakRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewCloakRangeInfo", "Cloak Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::PsychicRange)
            {
                range = mmh.GetSingle(ID, "PsychicDetectionRadius");
                color = ExtConfigs::PsychicRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewPsychicRangeInfo", "Psychic Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::DesignatorRange)
            {
                range = mmh.GetSingle(ID, "DesignatorRange");
                color = ExtConfigs::DesignatorRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewDesignatorRangeInfo", "Designator Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::InhibitorRange)
            {
                range = mmh.GetSingle(ID, "InhibitorRange");
                color = ExtConfigs::InhibitorRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewInhibitorRangeInfo", "Inhibitor Range");
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::GuardRange)
            {
                range = mmh.GetSingle(ID, "GuardRange");
                color = ExtConfigs::GuardRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewGuardRangeInfo", "Guard Range");
                if (range == 0)
                {
                    auto weapon = mmh.GetString(ID, elite ? "ElitePrimary" : "Primary");
                    if (weapon == "")
                    {
                        weapon = mmh.GetString(ID, elite ? "EliteWeapon1" : "Weapon1");
                    }
                    range = mmh.GetSingle(weapon, "Range");
                    if (mmh.GetBool(ID, "CanOccupyFire") && isBuilding)
                    {
                        range = mmh.GetSingle("CombatDamage", "OccupyWeaponRange");
                        const int Index = CMapDataExt::GetBuildingTypeIndex(ID);
                        const auto &DataExt = CMapDataExt::BuildingDataExts[Index];
                        int smallSide = 0;
                        if (DataExt.Height > DataExt.Width)
                            smallSide = DataExt.Width;
                        else
                            smallSide = DataExt.Height;
                        range += (int)(smallSide / 2.0f);
                    }
                }
            }
            else if (drawCase == CViewObjectsExt::ObjectTerrainType::SightRange)
            {
                range = mmh.GetSingle(ID, "Sight");
                color = ExtConfigs::SightRangeBound_Color;
                leftLine = Translations::TranslateOrDefault("ViewSightRangeInfo", "Sight Range");
            }

            if (range > 0)
            {
                float XCenter;
                float YCenter;
                if (isBuilding && drawCase != CViewObjectsExt::ObjectTerrainType::SightRange)
                {
                    const int Index = CMapDataExt::GetBuildingTypeIndex(ID);
                    const auto &DataExt = CMapDataExt::BuildingDataExts[Index];
                    XCenter = atoi(objectX) + (DataExt.Height - 1) / 2.0;
                    YCenter = atoi(objectY) + (DataExt.Width - 1) / 2.0;
                }
                else
                {
                    XCenter = atoi(objectX);
                    YCenter = atoi(objectY);
                }
                drawRange(XCenter, YCenter, range, color, isBuilding, objectX, objectY);
                drawRangeLabel(leftLine, color);
            }
        };

        auto displayRanges = [&](FString ID, FString objectX, FString objectY, bool isBuilding = false, bool elite = false, int subcell = 0)
        {
            if ((CIsoView::CurrentCommand->Type >= CViewObjectsExt::ObjectTerrainType::WeaponRange && CIsoView::CurrentCommand->Type <= CViewObjectsExt::ObjectTerrainType::AllRange) || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
            {
                bool All = false;
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::AllRange)
                    All = true;

                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::GapRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::GapRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::SensorsRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::SensorsRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::CloakRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::CloakRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::PsychicRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::PsychicRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::GuardRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::GuardRange, isBuilding, elite);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::SightRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::SightRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::DesignatorRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::DesignatorRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::InhibitorRange || All)
                {
                    drawOtherRange(ID, objectX, objectY, CViewObjectsExt::ObjectTerrainType::InhibitorRange, isBuilding);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::SecondaryWeaponRange || All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                {
                    drawWeaponRange(ID, objectX, objectY, isBuilding, true, elite, false, subcell);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::DeathWeaponRange || All)
                {
                    drawWeaponRange(ID, objectX, objectY, isBuilding, false, elite, true, subcell);
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::WeaponRange || All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                {
                    drawWeaponRange(ID, objectX, objectY, isBuilding, false, elite, false, subcell);
                }
            }
        };

        if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Infantry || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || bDrawRange)
        {
            std::vector<int> ids;
            int index = -1;
            auto &ini = CMapData::Instance->INI;
            if (auto pSection = ini.GetSection("Infantry"))
            {
                for (auto &pair : pSection->GetEntities())
                {
                    index++;
                    auto atoms = FString::SplitString(pair.second, 4);
                    int thisY = atoi(atoms[3]);
                    int thisX = atoi(atoms[4]);
                    if (point.X == thisX && point.Y == thisY)
                    {
                        ids.push_back(index);
                    }
                }
            }
            for (auto id : ids)
            {
                FString line1;
                FString line2;
                FString line3;
                FString line4;
                FString line5;
                FString line6;

                if (id > -1)
                {
                    CInfantryData object;
                    Map->GetInfantryData(id, object);

                    if (bDrawRange)
                        displayRanges(object.TypeID, object.X, object.Y, false,
                                      atoi(object.VeterancyPercentage) >= 200, atoi(object.SubCell));

                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        FString leftLine1;
                        FString leftLine2;
                        int objThisCount = 0;

                        for (auto &inf : mapIni.GetSection("Infantry")->GetEntities())
                        {
                            auto atoms = FString::SplitString(inf.second);
                            if (atoms.size() > 4)
                            {
                                if (atoms[0] == object.House)
                                {
                                    if (atoms[1] == object.TypeID)
                                        objThisCount++;
                                }
                            }
                        }
                        int cost = mmh.GetInteger(object.TypeID, "Cost");
                        FString house = Translations::ParseHouseName(object.House, true);

                        leftLine1.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.House", "House: %s:"), house);

                        leftLine2.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Infantry",
                                                                          "Infantry:  %s (%s), Count: %d, Cost: %d"),
                                         CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, objThisCount, objThisCount * cost);

                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(rect.left + 10, rect.top + 10 + lineHeight * leftIndex, leftLine1, fontSize);
                            leftIndex++;
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine2, fontSize);
                            leftIndex++;
                        }
                        else
                        {
                            ::TextOut(hDC, rect.left + 10, rect.top + 10 + lineHeight * leftIndex++, leftLine1, leftLine1.GetLength());
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine2, leftLine2.GetLength());
                        }
                    }
                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Infantry || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        int strength = (int)((double)mmh.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
                        if (strength == 0 && atoi(object.Health) > 0)
                            strength = 1;

                        FString veteran;
                        FString house = Translations::ParseHouseName(object.House, true);
                        if (atoi(object.VeterancyPercentage) < 100)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Rookie",
                                                                       "Rookie");
                        else if (atoi(object.VeterancyPercentage) < 200)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Veteran",
                                                                       "Veteran");
                        else
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Elite",
                                                                       "Elite");

                        auto tag = FString::SplitString(mapIni.GetString("Tags", object.Tag));
                        FString tagName = "";
                        if (tag.size() > 1)
                            tagName = tag[1];

                        line1.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.1",
                                                                      "Infantry: %s (%s), ID: %d, Subcell: %s"),
                                     CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, id, object.SubCell);
                        line2.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.2",
                                                                      "House: %s"),
                                     house);
                        line3.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.3",
                                                                      "Strength: %d (%s), Mission: %s"),
                                     strength, object.Health, object.Status);
                        line4.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.4",
                                                                      "Veterancy: %s (%s), Group: %s"),
                                     veteran, object.VeterancyPercentage, object.Group);
                        line5.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.5",
                                                                      "Tag: %s (%s), RecruitA: %s, RecruitB: %s"),
                                     tagName, object.Tag, object.AutoNORecruitType, object.AutoYESRecruitType);
                        line6.Format(Translations::TranslateOrDefault("ObjectInfo.Infantry.6",
                                                                      "On Bridge: %s"),
                                     object.IsAboveGround);
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line3, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line4, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line5, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line6, fontSize);
                            i++;
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 255));
                            ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                            ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line3, line3.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line4, line4.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line5, line5.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line6, line6.GetLength());
                        }
                    }
                }
            }
        }
        if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Vehicle || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || bDrawRange)
        {
            std::vector<int> ids;
            int index = -1;
            auto &ini = CMapData::Instance->INI;
            if (auto pSection = ini.GetSection("Units"))
            {
                for (auto &pair : pSection->GetEntities())
                {
                    index++;
                    auto atoms = FString::SplitString(pair.second, 4);
                    int thisY = atoi(atoms[3]);
                    int thisX = atoi(atoms[4]);
                    if (point.X == thisX && point.Y == thisY)
                    {
                        ids.push_back(index);
                    }
                }
            }
            for (auto id : ids)
            {
                FString line1;
                FString line2;
                FString line3;
                FString line4;
                FString line5;
                FString line6;

                if (id > -1)
                {
                    CUnitData object;
                    Map->GetUnitData(id, object);

                    if (bDrawRange)
                        displayRanges(object.TypeID, object.X, object.Y, false, atoi(object.VeterancyPercentage) >= 200);

                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        FString leftLine1;
                        FString leftLine2;
                        // int objCount = 0;
                        int objThisCount = 0;

                        for (auto &inf : mapIni.GetSection("Units")->GetEntities())
                        {
                            auto atoms = FString::SplitString(inf.second);
                            if (atoms.size() > 4)
                            {
                                if (atoms[0] == object.House)
                                {
                                    // objCount++;
                                    if (atoms[1] == object.TypeID)
                                        objThisCount++;
                                }
                            }
                        }
                        int cost = mmh.GetInteger(object.TypeID, "Cost");
                        FString house = Translations::ParseHouseName(object.House, true);

                        leftLine1.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.House", "House: %s:"), house);
                        leftLine2.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Vehicle",
                                                                          "Vehicle:  %s (%s), Count: %d, Cost: %d"),
                                         CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, objThisCount, objThisCount * cost);

                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(rect.left + 10, rect.top + 10 + lineHeight * leftIndex, leftLine1, fontSize);
                            leftIndex++;
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine2, fontSize);
                            leftIndex++;
                        }
                        else
                        {
                            ::TextOut(hDC, rect.left + 10, rect.top + 10 + lineHeight * leftIndex++, leftLine1, leftLine1.GetLength());
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine2, leftLine2.GetLength());
                        }
                    }
                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Vehicle || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        int strength = (int)((double)mmh.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
                        if (strength == 0 && atoi(object.Health) > 0)
                            strength = 1;

                        FString veteran;
                        FString house = Translations::ParseHouseName(object.House, true);

                        if (atoi(object.VeterancyPercentage) < 100)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Rookie",
                                                                       "Rookie");
                        else if (atoi(object.VeterancyPercentage) < 200)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Veteran",
                                                                       "Veteran");
                        else
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Elite",
                                                                       "Elite");

                        auto tag = FString::SplitString(mapIni.GetString("Tags", object.Tag));
                        FString tagName = "";
                        if (tag.size() > 1)
                            tagName = tag[1];

                        line1.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.1",
                                                                      "Vehicle: %s (%s), ID: %d"),
                                     CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, id);
                        line2.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.2",
                                                                      "House: %s"),
                                     house);
                        line3.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.3",
                                                                      "Strength: %d (%s), Mission: %s"),
                                     strength, object.Health, object.Status);
                        line4.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.4",
                                                                      "Veterancy: %s (%s), Group: %s"),
                                     veteran, object.VeterancyPercentage, object.Group);
                        line5.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.5",
                                                                      "Tag: %s (%s), RecruitA: %s, RecruitB: %s"),
                                     tagName, object.Tag, object.AutoNORecruitType, object.AutoYESRecruitType);
                        line6.Format(Translations::TranslateOrDefault("ObjectInfo.Vehicle.6",
                                                                      "On Bridge: %s, Follows: %s"),
                                     object.IsAboveGround, object.FollowsIndex);
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line3, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line4, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line5, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line6, fontSize);
                            i++;
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 255));
                            ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                            ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line3, line3.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line4, line4.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line5, line5.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line6, line6.GetLength());
                        }
                    }
                }
            }
        }
        if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Aircraft || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || bDrawRange)
        {
            std::vector<int> ids;
            int index = -1;
            auto &ini = CMapData::Instance->INI;
            if (auto pSection = ini.GetSection("Aircraft"))
            {
                for (auto &pair : pSection->GetEntities())
                {
                    index++;
                    auto atoms = FString::SplitString(pair.second, 4);
                    int thisY = atoi(atoms[3]);
                    int thisX = atoi(atoms[4]);
                    if (point.X == thisX && point.Y == thisY)
                    {
                        ids.push_back(index);
                    }
                }
            }
            for (auto id : ids)
            {
                FString line1;
                FString line2;
                FString line3;
                FString line4;
                FString line5;
                // auto id = cell->Aircraft;

                if (id > -1)
                {
                    CAircraftData object;
                    Map->GetAircraftData(id, object);

                    if (bDrawRange)
                        displayRanges(object.TypeID, object.X, object.Y, false, atoi(object.VeterancyPercentage) >= 200);

                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        FString leftLine1;
                        FString leftLine2;
                        // int objCount = 0;
                        int objThisCount = 0;

                        for (auto &inf : mapIni.GetSection("Aircraft")->GetEntities())
                        {
                            auto atoms = FString::SplitString(inf.second);
                            if (atoms.size() > 4)
                            {
                                if (atoms[0] == object.House)
                                {
                                    // objCount++;
                                    if (atoms[1] == object.TypeID)
                                        objThisCount++;
                                }
                            }
                        }
                        int cost = mmh.GetInteger(object.TypeID, "Cost");
                        FString house = Translations::ParseHouseName(object.House, true);

                        leftLine1.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.House", "House: %s:"), house);
                        leftLine2.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Aircraft",
                                                                          "Aircraft:  %s (%s), Count: %d, Cost: %d"),
                                         CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, objThisCount, objThisCount * cost);

                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(rect.left + 10, rect.top + 10 + lineHeight * leftIndex, leftLine1, fontSize);
                            leftIndex++;
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine2, fontSize);
                            leftIndex++;
                        }
                        else
                        {
                            ::TextOut(hDC, rect.left + 10, rect.top + 10 + lineHeight * leftIndex++, leftLine1, leftLine1.GetLength());
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine2, leftLine2.GetLength());
                        }
                    }
                    if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Aircraft || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                    {
                        int strength = (int)((double)mmh.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
                        if (strength == 0 && atoi(object.Health) > 0)
                            strength = 1;

                        FString veteran;
                        FString house = Translations::ParseHouseName(object.House, true);
                        if (atoi(object.VeterancyPercentage) < 100)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Rookie",
                                                                       "Rookie");
                        else if (atoi(object.VeterancyPercentage) < 200)
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Veteran",
                                                                       "Veteran");
                        else
                            veteran = Translations::TranslateOrDefault("ObjectInfo.Veterancy.Elite",
                                                                       "Elite");

                        auto tag = FString::SplitString(mapIni.GetString("Tags", object.Tag));
                        FString tagName = "";
                        if (tag.size() > 1)
                            tagName = tag[1];

                        line1.Format(Translations::TranslateOrDefault("ObjectInfo.Aircraft.1",
                                                                      "Aircraft: %s (%s), ID: %d"),
                                     CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, id);
                        line2.Format(Translations::TranslateOrDefault("ObjectInfo.Aircraft.2",
                                                                      "House: %s"),
                                     house);
                        line3.Format(Translations::TranslateOrDefault("ObjectInfo.Aircraft.3",
                                                                      "Strength: %d (%s), Mission: %s"),
                                     strength, object.Health, object.Status);
                        line4.Format(Translations::TranslateOrDefault("ObjectInfo.Aircraft.4",
                                                                      "Veteranc: %s (%s), Group: %s"),
                                     veteran, object.VeterancyPercentage, object.Group);
                        line5.Format(Translations::TranslateOrDefault("ObjectInfo.Aircraft.5",
                                                                      "Tag: %s (%s), RecruitA: %s, RecruitB: %s"),
                                     tagName, object.Tag, object.AutoNORecruitType, object.AutoYESRecruitType);
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line3, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line4, fontSize);
                            i++;
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line5, fontSize);
                            i++;
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 255));
                            ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                            ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line3, line3.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line4, line4.GetLength());
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line5, line5.GetLength());
                        }
                    }
                }
            }
        }
        if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Building || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || bDrawRange)
        {
            FString line1;
            FString line2;
            FString line3;
            FString line4;
            FString line5;

            std::vector<int> ids;
            int index = -1;
            auto &ini = CMapData::Instance->INI;
            if (auto pSection = ini.GetSection("Structures"))
            {
                bool found = false;
                for (auto &pair : pSection->GetEntities())
                {
                    index++;
                    auto atoms = FString::SplitString(pair.second, 4);
                    const int Index = CMapDataExt::GetBuildingTypeIndex(atoms[1]);
                    const int Y = atoi(atoms[3]);
                    const int X = atoi(atoms[4]);
                    const auto &DataExt = CMapDataExt::BuildingDataExts[Index];

                    if (!DataExt.IsCustomFoundation())
                    {
                        for (int dx = 0; dx < DataExt.Height; ++dx)
                        {
                            for (int dy = 0; dy < DataExt.Width; ++dy)
                            {
                                MapCoord coord = {X + dx, Y + dy};
                                if (CMapDataExt::IsCoordInFullMap(coord.X, coord.Y))
                                {
                                    if (coord.X == point.X && coord.Y == point.Y)
                                    {
                                        ids.push_back(index);
                                    }
                                }
                            }
                        }
                    }
                    else
                    {
                        for (const auto &block : *DataExt.Foundations)
                        {
                            MapCoord coord = {X + block.Y, Y + block.X};
                            if (CMapDataExt::IsCoordInFullMap(coord.X, coord.Y))
                            {
                                if (coord.X == point.X && coord.Y == point.Y)
                                {
                                    ids.push_back(index);
                                }
                            }
                        }
                    }
                }
            }
            for (auto id : ids)
            {
                CBuildingData object;
                CMapDataExt::GetBuildingDataByIniID(id, object);

                if (bDrawRange)
                    displayRanges(object.TypeID, object.X, object.Y, true);

                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                {
                    FString leftLine1;
                    FString leftLine2;
                    FString leftLine3;
                    // int objCount = 0;
                    int objThisCount = 0;
                    int housePower = 0;
                    int houseLoad = 0;

                    int strength = (int)((double)mmh.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
                    if (strength == 0 && atoi(object.Health) > 0)
                        strength = 1;

                    int cost = mmh.GetInteger(object.TypeID, "Cost");
                    FString house = Translations::ParseHouseName(object.House, true);
                    int power = CMapDataExt::GetStructurePower(object).TotalPower;

                    for (auto &str : mapIni.GetSection("Structures")->GetEntities())
                    {
                        auto atoms = FString::SplitString(str.second);
                        if (atoms.size() > 4)
                        {
                            if (atoms[0] == object.House)
                            {
                                auto ppower = CMapDataExt::GetStructurePower(str.second);
                                housePower += ppower.Output;
                                houseLoad -= ppower.Drain;
                                if (atoms[1] == object.TypeID)
                                    objThisCount++;
                            }
                        }
                    }

                    leftLine1.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.House", "House: %s:"), house);
                    leftLine2.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Structure",
                                                                      "Structure:  %s (%s), Count: %d, Cost: %d"),
                                     CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, objThisCount, objThisCount * cost);
                    leftLine3.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Power",
                                                                      "Total Power: %d, Output: %d, Drain: %d"),
                                     housePower - houseLoad, housePower, houseLoad);

                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(rect.left + 10, rect.top + 10 + lineHeight * leftIndex, leftLine1, fontSize);
                        leftIndex++;
                        CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine2, fontSize);
                        leftIndex++;
                        if (housePower - houseLoad >= 100)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(0, 255, 0));
                        else if (housePower - houseLoad >= 0)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(255, 255, 0));
                        else
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(255, 0, 0));
                        leftIndex++;
                    }
                    else
                    {
                        ::TextOut(hDC, rect.left + 10, rect.top + 10 + lineHeight * leftIndex++, leftLine1, leftLine1.GetLength());
                        ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine2, leftLine2.GetLength());
                        if (housePower - houseLoad >= 100)
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else if (housePower - houseLoad >= 0)
                        {
                            ::SetBkColor(hDC, RGB(255, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(255, 0, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                    }
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Building || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                {
                    int strength = (int)((double)mmh.GetInteger(object.TypeID, "Strength") * (double)(atoi(object.Health) / 256.0));
                    if (strength == 0 && atoi(object.Health) > 0)
                        strength = 1;

                    int power = CMapDataExt::GetStructurePower(object).TotalPower;

                    FString house = Translations::ParseHouseName(object.House, true);

                    auto tag = FString::SplitString(mapIni.GetString("Tags", object.Tag));
                    FString tagName = "";
                    if (tag.size() > 1)
                        tagName = tag[1];

                    line1.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.1",
                                                                  "Structure: %s (%s), ID: %d"),
                                 CViewObjectsExt::QueryUIName(object.TypeID, true), object.TypeID, id);
                    line2.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.2",
                                                                  "House: %s"),
                                 house);
                    line3.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.3",
                                                                  "Strength: %d (%s), AI Repair: %s"),
                                 strength, object.Health, object.AIRepairable);
                    if (power != 0 && object.PoweredOn != "0")
                        line3.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.4",
                                                                      "Strength: %d (%s), Power: %d, AI Repair: %s"),
                                     strength, object.Health, power, object.AIRepairable);
                    else if (object.PoweredOn == "0")
                        line3.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.7",
                                                                      "Strength: %d (%s), PoweredOn: 0, AI Repair: %s"),
                                     strength, object.Health, object.AIRepairable);
                    line4.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.5",
                                                                  "Tag: %s (%s), Spot Light: %s, Upgrade Count: %s"),
                                 tagName, object.Tag, object.SpotLight, object.Upgrades);
                    line5.Format(Translations::TranslateOrDefault("ObjectInfo.Structure.6",
                                                                  "Upgrade 1: %s, Upgrade 2: %s, Upgrade 3: %s"),
                                 object.Upgrade1, object.Upgrade2, object.Upgrade3);
                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                        i++;
                        CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                        i++;
                        CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line3, fontSize);
                        i++;
                        CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line4, fontSize);
                        i++;
                        if (!(object.Upgrade1 == "None" && object.Upgrade2 == "None" && object.Upgrade3 == "None" && object.Upgrades == "0"))
                        {
                            CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line5, fontSize);
                            i++;
                        }
                    }
                    else
                    {
                        ::SetBkColor(hDC, RGB(0, 255, 255));
                        ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                        ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                        ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                        ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line3, line3.GetLength());
                        ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line4, line4.GetLength());
                        if (!(object.Upgrade1 == "None" && object.Upgrade2 == "None" && object.Upgrade3 == "None" && object.Upgrades == "0"))
                            ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line5, line5.GetLength());
                    }
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::BaseNode || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House))
        {
            FString line1;
            FString line2;

            FString targetHouse;
            FString targetNode;
            std::vector<BaseNodeDataExt> datas;

            auto &ini = CMapData::Instance->INI;
            if (auto pSection = ini.GetSection("Houses"))
            {
                for (auto &pair : pSection->GetEntities())
                {
                    int nodeCount = ini.GetInteger(pair.second, "NodeCount", 0);
                    if (nodeCount > 0)
                    {
                        for (int i = 0; i < nodeCount; i++)
                        {
                            char key[10];
                            sprintf(key, "%03d", i);
                            auto value = ini.GetString(pair.second, key, "");
                            if (value == "")
                                continue;
                            auto atoms = FString::SplitString(value);
                            if (atoms.size() < 3)
                                continue;

                            const int Index = CMapDataExt::GetBuildingTypeIndex(atoms[0]);
                            const int Y = atoi(atoms[1]);
                            const int X = atoi(atoms[2]);
                            bool found = false;
                            const auto &DataExt = CMapDataExt::BuildingDataExts[Index];

                            if (!DataExt.IsCustomFoundation())
                            {
                                for (int dx = 0; dx < DataExt.Height; ++dx)
                                {
                                    for (int dy = 0; dy < DataExt.Width; ++dy)
                                    {
                                        MapCoord coord = {X + dx, Y + dy};
                                        if (CMapDataExt::IsCoordInFullMap(coord.X, coord.Y))
                                        {
                                            if (coord.X == point.X && coord.Y == point.Y)
                                            {
                                                auto &data = datas.emplace_back();
                                                data.BasenodeID = i;
                                                data.House = pair.second;
                                                data.ID = atoms[0];
                                                data.X = X;
                                                data.Y = Y;
                                            }
                                        }
                                    }
                                }
                            }
                            else
                            {
                                for (const auto &block : *DataExt.Foundations)
                                {
                                    MapCoord coord = {X + block.Y, Y + block.X};
                                    if (CMapDataExt::IsCoordInFullMap(coord.X, coord.Y))
                                    {
                                        if (coord.X == point.X && coord.Y == point.Y)
                                        {
                                            auto &data = datas.emplace_back();
                                            data.BasenodeID = i;
                                            data.House = pair.second;
                                            data.ID = atoms[0];
                                            data.X = X;
                                            data.Y = Y;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            for (auto &id : datas)
            {
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::House)
                {
                    FString leftLine1;
                    FString leftLine2;
                    FString leftLine3;
                    FString leftLine4;
                    FString leftLine5;

                    int objThisCount = 0;
                    int cost = mmh.GetInteger(id.ID, "Cost");

                    bool stopPowerCheck = false;
                    int housePowerTotal = 0;
                    int houseLoadTotal = 0;
                    int housePowerThis = 0;
                    int houseLoadThis = 0;
                    std::vector<int> powerShortage;

                    int nodeCount = ini.GetInteger(id.House, "NodeCount", 0);
                    if (nodeCount > 0)
                    {
                        for (int i = 0; i < nodeCount; i++)
                        {
                            char key[10];
                            sprintf(key, "%03d", i);
                            auto value = ini.GetString(id.House, key, "");
                            if (value == "")
                                continue;
                            auto atoms2 = FString::SplitString(value);
                            if (atoms2.size() < 3)
                                continue;
                            if (atoms2[0] == id.ID)
                                objThisCount++;

                            int ppower = mmh.GetInteger(atoms2[0], "Power");
                            if (ppower > 0)
                            {
                                housePowerTotal += ppower;
                                if (!stopPowerCheck)
                                    housePowerThis += ppower;
                            }
                            else
                            {
                                houseLoadTotal -= ppower;
                                if (!stopPowerCheck)
                                    houseLoadThis -= ppower;
                            }
                            if (i == id.BasenodeID)
                                stopPowerCheck = true;
                            if (housePowerTotal - houseLoadTotal < 0)
                                powerShortage.push_back(i);
                        }
                    }
                    FString targetHouse2 = Translations::ParseHouseName(id.House, true);
                    leftLine1.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.House", "House: %s:"), targetHouse2);
                    leftLine2.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Basenode",
                                                                      "Basenode:  %s (%s), Count: %d, Cost: %d"),
                                     CViewObjectsExt::QueryUIName(id.ID, true), id.ID, objThisCount, objThisCount * cost);

                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(rect.left + 10, rect.top + 10 + lineHeight * leftIndex, leftLine1, fontSize);
                        leftIndex++;
                        CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine2, fontSize);
                        leftIndex++;
                    }
                    else
                    {
                        ::TextOut(hDC, rect.left + 10, rect.top + 10 + lineHeight * leftIndex++, leftLine1, leftLine1.GetLength());
                        ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine2, leftLine2.GetLength());
                    }

                    leftLine3.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.Power",
                                                                      "Total Power: %d, Output: %d, Drain: %d"),
                                     housePowerTotal - houseLoadTotal, housePowerTotal, houseLoadTotal);
                    if (ExtConfigs::DirectXRendering)
                    {
                        if (housePowerTotal - houseLoadTotal >= 100)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(0, 255, 0));
                        else if (housePowerTotal - houseLoadTotal >= 0)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(255, 255, 0));
                        else
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine3, fontSize, RGB(0, 0, 0), RGB(255, 0, 0));
                        leftIndex++;
                    }
                    else
                    {
                        if (housePowerTotal - houseLoadTotal >= 100)
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else if (housePowerTotal - houseLoadTotal >= 0)
                        {
                            ::SetBkColor(hDC, RGB(255, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(255, 0, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine3, leftLine3.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                    }

                    leftLine4.Format(Translations::TranslateOrDefault("ObjectInfo.HouseInfo.CurrentPower",
                                                                      "(Build till this) Total Power: %d, Output: %d, Drain: %d"),
                                     housePowerThis - houseLoadThis, housePowerThis, houseLoadThis);
                    if (ExtConfigs::DirectXRendering)
                    {
                        if (housePowerThis - houseLoadThis >= 100)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine4, fontSize, RGB(0, 0, 0), RGB(0, 255, 0));
                        else if (housePowerThis - houseLoadThis >= 0)
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine4, fontSize, RGB(0, 0, 0), RGB(255, 255, 0));
                        else
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine4, fontSize, RGB(0, 0, 0), RGB(255, 0, 0));
                        leftIndex++;
                    }
                    else
                    {
                        if (housePowerThis - houseLoadThis >= 100)
                        {
                            ::SetBkColor(hDC, RGB(0, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine4, leftLine4.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else if (housePowerThis - houseLoadThis >= 0)
                        {
                            ::SetBkColor(hDC, RGB(255, 255, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine4, leftLine4.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                        else
                        {
                            ::SetBkColor(hDC, RGB(255, 0, 0));
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine4, leftLine4.GetLength());
                            ::SetBkColor(hDC, RGB(255, 255, 255));
                        }
                    }

                    if (powerShortage.size() > 0)
                    {
                        leftLine5 = Translations::TranslateOrDefault("ObjectInfo.HouseInfo.LowPowerNodes",
                                                                     "Low power nodes:");
                        bool firstp = true;
                        for (auto sindex : powerShortage)
                        {
                            FString bufferp;
                            bufferp.Format("%03d", sindex);
                            if (firstp)
                            {
                                leftLine5 += " " + bufferp;
                                firstp = false;
                            }
                            else
                            {
                                leftLine5 += ", " + bufferp;
                            }
                        }
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex, leftLine5, fontSize);
                            leftIndex++;
                        }
                        else
                        {
                            ::TextOut(hDC, rect.left + 10 + tab, rect.top + 10 + lineHeight * leftIndex++, leftLine5, leftLine5.GetLength());
                        }
                    }
                }
                if (CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::BaseNode || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Object || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All)
                {
                    FString targetHouse2 = Translations::ParseHouseName(id.House, true);
                    line1.Format(Translations::TranslateOrDefault("ObjectInfo.Basenode.1",
                                                                  "Basenode: %s (%s), ID: %d"),
                                 CViewObjectsExt::QueryUIName(id.ID, true), id.ID, id.BasenodeID);
                    line2.Format(Translations::TranslateOrDefault("ObjectInfo.Basenode.2",
                                                                  "House: %s"),
                                 targetHouse2);
                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                        i++;
                        CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                        i++;
                    }
                    else
                    {
                        ::SetBkColor(hDC, RGB(0, 255, 255));
                        ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                        ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                        ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                    }
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Tile || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::AllTerrain || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            FString line1;
            FString line2;
            FString line3;
            FString line4;

            int tileIndex = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
            int tileUnsafeIndex = cell->TileIndex;
            if (tileUnsafeIndex == 0xffff)
            {
                tileUnsafeIndex = 0;
            }
            int tileSubIndex = cell->TileSubIndex;
            int MarbleTileSet = -1;

            if (CFinalSunApp::Instance->FrameMode)
            {
                // show raw tile
                if (CMapDataExt::TileData[tileIndex].FrameModeIndex != 0xFFFF)
                {
                    FString section;
                    section.Format("TileSet%04d", CMapDataExt::TileData[tileIndex].TileSet);
                    tileIndex = CMapDataExt::TileData[tileIndex].FrameModeIndex;
                    tileUnsafeIndex = tileIndex;
                    MarbleTileSet = CINI::CurrentTheater->GetInteger(section, "MarbleMadness", -1);
                }
                else
                {
                    tileIndex = CMapDataExt::TileSet_starts[CMapDataExt::HeightBase] + cell->Height;
                    tileUnsafeIndex = tileIndex;
                    tileSubIndex = 0;
                }
            }
            tileIndex = CMapDataExt::GetSafeTileIndex(tileIndex);

            line2.Format(Translations::TranslateOrDefault("ObjectInfo.Tile.1",
                                                          "Index: %d, SubTile: %d"),
                         tileUnsafeIndex, tileSubIndex);

            auto theater = CINI::CurrentTheater();

            if (CMapDataExt::TileData && tileIndex < CMapDataExt::TileDataCount && tileSubIndex < CMapDataExt::TileData[tileIndex].TileBlockCount)
            {
                const auto &tile = CMapDataExt::TileData[tileIndex];
                const auto &tileBlock = tile.TileBlockDatas[tileSubIndex];

                line1.Format(Translations::TranslateOrDefault("ObjectInfo.Tile.2",
                                                              "TileSet: %s (%d)"),
                             Translations::TranslateTileSet(tile.TileSet), tile.TileSet);

                auto ttype = tileBlock.TerrainType;
                FString setID;
                setID.Format("TileSet%04d", tile.TileSet);
                FString ttypes = "unknown";
                FString filename;
                filename.Format("%s%02d", theater->GetString(setID, "FileName"), tileIndex - CMapDataExt::TileSet_starts[tile.TileSet] + 1);

                if (cell->Flag.AltIndex == 1)
                    filename += "a";
                else if (cell->Flag.AltIndex == 2)
                    filename += "b";
                else if (cell->Flag.AltIndex == 3)
                    filename += "c";
                else if (cell->Flag.AltIndex == 4)
                    filename += "d";
                else if (cell->Flag.AltIndex == 5)
                    filename += "e";
                else if (cell->Flag.AltIndex == 6)
                    filename += "f";
                else if (cell->Flag.AltIndex == 7)
                    filename += "g";

                auto ext = CLoadingExt::GetExtension()->GetFileExtension();
                ext.MakeLower();
                filename += ext;

                if (ttype == 0x0)
                    ttypes = "Clear";
                else if (ttype == 0xd)
                    ttypes = "Clear";
                else if (ttype == 0xb)
                    ttypes = "Road";
                else if (ttype == 0xc)
                    ttypes = "Road";
                else if (ttype == 0x9)
                    ttypes = "Water";
                else if (ttype == 0x7)
                    ttypes = "Rock";
                else if (ttype == 0x8)
                    ttypes = "Rock";
                else if (ttype == 0xf)
                    ttypes = "Rock";
                else if (ttype == 0xa)
                    ttypes = "Beach";
                else if (ttype == 0xe)
                    ttypes = "Rough";
                else if (ttype == 0x1)
                    ttypes = "Ice";
                else if (ttype == 0x2)
                    ttypes = "Ice";
                else if (ttype == 0x3)
                    ttypes = "Ice";
                else if (ttype == 0x4)
                    ttypes = "Ice";
                else if (ttype == 0x6)
                    ttypes = "Railroad";
                else if (ttype == 0x5)
                    ttypes = "Tunnel";

                line3.Format(Translations::TranslateOrDefault("ObjectInfo.Tile.3",
                                                              "Terrain Type: %s (0x%x)"),
                             ttypes, (int)ttype);
                line4.Format(Translations::TranslateOrDefault("ObjectInfo.Tile.4",
                                                              "Filename: %s"),
                             filename);

                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                    CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                    i++;
                    CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line3, fontSize);
                    i++;
                    CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line4, fontSize);
                    i++;
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                    ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                    ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line3, line3.GetLength());
                    ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line4, line4.GetLength());
                }
            }
            else
            {
                line1.Format(Translations::TranslateOrDefault("ObjectInfo.Tile.2",
                                                              "TileSet: %s (%d)"),
                             "MISSING", MarbleTileSet);

                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                    CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                    i++;
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                    ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Terrain || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::AllTerrain || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            FString line1;
            int id = cell->Terrain;

            if (id > -1 && id < CMapData::Instance->TerrainDatas.size())
            {
                FString name = CMapData::Instance->TerrainDatas[cell->Terrain].TypeID;
                auto name2 = CViewObjectsExt::QueryUIName(name, true);
                line1.Format(Translations::TranslateOrDefault("ObjectInfo.Terrain",
                                                              "Terrain: %s (%s), ID: %d"),
                             name2, name, id);
                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Smudge || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::AllTerrain || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            FString line1;

            CSmudgeData target;
            int id = 0;
            bool found = false;
            for (auto &thisSmudge : CMapData::Instance().SmudgeDatas)
            {
                if (thisSmudge.X <= 0 || thisSmudge.Y <= 0 || thisSmudge.Flag)
                    continue;

                auto &size = CMapDataExt::SmudgeSizes[thisSmudge.TypeID];

                int thisWidth = MAX(1, size.first);
                int thisHeight = MAX(1, size.second);
                int thisX = thisSmudge.Y;
                int thisY = thisSmudge.X; // opposite
                for (int i = 0; i < thisWidth; i++)
                    for (int j = 0; j < thisHeight; j++)
                        if (thisY + i == point.Y && thisX + j == point.X)
                        {
                            target = thisSmudge;
                            found = true;
                        }
                if (found)
                    break;
                id++;
            }

            if (found)
            {
                line1.Format(Translations::TranslateOrDefault("ObjectInfo.Smudge",
                                                              "Smudge: %s, ID: %d"),
                             target.TypeID, id);
                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Overlay || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::AllTerrain || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            FString line1;
            FString line2;

            auto overlay = cellExt.NewOverlay;
            auto overlayD = cell->OverlayData;

            FString name = "MISSING";
            FString ttype = "";

            auto value = Variables::RulesMap.GetValueAt("OverlayTypes", overlay);
            if (value != "")
            {
                FString text = Variables::RulesMap.GetString(value, "Name");
                if (text.IsEmpty() || !Translations::GetTranslationItem(text, name))
                {
                    name = CViewObjectsExt::QueryUIName(value, true);
                }

                // if (CINI::Rules().GetBool(value, "NoUseTileLandType"))
                ttype = mmh.GetString(value, "Land", "");
                if (mmh.GetBool(value, "Tiberium"))
                    ttype = "Tiberium";
                if (mmh.GetBool(value, "Wall"))
                {
                    ttype = "Wall";
                    if (mmh.GetBool(value, "Crushable"))
                        ttype = "Crushable Wall";
                }
            }

            if (overlay != 0xffff)
            {
                line1.Format(Translations::TranslateOrDefault("ObjectInfo.Overlay.1",
                                                              "Overlay: %s (%d), Overlay Data: %d"),
                             name, overlay, overlayD);
                line2.Format(Translations::TranslateOrDefault("ObjectInfo.Overlay.2",
                                                              "Terrain Type: %s"),
                             ttype);
                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                    if (ttype != "")
                    {
                        CIsoViewExt::TextOutDirectX(drawX + tab, drawY + lineHeight * i, line2, fontSize);
                        i++;
                    }
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                    if (ttype != "")
                        ::TextOut(hDC, drawX + tab, drawY + lineHeight * i++, line2, line2.GetLength());
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Celltag || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            FString line1;

            FString id = "";
            if (CMapData::Instance().INI.SectionExists("CellTags"))
            {
                char tmp[10];
                _itoa((point.X * 1000 + point.Y), tmp, 10);
                id = CMapData::Instance().INI.GetString("CellTags", tmp);
            }

            if (id != "")
            {
                FString name = "MISSING";
                auto tag = CMapData::Instance().INI.GetString("Tags", id);
                auto atoms = FString::SplitString(tag);
                if (atoms.size() > 1)
                {
                    name = atoms[1];
                }
                line1.Format(Translations::TranslateOrDefault("ObjectInfo.CellTag",
                                                              "Cell Tag: %s, ID: %s"),
                             name, id);
                if (ExtConfigs::DirectXRendering)
                {
                    CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize, RGB(0, 0, 0), RGB(0, 255, 255));
                    i++;
                }
                else
                {
                    ::SetBkColor(hDC, RGB(0, 255, 255));
                    ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
                }
            }
        }
        if ((CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::Waypoints || CIsoView::CurrentCommand->Type == CViewObjectsExt::ObjectTerrainType::All))
        {
            SetTextAlign(hDC, TA_RIGHT);

            if (cell->Waypoint != -1)
            {
                auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints");
                auto pWP = pSection->GetKeyAt(cell->Waypoint);
                auto pVal = pSection->GetValueAt(cell->Waypoint);
                if (pWP && pVal)
                {
                    int waypoint = atoi(*pWP);
                    int WPX = atoi(*pVal) / 1000;
                    int WPY = atoi(*pVal) % 1000;

                    if (point.X == WPX && point.Y == WPY)
                    {
                        const float radius = Variables::RulesMap.GetSingle("General", "RevealTriggerRadius");
                        if (radius > 0)
                        {
                            // Shift in map space, then let drawRange project at the destination cell height.
                            const float shift = cell->Height * 0.5f;
                            const auto color = ExtConfigs::SightRangeBound_Color;
                            drawRange(WPX - shift, WPY - shift, radius, color, false, "", "");
                            SetTextAlign(hDC, TA_LEFT);
                            drawRangeLabel(Translations::TranslateOrDefault("ViewSightRangeInfo", "Sight Range"), color);
                            SetTextAlign(hDC, TA_RIGHT);
                        }

                        const int offset = 18;
                        int i = 1;
                        FString pSrc;
                        auto process = [](const char *s)
                        {
                            int n = 0;
                            int len = strlen(s);
                            for (int i = len - 1, j = 1; i >= 0; i--, j *= 26)
                            {
                                int c = toupper(s[i]);
                                if (c < 'A' || c > 'Z')
                                    return 0;
                                n += ((int)c - 64) * j;
                            }
                            if (n <= 0)
                                return -1;
                            return n - 1;
                        };

                        for (auto &triggerPair : CMapDataExt::Triggers)
                        {
                            auto &trigger = triggerPair.second;
                            bool addEvent = false;
                            bool addAction = false;
                            for (auto &thisEvent : trigger->Events)
                            {

                                auto eventInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("EventsRA2"), thisEvent.EventNum, "MISSING,0,0,0,0,MISSING,0,1,0"), 8);
                                FString paramType[2];
                                paramType[0] = eventInfos[1];
                                paramType[1] = eventInfos[2];
                                std::vector<FString> pParamTypes[2];
                                pParamTypes[0] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[0], "MISSING,0"));
                                pParamTypes[1] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[1], "MISSING,0"));
                                FString thisWp = "-1";
                                if (thisEvent.Params[0] == "2")
                                {
                                    if (pParamTypes[0][1] == "1") // waypoint
                                    {
                                        thisWp = thisEvent.Params[1];
                                        if (thisWp == *pWP)
                                            addEvent = true;
                                    }
                                    if (pParamTypes[1][1] == "1") // waypoint
                                    {
                                        thisWp = thisEvent.Params[2];
                                        if (thisWp == *pWP)
                                            addEvent = true;
                                    }
                                }
                                else
                                {
                                    if (pParamTypes[1][1] == "1") // waypoint
                                    {
                                        thisWp = thisEvent.Params[1];
                                        if (thisWp == *pWP)
                                            addEvent = true;
                                    }
                                }
                            }
                            if (addEvent)
                            {
                                pSrc.Format(Translations::TranslateOrDefault("ObjectInfo.Waypoint.Event",
                                                                             "Event: %s (%s)"),
                                            trigger->Name, trigger->ID);
                                if (ExtConfigs::DirectXRendering)
                                {
                                    TextOutDirectX(drawX, drawY + lineHeight * i, pSrc, fontSize, true, 2);
                                    i++;
                                }
                                else
                                {
                                    TextOut(hDC, drawX, drawY + lineHeight * i, pSrc, strlen(pSrc));
                                    i++;
                                }
                                pSrc = "";
                            }

                            for (auto &thisAction : trigger->Actions)
                            {
                                auto actionInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ActionsRA2"), thisAction.ActionNum, "MISSING,0,0,0,0,0,0,0,0,0,MISSING,0,1,0"), 13);
                                FString thisWp = "-1";
                                FString paramType[7];
                                for (int i = 0; i < 7; i++)
                                    paramType[i] = actionInfos[i + 1];

                                std::vector<FString> pParamTypes[6];
                                for (int i = 0; i < 6; i++)
                                    pParamTypes[i] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[i], "MISSING,0"));

                                thisAction.Param7isWP = true;
                                for (auto &pair : CINI::FAData->GetSection("DontSaveAsWP")->GetEntities())
                                {
                                    if (atoi(pair.second) == -atoi(paramType[0]))
                                        thisAction.Param7isWP = false;
                                }

                                for (int i = 0; i < 6; i++)
                                {
                                    auto &param = pParamTypes[i];
                                    if (param[1] == "1") // waypoint
                                    {
                                        thisWp = thisAction.Params[i];
                                        if (thisWp == *pWP)
                                            addAction = true;
                                    }
                                }
                                if (atoi(paramType[6]) > 0 && thisAction.Param7isWP)
                                {
                                    thisWp.Format("%d", process(thisAction.Params[6]));
                                    if (thisWp == *pWP)
                                        addAction = true;
                                }
                            }
                            if (addAction)
                            {
                                pSrc.Format(Translations::TranslateOrDefault("ObjectInfo.Waypoint.Action",
                                                                             "Action: %s (%s)"),
                                            trigger->Name, trigger->ID);
                                if (ExtConfigs::DirectXRendering)
                                {
                                    TextOutDirectX(drawX, drawY + lineHeight * i, pSrc, fontSize, true, 2);
                                    i++;
                                }
                                else
                                {
                                    TextOut(hDC, drawX, drawY + lineHeight * i, pSrc, strlen(pSrc));
                                    i++;
                                }
                                pSrc = "";
                            }
                        }

                        if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
                        {
                            for (auto &pair : pSection->GetEntities())
                            {
                                bool add = false;

                                for (int i = 0; i < 50; i++)
                                {
                                    char id[10];
                                    _itoa(i, id, 10);
                                    auto line = CINIExt::CurrentDocument->GetString(pair.second, id);
                                    if (line == "")
                                        continue;

                                    auto app = FString::SplitString(line);
                                    if (app.size() != 2)
                                        continue;

                                    auto &actionType = app[0];
                                    auto paramType = CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ScriptsRA2"), actionType);
                                    FString param = FString::SplitString(paramType, 1)[1];
                                    auto scriptParamType = CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ScriptParams"), param);
                                    auto types = FString::SplitString(scriptParamType, 1);
                                    bool hasExtra = types.size() >= 4;
                                    auto &scriptParamA = types[1];
                                    FString scriptParamB = hasExtra ? types[3] : FString("");
                                    bool meetAtA = scriptParamA == "1";
                                    bool meetAtB = scriptParamB == "1";
                                    if (meetAtA || meetAtB)
                                    {
                                        int param = atoi(app[1]);
                                        if (hasExtra)
                                        {
                                            int low = LOWORD(param);
                                            int high = HIWORD(param);
                                            if (meetAtA && low == waypoint)
                                                add = true;
                                            if (meetAtB && high == waypoint)
                                                add = true;
                                        }
                                        else
                                        {
                                            if (meetAtA && param == waypoint)
                                                add = true;
                                        }
                                    }
                                }
                                if (add)
                                {
                                    pSrc.Format(Translations::TranslateOrDefault("ObjectInfo.Waypoint.Script",
                                                                                 "Script: %s (%s)"),
                                                CINIExt::CurrentDocument->GetString(pair.second, "Name"), pair.second);
                                    if (ExtConfigs::DirectXRendering)
                                    {
                                        TextOutDirectX(drawX, drawY + lineHeight * i, pSrc, fontSize, true, 2);
                                        i++;
                                    }
                                    else
                                    {
                                        TextOut(hDC, drawX, drawY + lineHeight * i, pSrc, strlen(pSrc));
                                        i++;
                                    }
                                    pSrc = "";
                                }
                            }
                        }
                        if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
                        {
                            auto process = [](const char *s)
                            {
                                int n = 0;
                                int len = strlen(s);
                                for (int i = len - 1, j = 1; i >= 0; i--, j *= 26)
                                {
                                    int c = toupper(s[i]);
                                    if (c < 'A' || c > 'Z')
                                        return 0;
                                    n += ((int)c - 64) * j;
                                }
                                if (n <= 0)
                                    return -1;
                                return n - 1;
                            };
                            for (auto &pair : pSection->GetEntities())
                            {
                                auto wp = CINIExt::CurrentDocument->GetString(pair.second, "Waypoint");
                                auto wp2 = CINIExt::CurrentDocument->GetString(pair.second, "TransportWaypoint");

                                if (process(wp) == atoi(*pWP) 
                                || (process(wp2) == atoi(*pWP) && CINIExt::CurrentDocument->GetBool(pair.second, "UseTransportOrigin")))
                                {
                                    pSrc.Format(Translations::TranslateOrDefault("ObjectInfo.Waypoint.Team",
                                                                                 "Team: %s (%s)"),
                                                CINIExt::CurrentDocument->GetString(pair.second, "Name"), pair.second);
                                    if (ExtConfigs::DirectXRendering)
                                    {
                                        TextOutDirectX(drawX, drawY + lineHeight * i, pSrc, fontSize, true, 2);
                                        i++;
                                    }
                                    else
                                    {
                                        TextOut(hDC, drawX, drawY + lineHeight * i, pSrc, strlen(pSrc));
                                        i++;
                                    }
                                    pSrc = "";
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    if (CIsoView::CurrentCommand->Command == 0x25)
    {
        int drawX = X - CIsoViewExt::drawOffsetX + 30;
        int drawY = Y - CIsoViewExt::drawOffsetY - 15;
        int i = 1;
        // 0-9: trigger editors
        if (CIsoView::CurrentCommand->Type >= 0 && CIsoView::CurrentCommand->Type <= 9 && CNewTrigger::Instance[CIsoView::CurrentCommand->Type].CurrentTrigger || CIsoView::CurrentCommand->Type == 10 && !CNewTag::CurrentTagID.IsEmpty())
        {
            FString line1;
            FString newTag = CIsoView::CurrentCommand->Type == 10 ? CNewTag::CurrentTagID : CNewTrigger::Instance[CIsoView::CurrentCommand->Type].CurrentTrigger->Tag;
            FString currentTag;
            bool hasObject = false;
            if (newTag != "" && newTag != "<none>")
            {
                if (cell->Structure > -1)
                {
                    hasObject = true;
                    CBuildingData data;
                    CMapData::Instance->GetBuildingData(cell->Structure, data);
                    currentTag = data.Tag;
                }
                if (cell->Unit > -1)
                {
                    hasObject = true;
                    CUnitData data;
                    CMapData::Instance->GetUnitData(cell->Unit, data);
                    currentTag = data.Tag;
                }
                if (cell->Aircraft > -1)
                {
                    hasObject = true;
                    CAircraftData data;
                    CMapData::Instance->GetAircraftData(cell->Aircraft, data);
                    currentTag = data.Tag;
                }
                int infantry = CMapDataExt::GetInfantryAt(point.X + point.Y * CMapData::Instance->MapWidthPlusHeight);
                if (infantry > -1)
                {
                    if (ExtConfigs::InfantrySubCell_Edit)
                    {
                        infantry = CIsoViewExt::GetSelectedSubcellInfantryIdx(point.X, point.Y);
                    }
                    if (infantry > -1)
                    {
                        hasObject = true;
                        CInfantryData data;
                        CMapData::Instance->GetInfantryData(infantry, data);
                        currentTag = data.Tag;
                    }
                }
                if (hasObject)
                {
                    ::SetBkColor(hDC, RGB(255, 255, 255));
                    if (currentTag == "" || currentTag == "None")
                    {
                        currentTag = "None";
                    }
                    else
                    {
                        auto tag = FString::SplitString(CINIExt::CurrentDocument->GetString("Tags", currentTag));
                        if (tag.size() > 1)
                            currentTag.Format("%s (%s)", currentTag, tag[1]);
                        else
                            currentTag.Format("%s", currentTag);
                    }
                    auto tag = FString::SplitString(CINIExt::CurrentDocument->GetString("Tags", newTag));
                    if (tag.size() > 1)
                        newTag.Format("%s (%s)", newTag, tag[1]);
                    else
                        newTag.Format("%s", newTag);

                    line1.Format(Translations::TranslateOrDefault("DragAttachTag",
                                                                  "Tag: %s -> %s"),
                                 currentTag, newTag);
                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line1, fontSize);
                        i++;
                    }
                    else
                    {
                        ::TextOut(hDC, drawX, drawY + lineHeight * i++, line1, line1.GetLength());
                    }
                }
            }

            if (!ExtConfigs::DirectXRendering)
                ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
        }
    }
    if (CIsoView::CurrentCommand->Command == 0x17)
    {
        int drawX = X - CIsoViewExt::drawOffsetX + 30;
        int drawY = Y - CIsoViewExt::drawOffsetY - 15;
        int i = 1;
        bool hasObject = false;

        auto display =
            [&i, drawX, drawY, &hDC, lineHeight, fontSize](int nCheckBoxIdx, bool *pCheckBoxBools,
                                                           const ppmfc::CString &src, const ppmfc::CString &dst,
                                                           const char *lpLabelName, const char *lpDefault)
        {
            FString line;
            if (pCheckBoxBools[nCheckBoxIdx])
            {
                if (!src.IsEmpty() && src != dst)
                {
                    FString format = Translations::TranslateOrDefault(lpLabelName, lpDefault);
                    format += ": %s -> %s";
                    line.Format(format, dst, src);
                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line, fontSize);
                        i++;
                    }
                    else
                    {
                        ::TextOut(hDC, drawX, drawY + lineHeight * i++, line, line.GetLength());
                    }
                }
            }
        };
        auto displayNew =
            [&i, drawX, drawY, &hDC, lineHeight, fontSize](int nCheckBoxIdx, bool *pCheckBoxBools,
                                                           const ppmfc::CString &src,
                                                           const char *lpLabelName, const char *lpDefault)
        {
            FString line;
            if (pCheckBoxBools[nCheckBoxIdx])
            {
                if (!src.IsEmpty())
                {
                    FString format = Translations::TranslateOrDefault(lpLabelName, lpDefault);
                    format += ": %s";
                    line.Format(format, src);
                    if (ExtConfigs::DirectXRendering)
                    {
                        CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line, fontSize);
                        i++;
                    }
                    else
                    {
                        ::TextOut(hDC, drawX, drawY + lineHeight * i++, line, line.GetLength());
                    }
                }
            }
        };

        if (!ExtConfigs::DirectXRendering)
            ::SetBkColor(hDC, RGB(255, 255, 255));

        int idx = CIsoViewExt::GetSelectedSubcellInfantryIdx(point.X, point.Y);
        int infantryCount = CMapDataExt::GetExtension()->GetInfantryCountAt(CMapData::Instance->GetCoordIndex(point.X, point.Y));
        if (ExtConfigs::InfantrySubCell_Edit &&
            pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 &&
            idx != -1 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure == -1 && CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Infantry)
        {
            auto &dlg = CViewObjectsExt::InfantryBrushDlg;
            auto &bools = CViewObjectsExt::InfantryBrushBools;
            if (idx > -1 && dlg)
            {
                for (int i = 0; i < 10; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    CInfantryData data;
                    CMapData::Instance->GetInfantryData(idx, data);

                    display(0, bools, dlg->CString_House, data.House, "PropertyBrush.House", "House");
                    display(1, bools, dlg->CString_HealthPoint, data.Health, "PropertyBrush.Health", "Health");
                    display(2, bools, dlg->CString_State, data.Status, "PropertyBrush.Status", "Status");
                    display(3, bools, dlg->CString_Direction, data.Facing, "PropertyBrush.Facing", "Facing");
                    display(4, bools, dlg->CString_VerteranStatus, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    display(5, bools, dlg->CString_Group, data.Group, "PropertyBrush.Group", "Group");
                    display(6, bools, dlg->CString_OnBridge, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                    display(7, bools, dlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    display(8, bools, dlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    display(9, bools, dlg->CString_Tag, data.Tag, "PropertyBrush.Tag", "Tag");
                }
            }
        }
        else if (!ExtConfigs::InfantrySubCell_Edit && pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 1 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure == -1 && CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Infantry)
        {
            idx = CMapDataExt::GetInfantryAt(CMapData::Instance->GetCoordIndex(point.X, point.Y));
            auto &dlg = CViewObjectsExt::InfantryBrushDlg;
            auto &bools = CViewObjectsExt::InfantryBrushBools;
            if (idx > -1 && dlg)
            {

                CInfantryData data;
                CMapData::Instance->GetInfantryData(idx, data);

                display(0, bools, dlg->CString_House, data.House, "PropertyBrush.House", "House");
                display(1, bools, dlg->CString_HealthPoint, data.Health, "PropertyBrush.Health", "Health");
                display(2, bools, dlg->CString_State, data.Status, "PropertyBrush.Status", "Status");
                display(3, bools, dlg->CString_Direction, data.Facing, "PropertyBrush.Facing", "Facing");
                display(4, bools, dlg->CString_VerteranStatus, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                display(5, bools, dlg->CString_Group, data.Group, "PropertyBrush.Group", "Group");
                display(6, bools, dlg->CString_OnBridge, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                display(7, bools, dlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                display(8, bools, dlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                display(9, bools, dlg->CString_Tag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
        }
        else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit != -1 && cell->Aircraft == -1 && cell->Structure == -1 && CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Vehicle)
        {
            auto &dlg = CViewObjectsExt::VehicleBrushDlg;
            auto &bools = CViewObjectsExt::VehicleBrushBools;
            if (dlg)
            {
                for (int i = 0; i < 11; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    CUnitData data;
                    CMapData::Instance->GetUnitData(cell->Unit, data);

                    display(0, bools, dlg->CString_House, data.House, "PropertyBrush.House", "House");
                    display(1, bools, dlg->CString_HealthPoint, data.Health, "PropertyBrush.Health", "Health");
                    display(2, bools, dlg->CString_State, data.Status, "PropertyBrush.Status", "Status");
                    display(3, bools, dlg->CString_Direction, data.Facing, "PropertyBrush.Facing", "Facing");
                    display(4, bools, dlg->CString_VeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    display(5, bools, dlg->CString_Group, data.Group, "PropertyBrush.Group", "Group");
                    display(6, bools, dlg->CString_OnBridge, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                    display(7, bools, dlg->CString_FollowerID, data.FollowsIndex, "PropertyBrush.FollowsIndex", "FollowsIndex");
                    display(8, bools, dlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    display(9, bools, dlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    display(10, bools, dlg->CString_Tag, data.Tag, "PropertyBrush.Tag", "Tag");
                }
            }
        }
        else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit == -1 && cell->Aircraft != -1 && cell->Structure == -1 && CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Aircraft)
        {
            auto &dlg = CViewObjectsExt::AircraftBrushDlg;
            auto &bools = CViewObjectsExt::AircraftBrushBools;
            if (dlg)
            {
                for (int i = 0; i < 9; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    CAircraftData data;
                    CMapData::Instance->GetAircraftData(cell->Aircraft, data);

                    display(0, bools, dlg->CString_House, data.House, "PropertyBrush.House", "House");
                    display(1, bools, dlg->CString_HealthPoint, data.Health, "PropertyBrush.Health", "Health");
                    display(2, bools, dlg->CString_Direction, data.Facing, "PropertyBrush.Facing", "Facing");
                    display(3, bools, dlg->CString_State, data.Status, "PropertyBrush.Status", "Status");
                    display(4, bools, dlg->CString_VeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    display(5, bools, dlg->CString_Group, data.Group, "PropertyBrush.Group", "Group");
                    display(6, bools, dlg->CString_AutoCreateNoRecruitable, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    display(7, bools, dlg->CString_AutoCreateYesRecruitable, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    display(8, bools, dlg->CString_Tag, data.Tag, "PropertyBrush.Tag", "Tag");
                }
            }
        }
        else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure != -1 && CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Building)
        {
            auto &dlg = CViewObjectsExt::BuildingBrushDlg;
            auto &bools = CViewObjectsExt::BuildingBrushBools;
            if (dlg)
            {
                for (int i = 0; i < 14; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    CBuildingData data;
                    CMapData::Instance->GetBuildingData(cell->Structure, data);

                    display(0, bools, dlg->CString_House, data.House, "PropertyBrush.House", "House");
                    display(1, bools, dlg->CString_HealthPoint, data.Health, "PropertyBrush.Health", "Health");
                    display(2, bools, dlg->CString_Direction, data.Facing, "PropertyBrush.Facing", "Facing");
                    display(3, bools, dlg->CString_Sellable, data.AISellable, "PropertyBrush.AISellable", "AISellable");
                    display(4, bools, dlg->CString_Rebuildable, data.AIRebuildable, "PropertyBrush.AIRebuildable", "AIRebuildable");
                    display(5, bools, dlg->CString_EnergySupport, data.PoweredOn, "PropertyBrush.PoweredOn", "PoweredOn");
                    display(6, bools, dlg->CString_UpgradeCount, data.Upgrades, "PropertyBrush.Upgrades", "Upgrades");
                    display(7, bools, dlg->CString_Spotlight, data.SpotLight, "PropertyBrush.SpotLight", "SpotLight");
                    display(8, bools, dlg->CString_Upgrade1, data.Upgrade1, "PropertyBrush.Upgrade1", "Upgrade1");
                    display(9, bools, dlg->CString_Upgrade2, data.Upgrade2, "PropertyBrush.Upgrade2", "Upgrade2");
                    display(10, bools, dlg->CString_Upgrade3, data.Upgrade3, "PropertyBrush.Upgrade3", "Upgrade3");
                    display(11, bools, dlg->CString_AIRepairs, data.AIRepairable, "PropertyBrush.AIRepairable", "AIRepairable");
                    display(12, bools, dlg->CString_ShowName, data.Nominal, "PropertyBrush.Nominal", "Nominal");
                    display(13, bools, dlg->CString_Tag, data.Tag, "PropertyBrush.Tag", "Tag");
                }
            }
        }
        else
        {
            if (CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Building)
            {
                auto &dlg = CViewObjectsExt::BuildingBrushDlg;
                auto &bools = CViewObjectsExt::BuildingBrushBools;
                for (int i = 0; i < 14; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    displayNew(0, bools, dlg->CString_House, "PropertyBrush.House", "House");
                    displayNew(1, bools, dlg->CString_HealthPoint, "PropertyBrush.Health", "Health");
                    displayNew(2, bools, dlg->CString_Direction, "PropertyBrush.Facing", "Facing");
                    displayNew(3, bools, dlg->CString_Sellable, "PropertyBrush.AISellable", "AISellable");
                    displayNew(4, bools, dlg->CString_Rebuildable, "PropertyBrush.AIRebuildable", "AIRebuildable");
                    displayNew(5, bools, dlg->CString_EnergySupport, "PropertyBrush.PoweredOn", "PoweredOn");
                    displayNew(6, bools, dlg->CString_UpgradeCount, "PropertyBrush.Upgrades", "Upgrades");
                    displayNew(7, bools, dlg->CString_Spotlight, "PropertyBrush.SpotLight", "SpotLight");
                    displayNew(8, bools, dlg->CString_Upgrade1, "PropertyBrush.Upgrade1", "Upgrade1");
                    displayNew(9, bools, dlg->CString_Upgrade2, "PropertyBrush.Upgrade2", "Upgrade2");
                    displayNew(10, bools, dlg->CString_Upgrade3, "PropertyBrush.Upgrade3", "Upgrade3");
                    displayNew(11, bools, dlg->CString_AIRepairs, "PropertyBrush.AIRepairable", "AIRepairable");
                    displayNew(12, bools, dlg->CString_ShowName, "PropertyBrush.Nominal", "Nominal");
                    displayNew(13, bools, dlg->CString_Tag, "PropertyBrush.Tag", "Tag");
                }
            }
            else if (CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Infantry)
            {
                auto &dlg = CViewObjectsExt::InfantryBrushDlg;
                auto &bools = CViewObjectsExt::InfantryBrushBools;
                for (int i = 0; i < 10; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    displayNew(0, bools, dlg->CString_House, "PropertyBrush.House", "House");
                    displayNew(1, bools, dlg->CString_HealthPoint, "PropertyBrush.Health", "Health");
                    displayNew(2, bools, dlg->CString_State, "PropertyBrush.Status", "Status");
                    displayNew(3, bools, dlg->CString_Direction, "PropertyBrush.Facing", "Facing");
                    displayNew(4, bools, dlg->CString_VerteranStatus, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    displayNew(5, bools, dlg->CString_Group, "PropertyBrush.Group", "Group");
                    displayNew(6, bools, dlg->CString_OnBridge, "PropertyBrush.IsAboveGround", "IsAboveGround");
                    displayNew(7, bools, dlg->CString_AutoCreateNoRecruitable, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    displayNew(8, bools, dlg->CString_AutoCreateYesRecruitable, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    displayNew(9, bools, dlg->CString_Tag, "PropertyBrush.Tag", "Tag");
                }
            }
            else if (CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Vehicle)
            {
                auto &dlg = CViewObjectsExt::VehicleBrushDlg;
                auto &bools = CViewObjectsExt::VehicleBrushBools;
                for (int i = 0; i < 11; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    displayNew(0, bools, dlg->CString_House, "PropertyBrush.House", "House");
                    displayNew(1, bools, dlg->CString_HealthPoint, "PropertyBrush.Health", "Health");
                    displayNew(2, bools, dlg->CString_State, "PropertyBrush.Status", "Status");
                    displayNew(3, bools, dlg->CString_Direction, "PropertyBrush.Facing", "Facing");
                    displayNew(4, bools, dlg->CString_VeteranLevel, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    displayNew(5, bools, dlg->CString_Group, "PropertyBrush.Group", "Group");
                    displayNew(6, bools, dlg->CString_OnBridge, "PropertyBrush.IsAboveGround", "IsAboveGround");
                    displayNew(7, bools, dlg->CString_FollowerID, "PropertyBrush.FollowsIndex", "FollowsIndex");
                    displayNew(8, bools, dlg->CString_AutoCreateNoRecruitable, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    displayNew(9, bools, dlg->CString_AutoCreateYesRecruitable, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    displayNew(10, bools, dlg->CString_Tag, "PropertyBrush.Tag", "Tag");
                }
            }
            else if (CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Aircraft)
            {
                auto &dlg = CViewObjectsExt::AircraftBrushDlg;
                auto &bools = CViewObjectsExt::AircraftBrushBools;
                for (int i = 0; i < 9; ++i)
                {
                    if (bools[i])
                    {
                        hasObject = true;
                        break;
                    }
                }
                if (hasObject)
                {
                    displayNew(0, bools, dlg->CString_House, "PropertyBrush.House", "House");
                    displayNew(1, bools, dlg->CString_HealthPoint, "PropertyBrush.Health", "Health");
                    displayNew(2, bools, dlg->CString_Direction, "PropertyBrush.Facing", "Facing");
                    displayNew(3, bools, dlg->CString_State, "PropertyBrush.Status", "Status");
                    displayNew(4, bools, dlg->CString_VeteranLevel, "PropertyBrush.VeterancyPercentage", "Veterancy");
                    displayNew(5, bools, dlg->CString_Group, "PropertyBrush.Group", "Group");
                    displayNew(6, bools, dlg->CString_AutoCreateNoRecruitable, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                    displayNew(7, bools, dlg->CString_AutoCreateYesRecruitable, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                    displayNew(8, bools, dlg->CString_Tag, "PropertyBrush.Tag", "Tag");
                }
            }
        }
        auto dlg = CFinalSunDlgExt::TechnoDialog.get();
        if (CIsoView::CurrentCommand->Type == CViewObjectsExt::PropertyBrushTypes::Set_Count && dlg && dlg->HasAnyEnabledItem())
        {
            auto displayTechno =
                [&i, drawX, drawY, &hDC, lineHeight, fontSize](bool allowToChange,
                                                               const ppmfc::CString &src, const ppmfc::CString &dst,
                                                               const char *lpLabelName, const char *lpDefault)
            {
                FString line;
                if (allowToChange)
                {
                    if (!src.IsEmpty() && src != dst)
                    {
                        FString format = Translations::TranslateOrDefault(lpLabelName, lpDefault);
                        format += ": %s -> %s";
                        line.Format(format, dst, src);
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line, fontSize);
                            i++;
                        }
                        else
                        {
                            ::TextOut(hDC, drawX, drawY + lineHeight * i++, line, line.GetLength());
                        }
                    }
                }
            };
            auto displayTechnoNew =
                [&i, drawX, drawY, &hDC, lineHeight, fontSize](bool allowToChange,
                                                               const ppmfc::CString &src,
                                                               const char *lpLabelName, const char *lpDefault)
            {
                FString line;
                if (allowToChange)
                {
                    if (!src.IsEmpty())
                    {
                        FString format = Translations::TranslateOrDefault(lpLabelName, lpDefault);
                        format += ": %s";
                        line.Format(format, src);
                        if (ExtConfigs::DirectXRendering)
                        {
                            CIsoViewExt::TextOutDirectX(drawX, drawY + lineHeight * i, line, fontSize);
                            i++;
                        }
                        else
                        {
                            ::TextOut(hDC, drawX, drawY + lineHeight * i++, line, line.GetLength());
                        }
                    }
                }
            };

            if (ExtConfigs::InfantrySubCell_Edit &&
                pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 &&
                idx != -1 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure == -1)
            {
                CInfantryData data;
                CMapData::Instance->GetInfantryData(idx, data);
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechno(dlg->m_bEnableHouse, dlg->m_strHouse, data.House, "PropertyBrush.House", "House");
                displayTechno(dlg->m_bEnableStrength, strength, data.Health, "PropertyBrush.Health", "Health");
                displayTechno(dlg->m_bEnableState, dlg->m_strState, data.Status, "PropertyBrush.Status", "Status");
                displayTechno(dlg->m_bEnableDirection, dlg->m_strDirection, data.Facing, "PropertyBrush.Facing", "Facing");
                displayTechno(dlg->m_bEnableVeteran, dlg->m_strVeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                displayTechno(dlg->m_bEnableGroup, dlg->m_strGroup, data.Group, "PropertyBrush.Group", "Group");
                displayTechno(dlg->m_bEnableAboveGround, dlg->m_strAboveGround, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                displayTechno(dlg->m_bEnableAutoNO, dlg->m_strAutoNO_Recruit, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                displayTechno(dlg->m_bEnableAutoYES, dlg->m_strAutoYES_Recruit, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                displayTechno(dlg->m_bEnableTag, dlg->m_strTag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
            else if (!ExtConfigs::InfantrySubCell_Edit && pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 1 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure == -1)
            {
                idx = CMapDataExt::GetInfantryAt(CMapData::Instance->GetCoordIndex(point.X, point.Y));
                CInfantryData data;
                CMapData::Instance->GetInfantryData(idx, data);
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechno(dlg->m_bEnableHouse, dlg->m_strHouse, data.House, "PropertyBrush.House", "House");
                displayTechno(dlg->m_bEnableStrength, strength, data.Health, "PropertyBrush.Health", "Health");
                displayTechno(dlg->m_bEnableState, dlg->m_strState, data.Status, "PropertyBrush.Status", "Status");
                displayTechno(dlg->m_bEnableDirection, dlg->m_strDirection, data.Facing, "PropertyBrush.Facing", "Facing");
                displayTechno(dlg->m_bEnableVeteran, dlg->m_strVeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                displayTechno(dlg->m_bEnableGroup, dlg->m_strGroup, data.Group, "PropertyBrush.Group", "Group");
                displayTechno(dlg->m_bEnableAboveGround, dlg->m_strAboveGround, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                displayTechno(dlg->m_bEnableAutoNO, dlg->m_strAutoNO_Recruit, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                displayTechno(dlg->m_bEnableAutoYES, dlg->m_strAutoYES_Recruit, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                displayTechno(dlg->m_bEnableTag, dlg->m_strTag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
            else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit != -1 && cell->Aircraft == -1 && cell->Structure == -1)
            {
                CUnitData data;
                CMapData::Instance->GetUnitData(cell->Unit, data);
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechno(dlg->m_bEnableHouse, dlg->m_strHouse, data.House, "PropertyBrush.House", "House");
                displayTechno(dlg->m_bEnableStrength, strength, data.Health, "PropertyBrush.Health", "Health");
                displayTechno(dlg->m_bEnableState, dlg->m_strState, data.Status, "PropertyBrush.Status", "Status");
                displayTechno(dlg->m_bEnableDirection, dlg->m_strDirection, data.Facing, "PropertyBrush.Facing", "Facing");
                displayTechno(dlg->m_bEnableVeteran, dlg->m_strVeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                displayTechno(dlg->m_bEnableGroup, dlg->m_strGroup, data.Group, "PropertyBrush.Group", "Group");
                displayTechno(dlg->m_bEnableAboveGround, dlg->m_strAboveGround, data.IsAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                displayTechno(dlg->m_bEnableFollowsIndex, dlg->m_strFollowsIndex, data.FollowsIndex, "PropertyBrush.FollowsIndex", "FollowsIndex");
                displayTechno(dlg->m_bEnableAutoNO, dlg->m_strAutoNO_Recruit, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                displayTechno(dlg->m_bEnableAutoYES, dlg->m_strAutoYES_Recruit, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                displayTechno(dlg->m_bEnableTag, dlg->m_strTag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
            else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit == -1 && cell->Aircraft != -1 && cell->Structure == -1)
            {
                CAircraftData data;
                CMapData::Instance->GetAircraftData(cell->Aircraft, data);
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechno(dlg->m_bEnableHouse, dlg->m_strHouse, data.House, "PropertyBrush.House", "House");
                displayTechno(dlg->m_bEnableStrength, strength, data.Health, "PropertyBrush.Health", "Health");
                displayTechno(dlg->m_bEnableState, dlg->m_strState, data.Status, "PropertyBrush.Status", "Status");
                displayTechno(dlg->m_bEnableDirection, dlg->m_strDirection, data.Facing, "PropertyBrush.Facing", "Facing");
                displayTechno(dlg->m_bEnableVeteran, dlg->m_strVeteranLevel, data.VeterancyPercentage, "PropertyBrush.VeterancyPercentage", "Veterancy");
                displayTechno(dlg->m_bEnableGroup, dlg->m_strGroup, data.Group, "PropertyBrush.Group", "Group");
                displayTechno(dlg->m_bEnableAutoNO, dlg->m_strAutoNO_Recruit, data.AutoNORecruitType, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                displayTechno(dlg->m_bEnableAutoYES, dlg->m_strAutoYES_Recruit, data.AutoYESRecruitType, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                displayTechno(dlg->m_bEnableTag, dlg->m_strTag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
            else if (pIsoView->BrushSizeX == 1 && pIsoView->BrushSizeY == 1 && infantryCount == 0 && cell->Unit == -1 && cell->Aircraft == -1 && cell->Structure != -1)
            {
                CBuildingData data;
                CMapData::Instance->GetBuildingData(cell->Structure, data);
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechno(dlg->m_bEnableHouse, dlg->m_strHouse, data.House, "PropertyBrush.House", "House");
                displayTechno(dlg->m_bEnableStrength, strength, data.Health, "PropertyBrush.Health", "Health");
                displayTechno(dlg->m_bEnableDirection, dlg->m_strDirection, data.Facing, "PropertyBrush.Facing", "Facing");
                displayTechno(dlg->m_bEnableSellable, dlg->m_strSellable, data.AISellable, "PropertyBrush.AISellable", "AISellable");
                displayTechno(dlg->m_bEnableRebuild, dlg->m_strRebuild, data.AIRebuildable, "PropertyBrush.AIRebuildable", "AIRebuildable");
                displayTechno(dlg->m_bEnablePowered, dlg->m_strPowered, data.PoweredOn, "PropertyBrush.PoweredOn", "PoweredOn");
                displayTechno(dlg->m_bEnableUpgradeCount, dlg->m_strUpgradeCount, data.Upgrades, "PropertyBrush.Upgrades", "Upgrades");
                displayTechno(dlg->m_bEnableSpotlight, dlg->m_strSpotlight, data.SpotLight, "PropertyBrush.SpotLight", "SpotLight");
                displayTechno(dlg->m_bEnableUpgrade1, dlg->m_strUpgrade1, data.Upgrade1, "PropertyBrush.Upgrade1", "Upgrade1");
                displayTechno(dlg->m_bEnableUpgrade2, dlg->m_strUpgrade2, data.Upgrade2, "PropertyBrush.Upgrade2", "Upgrade2");
                displayTechno(dlg->m_bEnableUpgrade3, dlg->m_strUpgrade3, data.Upgrade3, "PropertyBrush.Upgrade3", "Upgrade3");
                displayTechno(dlg->m_bEnableAIRepairs, dlg->m_strAIRepairs, data.AIRepairable, "PropertyBrush.AIRepairable", "AIRepairable");
                displayTechno(dlg->m_bEnableNominal, dlg->m_strNominal, data.Nominal, "PropertyBrush.Nominal", "Nominal");
                displayTechno(dlg->m_bEnableTag, dlg->m_strTag, data.Tag, "PropertyBrush.Tag", "Tag");
            }
            else
            {
                ppmfc::CString strength;
                strength.Format("%d", dlg->m_nStrength);
                displayTechnoNew(dlg->m_bEnableHouse, dlg->m_strHouse, "PropertyBrush.House", "House");
                displayTechnoNew(dlg->m_bEnableStrength, strength, "PropertyBrush.Health", "Health");
                displayTechnoNew(dlg->m_bEnableState, dlg->m_strState, "PropertyBrush.Status", "Status");
                displayTechnoNew(dlg->m_bEnableDirection, dlg->m_strDirection, "PropertyBrush.Facing", "Facing");
                displayTechnoNew(dlg->m_bEnableVeteran, dlg->m_strVeteranLevel, "PropertyBrush.VeterancyPercentage", "Veterancy");
                displayTechnoNew(dlg->m_bEnableGroup, dlg->m_strGroup, "PropertyBrush.Group", "Group");
                displayTechnoNew(dlg->m_bEnableAboveGround, dlg->m_strAboveGround, "PropertyBrush.IsAboveGround", "IsAboveGround");
                displayTechnoNew(dlg->m_bEnableFollowsIndex, dlg->m_strFollowsIndex, "PropertyBrush.FollowsIndex", "FollowsIndex");
                displayTechnoNew(dlg->m_bEnableAutoNO, dlg->m_strAutoNO_Recruit, "PropertyBrush.AutoNORecruitType", "AutoNORecruitType");
                displayTechnoNew(dlg->m_bEnableAutoYES, dlg->m_strAutoYES_Recruit, "PropertyBrush.AutoYESRecruitType", "AutoYESRecruitType");
                displayTechnoNew(dlg->m_bEnableTag, dlg->m_strTag, "PropertyBrush.Tag", "Tag");
                displayTechnoNew(dlg->m_bEnableSellable, dlg->m_strSellable, "PropertyBrush.AISellable", "AISellable");
                displayTechnoNew(dlg->m_bEnableRebuild, dlg->m_strRebuild, "PropertyBrush.AIRebuildable", "AIRebuildable");
                displayTechnoNew(dlg->m_bEnablePowered, dlg->m_strPowered, "PropertyBrush.PoweredOn", "PoweredOn");
                displayTechnoNew(dlg->m_bEnableUpgradeCount, dlg->m_strUpgradeCount, "PropertyBrush.Upgrades", "Upgrades");
                displayTechnoNew(dlg->m_bEnableSpotlight, dlg->m_strSpotlight, "PropertyBrush.SpotLight", "SpotLight");
                displayTechnoNew(dlg->m_bEnableUpgrade1, dlg->m_strUpgrade1, "PropertyBrush.Upgrade1", "Upgrade1");
                displayTechnoNew(dlg->m_bEnableUpgrade2, dlg->m_strUpgrade2, "PropertyBrush.Upgrade2", "Upgrade2");
                displayTechnoNew(dlg->m_bEnableUpgrade3, dlg->m_strUpgrade3, "PropertyBrush.Upgrade3", "Upgrade3");
                displayTechnoNew(dlg->m_bEnableAIRepairs, dlg->m_strAIRepairs, "PropertyBrush.AIRepairable", "AIRepairable");
                displayTechnoNew(dlg->m_bEnableNominal, dlg->m_strNominal, "PropertyBrush.Nominal", "Nominal");
            }
        }

        ::SetBkColor(hDC, RGB(0xFF, 0xFF, 0xFF));
    }

    auto &command = pIsoView->LastAltCommand;
    if ((GetKeyState(VK_MENU) & 0x8000) && command.isSame() &&
        (CIsoView::CurrentCommand->Command == 4 && CIsoView::CurrentCommand->Type == 4))
    {
        auto point = pIsoView->GetCurrentMapCoord(pIsoView->MouseCurrentPosition);
        auto mapCoords = pIsoView->GetLinePoints({command.X, command.Y}, {point.X, point.Y});
        if (ExtConfigs::DirectXRendering)
        {
            DirectXDrawMultiMapCoordBorders(mapCoords, ExtConfigs::CursorSelectionBound_Color);
        }
        else
        {
            CIsoViewExt::DrawMultiMapCoordBorders(hDC, mapCoords, ExtConfigs::CursorSelectionBound_Color);
        }
    }

    if (!ExtConfigs::DisplayObjectsOutside && CMapData::Instance().IsCoordInMap(point.X, point.Y) || ExtConfigs::DisplayObjectsOutside && CMapDataExt::IsCoordInFullMap(point.X, point.Y))
    {
		auto bound = CMapDataExt::IsBlueMapBound();
		if (bound && CMapDataExt::CellCannotDrag(point.X, point.Y))
		{
			const char* cursors[] =
				{
					"sizewe.bmp",
					"sizens.bmp",
					"sizewe.bmp",
					"sizens.bmp",
					"sizenwse.bmp",
					"sizeswne.bmp",
					"sizeswne.bmp",
					"sizenwse.bmp"
                };

			if (ExtConfigs::DirectXRendering)
			{
				DrawParams params;
				params.SetOpacity(1.0f)
					.SetStencilRef(127)
					.SetScreenSpace()
					.SetScale(1.0 * CFinalSunAppExt::ProgramScaleFactor,
							  1.0 * CFinalSunAppExt::ProgramScaleFactor);

				params.bWriteStencil = true;

				if (auto pTexture = g_pDX->GetBitmapTexture(cursors[bound - 1]))
				{
                    params.SetPosition(
                        pIsoView->MouseCenterPosition.x + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0) +
                            (1 - pTexture->sourceView.FullWidth / 2) * CFinalSunAppExt::ProgramScaleFactor,
                        pIsoView->MouseCenterPosition.y + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0) +
                            (-2 - pTexture->sourceView.FullHeight / 2) * CFinalSunAppExt::ProgramScaleFactor);
                    g_pDX->DrawTexture(pTexture, params);
                }
			}
            else
			{
				if (auto cursor = CLoadingExt::GetSurfaceImageDataFromMap(cursors[bound - 1]))
				{
					auto point = pIsoView->MouseCenterPosition;
					point.x += rect.left + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0) - cursor->FullWidth / 2;
					point.y += rect.top + (ExtConfigs::SecondScreenSupport ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0) - cursor->FullHeight / 2;

					HDC hSurfDC = nullptr;
					if (SUCCEEDED(cursor->lpSurface->GetDC(&hSurfDC)))
					{
						TransparentBlt(
							hDC,
							point.x, point.y,
							cursor->FullWidth, cursor->FullHeight,
							hSurfDC,
							0, 0,
							cursor->FullWidth, cursor->FullHeight,
							RGB(255, 255, 255));

						cursor->lpSurface->ReleaseDC(hSurfDC);
					}
				}
			}
		}
		else
        {
			if (CIsoViewExt::UsingNewRaiseGround && 
                (CIsoView::CurrentCommand->Command == 11
                || CIsoView::CurrentCommand->Command == 12
                || CIsoView::CurrentCommand->Command == 15
                )
                || CIsoView::CurrentCommand->Command == 0x27 && CIsoView::CurrentCommand->Type == 1
            )
            {
                VertexHeight vh = { point.X, point.Y };
				vh.GetVertexHeight(true, true);
                int offset = CFinalSunApp::Instance->FlatToGround ? 0 : (vh.Height - cell->Height);				
				if (ExtConfigs::DirectXRendering)
                    pIsoView->DirectXMouseNewRaiseGroundCursor(X - CIsoViewExt::drawOffsetX, 
                        Y - CIsoViewExt::drawOffsetY - offset * 15 / CIsoViewExt::ScaledFactor, 
                        CFinalSunApp::Instance->FlatToGround ? cell->Height : vh.Height);
                else
                    pIsoView->DrawLockedCellOutlinePaintNewRaiseGroundCursor(X - CIsoViewExt::drawOffsetX, 
                        Y - CIsoViewExt::drawOffsetY - offset * 15 / CIsoViewExt::ScaledFactor, 
                        CFinalSunApp::Instance->FlatToGround ? cell->Height : vh.Height, 
                        ExtConfigs::CursorSelectionBound_Color, hDC, pIsoView->m_hWnd, 
                        ExtConfigs::CursorSelectionBound_AutoColor);
			}
			else if (CIsoView::CurrentCommand->Command == 0x27 && CIsoView::CurrentCommand->Type == 0)
            {        
                for (int gx = point.X - pIsoView->BrushSizeX / 2; gx <= point.X + pIsoView->BrushSizeX / 2; gx++)
                {
                    for (int gy = point.Y - pIsoView->BrushSizeY / 2; gy <= point.Y + pIsoView->BrushSizeY / 2; gy++)
                    {
                        int X = gx, Y = gy;
                        CIsoViewExt::MapCoord2ScreenCoord(X, Y);
                        VertexHeight vh = { gx, gy };		
                        vh.GetVertexHeight(true, true);
                        int offset = CFinalSunApp::Instance->FlatToGround ? 0 : (vh.Height - cell->Height);		
                        if (ExtConfigs::DirectXRendering)
                        {    
                            pIsoView->DirectXMouseNewRaiseGroundCursor(X - CIsoViewExt::drawOffsetX, 
                                Y - CIsoViewExt::drawOffsetY - offset * 15 / CIsoViewExt::ScaledFactor, 
                                CFinalSunApp::Instance->FlatToGround ? cell->Height : vh.Height, true);
                        }
                        else
                        {                        
                            pIsoView->DrawLockedCellOutlinePaintNewRaiseGroundCursor(X - CIsoViewExt::drawOffsetX, 
                                Y - CIsoViewExt::drawOffsetY - offset * 15 / CIsoViewExt::ScaledFactor, 
                                CFinalSunApp::Instance->FlatToGround ? cell->Height : vh.Height, 
                                ExtConfigs::CursorSelectionBound_Color, hDC, pIsoView->m_hWnd, 
                                ExtConfigs::CursorSelectionBound_AutoColor, true);
                        }
                    }
                }
			}
            else
            {
                if (ExtConfigs::DirectXRendering)
                    pIsoView->DirectXMouseCursor(X - CIsoViewExt::drawOffsetX, 
                        Y - CIsoViewExt::drawOffsetY, cell->Height);
                else
                    pIsoView->DrawLockedCellOutlinePaintCursor(X - CIsoViewExt::drawOffsetX, 
                        Y - CIsoViewExt::drawOffsetY, cell->Height, 
                        ExtConfigs::CursorSelectionBound_Color, hDC, pIsoView->m_hWnd, 
                        ExtConfigs::CursorSelectionBound_AutoColor);
            }
		}
    }
}
