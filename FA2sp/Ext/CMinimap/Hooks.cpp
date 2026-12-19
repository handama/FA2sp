#include <Helpers/Macro.h>

#include "Body.h"

#include <CMapData.h>
#include <CFinalSunDlg.h>
#include <CIsoView.h>
#include "../CIsoView/Body.h"
#include "../CFinalSunApp/Body.h"
#include "../../Helpers/STDHelpers.h"
constexpr float kFactor = 0.7f;
constexpr BYTE MakeValue(int i) {
	int v = static_cast<int>(i * kFactor);
	return v > 255 ? 255 : static_cast<BYTE>(v);
}
constexpr auto MakeBrightnessLUT() {
	std::array<BYTE, 256> lut{};
	for (int i = 0; i < 256; ++i) {
		lut[i] = MakeValue(i);
	}
	return lut;
}
constexpr std::array<BYTE, 256> BrightnessLUT = MakeBrightnessLUT();

DEFINE_HOOK(4D1DDF, CMinimap_Update_QueueLayout, 6)
{
	CFinalSunDlgExt::HasMinimap = true;
	CFinalSunDlgExt::GetExtension()->CheckToolBarButton(30107, true);
	CFinalSunDlg::Instance->GetMenu()->CheckMenuItem(30107, MF_CHECKED);
	CMinimapExt::QueueLayout();

	// Skip the host's topmost show and synchronous paint. The popup is owned
	// by the editor and will be shown at its final size after loading.
	return 0x4D1E34;
}

DEFINE_HOOK(4D1B50, CMinimap_OnDraw, 7)
{
    GET(CMinimap*, pThis, ECX);
    GET_STACK(CDC*, pDC, 0x4);

	BITMAPINFO bmi;
	int nStride;
	BYTE* pData = nullptr;
	CMapData::Instance->GetMapPreview(pData, &bmi, nStride);

	if (!pData) return 0x4D1CE0;

	// fix bottom left and right top pixels in the bottom-up bitmap
	memcpy(&pData[0], &pData[sizeof(RGBTRIPLE)], sizeof(RGBTRIPLE));
	auto firstLine = (bmi.bmiHeader.biHeight - 1) * nStride;
	memcpy(&pData[firstLine + (bmi.bmiHeader.biWidth - 1) * sizeof(RGBTRIPLE)],
		&pData[firstLine + (bmi.bmiHeader.biWidth - 2) * sizeof(RGBTRIPLE)], sizeof(RGBTRIPLE));

	if (ExtConfigs::EnableDarkMode && ExtConfigs::EnableDarkMode_DimMap)
	{
		auto pDataModified = new BYTE[nStride * bmi.bmiHeader.biHeight];
		memcpy(pDataModified, pData, nStride * bmi.bmiHeader.biHeight);

		int height = bmi.bmiHeader.biHeight;
		int width = bmi.bmiHeader.biWidth;
		int stride = nStride;

		for (int y = 0; y < height; y++)
		{
			auto row = reinterpret_cast<RGBTRIPLE*>(pDataModified + y * stride);
			for (int x = 0; x < width; x++)
			{
				row[x].rgbtRed = BrightnessLUT[row[x].rgbtRed];
				row[x].rgbtGreen = BrightnessLUT[row[x].rgbtGreen];
				row[x].rgbtBlue = BrightnessLUT[row[x].rgbtBlue];
			}
		}

		RECT r;
		pThis->GetClientRect(&r);
		StretchDIBits(pDC->m_hDC, 0, 0, r.right, r.bottom, 0, 0,
			CMapData::Instance->Size.Width * 2, CMapData::Instance->Size.Height,
			pDataModified, &bmi, DIB_RGB_COLORS, SRCCOPY);

		delete[] pDataModified;
	}
	else
	{
		RECT r;
		pThis->GetClientRect(&r);
		StretchDIBits(pDC->m_hDC, 0, 0, r.right, r.bottom, 0, 0,
			CMapData::Instance->Size.Width * 2, CMapData::Instance->Size.Height,
			pData, &bmi, DIB_RGB_COLORS, SRCCOPY);
	}

	auto GetMiniMapPos = [&bmi](int i, int e)
		{
			auto pIsoView = CIsoView::GetInstance();
			i += pIsoView->ViewPosition.x;
			e += pIsoView->ViewPosition.y;
			pIsoView->ScreenCoord2MapCoord_Flat(i, e);
			int x, y;
			const int pheight = bmi.bmiHeader.biHeight;

			const DWORD dwIsoSize = CMapData::Instance->MapWidthPlusHeight;
			y = e / 2 + i / 2;
			x = dwIsoSize - i + e;

			int tx, ty;
			tx = CMapData::Instance->Size.Width;
			ty = CMapData::Instance->Size.Height;

			ty = ty / 2 + tx / 2;
			tx = dwIsoSize - CMapData::Instance->Size.Width + CMapData::Instance->Size.Height;

			x -= tx;
			y -= ty;

			x += pheight;
			y += pheight / 2;
			return CPoint(x, y);
		};

	auto GetMiniMapPos_MapCoord = [&bmi](int X, int Y)
		{
			int x, y;
			const int pheight = bmi.bmiHeader.biHeight;

			const DWORD dwIsoSize = CMapData::Instance->MapWidthPlusHeight;
			y = Y / 2 + X / 2;
			x = dwIsoSize - X + Y;

			int tx, ty;
			tx = CMapData::Instance->Size.Width;
			ty = CMapData::Instance->Size.Height;

			ty = ty / 2 + tx / 2;
			tx = dwIsoSize - CMapData::Instance->Size.Width + CMapData::Instance->Size.Height;

			x -= tx;
			y -= ty;

			x += pheight;
			y += pheight / 2;
			return CPoint(x, y);
		};
	
	if (CIsoViewExt::DrawScriptPath && CIsoViewExt::ScriptPath.size() > 1)
	{
		int penWidth = CMinimapExt::CurrentScale >= 1.8 ? 4 : 2;
		HPEN hPen = ::CreatePen(PS_SOLID, penWidth, ExtConfigs::DistanceRuler_Color);
		HGDIOBJ hOldPen = ::SelectObject(pDC->m_hDC, hPen);

		for (size_t i = 1; i < CIsoViewExt::ScriptPath.size(); ++i)
		{
			auto p1 = GetMiniMapPos_MapCoord(CIsoViewExt::ScriptPath[i - 1].X, CIsoViewExt::ScriptPath[i - 1].Y);
			auto p2 = GetMiniMapPos_MapCoord(CIsoViewExt::ScriptPath[i].X, CIsoViewExt::ScriptPath[i].Y);
			p1.x *= CMinimapExt::CurrentScale;
			p1.y *= CMinimapExt::CurrentScale;
			p2.x *= CMinimapExt::CurrentScale;
			p2.y *= CMinimapExt::CurrentScale;
			::MoveToEx(pDC->m_hDC, p1.x, p1.y, nullptr);
			::LineTo(pDC->m_hDC, p2.x, p2.y);
		}

		::SelectObject(pDC->m_hDC, hOldPen);
		::DeleteObject(hPen);
	}

	if (ExtConfigs::ShowMapBoundInMiniMap)
	{
		const int& mapwidth = CMapData::Instance->Size.Width;
		const int& mapheight = CMapData::Instance->Size.Height;

		const int& mpL = CMapData::Instance->LocalSize.Left;
		const int& mpT = CMapData::Instance->LocalSize.Top;
		const int& mpW = CMapData::Instance->LocalSize.Width;
		const int& mpH = CMapData::Instance->LocalSize.Height;

		int y1 = mpT + mpL - 2;
		int x1 = mapwidth + mpT - mpL - 3;

		int y2 = mpT + mpL + mpW - 2 + mpH + 4;
		int x2 = mapwidth - mpL - mpW + mpT - 3 + mpH + 4;

		auto topLeft2 = GetMiniMapPos_MapCoord(x1, y1);
		auto bottomRight2 = GetMiniMapPos_MapCoord(x2, y2);

		CRect borderRect;

		borderRect.left = topLeft2.x;
		borderRect.top = topLeft2.y;
		borderRect.right = bottomRight2.x;
		borderRect.bottom = bottomRight2.y;

		borderRect.left *= CMinimapExt::CurrentScale;
		borderRect.top *= CMinimapExt::CurrentScale;
		borderRect.right *= CMinimapExt::CurrentScale;
		borderRect.bottom *= CMinimapExt::CurrentScale;

		pDC->Draw3dRect(&borderRect, RGB(0, 0, 255), RGB(0, 0, 200));
		if (CMinimapExt::CurrentScale >= 1.8)
		{
			borderRect.OffsetRect(1, 1);
			pDC->Draw3dRect(&borderRect, RGB(0, 0, 255), RGB(0, 0, 200));
		}
	}

	RECT cr;
	CRect selRect;
	CIsoView::GetInstance()->GetWindowRect(&cr);
	CIsoViewExt::AdaptRectForSecondScreen(&cr);

	auto topLeft = GetMiniMapPos(cr.left, cr.top);
	auto topRight = GetMiniMapPos(cr.right, cr.top);
	auto bottomLeft = GetMiniMapPos(cr.left, cr.bottom);
	auto bottomRight = GetMiniMapPos(cr.right, cr.bottom);
	auto left = std::min(topLeft.x, topRight.x);
	auto top = std::min(topLeft.y, topRight.y);
	auto right = std::max(bottomLeft.x, bottomRight.x);
	auto bottom = std::max(bottomLeft.y, bottomRight.y);

	selRect.left = left;
	selRect.top = top;
	selRect.right = right;
	selRect.bottom = bottom;

	selRect.left *= CMinimapExt::CurrentScale;
	selRect.top *= CMinimapExt::CurrentScale;
	selRect.right *= CMinimapExt::CurrentScale;
	selRect.bottom *= CMinimapExt::CurrentScale;

	pDC->Draw3dRect(&selRect, RGB(200, 0, 0), RGB(120, 0, 0));
	if (CMinimapExt::CurrentScale >= 1.8)
	{
		selRect.OffsetRect(1, 1);
		pDC->Draw3dRect(&selRect, RGB(200, 0, 0), RGB(120, 0, 0));
	}

	return 0x4D1CE0;
}

DEFINE_HOOK(4D1E70, CMinimap_OnMouseMove, 7)
{
	GET(CMinimap*, pThis, ECX);
	GET_STACK(UINT, nFlags, 0x4);
	GET_STACK(ppmfc::CPoint, point, 0x8);

	if (nFlags == MK_LBUTTON)
	{
		RECT cr;
		pThis->GetClientRect(&cr);
		RECT r = CIsoViewExt::GetScaledWindowRect();

		float defaultXSize = (CMapData::Instance->Size.Width * 2);
		float defaultYSize = (CMapData::Instance->Size.Height);
		float resizedXScale = cr.right / defaultXSize;
		float resizedYScale = cr.bottom / defaultYSize;

		auto pIsoView = CIsoView::GetInstance();

		int x = (point.x / resizedXScale) / 2 + CMapData::Instance->Size.Height / 2;
		int y = (point.y / resizedYScale) + CMapData::Instance->Size.Width / 2;

		int X = (x - r.right / 60 / 2) * 60;
		int Y = (y - r.bottom / 30 / 2) * 30;

		RECT wr;
		pIsoView->GetWindowRect(&wr);
		CIsoViewExt::AdaptRectForSecondScreen(&wr);
		X -= wr.left / 2;
		Y -= wr.top / 2;

		pIsoView->MoveTo(X, Y);
		pIsoView->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
		pThis->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
	}

	return 0x4D1F57;
}

DEFINE_HOOK(4D1E4A, CMinimap_OnSysCommand, 5)
{
	ShowWindow(CFinalSunDlg::Instance->MyViewFrame.Minimap, SW_HIDE);
	CFinalSunDlgExt::HasMinimap = false;
	CFinalSunDlgExt::GetExtension()->CheckToolBarButton(30107, false);
	CFinalSunDlg::Instance->GetMenu()->CheckMenuItem(30107, MF_UNCHECKED);
	return 0x4D1E5B;
}

//
//DEFINE_HOOK(4D1E0F, CMinimap_UpdateDialog_Size, 8)
//{
//    R->ECX(R->Stack32(STACK_OFFS(0x2C, 0x10)));
//    R->EAX(R->EAX() + R->EDI());
//    return 0x4D1E17;
//}