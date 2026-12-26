#include "DialogStyle.h"
#include "../Helpers/STDHelpers.h"
#include "../Helpers/WinVer.h"
#include <windowsx.h>
#include <vssym32.h>
#include <optional>
#include <utility>
#include "CFinalSunDlg.h"
#include <psapi.h>
#include "../ExtraWindow/CTriggerAnnotation/CTriggerAnnotation.h"
#include "../Helpers/Translations.h"
#include "../Ext/CFinalSunApp/Body.h"
#include "../ExtraWindow/Common.h"

HBRUSH DarkTheme::g_hDarkBackgroundBrush = NULL;
HBRUSH DarkTheme::g_hDarkControlBrush = NULL;
HBRUSH DarkTheme::g_hDarkMenuBrush = NULL;
HBRUSH DarkTheme::g_hDarkInfoBkBrush = NULL;
HBRUSH DarkTheme::g_hLightTextBrush = NULL;
HBRUSH DarkTheme::g_hHighlightBrush = NULL;
HBRUSH DarkTheme::g_hDisabledBgBrush = NULL;
HBRUSH DarkTheme::g_hDisabledTextBrush = NULL;
HBRUSH DarkTheme::g_hBtnBgBrush = NULL;
HBRUSH DarkTheme::g_hBtnBgHoverBrush = NULL;
HBRUSH DarkTheme::g_hCheckFillBrush = NULL;
HBRUSH DarkTheme::g_hRadioFillBrush = NULL;
HPEN DarkTheme::g_hBackGroundPen = NULL;
HPEN DarkTheme::g_hBorderPen = NULL;
HPEN DarkTheme::g_hCheckBorderPen = NULL;
HPEN DarkTheme::g_hRadioBorderPen = NULL;
HPEN DarkTheme::g_hHoverBorderPen = NULL;
HPEN DarkTheme::g_hGroupBoxBorderPen = NULL;
HWND DarkTheme::g_hMenuOverlay = NULL;
HMENU DarkTheme::g_hMainMenu = NULL;
std::vector<TopMenuItemInfo> DarkTheme::g_menuItems;
std::map<HMENU, std::map<UINT, MenuItemInfo>> DarkTheme::g_menuItemData;
static bool useNativePopupMenus = false;
bool DarkTheme::b_isImportingINI = false;
bool DarkTheme::b_isSelectingGameFolder = false;
const wchar_t* const DarkTheme::PROP_ORIGINAL_WNDPROC = L"DarkTheme_OriginalComboWndProc";

DEFINE_HOOK(40B740, CINIEditor_OnClickImportINI, 7)
{
    DarkTheme::b_isImportingINI = true;
    return 0;
}
DEFINE_HOOK(50E220, CFinalSunDlg_SelectMainExecutive, 7)
{
    DarkTheme::b_isSelectingGameFolder = true;
    return 0;
}


int DarkTheme::ScalePixels(int basePixels)
{
    int scaled = (int)(basePixels * CFinalSunAppExt::ProgramScaleFactor + 0.5f);
    return (scaled < 1) ? 1 : scaled;
}

int DarkTheme::GetScaledGlyphSize()
{
    int targetSize = ScalePixels(16);
    const int available[] = { 16, 24, 32, 48 };
    for (int s : available)
        if (s >= targetSize)
            return s;
    return 48;
}

int DarkTheme::GetBitmapResourceForSize(int baseResID, int glyphSize)
{
    int sizeIndex;
    switch (glyphSize)
    {
        case 24: sizeIndex = 1; break;
        case 32: sizeIndex = 2; break;
        case 48: sizeIndex = 3; break;
        default: sizeIndex = 0; break;
    }
    return baseResID + sizeIndex * 10;
}

void DarkTheme::InitDarkThemeBrushes()
{
    if (!g_hDarkBackgroundBrush)
        g_hDarkBackgroundBrush = CreateSolidBrush(DarkColors::Background);
    if (!g_hDarkControlBrush)
        g_hDarkControlBrush = CreateSolidBrush(DarkColors::Control);
    if (!g_hDarkMenuBrush)
        g_hDarkMenuBrush = CreateSolidBrush(DarkColors::Menu);
    if (!g_hDarkInfoBkBrush)
        g_hDarkInfoBkBrush = CreateSolidBrush(DarkColors::InfoBk);
    if (!g_hLightTextBrush)
        g_hLightTextBrush = CreateSolidBrush(DarkColors::LightText);
    if (!g_hHighlightBrush)
        g_hHighlightBrush = CreateSolidBrush(DarkColors::Highlight);
    if (!g_hDisabledBgBrush)
        g_hDisabledBgBrush = CreateSolidBrush(DarkColors::DisabledBg);
    if (!g_hDisabledTextBrush)
        g_hDisabledTextBrush = CreateSolidBrush(DarkColors::DisabledText);

    if (!g_hBtnBgBrush)
        g_hBtnBgBrush = CreateSolidBrush(DarkColors::BtnBg);
    if (!g_hBtnBgHoverBrush)
        g_hBtnBgHoverBrush = CreateSolidBrush(DarkColors::BtnBgHover);
    if (!g_hCheckFillBrush)
        g_hCheckFillBrush = CreateSolidBrush(DarkColors::CheckFill);
    if (!g_hRadioFillBrush)
        g_hRadioFillBrush = CreateSolidBrush(DarkColors::RadioFill);

    if (!g_hBorderPen)
        g_hBorderPen = CreatePen(PS_SOLID, 1, DarkColors::BorderGray);
    if (!g_hBackGroundPen)
        g_hBackGroundPen = CreatePen(PS_SOLID, 1, DarkColors::Background);
    if (!g_hCheckBorderPen)
        g_hCheckBorderPen = CreatePen(PS_SOLID, 1, DarkColors::CheckBorder);
    if (!g_hRadioBorderPen)
        g_hRadioBorderPen = CreatePen(PS_SOLID, 1, DarkColors::RadioBorder);
    if (!g_hHoverBorderPen)
        g_hHoverBorderPen = CreatePen(PS_SOLID, 1, DarkColors::HoverBorder);
    if (!g_hGroupBoxBorderPen)
        g_hGroupBoxBorderPen = CreatePen(PS_SOLID, 1, DarkColors::GroupBoxBorder);
}

void DarkTheme::CleanupDarkThemeBrushes()
{
    if (g_hDarkBackgroundBrush)
        DeleteObject(g_hDarkBackgroundBrush);
    if (g_hDarkControlBrush)
        DeleteObject(g_hDarkControlBrush);
    if (g_hDarkMenuBrush)
        DeleteObject(g_hDarkMenuBrush);
    if (g_hDarkInfoBkBrush)
        DeleteObject(g_hDarkInfoBkBrush);
    if (g_hLightTextBrush)
        DeleteObject(g_hLightTextBrush);
    if (g_hHighlightBrush)
        DeleteObject(g_hHighlightBrush);
    if (g_hDisabledBgBrush)
        DeleteObject(g_hDisabledBgBrush);
    if (g_hDisabledTextBrush)
        DeleteObject(g_hDisabledTextBrush);

    if (g_hBtnBgBrush)
        DeleteObject(g_hBtnBgBrush);
    if (g_hBtnBgHoverBrush)
        DeleteObject(g_hBtnBgHoverBrush);
    if (g_hCheckFillBrush)
        DeleteObject(g_hCheckFillBrush);
    if (g_hRadioFillBrush)
        DeleteObject(g_hRadioFillBrush);

    if (g_hBorderPen)
        DeleteObject(g_hBorderPen);
    if (g_hBackGroundPen)
        DeleteObject(g_hBackGroundPen);
    if (g_hCheckBorderPen)
        DeleteObject(g_hCheckBorderPen);
    if (g_hRadioBorderPen)
        DeleteObject(g_hRadioBorderPen);
    if (g_hHoverBorderPen)
        DeleteObject(g_hHoverBorderPen);
    if (g_hGroupBoxBorderPen)
        DeleteObject(g_hGroupBoxBorderPen);

    g_hDarkBackgroundBrush = g_hDarkControlBrush = g_hDarkMenuBrush
        = g_hDarkInfoBkBrush = g_hLightTextBrush = g_hHighlightBrush
        = g_hDisabledBgBrush = g_hDisabledTextBrush = g_hBtnBgBrush 
        = g_hBtnBgHoverBrush = g_hCheckFillBrush = g_hRadioFillBrush = NULL;
    g_hBorderPen = g_hCheckBorderPen = g_hRadioBorderPen 
        = g_hHoverBorderPen = g_hGroupBoxBorderPen = g_hBackGroundPen = NULL;
}

int WINAPI DarkTheme::MyFillRect(HDC hDC, const RECT* lprc, HBRUSH hbr)
{
    return ::FillRect(hDC, lprc, g_hDarkBackgroundBrush);
}

BOOL WINAPI DarkTheme::MyPatBlt(HDC hdc, int x, int y, int w, int h, DWORD rop)
{
    if (rop == BLACKNESS || rop == WHITENESS || rop == PATCOPY)
    {
        RECT rc = { x, y, x + w, y + h };
        FillRect(hdc, &rc, g_hDarkBackgroundBrush);
        return TRUE;
    }
    return ::PatBlt(hdc, x, y, w, h, rop);
}

BOOL WINAPI DarkTheme::MyTextOutA(HDC hdc, int x, int y, LPCSTR lpString, int c)
{
    ::SetTextColor(hdc, DarkColors::LightText);
    ::SetBkColor(hdc, DarkColors::Background);
    return ::TextOutA(hdc, x, y, lpString, c);
}

COLORREF WINAPI DarkTheme::MySetBkColor(HDC hdc, COLORREF color)
{
    return  ::SetBkColor(hdc, DarkColors::DisabledBg);
}

BOOL WINAPI DarkTheme::MyExtTextOutA(HDC hdc, int x, int y, UINT options,
    const RECT* lprc, LPCSTR lpString,
    UINT c, const INT* lpDx)
{
    ::SetTextColor(hdc, DarkColors::LightText);
    ::SetBkColor(hdc, DarkColors::Background);

    return ::ExtTextOutA(hdc, x, y, options, lprc, lpString, c, lpDx);
}

COLORREF WINAPI DarkTheme::MySetPixel(HDC hdc, int x, int y, COLORREF color)
{
    return ::SetPixel(hdc, x, y, DarkColors::Background);
}

BOOL __fastcall DarkTheme::MyOnEraseBkgnd(CFrameWnd* pThis, void* /*edx*/, CDC* pDC)
{
    CRect rect;
    pThis->GetClientRect(&rect);
    pDC->FillSolidRect(&rect, DarkColors::DarkGray);
    return TRUE;
}

DWORD WINAPI DarkTheme::MyGetSysColor(int nIndex)
{
    switch (nIndex)
    {
    case COLOR_MENU:
    case COLOR_MENUBAR:
        return DarkColors::Menu;
    case COLOR_MENUTEXT:
    case COLOR_WINDOWTEXT:
    case COLOR_BTNTEXT:
        return DarkColors::LightText;
    case COLOR_WINDOW:
    case COLOR_BTNFACE:
    case COLOR_SCROLLBAR:
        return DarkColors::Background;
    case COLOR_HIGHLIGHT:
        return DarkColors::MediumGray;
    case COLOR_HIGHLIGHTTEXT:
        return DarkColors::White;
    default:
        return ::GetSysColor(nIndex);
    }
}

HBRUSH WINAPI DarkTheme::MyGetSysColorBrush(int nIndex)
{
    switch (nIndex)
    {
    case COLOR_WINDOW:
    case COLOR_WINDOWFRAME:
    case COLOR_BACKGROUND:
    case COLOR_APPWORKSPACE:
        return g_hDarkBackgroundBrush;

    case COLOR_BTNFACE:
        return g_hDarkControlBrush;

    case COLOR_MENU:
    case COLOR_MENUBAR:
        return g_hDarkMenuBrush;

    case COLOR_INFOBK:
        return g_hDarkInfoBkBrush;

    case COLOR_WINDOWTEXT:
    case COLOR_MENUTEXT:
    case COLOR_BTNTEXT:
    case COLOR_CAPTIONTEXT:
    case COLOR_INFOTEXT:
    case COLOR_BTNHIGHLIGHT:
        return g_hLightTextBrush;

    default:
        return ::GetSysColorBrush(nIndex);
    }
}

HGDIOBJ WINAPI DarkTheme::MyGetStockObject(int fnObject)
{
    switch (fnObject)
    {
    case WHITE_BRUSH:
    case LTGRAY_BRUSH:
    case GRAY_BRUSH:
        return g_hDarkBackgroundBrush;
    case DKGRAY_BRUSH:
        return g_hDarkControlBrush;
    default:
        return ::GetStockObject(fnObject);
    }
}

HPEN WINAPI DarkTheme::MyCreatePen(int iStyle, int cWidth, COLORREF crColor)
{
    if (crColor == GetSysColor(COLOR_3DDKSHADOW) ||
        crColor == GetSysColor(COLOR_3DLIGHT) ||
        crColor == GetSysColor(COLOR_3DFACE))
    {
        crColor = DarkColors::Background;
    }

    return ::CreatePen(iStyle, cWidth, crColor);
}

COLORREF WINAPI DarkTheme::MySetTextColor(HDC hdc, COLORREF crColor)
{
    if (crColor == GetSysColor(COLOR_WINDOWTEXT) ||
        crColor == GetSysColor(COLOR_BTNTEXT))
    {
        crColor = DarkColors::LightText;
    }
    else if (crColor == GetSysColor(COLOR_HIGHLIGHTTEXT))
    {
        crColor = DarkColors::White;
    }

    return ::SetTextColor(hdc, crColor);
}

BOOL WINAPI DarkTheme::MyGetWindowRect(HWND hWnd, LPRECT lpRect)
{
    auto result = ::GetWindowRect(hWnd, lpRect);
    ::OffsetRect(lpRect, -GetSystemMetrics(SM_XVIRTUALSCREEN), -GetSystemMetrics(SM_YVIRTUALSCREEN));
    return result;
}

LRESULT CALLBACK DarkTheme::TabCtrlSubclassProc(
    HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    static HFONT hDefaultFont = NULL;
    switch (uMsg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        FillRect(hdc, &rc, g_hDarkBackgroundBrush);

        if (!hDefaultFont)
        {
            hDefaultFont = (HFONT)GetModernDefaultGUIFont();
        }
        HFONT hFont = hDefaultFont;
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

        int itemCount = TabCtrl_GetItemCount(hWnd);
        int selItem = TabCtrl_GetCurSel(hWnd);

        RECT tabArea = { 0 };
        if (itemCount > 0)
        {
            RECT firstTabRect;
            TabCtrl_GetItemRect(hWnd, 0, &firstTabRect);
            tabArea.top = 0;
            tabArea.bottom = firstTabRect.bottom;
            tabArea.left = rc.left;
            tabArea.right = rc.right;
        }

        RECT borderRect = rc;
        borderRect.top = tabArea.bottom;
        if (itemCount > 0)
        {
            HPEN hOldPen = (HPEN)SelectObject(hdc, g_hBorderPen);
            HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, borderRect.left, borderRect.top, borderRect.right, borderRect.bottom);
            SelectObject(hdc, hOldPen);
            SelectObject(hdc, hOldBrush);
        }

        for (int i = 0; i < itemCount; i++)
        {
            RECT itemRect;
            TabCtrl_GetItemRect(hWnd, i, &itemRect);

            TCHAR text[256];
            TCITEM tci = { 0 };
            tci.mask = TCIF_TEXT;
            tci.pszText = text;
            tci.cchTextMax = 256;
            TabCtrl_GetItem(hWnd, i, &tci);

            COLORREF bgColor, textColor;
            if (i == selItem)
            {
                bgColor = DarkColors::LightGray;
                textColor = DarkColors::White;
            }
            else
            {
                bgColor = DarkColors::DisabledBg;
                textColor = DarkColors::LightText;
            }

            HBRUSH hItemBrush = CreateSolidBrush(bgColor);
            FillRect(hdc, &itemRect, hItemBrush);
            DeleteObject(hItemBrush);

            HPEN hOldPen = (HPEN)SelectObject(hdc, g_hBorderPen);
            HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, itemRect.left, itemRect.top, itemRect.right, itemRect.bottom);
            SelectObject(hdc, hOldPen);
            SelectObject(hdc, hOldBrush);

            SetTextColor(hdc, textColor);
            SetBkMode(hdc, TRANSPARENT);

            DrawText(hdc, text, -1, &itemRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(hdc, hOldFont);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
    {
        return TRUE;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hWnd, TabCtrlSubclassProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK DarkTheme::HeaderSubclassProc(
    HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    static HFONT hDefaultFont = NULL;
    switch (uMsg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        FillRect(hdc, &rc, g_hDarkBackgroundBrush);

        int colCount = Header_GetItemCount(hWnd);
        if (!hDefaultFont)
        {
            hDefaultFont = (HFONT)GetModernDefaultGUIFont();
        }
        HFONT hFont = hDefaultFont;
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
        for (int i = 0; i < colCount; i++)
        {
            RECT colRect;
            Header_GetItemRect(hWnd, i, &colRect);

            HDITEM hdi = { 0 };
            TCHAR text[256];
            hdi.mask = HDI_TEXT | HDI_FORMAT;
            hdi.pszText = text;
            hdi.cchTextMax = 256;

            if (Header_GetItem(hWnd, i, &hdi))
            {
                FillRect(hdc, &colRect, g_hHighlightBrush);

                HPEN hOldPen = (HPEN)SelectObject(hdc, g_hBorderPen);
                MoveToEx(hdc, colRect.right - ScalePixels(1), colRect.top, NULL);
                LineTo(hdc, colRect.right - ScalePixels(1), colRect.bottom);
                SelectObject(hdc, hOldPen);

                SetTextColor(hdc, DarkColors::LightText);
                SetBkMode(hdc, TRANSPARENT);

                RECT textRect = colRect;
                textRect.left += ScalePixels(5);
                textRect.right -= ScalePixels(5);

                UINT format = DT_VCENTER | DT_SINGLELINE;
                if (hdi.fmt & HDF_CENTER)
                    format |= DT_CENTER;
                else if (hdi.fmt & HDF_RIGHT)
                    format |= DT_RIGHT;
                else
                    format |= DT_LEFT;

                // Custom painting bypasses the native header's sort indicator.
                if (hdi.fmt & (HDF_SORTUP | HDF_SORTDOWN))
                {
                    const int size = ScalePixels(3);
                    const int x = textRect.right - size;
                    const int y = (textRect.top + textRect.bottom) / 2;
                    const int dy = hdi.fmt & HDF_SORTDOWN ? size : -size;
                    if (x - size > textRect.left)
                    {
                        POINT arrow[] = {{x - size, y - dy / 2}, {x, y + dy - dy / 2}, {x + size, y - dy / 2}};
                        auto oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
                        auto oldColor = SetDCPenColor(hdc, DarkColors::LightText);
                        Polyline(hdc, arrow, 3);
                        SetDCPenColor(hdc, oldColor);
                        SelectObject(hdc, oldPen);
                        textRect.right -= 3 * size;
                        format |= DT_END_ELLIPSIS;
                    }
                }
                DrawText(hdc, text, -1, &textRect, format);
            }
        }
        SelectObject(hdc, hOldFont);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
    {
        return TRUE;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hWnd, HeaderSubclassProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

LRESULT DarkTheme::HandleCustomDraw(LPARAM lParam)
{
    LPNMCUSTOMDRAW pNMCD = reinterpret_cast<LPNMCUSTOMDRAW>(lParam);

    wchar_t className[32] = { 0 };
    GetClassNameW(pNMCD->hdr.hwndFrom, className, 32);
    bool isTreeView = (wcscmp(className, L"SysTreeView32") == 0);

    switch (pNMCD->dwDrawStage)
    {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT:
    {
        HDC hdc = pNMCD->hdc;
        RECT rc = pNMCD->rc;
        BOOL isSelected = (pNMCD->uItemState & CDIS_SELECTED) != 0;

        if (isTreeView)
        {
            LPNMTVCUSTOMDRAW pNMTVCD = reinterpret_cast<LPNMTVCUSTOMDRAW>(pNMCD);
            pNMTVCD->clrTextBk = isSelected ? DarkColors::MediumGray : DarkColors::Background;
            pNMTVCD->clrText = isSelected ? DarkColors::White : DarkColors::LightText;
            return CDRF_DODEFAULT;
        }

        break;
    }
    }

    return CDRF_DODEFAULT;
}

static bool SupportsNativeDarkControls()
{
    return FA2sp::WinInfo.IsWindows10OrGreater() && FA2sp::WinInfo.buildNumber >= 18362 && IsAppThemed();
}

static HTHEME OpenNativeDarkControlTheme(const wchar_t* themeClass)
{
    if (!SupportsNativeDarkControls())
        return nullptr;

    return OpenThemeData(nullptr, themeClass);
}

static bool HasLightThemeText(HTHEME theme, int part, int state)
{
    // Dark artwork alone isn't sufficient: some styles leave the label black.
    COLORREF textColor{};
    return IsThemePartDefined(theme, part, 0) &&
        SUCCEEDED(GetThemeColor(theme, part, state, TMT_TEXTCOLOR, &textColor)) &&
        GetRValue(textColor) >= 128 && GetGValue(textColor) >= 128 && GetBValue(textColor) >= 128;
}

namespace
{
    constexpr wchar_t NativeDarkHeader[] = L"FA2sp_NativeDarkHeader";
    constexpr wchar_t DarkToolbarButtons[] = L"FA2sp_DarkToolbarButtons";
    constexpr wchar_t DarkTrackbarChannel[] = L"FA2sp_DarkTrackbarChannel";
    constexpr wchar_t DarkListViewColumns[] = L"FA2sp_DarkListViewColumns";

    LRESULT DrawDarkToolbarButton(const NMCUSTOMDRAW& draw)
    {
        const bool checked = (draw.uItemState & CDIS_CHECKED) != 0;
        const bool pressed = (draw.uItemState & CDIS_SELECTED) != 0;
        const bool hot = (draw.uItemState & CDIS_HOT) != 0;
        if ((!checked && !pressed && !hot) || (draw.uItemState & (CDIS_DISABLED | CDIS_GRAYED)))
            return CDRF_DODEFAULT;

        COLORREF fill = DarkColors::BtnBgHover;
        if (pressed)
            fill = RGB(30, 67, 98);
        else if (checked)
            fill = hot ? RGB(62, 110, 152) : DarkColors::CheckFill;

        RECT face = draw.rc;
        InflateRect(&face, -1, 0);
        const int saved = SaveDC(draw.hdc);
        if (!saved)
            return CDRF_DODEFAULT;

        const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        SelectObject(draw.hdc, brush);
        SelectObject(draw.hdc, GetStockObject(DC_PEN));
        SetDCBrushColor(draw.hdc, fill);
        SetDCPenColor(draw.hdc, pressed ? DarkColors::HoverBorder : fill);
        const int corner = DarkTheme::ScalePixels(4);
        RoundRect(draw.hdc, face.left, face.top, face.right, face.bottom, corner, corner);
        if (checked)
        {
            // The native toolbar leaves only three pixels below even the largest icons.
            const LONG inset = (face.right - face.left) / 5;
            const RECT mark{ face.left + inset, face.bottom - 2, face.right - inset, face.bottom };
            SetDCBrushColor(draw.hdc, DarkColors::HoverBorder);
            FillRect(draw.hdc, &mark, brush);
        }
        RestoreDC(draw.hdc, saved);

        // Keep native icon rendering without painting the theme over the state indicator.
        return TBCDRF_NOBACKGROUND | TBCDRF_NOEDGES | TBCDRF_NOOFFSET;
    }

    void DrawDarkListViewColumns(const NMCUSTOMDRAW& draw, int separatorWidth)
    {
        const HWND list = draw.hdr.hwndFrom;
        const HWND header = ListView_GetHeader(list);
        const COLORREF background = ListView_GetBkColor(list);
        if (!header || ListView_GetView(list) != LV_VIEW_DETAILS || background == CLR_NONE)
            return;

        RECT body{};
        GetClientRect(list, &body);
        if (!(GetWindowLongPtr(list, GWL_STYLE) & LVS_NOCOLUMNHEADER))
        {
            RECT headerRect{};
            GetClientRect(header, &headerRect);
            MapWindowPoints(header, list, reinterpret_cast<POINT*>(&headerRect), 2);
            body.top = headerRect.bottom;
        }
        RECT paint{};
        if (!IntersectRect(&paint, &body, &draw.rc))
            return;

        // The native theme has already drawn its column lines into the
        // background. Repaint those strips before Win32 paints the rows.
        constexpr COLORREF separator = RGB(88, 88, 88);
        const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        const COLORREF previousColor = GetDCBrushColor(draw.hdc);
        const int columns = Header_GetItemCount(header);
        for (int i = 0; i < columns; ++i)
        {
            RECT column{};
            if (!Header_GetItemRect(header, i, &column) || column.left >= column.right)
                continue;

            MapWindowPoints(header, list, reinterpret_cast<POINT*>(&column), 2);
            const LONG left = (std::max)(column.left, column.right - separatorWidth);
            RECT strip{ left, paint.top, column.right, paint.bottom };
            RECT clipped{};
            if (!IntersectRect(&clipped, &strip, &paint))
                continue;

            SetDCBrushColor(draw.hdc, background);
            FillRect(draw.hdc, &clipped, brush);
            const LONG x = strip.left + (strip.right - strip.left - 1) / 2;
            if (x >= clipped.left && x < clipped.right)
            {
                const RECT line{ x, clipped.top, x + 1, clipped.bottom };
                SetDCBrushColor(draw.hdc, separator);
                FillRect(draw.hdc, &line, brush);
            }
        }
        SetDCBrushColor(draw.hdc, previousColor);
    }

    LRESULT CALLBACK DarkControlNotifyProc(HWND parent, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR)
    {
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(parent, DarkControlNotifyProc, subclassId);

        if (message != WM_NOTIFY || !lParam || reinterpret_cast<NMHDR*>(lParam)->code != NM_CUSTOMDRAW)
            return DefSubclassProc(parent, message, wParam, lParam);

        auto* draw = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
        const HWND control = draw->hdr.hwndFrom;
        const bool header = GetPropW(control, NativeDarkHeader) != nullptr;
        const bool toolbar = GetPropW(control, DarkToolbarButtons) != nullptr;
        const bool trackbar = GetPropW(control, DarkTrackbarChannel) != nullptr;
        const int separatorWidth = static_cast<int>(reinterpret_cast<INT_PTR>(GetPropW(control, DarkListViewColumns)));
        const LRESULT result = DefSubclassProc(parent, message, wParam, lParam);
        if (result & CDRF_SKIPDEFAULT)
            return result;

        if (separatorWidth > 0 && draw->dwDrawStage == CDDS_PREPAINT)
            DrawDarkListViewColumns(*draw, separatorWidth);

        if (!header && !trackbar && !toolbar)
            return result;

        if (draw->dwDrawStage == CDDS_PREPAINT)
            return result | CDRF_NOTIFYITEMDRAW;
        if (draw->dwDrawStage != CDDS_ITEMPREPAINT)
            return result;

        if (toolbar)
            return result | DrawDarkToolbarButton(*draw);
        if (header)
        {
            SetTextColor(draw->hdc, DarkColors::LightText);
            return result | CDRF_NEWFONT;
        }
        if (draw->dwItemSpec == TBCD_CHANNEL)
        {
            // Use the native channel geometry and leave the thumb and ticks to Win32.
            RECT channel{};
            SendMessage(control, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
            if (!IsRectEmpty(&channel))
            {
                FillRect(draw->hdc, &channel, DarkTheme::g_hHighlightBrush);
                return result | CDRF_SKIPDEFAULT;
            }
        }
        return result;
    }

    bool AttachDarkControlNotify(HWND control, const wchar_t* property, UINT_PTR value = 1)
    {
        const HWND parent = GetParent(control);
        return parent && SetWindowSubclass(parent, DarkControlNotifyProc, 0, 0) &&
            SetPropW(control, property, reinterpret_cast<HANDLE>(value));
    }
}

bool DarkTheme::ApplyNativeControlTheme(HWND control)
{
    if (!ExtConfigs::EnableDarkMode || !control)
        return false;

    wchar_t className[32]{};
    GetClassNameW(control, className, _countof(className));

    if (_wcsicmp(className, TRACKBAR_CLASSW) == 0)
    {
        if (!SupportsNativeDarkControls() || !AttachDarkControlNotify(control, DarkTrackbarChannel))
            return false;

        ApplyNativeControlTheme(reinterpret_cast<HWND>(SendMessage(control, TBM_GETTOOLTIPS, 0, 0)));
        return true;
    }

    struct ThemePart
    {
        const wchar_t* controlClass;
        const wchar_t* themeClass;
        int part;
        int textState = -1;
        int extraPart = 0;
        const wchar_t* subApp = L"DarkMode_DarkTheme";
    };

    static constexpr ThemePart themes[] = {
        { WC_HEADERW, L"DarkMode_DarkTheme::Header", HP_HEADERITEM, HIS_NORMAL },
        { WC_LISTVIEWW, L"DarkMode_Explorer::ListView", LVP_LISTITEM, -1, 0, L"DarkMode_Explorer" },
        { WC_TREEVIEWW, L"DarkMode_Explorer::TreeView", TVP_GLYPH, -1, TVP_HOTGLYPH, L"DarkMode_Explorer" },
        { STATUSCLASSNAMEW, L"DarkMode_DarkTheme::Status", SP_PANE, 0 },
        { PROGRESS_CLASSW, L"DarkMode_DarkTheme::Progress", PP_TRANSPARENTBAR, -1, PP_FILL },
        { TOOLBARCLASSNAMEW, L"DarkMode_DarkTheme::Toolbar", TP_BUTTON, TS_HOT },
        { TOOLTIPS_CLASSW, L"DarkMode_DarkTheme::Tooltip", TTP_STANDARD, TTSS_NORMAL }
    };

    for (const auto& entry : themes)
    {
        if (_wcsicmp(className, entry.controlClass) != 0)
            continue;

        HTHEME theme = OpenNativeDarkControlTheme(entry.themeClass);
        if (!theme)
            return false;

        const bool supported = (entry.textState >= 0 ? HasLightThemeText(theme, entry.part, entry.textState) :
            IsThemePartDefined(theme, entry.part, 0)) &&
            (!entry.extraPart || IsThemePartDefined(theme, entry.extraPart, 0));
        SIZE columnSeparator{};
        if (_wcsicmp(className, WC_LISTVIEWW) == 0 &&
            IsThemePartDefined(theme, LVP_COLUMNDETAIL, 0))
        {
            GetThemePartSize(theme, nullptr, LVP_COLUMNDETAIL, 0, nullptr, TS_TRUE, &columnSeparator);
        }
        CloseThemeData(theme);

        if (!supported || FAILED(SetWindowTheme(control, entry.subApp, nullptr)))
            return false;

        if (columnSeparator.cx > 0)
            AttachDarkControlNotify(control, DarkListViewColumns, columnSeparator.cx);

        if (_wcsicmp(className, WC_TREEVIEWW) == 0)
        {
            // Explorer supplies dark chevrons. The tree's text and canvas still
            // use the editor palette, including when native menus are disabled.
            TreeView_SetBkColor(control, DarkColors::Background);
            TreeView_SetTextColor(control, DarkColors::LightText);
            ApplyNativeControlTheme(reinterpret_cast<HWND>(SendMessage(control, TVM_GETTOOLTIPS, 0, 0)));
        }
        else if (_wcsicmp(className, TOOLBARCLASSNAMEW) == 0)
        {
            AttachDarkControlNotify(control, DarkToolbarButtons);
            ApplyNativeControlTheme(reinterpret_cast<HWND>(SendMessage(control, TB_GETTOOLTIPS, 0, 0)));
        }
        return true;
    }
    return false;
}

BOOL DarkTheme::SubclassListViewHeader(HWND hListView)
{
    HWND hHeader = FindWindowEx(hListView, nullptr, WC_HEADER, nullptr);
    if (!hHeader)
        return FALSE;

    if (ApplyNativeControlTheme(hHeader) && AttachDarkControlNotify(hHeader, NativeDarkHeader))
    {
        RemoveWindowSubclass(hHeader, HeaderSubclassProc, 0);
        ApplyNativeControlTheme(hListView);
        SendMessage(hListView, LVM_SETBKCOLOR, 0, DarkColors::Background);
        return TRUE;
    }

    RemovePropW(hHeader, NativeDarkHeader);
    return SetWindowSubclass(hHeader, HeaderSubclassProc, 0, 0);
}

static bool TryApplyNativeButtonTheme(HWND button, int part, int normalState)
{
    HTHEME theme = OpenNativeDarkControlTheme(L"DarkMode_DarkTheme::Button");
    if (!theme)
        return false;

    const bool supported = HasLightThemeText(theme, part, normalState);
    CloseThemeData(theme);

    return supported && SUCCEEDED(SetWindowTheme(button, L"DarkMode_DarkTheme", nullptr));
}

namespace
{
    thread_local HWND nativeTabPaintParent = nullptr;

    LRESULT CALLBACK NativeDarkTabParentProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR)
    {
        // UxTheme prints the parent to fill the space around the tab items.
        if (message == WM_PRINTCLIENT && hWnd == nativeTabPaintParent)
        {
            RECT rect;
            GetClientRect(hWnd, &rect);
            FillRect(reinterpret_cast<HDC>(wParam), &rect, DarkTheme::g_hDarkBackgroundBrush);
            return 0;
        }

        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(hWnd, NativeDarkTabParentProc, subclassId);
        return DefSubclassProc(hWnd, message, wParam, lParam);
    }

    LRESULT CALLBACK NativeDarkTabProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR)
    {
        switch (message)
        {
        case WM_PAINT:
        case WM_ERASEBKGND:
        case WM_PRINT:
        case WM_PRINTCLIENT:
        {
            const HWND previousParent = nativeTabPaintParent;
            nativeTabPaintParent = GetParent(hWnd);
            const LRESULT result = DefSubclassProc(hWnd, message, wParam, lParam);
            nativeTabPaintParent = previousParent;
            return result;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(hWnd, NativeDarkTabProc, subclassId);
            break;
        }
        return DefSubclassProc(hWnd, message, wParam, lParam);
    }
}

void DarkTheme::ApplyDarkTabTheme(HWND tab)
{
    if (!ExtConfigs::EnableDarkMode || !tab || (GetWindowLongPtr(tab, GWL_STYLE) & TCS_OWNERDRAWFIXED))
        return;

    if (HTHEME theme = OpenNativeDarkControlTheme(L"DarkMode_DarkTheme::Tab"))
    {
        const bool supported = IsThemePartDefined(theme, TABP_PANE, 0) &&
            HasLightThemeText(theme, TABP_TABITEM, TIS_NORMAL) &&
            HasLightThemeText(theme, TABP_TABITEM, TIS_SELECTED);
        CloseThemeData(theme);

        const HWND parent = GetParent(tab);
        if (supported && parent && SUCCEEDED(SetWindowTheme(tab, L"DarkMode_DarkTheme", nullptr)) &&
            SetWindowSubclass(parent, NativeDarkTabParentProc, 0, 0) &&
            SetWindowSubclass(tab, NativeDarkTabProc, 0, 0))
        {
            RemoveWindowSubclass(tab, TabCtrlSubclassProc, 0);
            InvalidateRect(tab, nullptr, TRUE);
            return;
        }
    }

    RemoveWindowSubclass(tab, NativeDarkTabProc, 0);
    SetWindowTheme(tab, L"DarkMode_Explorer", nullptr);
    SetWindowSubclass(tab, TabCtrlSubclassProc, 0, 0);
}

static void ApplyDarkButtonTheme(HWND button)
{
    const LONG_PTR style = GetWindowLongPtr(button, GWL_STYLE);
    const auto type = style & BS_TYPEMASK;
    int part = 0;
    int state = 0;

    switch (type)
    {
    case BS_PUSHBUTTON:
    case BS_DEFPUSHBUTTON:
        part = BP_PUSHBUTTON;
        state = PBS_NORMAL;
        break;
    case BS_CHECKBOX:
    case BS_AUTOCHECKBOX:
    case BS_3STATE:
    case BS_AUTO3STATE:
        part = BP_CHECKBOX;
        state = CBS_UNCHECKEDNORMAL;
        break;
    case BS_RADIOBUTTON:
    case BS_AUTORADIOBUTTON:
        part = BP_RADIOBUTTON;
        state = RBS_UNCHECKEDNORMAL;
        break;
    case BS_GROUPBOX:
        part = BP_GROUPBOX;
        state = GBS_NORMAL;
        break;
    }

    const bool standardButton = (style & (BS_PUSHLIKE | BS_ICON | BS_BITMAP)) == 0;
    if (part && standardButton && TryApplyNativeButtonTheme(button, part, state))
    {
        if (type == BS_GROUPBOX)
            RemoveWindowSubclass(button, DarkTheme::DarkGroupBoxclassProc, 0);
        else
            DarkTheme::UnsubclassDarkButton(button);
        return;
    }

    SetWindowTheme(button, L"DarkMode_Explorer", nullptr);
    if (part == BP_CHECKBOX || part == BP_RADIOBUTTON)
        DarkTheme::SubclassDarkButton(button);
    else if (type == BS_GROUPBOX)
        DarkTheme::SubclassDarkGroupBox(button);
}

static LRESULT CALLBACK ChildDialogSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR)
{
    if (uMsg == WM_NCDESTROY)
        RemoveWindowSubclass(hWnd, ChildDialogSubclassProc, subclassId);

    if (uMsg == WM_PRINTCLIENT)
    {
        RECT client{};
        if (GetClientRect(hWnd, &client))
            FillRect(reinterpret_cast<HDC>(wParam), &client, DarkTheme::g_hDarkBackgroundBrush);
        return 0;
    }

    if (const LRESULT result = DarkTheme::GenericWindowProcA(hWnd, uMsg, wParam, lParam))
        return result;
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

// Child dialogs have their own background and control-color messages.
// The top-level dialog's theme alone only styles their descendants.
void DarkTheme::ApplyChildDialogTheme(HWND page)
{
    if (!page || !ExtConfigs::EnableDarkMode) return;
    SetWindowSubclass(page, ChildDialogSubclassProc, 0, 0);
    EnableThemeDialogTexture(page, ETDT_DISABLE);
    SetDarkTheme(page);
    SubclassAllControls(page);
}

void DarkTheme::SetDarkTheme(HWND hWndParent)
{
    if (!ExtConfigs::EnableDarkMode)
        return;

    HWND hWndChild = NULL;

    BOOL darkMode19 = TRUE;
    BOOL darkMode20 = TRUE;
    DwmSetWindowAttribute(hWndParent, 19, &darkMode19, sizeof(darkMode19));
    DwmSetWindowAttribute(hWndParent, 20, &darkMode20, sizeof(darkMode20));

    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, NULL, NULL)) != NULL)
    {
        wchar_t className[32]{};
        GetClassNameW(hWndChild, className, _countof(className));
        bool nativeTheme = false;
        if (_wcsicmp(className, L"Button") == 0)
            ApplyDarkButtonTheme(hWndChild);
        else if (_wcsicmp(className, WC_TABCONTROLW) == 0)
            ApplyDarkTabTheme(hWndChild);
        else if (_wcsicmp(className, WC_COMBOBOXW) != 0)
        {
            nativeTheme = ApplyNativeControlTheme(hWndChild);
            if (!nativeTheme)
                SetWindowTheme(hWndChild, L"DarkMode_Explorer", NULL);
        }

        if (_wcsicmp(className, L"SysListView32") == 0)
        {
            if (nativeTheme)
                ::SendMessage(hWndChild, LVM_SETBKCOLOR, 0, DarkColors::Background);
            ::SendMessage(hWndChild, LVM_SETTEXTBKCOLOR, 0, DarkColors::Background);
            ::SendMessage(hWndChild, LVM_SETTEXTCOLOR, 0, DarkColors::TextColor);
        }

        SetDarkTheme(hWndChild);
    }
}

void DarkTheme::EnableOwnerDrawMenu(HMENU hMenu, bool isTopLevel)
{
    if (!ExtConfigs::EnableDarkMode || useNativePopupMenus)
        return;

    int count = GetMenuItemCount(hMenu);
    for (int i = 0; i < count; ++i)
    {
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_FTYPE | MIIM_ID | MIIM_STATE | MIIM_STRING | MIIM_SUBMENU;

        wchar_t buf[256] = { 0 };
        mii.dwTypeData = buf;
        mii.cch = 256;

        if (GetMenuItemInfoW(hMenu, i, TRUE, &mii))
        {
            if (mii.fType & MFT_SEPARATOR)
                continue;

            if (!isTopLevel)
            {
                MenuItemInfo info;
                info.text = buf;
                info.bChecked = (mii.fState & MFS_CHECKED) != 0;
                info.bRadioCheck = (mii.fType & MFT_RADIOCHECK) != 0;
                info.uID = mii.wID;

                DarkTheme::g_menuItemData[hMenu][mii.wID] = info;

                mii.fMask = MIIM_FTYPE | MIIM_DATA;
                mii.fType = MFT_OWNERDRAW;
                mii.dwItemData = (ULONG_PTR)&DarkTheme::g_menuItemData[hMenu][mii.wID];

                SetMenuItemInfoW(hMenu, i, TRUE, &mii);
            }

            if (mii.hSubMenu)
            {
                EnableOwnerDrawMenu(mii.hSubMenu, false);
            }
        }
    }
}

LRESULT DarkTheme::HandleMenuMessages(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITMENUPOPUP:
    {
        if (CFinalSunDlg::Instance)
        {
            HMENU hMenu = (HMENU)wParam;
            HMENU hParent = CFinalSunDlg::Instance->GetMenu()->m_hMenu;
            int count = GetMenuItemCount(hParent);
            if (count == -1)
                break;
        
            for (int i = 0; i < count; ++i)
            {
                HMENU hSubMenu = GetSubMenu(hParent, i);
                if (hSubMenu == hMenu)
                {
                    MENUINFO mi = { sizeof(MENUINFO) };
                    mi.fMask = MIM_BACKGROUND;
                    mi.hbrBack = g_hDarkMenuBrush;
                    SetMenuInfo(hMenu, &mi);
                }
            }
        }
        break;
    }
    case WM_MEASUREITEM:
    {
        LPMEASUREITEMSTRUCT pmis = (LPMEASUREITEMSTRUCT)lParam;
        if (pmis->CtlType == ODT_MENU)
        {
            MenuItemInfo* pInfo = (MenuItemInfo*)pmis->itemData;
            if (!pInfo)
            {
                pmis->itemHeight = 24;
                pmis->itemWidth = 100;
                return TRUE;
            }

            HDC hdc = GetDC(hWnd);
            HFONT hFont = (HFONT)GetModernDefaultGUIFont();
            HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

            std::wstring leftText = pInfo->text;
            std::wstring rightText;
            size_t tabPos = pInfo->text.find(L'\t');
            if (tabPos != std::wstring::npos)
            {
                leftText = pInfo->text.substr(0, tabPos);
                rightText = pInfo->text.substr(tabPos + 1);
            }

            SIZE sizeLeft{}, sizeRight{};
            GetTextExtentPoint32W(hdc, leftText.c_str(), (int)leftText.length(), &sizeLeft);
            if (!rightText.empty())
                GetTextExtentPoint32W(hdc, rightText.c_str(), (int)rightText.length(), &sizeRight);

            pmis->itemHeight = std::max((long)24, sizeLeft.cy + 8);
            pmis->itemWidth = sizeLeft.cx + sizeRight.cx + 70 * CFinalSunAppExt::ProgramScaleFactor;

            SelectObject(hdc, hOldFont);
            ReleaseDC(hWnd, hdc);

            return TRUE;
        }
        break;
    }

    case WM_DRAWITEM:
    {
        LPDRAWITEMSTRUCT pdis = (LPDRAWITEMSTRUCT)lParam;
        if (pdis->CtlType == ODT_MENU)
        {
            MenuItemInfo* pInfo = (MenuItemInfo*)pdis->itemData;
            if (!pInfo)
                return FALSE;

            HDC hdc = pdis->hDC;
            RECT rc = pdis->rcItem;

            COLORREF textColor;
            HBRUSH hBgBrush;

            if (pdis->itemState & ODS_SELECTED)
            {
                hBgBrush = g_hDarkBackgroundBrush;
                textColor = DarkColors::White;
            }
            else if (pdis->itemState & ODS_GRAYED)
            {
                hBgBrush = g_hDarkMenuBrush;
                textColor = DarkColors::DisabledText;
            }
            else
            {
                hBgBrush = g_hDarkMenuBrush;
                textColor = DarkColors::LightText;
            }

            FillRect(hdc, &rc, hBgBrush);

            SetTextColor(hdc, textColor);
            SetBkMode(hdc, TRANSPARENT);

            int menuGlyphSize = GetScaledGlyphSize();

            if (pInfo->bChecked)
            {
                RECT checkRc = rc;
                checkRc.right = checkRc.left + menuGlyphSize + ScalePixels(4);
                checkRc.top += (rc.bottom - rc.top - menuGlyphSize) / 2;
                checkRc.bottom = checkRc.top + menuGlyphSize;
                int menuBaseID = pInfo->bRadioCheck ? 1029 : 1028;
                int menuResID = GetBitmapResourceForSize(menuBaseID, menuGlyphSize);
                HBITMAP hBmp = (HBITMAP)LoadImage(static_cast<HINSTANCE>(FA2sp::hInstance), 
                    MAKEINTRESOURCE(menuResID),
                    IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
                if (hBmp)
                {
                    HDC hMemDC = CreateCompatibleDC(hdc);
                    HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hBmp);

                    BITMAP bm;
                    GetObject(hBmp, sizeof(bm), &bm);

                    int x = rc.left + ScalePixels(3);
                    int y = rc.top + (rc.bottom - rc.top - bm.bmHeight) / 2;

                    TransparentBlt(hdc, x, y, bm.bmWidth, bm.bmHeight,
                        hMemDC, 0, 0, bm.bmWidth, bm.bmHeight, DarkColors::Background);

                    SelectObject(hMemDC, hOldBmp);
                    DeleteDC(hMemDC);
                }
            }

            std::wstring leftText = pInfo->text;
            std::wstring rightText;
            size_t tabPos = pInfo->text.find(L'\t');
            if (tabPos != std::wstring::npos)
            {
                leftText = pInfo->text.substr(0, tabPos);
                rightText = pInfo->text.substr(tabPos + 1);
            }

            RECT textRc = rc;
            textRc.left += menuGlyphSize + ScalePixels(8);

            DrawTextW(hdc, leftText.c_str(), -1, &textRc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            if (!rightText.empty())
            {
                RECT accelRc = rc;
                accelRc.right -= ScalePixels(10);
                DrawTextW(hdc, rightText.c_str(), -1, &accelRc,
                    DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            return TRUE;
        }
        break;
    }
    }
    return 0;
}

void DarkTheme::UpdateHighlightStates()
{
    if (!g_hMainMenu) return;
    int count = GetMenuItemCount(g_hMainMenu);
    for (int i = 0; i < count && i < (int)g_menuItems.size(); i++)
    {
        MENUITEMINFO mii = { sizeof(MENUITEMINFO) };
        mii.fMask = MIIM_STATE;
        if (GetMenuItemInfo(g_hMainMenu, i, TRUE, &mii))
        {
            g_menuItems[i].isHighlighted = (mii.fState & MFS_HILITE) != 0;
            g_menuItems[i].isDisabled = (mii.fState & MFS_DISABLED) != 0;
        }
    }
}

void DarkTheme::InitMenuItems(HWND hOverlay)
{
    g_menuItems.clear();
    if (!g_hMainMenu) return;

    int count = GetMenuItemCount(g_hMainMenu);
    HWND hParent = GetParent(hOverlay);

    for (int i = 0; i < count; i++)
    {
        RECT rcItem{};
        if (GetMenuItemRect(hParent, g_hMainMenu, i, &rcItem))
        {
            MapWindowPoints(HWND_DESKTOP, hOverlay, (POINT*)&rcItem, 2);

            WCHAR text[256] = L"";
            MENUITEMINFOW mii = { sizeof(MENUITEMINFOW) };
            mii.fMask = MIIM_STRING | MIIM_STATE;
            mii.dwTypeData = text;
            mii.cch = 256;

            if (GetMenuItemInfoW(g_hMainMenu, i, TRUE, &mii))
            {
                TopMenuItemInfo item;
                item.text = text;
                item.rect = rcItem;
                item.isHighlighted = (mii.fState & MFS_HILITE) != 0;
                item.isDisabled = (mii.fState & MFS_DISABLED) != 0;

                g_menuItems.push_back(item);
            }
        }
    }
}

void DarkTheme::DrawMenuItems(HDC hdc, RECT rc)
{
    HFONT hFont = (HFONT)GetModernDefaultGUIFont();
    HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

    for (const auto& item : g_menuItems)
    {
        HBRUSH hBgBrush;
        if (item.isHighlighted)
            hBgBrush = DarkTheme::g_hHighlightBrush;
        else
            hBgBrush = DarkTheme::g_hDarkBackgroundBrush;

        FillRect(hdc, &item.rect, hBgBrush);

        SetBkMode(hdc, TRANSPARENT);
        if (item.isDisabled)
            SetTextColor(hdc, DarkColors::DisabledText);
        else
            SetTextColor(hdc, DarkColors::LightText);

        RECT textRc = item.rect;

        DrawTextW(hdc, item.text.c_str(), -1, &textRc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdc, hOldFont);
}

LRESULT CALLBACK DarkTheme::MenuOverlayProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_PAINT:
    {
        UpdateHighlightStates();

        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        HDC hdcMem = CreateCompatibleDC(hdc);
        HBITMAP hbmMem = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP hbmOld = (HBITMAP)SelectObject(hdcMem, hbmMem);

        FillRect(hdcMem, &rc, g_hDarkBackgroundBrush);
        RECT rcBottom = rc;
        rcBottom.top = rcBottom.bottom - ScalePixels(2);
        FillRect(hdcMem, &rcBottom, g_hDarkInfoBkBrush);

        DrawMenuItems(hdcMem, rc);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, hdcMem, 0, 0, SRCCOPY);

        SelectObject(hdcMem, hbmOld);
        DeleteObject(hbmMem);
        DeleteDC(hdcMem);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    default:
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }
}

void GetMenuBarRect(HWND hWnd, RECT* pRect)
{
    MENUBARINFO mbi = { sizeof(mbi) };
    if (GetMenuBarInfo(hWnd, OBJID_MENU, 0, &mbi))
    {
        *pRect = mbi.rcBar;
        pRect->bottom += 3;
    }
    else
    {
        SetRectEmpty(pRect);
    }
}

HWND DarkTheme::CreateMenuOverlay(HWND hParent)
{
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = MenuOverlayProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = L"MenuOverlay";

    RegisterClassExW(&wc);

    RECT rc;
    GetMenuBarRect(hParent, &rc);

    HWND hOverlay = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW,
        L"MenuOverlay", NULL, WS_POPUP,
        rc.left, rc.top,
        rc.right - rc.left, rc.bottom - rc.top,
        hParent, NULL, GetModuleHandle(NULL), NULL);

    SetLayeredWindowAttributes(hOverlay, 0, 255, LWA_ALPHA);
    return hOverlay;
}

namespace
{
    // UxTheme's menu-bar paint messages and the fields used by their handlers.
    // User32 still owns layout, measurement, and input for the attached menu.
    constexpr UINT DrawMenuBarMessage = 0x0091;  // WM_UAHDRAWMENU
    constexpr UINT DrawMenuBarItemMessage = 0x0092;  // WM_UAHDRAWMENUITEM

    struct MenuBarPaint
    {
        HMENU menu;
        HDC dc;
        DWORD flags;
    };

    struct MenuBarItemPaint
    {
        DRAWITEMSTRUCT item;
        MenuBarPaint bar;
        int position;
    };

    void PaintMenuBarSeparator(HWND hWnd)
    {
        MENUBARINFO info{ sizeof(info) };
        RECT window;
        POINT clientTop{};
        if (!GetMenuBarInfo(hWnd, OBJID_MENU, 0, &info) ||
            !GetWindowRect(hWnd, &window) || !ClientToScreen(hWnd, &clientTop))
            return;

        // Paint the native frame's line just above the client area.
        RECT line{ info.rcBar.left, clientTop.y - 1, info.rcBar.right, clientTop.y };
        OffsetRect(&line, -window.left, -window.top);
        if (HDC dc = GetWindowDC(hWnd))
        {
            FillRect(dc, &line, DarkTheme::g_hDarkInfoBkBrush);
            ReleaseDC(hWnd, dc);
        }
    }

    LRESULT CALLBACK MainMenuBarProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR)
    {
        switch (message)
        {
        case DrawMenuBarMessage:
        {
            const auto* bar = reinterpret_cast<const MenuBarPaint*>(lParam);
            MENUBARINFO info{ sizeof(info) };
            RECT window;
            if (!bar || !bar->dc || bar->menu != GetMenu(hWnd) ||
                !GetMenuBarInfo(hWnd, OBJID_MENU, 0, &info) || !GetWindowRect(hWnd, &window))
                break;

            OffsetRect(&info.rcBar, -window.left, -window.top);
            FillRect(bar->dc, &info.rcBar, DarkTheme::g_hDarkBackgroundBrush);
            return 0;
        }
        case DrawMenuBarItemMessage:
        {
            const auto* draw = reinterpret_cast<const MenuBarItemPaint*>(lParam);
            if (!draw || !draw->bar.dc || draw->bar.menu != GetMenu(hWnd))
                break;

            wchar_t text[256]{};
            const int length = GetMenuStringW(draw->bar.menu, draw->position, text, _countof(text), MF_BYPOSITION);
            const UINT state = draw->item.itemState;
            const bool highlighted = (state & (ODS_HOTLIGHT | ODS_SELECTED)) != 0;
            const bool disabled = (state & (ODS_DISABLED | ODS_GRAYED)) != 0;
            const HDC dc = draw->bar.dc;
            RECT rect = draw->item.rcItem;
            FillRect(dc, &rect, highlighted ? DarkTheme::g_hHighlightBrush : DarkTheme::g_hDarkBackgroundBrush);

            const int oldBkMode = SetBkMode(dc, TRANSPARENT);
            const COLORREF oldTextColor = SetTextColor(dc, disabled ? DarkColors::DisabledText : DarkColors::LightText);
            const UINT flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE |
                ((state & ODS_NOACCEL) ? DT_HIDEPREFIX : 0);
            DrawTextW(dc, text, length, &rect, flags);
            SetTextColor(dc, oldTextColor);
            SetBkMode(dc, oldBkMode);
            return 0;
        }
        case WM_NCPAINT:
        case WM_NCACTIVATE:
        {
            const LRESULT result = DefSubclassProc(hWnd, message, wParam, lParam);
            if ((message == WM_NCPAINT || lParam != -1) && !IsIconic(hWnd))
                PaintMenuBarSeparator(hWnd);
            return result;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(hWnd, MainMenuBarProc, subclassId);
            break;
        }

        return DefSubclassProc(hWnd, message, wParam, lParam);
    }
}

void DarkTheme::InitializeMainMenu(HWND hWnd)
{
    if (!ExtConfigs::EnableDarkMode || !GetMenu(hWnd))
        return;

    if (useNativePopupMenus && IsAppThemed() && SetWindowSubclass(hWnd, MainMenuBarProc, 0, 0))
    {
        DrawMenuBar(hWnd);
        return;
    }

    g_hMainMenu = GetMenu(hWnd);
    EnableOwnerDrawMenu(g_hMainMenu);

    if (g_hMenuOverlay) DestroyWindow(g_hMenuOverlay);
    g_hMenuOverlay = CreateMenuOverlay(hWnd);

    if (g_hMenuOverlay)
    {
        InitMenuItems(g_hMenuOverlay);
        ShowWindow(g_hMenuOverlay, SW_SHOW);
        UpdateWindow(g_hMenuOverlay);
    }
}

void DarkTheme::CleanupMenuOverlay()
{
    if (g_hMenuOverlay)
    {
        DestroyWindow(g_hMenuOverlay);
        g_hMenuOverlay = NULL;
    }
}

void DarkTheme::UpdateMenuOverlayPosition(HWND hWnd)
{
    if (!g_hMenuOverlay) return;

    RECT rc;
    GetMenuBarRect(hWnd, &rc);
    SetWindowPos(g_hMenuOverlay, NULL,
        rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
        SWP_NOZORDER | SWP_NOACTIVATE);

    InvalidateRect(g_hMenuOverlay, NULL, TRUE);
}

HFONT DarkTheme::GetModernDefaultGUIFont()
{
    static HFONT font = NULL;

    if (!font)
    {
        if (!CFinalSunDlg::Instance)
            return (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
        else
            font = (HFONT)SendMessage(CFinalSunDlg::Instance->GetSafeHwnd(), WM_GETFONT, 0, 0);
    }
    return font;
}

// Repaints the dark frame of a subclassed control.
//
// The frame may only be painted on the non-client area. Controls that have no
// non-client area at all - most notably the EDIT and the LISTBOX living inside
// a ComboBox, which SubclassAllControls also subclasses - have their window
// rect equal to their client rect, so painting a frame "around" them would
// paint it on top of their content. That is what made the text of a dark
// ComboBox look clipped by its own border.
static void PaintControlFrame(HWND hWnd)
{
    RECT rcWindow;
    ::GetWindowRect(hWnd, &rcWindow);

    RECT rcClient;
    ::GetClientRect(hWnd, &rcClient);
    ::MapWindowPoints(hWnd, HWND_DESKTOP, reinterpret_cast<LPPOINT>(&rcClient), 2);

    const int frameLeft = rcClient.left - rcWindow.left;
    const int frameTop = rcClient.top - rcWindow.top;
    const int frameRight = rcWindow.right - rcClient.right;
    const int frameBottom = rcWindow.bottom - rcClient.bottom;

    if (frameLeft <= 0 && frameTop <= 0 && frameRight <= 0 && frameBottom <= 0)
        return;

    const int winW = rcWindow.right - rcWindow.left;
    const int winH = rcWindow.bottom - rcWindow.top;
    const int maxCover = DarkTheme::ScalePixels(3);

    // Cover the non-client frame plus one client pixel, so a light border the
    // theme draws on the client edge disappears too - but never more than that.
    auto cover = [maxCover](int frame) -> int
    {
        if (frame <= 0)
            return 0;

        const int wanted = frame + 1;
        return wanted < maxCover ? wanted : maxCover;
    };

    const int coverLeft = cover(frameLeft);
    const int coverTop = cover(frameTop);
    const int coverRight = cover(frameRight);
    const int coverBottom = cover(frameBottom);

    HDC hdc = ::GetWindowDC(hWnd);
    if (!hdc)
        return;

    // Use the themed edit border where the window only has a simple client edge.
    // Leave scrollbar frames and app-specific controls on their existing path.
    wchar_t className[32]{};
    GetClassNameW(hWnd, className, _countof(className));
    const auto style = GetWindowLongPtr(hWnd, GWL_STYLE);
    const auto exStyle = GetWindowLongPtr(hWnd, GWL_EXSTYLE);
    if (_wcsicmp(className, WC_EDITW) == 0 && ((style & WS_BORDER) || (exStyle & WS_EX_CLIENTEDGE)) &&
        !(style & (WS_HSCROLL | WS_VSCROLL)))
    {
        if (HTHEME theme = OpenNativeDarkControlTheme(L"DarkMode_DarkTheme::Edit"))
        {
            bool drawn = false;
            if (IsThemePartDefined(theme, EP_EDITBORDER_NOSCROLL, 0))
            {
                const int state = !IsWindowEnabled(hWnd) ? EPSN_DISABLED :
                    GetFocus() == hWnd ? EPSN_FOCUSED : EPSN_NORMAL;
                if (const int saved = SaveDC(hdc))
                {
                    const RECT border{ 0, 0, winW, winH };
                    if (ExcludeClipRect(hdc, frameLeft, frameTop, winW - frameRight, winH - frameBottom) != ERROR)
                    {
                        // Rounded theme corners blend with the pixels already in the DC.
                        FillRect(hdc, &border, DarkTheme::g_hDarkBackgroundBrush);
                        drawn = SUCCEEDED(DrawThemeBackground(theme, hdc, EP_EDITBORDER_NOSCROLL, state, &border, nullptr));
                        if (drawn)
                        {
                            SetPixelV(hdc, 0, 0, DarkColors::Background);
                            SetPixelV(hdc, winW - 1, 0, DarkColors::Background);
                            SetPixelV(hdc, 0, winH - 1, DarkColors::Background);
                            SetPixelV(hdc, winW - 1, winH - 1, DarkColors::Background);
                        }
                    }
                    RestoreDC(hdc, saved);
                }
            }
            CloseThemeData(theme);
            if (drawn)
            {
                ReleaseDC(hWnd, hdc);
                return;
            }
        }
    }

    RECT bands[4];
    int bandCount = 0;
    if (coverTop > 0)
        bands[bandCount++] = { 0, 0, winW, coverTop };
    if (coverBottom > 0)
        bands[bandCount++] = { 0, winH - coverBottom, winW, winH };
    if (coverLeft > 0)
        bands[bandCount++] = { 0, coverTop, coverLeft, winH - coverBottom };
    if (coverRight > 0)
        bands[bandCount++] = { winW - coverRight, coverTop, winW, winH - coverBottom };

    for (int i = 0; i < bandCount; ++i)
        ::FillRect(hdc, &bands[i], DarkTheme::g_hDarkBackgroundBrush);

    HPEN hOldPen = (HPEN)::SelectObject(hdc, DarkTheme::g_hBorderPen);

    if (frameTop > 0)
    {
        ::MoveToEx(hdc, 0, 0, NULL);
        ::LineTo(hdc, winW, 0);
    }
    if (frameBottom > 0)
    {
        ::MoveToEx(hdc, 0, winH - 1, NULL);
        ::LineTo(hdc, winW, winH - 1);
    }
    if (frameLeft > 0)
    {
        ::MoveToEx(hdc, 0, 0, NULL);
        ::LineTo(hdc, 0, winH);
    }
    if (frameRight > 0)
    {
        ::MoveToEx(hdc, winW - 1, 0, NULL);
        ::LineTo(hdc, winW - 1, winH);
    }

    ::SelectObject(hdc, hOldPen);
    ::ReleaseDC(hWnd, hdc);
}

void DarkTheme::DrawComboBoxArrow(HDC hdc, RECT rcButton, bool enabled)
{
    FillRect(hdc, &rcButton, enabled ? g_hHighlightBrush : g_hDarkMenuBrush);

    HPEN hPen = CreatePen(PS_SOLID, ScalePixels(1), enabled ? DarkColors::RadioFill : DarkColors::DisabledText);
    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);

    int centerX = rcButton.left + (rcButton.right - rcButton.left) / 2;
    int centerY = rcButton.top + (rcButton.bottom - rcButton.top) / 2;

    int arrowSize = ScalePixels(4);
    for (int i = 0; i < arrowSize; i++)
    {
        MoveToEx(hdc, centerX - i, centerY + arrowSize / 2 - i, NULL);
        LineTo(hdc, centerX + i + 1, centerY + arrowSize / 2 - i);
    }

    SelectObject(hdc, hOldPen);
    DeleteObject(hPen);
}

static constexpr wchar_t NativeDarkComboTheme[] = L"FA2sp_NativeDarkComboTheme";

static bool CanUseNativeComboFrame(HWND combo, bool virtualCombo)
{
    const LONG_PTR style = GetWindowLongPtr(combo, GWL_STYLE);
    const LONG_PTR type = style & CBS_DROPDOWNLIST;
    // The virtual editable combo owns its list rows and edit colors, while the
    // stock combo still owns the frame and drop button.
    if (virtualCombo)
        return type == CBS_DROPDOWN;

    return (type == CBS_DROPDOWN || type == CBS_DROPDOWNLIST) &&
        !(style & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE));
}

static void TryApplyNativeComboTheme(HWND combo, bool virtualCombo)
{
    if (GetPropW(combo, NativeDarkComboTheme) || !CanUseNativeComboFrame(combo, virtualCombo))
        return;

    struct ComboTheme
    {
        const wchar_t* themeClass;
        const wchar_t* subApp;
    };
    // The file-dialog variant has a much brighter idle outline on newer Windows.
    static constexpr ComboTheme themes[] = {
        { L"DarkMode_DarkTheme::ComboBox", L"DarkMode_DarkTheme" },
        { L"DarkMode_CFD::ComboBox", L"DarkMode_CFD" },
    };
    for (const auto& entry : themes)
    {
        HTHEME theme = OpenNativeDarkControlTheme(entry.themeClass);
        if (!theme)
            continue;

        const bool supported = HasLightThemeText(theme, CP_READONLY, CBRO_NORMAL) &&
            IsThemePartDefined(theme, CP_BORDER, 0) &&
            IsThemePartDefined(theme, CP_DROPDOWNBUTTONRIGHT, 0);
        CloseThemeData(theme);
        if (!supported)
            continue;

        if (!SetPropW(combo, NativeDarkComboTheme, reinterpret_cast<HANDLE>(1)))
            return;
        if (SUCCEEDED(SetWindowTheme(combo, entry.subApp, nullptr)))
            return;

        RemovePropW(combo, NativeDarkComboTheme);
    }
}

LRESULT CALLBACK DarkTheme::ComboBoxSubclassProcA(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    WNDPROC originalProc = (WNDPROC)GetPropW(hWnd, PROP_ORIGINAL_WNDPROC);
    if (!originalProc)
        return DefWindowProcA(hWnd, uMsg, wParam, lParam);

    // A virtual combo may be painted before its item model has registered.
    // Frame eligibility was already checked when setting the window property.
    const bool nativeFrame = GetPropW(hWnd, NativeDarkComboTheme) != nullptr;
    switch (uMsg)
    {
    case WM_THEMECHANGED:
    {
        // Reapplying the native theme selects all text in a populated edit,
        // even when another control has focus. Keep its previous selection.
        if (!nativeFrame || (GetWindowLongPtr(hWnd, GWL_STYLE) & CBS_DROPDOWNLIST) != CBS_DROPDOWN)
            break;

        COMBOBOXINFO info = { sizeof(info) };
        const HWND focus = GetFocus();
        if (!GetComboBoxInfo(hWnd, &info) || !info.hwndItem || focus == hWnd || focus == info.hwndItem)
            break;

        DWORD start = 0, end = 0;
        SendMessage(info.hwndItem, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        const LRESULT result = CallWindowProcA(originalProc, hWnd, uMsg, wParam, lParam);
        SendMessage(info.hwndItem, EM_SETSEL, start, end);
        return result;
    }

    case WM_PAINT:
    {
        if (nativeFrame)
            break;

        LONG style = GetWindowLongA(hWnd, GWL_STYLE);
        BOOL bDropdownList = (style & CBS_DROPDOWNLIST) == CBS_DROPDOWNLIST;

        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        // Ask the control for the real item/button rectangles instead of
        // guessing them (SM_CXVSCROLL does not match the themed metrics), so
        // the frame and the arrow button never overlap the item area.
        bool hasItemRect = false;
        COMBOBOXINFO cbi = { sizeof(cbi) };
        RECT rcItem = rc;
        RECT rcButton = { rc.right - GetSystemMetrics(SM_CXVSCROLL), rc.top, rc.right, rc.bottom };
        if (GetComboBoxInfo(hWnd, &cbi))
        {
            if (!IsRectEmpty(&cbi.rcItem))
            {
                rcItem = cbi.rcItem;
                hasItemRect = true;
            }
            if (!IsRectEmpty(&cbi.rcButton))
                rcButton = cbi.rcButton;
        }

        if (bDropdownList)
        {
            int idx = (int)SendMessageA(hWnd, CB_GETCURSEL, 0, 0);
            if (idx >= 0)
            {
                char text[512] = { 0 };
                SendMessageA(hWnd, CB_GETLBTEXT, idx, (LPARAM)text);

                RECT rcText = rcItem;
                rcText.left += ScalePixels(5);

                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, IsWindowEnabled(hWnd) ? DarkColors::LightText : DarkColors::DisabledText);

                HFONT hFont = GetModernDefaultGUIFont();
                HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
                DrawTextA(hdc, text, -1, &rcText, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
                SelectObject(hdc, hOldFont);
            }
        }

        // The child edit owns the item area - keep the frame and the arrow
        // button out of it, otherwise they end up painted over its text.
        int savedDC = SaveDC(hdc);
        if (hasItemRect && !bDropdownList)
            ExcludeClipRect(hdc, rcItem.left, rcItem.top, rcItem.right, rcItem.bottom);

        HPEN hOldPen = (HPEN)SelectObject(hdc, g_hBorderPen);
        HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
        DrawComboBoxArrow(hdc, rcButton, IsWindowEnabled(hWnd));
        SelectObject(hdc, hOldPen);
        SelectObject(hdc, hOldBrush);

        RestoreDC(hdc, savedDC);

        EndPaint(hWnd, &ps);
        return TRUE;
    }

    case WM_ERASEBKGND:
    {
        if (nativeFrame)
            break;

        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, g_hDisabledBgBrush);
        return TRUE;
    }

    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
        COLORREF vcbTextColor = VirtualComboBoxEx::GetCurEditTextColor(hWnd);
        if (vcbTextColor != CLR_INVALID)
            SetTextColor(hdc, vcbTextColor);
        else
            SetTextColor(hdc, IsWindowEnabled(hWnd) ? RGB(255, 255, 255) : RGB(128, 128, 128));
        SetBkMode(hdc, TRANSPARENT);
        return (LRESULT)g_hDarkControlBrush;
    }

    case WM_CTLCOLORLISTBOX:
    {
        HDC hdc = (HDC)wParam;
        HWND hComboLBox = (HWND)lParam;
        SetTextColor(hdc, IsWindowEnabled(hWnd) ? RGB(255, 255, 255) : RGB(128, 128, 128));
        SetBkMode(hdc, TRANSPARENT);
        // The combo's theme does not cover its separate drop list scrollbar.
        if (hComboLBox && !GetPropW(hComboLBox, L"DarkThemeApplied"))
        {
            SetWindowTheme(hComboLBox, L"DarkMode_Explorer", NULL);
            SetPropW(hComboLBox, L"DarkThemeApplied", (HANDLE)1);
        }
        return (LRESULT)g_hDarkControlBrush;
    }

    case WM_NCDESTROY:
    {
        DarkTheme::DetachFromComboBox(hWnd);
        break;
    }
    }
    return CallWindowProcA(originalProc, hWnd, uMsg, wParam, lParam);
}

BOOL DarkTheme::AttachToComboBox(HWND hWndCombo, bool virtualCombo)
{
    if (!hWndCombo || !IsWindow(hWndCombo))
        return FALSE;

    if (GetPropW(hWndCombo, PROP_ORIGINAL_WNDPROC))
    {
        TryApplyNativeComboTheme(hWndCombo, virtualCombo);
        return TRUE;
    }

    WNDPROC originalProc = (WNDPROC)GetWindowLongPtrA(hWndCombo, GWLP_WNDPROC);
    if (!originalProc)
        return FALSE;

    if (!SetPropW(hWndCombo, PROP_ORIGINAL_WNDPROC, (HANDLE)originalProc))
        return FALSE;

    SetWindowLongPtrA(hWndCombo, GWLP_WNDPROC, (LONG_PTR)ComboBoxSubclassProcA);
    TryApplyNativeComboTheme(hWndCombo, virtualCombo);

    InvalidateRect(hWndCombo, NULL, TRUE);
    return TRUE;
}

void DarkTheme::DetachFromComboBox(HWND hWndCombo)
{
    if (!hWndCombo || !IsWindow(hWndCombo))
        return;

    WNDPROC originalProc = (WNDPROC)GetPropW(hWndCombo, PROP_ORIGINAL_WNDPROC);
    if (originalProc)
    {
        SetWindowLongPtrA(hWndCombo, GWLP_WNDPROC, (LONG_PTR)originalProc);
        RemovePropW(hWndCombo, PROP_ORIGINAL_WNDPROC);
        RemovePropW(hWndCombo, NativeDarkComboTheme);
    }
}

LRESULT CALLBACK DarkTheme::EditSubclassProc(
    HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    switch (uMsg)
    {
    case WM_NCPAINT:
    {
        if (GetPropW(hWnd, L"LuaDialog_LabelEdit"))
        {
            return 0;
        }
        DefWindowProc(hWnd, uMsg, wParam, lParam);
        // Only paints the non-client area; controls without one (such as the
        // EDIT inside a ComboBox) are left untouched so their text survives.
        PaintControlFrame(hWnd);

        return 0;
    }
    case WM_ERASEBKGND:
    {
        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
    
        FillRect(hdc, &rc, g_hDarkBackgroundBrush);
    
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
    
        SetTextColor(hdc, DarkColors::LightText);
        SetBkMode(hdc, TRANSPARENT);
    
        return (LRESULT)g_hDisabledBgBrush;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hWnd, EditSubclassProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK DarkTheme::StaticSubclassProc(
    HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    switch (uMsg)
    {
    case WM_NCPAINT:
    {
        LONG_PTR style = GetWindowLongPtr(hWnd, GWL_STYLE);
        LONG_PTR exstyle = GetWindowLongPtr(hWnd, GWL_EXSTYLE);

        bool shouldDrawBorder = false;

        if (style & WS_BORDER) {
            shouldDrawBorder = true;
        }
        else if (style & SS_SUNKEN) {
            shouldDrawBorder = true;
        }
        else if (style & SS_ETCHEDHORZ) {
            shouldDrawBorder = true;
        }
        else if (style & SS_ETCHEDVERT) {
            shouldDrawBorder = true;
        }
        else if ((style & SS_TYPEMASK) == SS_BLACKFRAME ||
            (style & SS_TYPEMASK) == SS_GRAYFRAME ||
            (style & SS_TYPEMASK) == SS_WHITEFRAME) {
            shouldDrawBorder = true;
        }

        if (!shouldDrawBorder)
        {
            return DefSubclassProc(hWnd, uMsg, wParam, lParam);
        }

        DefWindowProc(hWnd, uMsg, wParam, lParam);
        PaintControlFrame(hWnd);

        return 0;
    }
    case WM_ERASEBKGND:
    {
        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
    
        FillRect(hdc, &rc, g_hDarkBackgroundBrush);
    
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
    
        SetTextColor(hdc, DarkColors::LightText);
        SetBkMode(hdc, TRANSPARENT);
    
        return (LRESULT)g_hDisabledBgBrush;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hWnd, StaticSubclassProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

void DarkTheme::DrawCheckMark(HDC hdc, RECT rc)
{
    int h = rc.bottom - rc.top;
    int w = rc.right - rc.left;

    RECT fillRc = rc;

    HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, g_hCheckFillBrush);
    HPEN hOldPen = (HPEN)SelectObject(hdc, GetStockObject(NULL_PEN));

    RoundRect(hdc, fillRc.left, fillRc.top, fillRc.right + 1, fillRc.bottom + 1, ScalePixels(4), ScalePixels(4));

    SelectObject(hdc, hOldBrush);
    SelectObject(hdc, hOldPen);

    POINT p1 = { rc.left + w / 6, (rc.top + rc.bottom) / 2 };
    POINT p2 = { rc.left + w / 2 - 1, rc.bottom - h / 5 };
    POINT p3 = { rc.right - w / 6, rc.top + h / 6 };

    HPEN hPen = CreatePen(PS_SOLID, std::max(1, h / 8), DarkColors::RadioFill);
    HPEN hOld = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hOldBrush2 = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

    MoveToEx(hdc, p1.x, p1.y, NULL);
    LineTo(hdc, p2.x, p2.y);
    LineTo(hdc, p3.x, p3.y);

    SelectObject(hdc, hOldBrush2);
    SelectObject(hdc, hOld);
    DeleteObject(hPen);
}

void DarkTheme::SubclassDarkButton(HWND hwndButton)
{
    DWORD_PTR existingState = 0;
    if (!hwndButton || GetWindowSubclass(hwndButton, DarkButtonSubclassProc, 1, &existingState))
        return;

    DarkBtnState* state = new DarkBtnState{};
    if (!SetWindowSubclass(hwndButton, DarkButtonSubclassProc, 1, reinterpret_cast<DWORD_PTR>(state)))
    {
        delete state;
    }
}

void DarkTheme::SubclassDarkGroupBox(HWND hwndButton)
{
    if (!hwndButton) return;

    SetWindowSubclass(hwndButton, DarkGroupBoxclassProc, 0, 0);
}

void DarkTheme::UnsubclassDarkButton(HWND hwndButton)
{
    DWORD_PTR refData = 0;
    if (GetWindowSubclass(hwndButton, DarkButtonSubclassProc, 1, &refData) &&
        RemoveWindowSubclass(hwndButton, DarkButtonSubclassProc, 1))
        delete reinterpret_cast<DarkBtnState*>(refData);
}

LRESULT CALLBACK DarkTheme::DarkButtonSubclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    DarkBtnState* state = reinterpret_cast<DarkBtnState*>(dwRefData);

    switch (uMsg)
    {
    case WM_NCDESTROY:
    {
        RemoveWindowSubclass(hwnd, DarkButtonSubclassProc, uIdSubclass);
        if (state) { delete state; }
        return DefSubclassProc(hwnd, uMsg, wParam, lParam);
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
    {
        if (state && !state->tracking)
        {
            TRACKMOUSEEVENT tme = { sizeof(tme) };
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            state->tracking = true;
        }

        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rc; GetClientRect(hwnd, &rc);
        bool hover = PtInRect(&rc, pt) != 0;
        if (state && hover != state->hover)
        {
            state->hover = hover;
            InvalidateRect(hwnd, NULL, TRUE);
        }
        break;
    }
    case WM_MOUSELEAVE:
    {
        if (state)
        {
            state->tracking = false;
            if (state->hover)
            {
                state->hover = false;
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        break;
    }

    case BM_SETCHECK:
    case BM_CLICK:
    case BM_SETSTATE:
    {
        LRESULT res = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return res;
    }

    case WM_ENABLE:
    {
        LRESULT res = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return res;
    }

    case WM_LBUTTONUP:
    {
        LRESULT res = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return res;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rcClient; GetClientRect(hwnd, &rcClient);
        int w = rcClient.right - rcClient.left;
        int h = rcClient.bottom - rcClient.top;

        HDC hdcMem = CreateCompatibleDC(hdc);
        HBITMAP hbmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP hbmpOld = (HBITMAP)SelectObject(hdcMem, hbmp);

        FillRect(hdcMem, &rcClient, g_hBtnBgBrush);

        BOOL enabled = IsWindowEnabled(hwnd);

        wchar_t textBuf[256] = {};
        GetWindowTextW(hwnd, textBuf, _countof(textBuf));

        LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
        UINT type = style & BS_TYPEMASK;

        bool isCheckbox = (type == BS_CHECKBOX) || (type == BS_AUTOCHECKBOX) ||
            (type == BS_3STATE) || (type == BS_AUTO3STATE);
        bool isRadio = (type == BS_RADIOBUTTON) || (type == BS_AUTORADIOBUTTON);
        bool isGroupBox = (type == BS_GROUPBOX);

        int checked = (int)SendMessage(hwnd, BM_GETCHECK, 0, 0);

        int glyphSize = ScalePixels(12);
        RECT glyphRc = { 0, 0, 0, 0 };

        if (isCheckbox)
        {
            glyphSize = ScalePixels(12);
            glyphRc = { ScalePixels(2), (h - glyphSize) / 2, ScalePixels(2) + glyphSize, (h - glyphSize) / 2 + glyphSize };

            HPEN hOldPen = (HPEN)SelectObject(hdcMem, (state && state->hover) ? g_hHoverBorderPen : g_hCheckBorderPen);
            HBRUSH hOldBrush = (HBRUSH)SelectObject(hdcMem, GetStockObject(NULL_BRUSH));

            if (checked == BST_CHECKED)
                DrawCheckMark(hdcMem, glyphRc);

            RoundRect(hdcMem, glyphRc.left, glyphRc.top, glyphRc.right, glyphRc.bottom, ScalePixels(4), ScalePixels(4));

            SelectObject(hdcMem, hOldBrush);
            SelectObject(hdcMem, hOldPen);
        }
        else if (isRadio)
        {
            glyphSize = GetScaledGlyphSize();
            glyphRc = { ScalePixels(2), (h - glyphSize) / 2, ScalePixels(2) + glyphSize, (h - glyphSize) / 2 + glyphSize };

            int radioBaseID = checked == BST_CHECKED ? 
                ((state && state->hover) ? 1031 : 1029) : ((state && state->hover) ? 1032 : 1030);
            int radioResID = GetBitmapResourceForSize(radioBaseID, glyphSize);
            HBITMAP hBmp = (HBITMAP)LoadImage(static_cast<HINSTANCE>(FA2sp::hInstance),
                MAKEINTRESOURCE(radioResID),
                IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
            if (hBmp)
            {
                HDC hBmpDC = CreateCompatibleDC(hdc);
                HBITMAP hOldBmp = (HBITMAP)SelectObject(hBmpDC, hBmp);

                BITMAP bm;
                GetObject(hBmp, sizeof(bm), &bm);

                TransparentBlt(
                    hdcMem,  
                    glyphRc.left, glyphRc.top,
                    bm.bmWidth, bm.bmHeight,
                    hBmpDC, 0, 0, bm.bmWidth, bm.bmHeight,
                    DarkColors::Background);

                SelectObject(hBmpDC, hOldBmp);
                DeleteDC(hBmpDC);
                DeleteObject(hBmp);
            }
        }

        RECT textRc = { glyphRc.right + ScalePixels(3), 0, w - ScalePixels(3), h };
        SetBkMode(hdcMem, TRANSPARENT);
        SetTextColor(hdcMem, enabled ? DarkColors::TextColor : DarkColors::DisabledTextColor);
        HFONT hFont = (HFONT)GetModernDefaultGUIFont();
        HFONT hOldFont = (HFONT)SelectObject(hdcMem, hFont);

        UINT dtFlags;
        if (style & BS_MULTILINE)
        {
            dtFlags = DT_LEFT | DT_WORDBREAK; 

            RECT calcRc = textRc;
            DrawTextW(hdcMem, textBuf, -1, &calcRc, dtFlags | DT_CALCRECT);

            int textHeight = calcRc.bottom - calcRc.top;
            int yOffset = std::max(0, (h - textHeight) / 2);
            OffsetRect(&textRc, 0, yOffset);
        }
        else
        {
            dtFlags = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
        }

        DrawTextW(hdcMem, textBuf, -1, &textRc, dtFlags);
        SelectObject(hdcMem, hOldFont);

        BitBlt(hdc, 0, 0, w, h, hdcMem, 0, 0, SRCCOPY);
        SelectObject(hdcMem, hbmpOld);
        DeleteObject(hbmp);
        DeleteDC(hdcMem);

        EndPaint(hwnd, &ps);
        return 0;
    }

    default:
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK DarkTheme::DarkGroupBoxclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    switch (uMsg)
    {
    case WM_ERASEBKGND:
        return TRUE;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rcClient; GetClientRect(hwnd, &rcClient);

        BOOL enabled = IsWindowEnabled(hwnd);

        wchar_t textBuf[256] = {};
        GetWindowTextW(hwnd, textBuf, _countof(textBuf));

        RECT textRc = rcClient;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, enabled ? DarkColors::TextColor : DarkColors::DisabledTextColor);

        HFONT hFont = (HFONT)GetModernDefaultGUIFont();
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

        DrawTextW(hdc, textBuf, -1, &textRc, DT_CALCRECT | DT_SINGLELINE);
        int textHeight = textRc.bottom - textRc.top;
        textRc.left += ScalePixels(8);
        textRc.right += ScalePixels(8);

        HPEN hOldPen = (HPEN)SelectObject(hdc, g_hGroupBoxBorderPen);
        HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

        int y = textHeight / 2;
        MoveToEx(hdc, 0, y, NULL);
        LineTo(hdc, textRc.left - ScalePixels(2), y);
        MoveToEx(hdc, textRc.right + ScalePixels(2), y, NULL);
        LineTo(hdc, rcClient.right, y);
        LineTo(hdc, rcClient.right, rcClient.bottom);
        LineTo(hdc, 0, rcClient.bottom);
        LineTo(hdc, 0, y);

        DrawTextW(hdc, textBuf, -1, &textRc, DT_SINGLELINE | DT_LEFT | DT_TOP);

        SelectObject(hdc, hOldBrush);
        SelectObject(hdc, hOldPen);
        SelectObject(hdc, hOldFont);

        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK DarkTheme::DarkStatusBarProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
    UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    switch (uMsg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rcClient;
        GetClientRect(hwnd, &rcClient);

        FillRect(hdc, &rcClient, g_hDarkBackgroundBrush);

        int partCount = (int)SendMessage(hwnd, SB_GETPARTS, 0, 0);

        HFONT hFont = (HFONT)GetModernDefaultGUIFont();
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, IsWindowEnabled(hwnd) ? DarkColors::LightText : DarkColors::DisabledText);

        for (int i = 0; i < partCount; i++)
        {
            RECT rcPart{};
            SendMessage(hwnd, SB_GETRECT, i, (LPARAM)&rcPart);

            if (i < partCount - 1)
            {
                HPEN hOldPen = (HPEN)SelectObject(hdc, g_hBorderPen);
                MoveToEx(hdc, rcPart.right - ScalePixels(1), rcPart.top + ScalePixels(2), NULL);
                LineTo(hdc, rcPart.right - ScalePixels(1), rcPart.bottom - ScalePixels(2));
                SelectObject(hdc, hOldPen);
            }

            char buf[512] = {};
            SendMessage(hwnd, SB_GETTEXT, i, (LPARAM)buf);

            UINT dtFlags = DT_SINGLELINE | DT_VCENTER;

            if (i == partCount - 1)
                dtFlags |= DT_RIGHT;
            else
                dtFlags |= DT_LEFT;

            DrawText(hdc, buf, -1, &rcPart, dtFlags);
        }

        SelectObject(hdc, hOldFont);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, DarkStatusBarProc, uIdSubclass);
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void DarkTheme::SubclassAllControls(HWND hWndParent)
{
    if (!ExtConfigs::EnableDarkMode)
        return;

    HWND hWndChild = NULL;
    while ((hWndChild = FindWindowExA(hWndParent, hWndChild, "ComboBox", NULL)) != NULL)
    {
        DarkTheme::AttachToComboBox(hWndChild);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, WC_EDIT, NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, WC_LISTBOX, NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }
    
    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, "RichEdit", NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }
    
    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, "Scintilla", NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }
    
    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, WC_STATIC, NULL)) != NULL)
    {
        if (GetPropW(hWndParent, L"IS_CHOOSECOLOR"))
            break;
        SetWindowSubclass(hWndChild, StaticSubclassProc, 0, 0);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, "SysListView32", NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, "AfxFrameOrView42s", NULL)) != NULL)
    {
        SetWindowSubclass(hWndChild, EditSubclassProc, 0, 0);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, "msctls_statusbar32", NULL)) != NULL)
    {
        if (ApplyNativeControlTheme(hWndChild))
            RemoveWindowSubclass(hWndChild, DarkStatusBarProc, 1);
        else
            SetWindowSubclass(hWndChild, DarkStatusBarProc, 1, 0);
    }

    hWndChild = NULL;
    while ((hWndChild = FindWindowEx(hWndParent, hWndChild, NULL, NULL)) != NULL)
    {
        SubclassAllControls(hWndChild);
    }
}

static thread_local bool showingFileDialog = false;

static bool IsNativeFileDialogWindow(HWND hWnd)
{
    if (!showingFileDialog)
        return false;

    // The Shell requests colors inside WM_INITDIALOG, before the picker has
    // populated its child windows. Its autocomplete popup has a separate root.
    const HWND root = GetAncestor(hWnd, GA_ROOT);
    const auto module = reinterpret_cast<HMODULE>(GetWindowLongPtrW(root, GWLP_HINSTANCE));
    return module && (module == GetModuleHandleW(L"comdlg32.dll") ||
                      module == GetModuleHandleW(L"shell32.dll"));
}

LRESULT DarkTheme::GenericWindowProcA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    if (!ExtConfigs::EnableDarkMode)
        return FALSE;

    if (CFinalSunDlg::Instance
        && hWnd == CFinalSunDlg::Instance->GetSafeHwnd())
    {
        switch (Msg)
        {
        case WM_MOVE:
        case WM_SIZE:
            DarkTheme::UpdateMenuOverlayPosition(hWnd);
        }
    }

    if (!useNativePopupMenus)
    {
        LRESULT menuResult = HandleMenuMessages(hWnd, Msg, wParam, lParam);
        if (menuResult != 0)
            return menuResult;
    }

    if (Msg == WM_ERASEBKGND)
    {
        HDC hdc = (HDC)wParam;
        RECT rc;
        ::GetClientRect(hWnd, &rc);
        ::FillRect(hdc, &rc, g_hDarkBackgroundBrush);

        return TRUE;
    }
    else if (Msg == WM_PAINT)
    {
        if (GetPropW(hWnd, L"IS_MESSAGEBOX"))
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            RECT rc;
            GetClientRect(hWnd, &rc);
            FillRect(hdc, &rc, g_hDarkBackgroundBrush);
            EndPaint(hWnd, &ps);
        }
    }
    else if (Msg >= WM_CTLCOLORMSGBOX && Msg <= WM_CTLCOLORSTATIC)
    {
        HDC hdc = (HDC)wParam;
        SetBkMode(hdc, TRANSPARENT);
        SetBkColor(hdc, DarkColors::Background);
        SetTextColor(hdc, DarkColors::LightText);
        return (LRESULT)g_hDarkBackgroundBrush;
    }
    else if (Msg == WM_NOTIFY)
    {
        LPNMHDR pNMHDR = (LPNMHDR)lParam;
        if (pNMHDR->code == NM_CUSTOMDRAW)
            return HandleCustomDraw(lParam);
    }
    else if (Msg == WM_CTLCOLOR)
    {
        return (HRESULT)GetStockObject(DKGRAY_BRUSH);
    }
    return FALSE;
}

void DarkTheme::InitDialogOptions(HWND hWnd)
{
    if (ExtConfigs::EnableDarkMode)
    {
        WCHAR className[32] = {};
        GetClassNameW(hWnd, className, 32);
        if (wcscmp(className, L"#32770") == 0)
        {
            for (int i = IDOK; i <= IDCONTINUE; ++i)
            {
                if (GetDlgItem(hWnd, i))
                {
                    HMODULE hMod = (HMODULE)GetWindowLongPtrW(hWnd, GWLP_HINSTANCE);
                    if (hMod != NULL)
                    {
                        wchar_t modPath[MAX_PATH];
                        if (GetModuleFileNameW(hMod, modPath, _countof(modPath)) != 0)
                        {
                            // CHOOSECOLOR dialog
                            if (wcsstr(modPath, L"comdlg32") != nullptr || wcsstr(modPath, L"comdlg32.dll") != nullptr)
                            {
                                SetPropW(hWnd, L"IS_CHOOSECOLOR", (HANDLE)1);
                                break;
                            }
                        }
                    }
                    SetPropW(hWnd, L"IS_MESSAGEBOX", (HANDLE)1);
                    break;
                }
            }
        }
        SetDarkTheme(hWnd);
        SubclassAllControls(hWnd);
    }
    HWND mapValidatorList = ::GetDlgItem(hWnd, 1357);
    HWND mapValidatorText = ::GetDlgItem(hWnd, 1358);
    if (mapValidatorList && mapValidatorText)
    {
        LVCOLUMN col = { 0 };
        col.mask = LVCF_WIDTH;
        col.cx = 800;
        ListView_InsertColumn(mapValidatorList, 0, &col);
    }
    Translations::TranslateDialog(hWnd);
}

LRESULT WINAPI DarkTheme::MyDefWindowProcA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    if (IsNativeFileDialogWindow(hWnd))
        return ::DefWindowProcA(hWnd, Msg, wParam, lParam);

    if (Msg == WM_INITDIALOG)
    {
        LRESULT result = ::DefWindowProcA(hWnd, Msg, wParam, lParam);
        InitDialogOptions(hWnd);
        return result;
    }

    LRESULT result = GenericWindowProcA(hWnd, Msg, wParam, lParam);
    if (result)
        return result;

    return ::DefWindowProcA(hWnd, Msg, wParam, lParam);
}

LRESULT WINAPI DarkTheme::MyCallWindowProcA(
    WNDPROC lpPrevWndFunc,
    HWND hWnd,
    UINT Msg,
    WPARAM wParam,
    LPARAM lParam)
{
    if (IsNativeFileDialogWindow(hWnd))
        return ::CallWindowProcA(lpPrevWndFunc, hWnd, Msg, wParam, lParam);

    if (Msg == WM_INITDIALOG)
    {
        LRESULT result = ::CallWindowProcA(lpPrevWndFunc, hWnd, Msg, wParam, lParam);
        InitDialogOptions(hWnd);
        return result;
    }

    LRESULT result = GenericWindowProcA(hWnd, Msg, wParam, lParam);
    if (result)
        return result;

    return ::CallWindowProcA(lpPrevWndFunc, hWnd, Msg, wParam, lParam);
}

int DarkTheme::MyLoadStringA(HINSTANCE hInstance, UINT uID, LPSTR lpBuffer, int cchBufferMax)
{
    int len = ::LoadStringA(hInstance, uID, lpBuffer, cchBufferMax);

    auto it = Translations::StringTable.find(uID);
    if (it != Translations::StringTable.end())
    {
        const std::string& translated = it->second;
        strncpy(lpBuffer, translated.c_str(), cchBufferMax);
        lpBuffer[cchBufferMax - 1] = '\0';

        return (int)translated.size();
    }

    return len;
}

std::string DarkTheme::GetIniPath(const char* iniFile)
{
    char path[MAX_PATH] = { 0 };
    GetModuleFileName(NULL, path, MAX_PATH);
    std::string iniPath(path);
    size_t pos = iniPath.find_last_of("\\/");
    if (pos != std::string::npos)
        iniPath = iniPath.substr(0, pos + 1);
    iniPath += iniFile;
    return iniPath;
}

std::string DarkTheme::ReadIniString(const char* iniFile, const std::string& section, const std::string& key, const std::string& defaultValue)
{
    std::string iniPath = GetIniPath(iniFile);
    char buffer[512] = { 0 };
    GetPrivateProfileString(section.c_str(), key.c_str(), defaultValue.c_str(), buffer, _countof(buffer), iniPath.c_str());
    return std::string(buffer);
}

std::vector<FilterSpecEx> DarkTheme::ConvertFilter(LPCSTR lpstrFilter)
{
    std::vector<FilterSpecEx> filters;
    if (!lpstrFilter) return filters;

    LPCSTR p = lpstrFilter;
    while (*p)
    {
        std::string name = p;
        p += name.size() + 1;
        if (!*p) break;

        std::string pattern = p;
        p += pattern.size() + 1;

        filters.push_back({ STDHelpers::StringToWString(name), STDHelpers::StringToWString(pattern)});
    }
    return filters;
}

BOOL DarkTheme::HandleDialogResult(IFileDialog* pfd, OPENFILENAMEA* ofn, std::vector<COMDLG_FILTERSPEC>* specs, bool isSave)
{
    if (!pfd || !ofn || !ofn->lpstrFile) return FALSE;

    IShellItem* pItem = nullptr;
    if (FAILED(pfd->GetResult(&pItem)) || !pItem) return FALSE;

    PWSTR pszFilePath = nullptr;
    if (FAILED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)) || !pszFilePath)
    {
        pItem->Release();
        return FALSE;
    }

    std::wstring wpath = pszFilePath;
    pItem->Release();
    CoTaskMemFree(pszFilePath);

    if (isSave && specs && !specs->empty())
    {
        size_t dotPos = wpath.find_last_of(L'.');
        size_t slashPos = wpath.find_last_of(L"\\/");

        if (dotPos == std::wstring::npos ||
            (slashPos != std::wstring::npos && dotPos < slashPos))
        {
            UINT idx = 1;
            if (SUCCEEDED(pfd->GetFileTypeIndex(&idx)))
            {
                if (idx == 0) idx = 1;
                if (idx > specs->size()) idx = (UINT)specs->size();
            }

            std::wstring ext = (*specs)[idx - 1].pszSpec;

            size_t star = ext.find(L'*');
            size_t dot = ext.find(L'.', star);
            if (dot != std::wstring::npos)
            {
                size_t end = ext.find_first_of(L";)", dot);
                ext = ext.substr(dot, end - dot);
            }

            if (!ext.empty())
                wpath += ext;
        }
    }

    std::string pathA = STDHelpers::WStringToString(wpath);
    lstrcpynA(ofn->lpstrFile, pathA.c_str(), ofn->nMaxFile);

    return TRUE;
}

BOOL WINAPI DarkTheme::MyGetOpenFileNameA(LPOPENFILENAMEA ofn)
{
    if (!ofn || !ofn->lpstrFile) return FALSE;

    auto veh = VEHGuard(false);

    HRESULT hr = CoInitializeEx(nullptr,
        COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    IFileOpenDialog* pFileOpen = nullptr;
    hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr,
        CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFileOpen));
    if (FAILED(hr)) { if (SUCCEEDED(hr)) CoUninitialize(); return FALSE; }

    DWORD dwOptions;
    pFileOpen->GetOptions(&dwOptions);
    dwOptions |= FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST;
    if (ofn->Flags & OFN_ALLOWMULTISELECT) dwOptions |= FOS_ALLOWMULTISELECT;
    pFileOpen->SetOptions(dwOptions);

    if (ofn->lpstrInitialDir)
    {
        IShellItem* psiFolder = nullptr;
        std::wstring dir = STDHelpers::StringToWString(ofn->lpstrInitialDir);
        if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&psiFolder))))
        {
            pFileOpen->SetDefaultFolder(psiFolder);
            psiFolder->Release();
        }
    }

    if (DarkTheme::b_isSelectingGameFolder)
    {
        DarkTheme::b_isSelectingGameFolder = false;

        ofn->lpstrFilter = "Mix Files (ra2md.mix)\0*.mix\0Executable Files (gamemd.exe)\0*.exe\0All Files (*.*)\0*.*\0";
        ofn->lpstrTitle = "Select File";
    }

    auto filters = ConvertFilter(ofn->lpstrFilter);
    if (!filters.empty())
    {
        std::vector<COMDLG_FILTERSPEC> specs(filters.size());
        for (int i = 0; i < filters.size(); ++i)
        {
            specs[i].pszName = filters[i].name.c_str();
            specs[i].pszSpec = filters[i].pattern.c_str();
        }
        pFileOpen->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
        pFileOpen->SetFileTypeIndex(ofn->nFilterIndex);
    }

    hr = ShowNativeFileDialog(pFileOpen, ofn->hwndOwner);
    if (FAILED(hr)) { pFileOpen->Release(); CoUninitialize(); return FALSE; }

    BOOL ok = HandleDialogResult(pFileOpen, ofn, nullptr, false);
    pFileOpen->Release();
    CoUninitialize();
    return ok;
}

BOOL WINAPI DarkTheme::MyGetSaveFileNameA(LPOPENFILENAMEA ofn)
{
    if (DarkTheme::b_isImportingINI)
    {
        DarkTheme::b_isImportingINI = false;
        return MyGetOpenFileNameA(ofn);
    }

    if (!ofn || !ofn->lpstrFile) return FALSE;

    auto veh = VEHGuard(false);

    HRESULT hr = CoInitializeEx(nullptr,
        COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    IFileSaveDialog* pFileSave = nullptr;
    hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr,
        CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFileSave));
    if (FAILED(hr)) { if (SUCCEEDED(hr)) CoUninitialize(); return FALSE; }

    DWORD dwOptions;
    pFileSave->GetOptions(&dwOptions);
    dwOptions |= FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST;
    pFileSave->SetOptions(dwOptions);

    if (ofn->lpstrFile && ofn->lpstrFile[0])
    {
        std::wstring filename = STDHelpers::StringToWString(ofn->lpstrFile);
        pFileSave->SetFileName(filename.c_str());
    }

    if (ofn->lpstrDefExt)
    {
        std::wstring defExt = STDHelpers::StringToWString(ofn->lpstrDefExt);
        pFileSave->SetDefaultExtension(defExt.c_str());
    }

    if (ofn->lpstrInitialDir)
    {
        IShellItem* psiFolder = nullptr;
        std::wstring dir = STDHelpers::StringToWString(ofn->lpstrInitialDir);
        if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&psiFolder))))
        {
            pFileSave->SetDefaultFolder(psiFolder);
            psiFolder->Release();
        }
    }

    auto filters = ConvertFilter(ofn->lpstrFilter);
    std::vector<COMDLG_FILTERSPEC> specs(filters.size());
    if (!filters.empty())
    {
        for (int i = 0; i < filters.size(); ++i)
        {
            specs[i].pszName = filters[i].name.c_str();
            specs[i].pszSpec = filters[i].pattern.c_str();
        }
        pFileSave->SetFileTypes(static_cast<UINT>(filters.size()), specs.data());
        pFileSave->SetFileTypeIndex(ofn->nFilterIndex);
    }

    hr = ShowNativeFileDialog(pFileSave, ofn->hwndOwner);
    if (FAILED(hr)) { pFileSave->Release(); CoUninitialize(); return FALSE; }

    BOOL ok = HandleDialogResult(pFileSave, ofn, &specs, true);
    pFileSave->Release();
    CoUninitialize();
    return ok;
}

static double GetDouble(std::string value, double nDefault = 0) {
    double ret = 0;
    if (sscanf_s(value.c_str(), "%lf", &ret) == 1)
    {
        if (strchr(value.c_str(), '%%'))
            ret *= 0.01;
        return ret;
    }
    return nDefault;
}

enum class PreferredAppMode { AllowDark = 1, ForceDark = 2, ForceLight = 3 };

static std::optional<PreferredAppMode> ApplyNativeMenuTheme(PreferredAppMode mode)
{
    // Ordinal 135 has a different signature before Windows 10 version 1903.
    if (!FA2sp::WinInfo.IsWindows10OrGreater() || FA2sp::WinInfo.buildNumber < 18362)
        return std::nullopt;

    HMODULE themeModule = GetModuleHandleW(L"uxtheme.dll");
    if (!themeModule)
        return std::nullopt;

    // These optional UxTheme exports select the process theme for native
    // popup menus, including the window's system menu.
    using SetPreferredAppMode = PreferredAppMode(WINAPI*)(PreferredAppMode);
    using FlushMenuThemes = void(WINAPI*)();
    const auto setAppMode = reinterpret_cast<SetPreferredAppMode>(
        GetProcAddress(themeModule, MAKEINTRESOURCEA(135)));
    const auto flushMenuThemes = reinterpret_cast<FlushMenuThemes>(
        GetProcAddress(themeModule, MAKEINTRESOURCEA(136)));
    if (!setAppMode || !flushMenuThemes)
        return std::nullopt;

    const auto previous = setAppMode(mode);
    flushMenuThemes();
    return previous;
}

HRESULT DarkTheme::ShowNativeFileDialog(IFileDialog* dialog, HWND owner)
{
    // Let the picker and its native menus use the system preference for the
    // modal loop. The editor still paints its own windows underneath.
    struct FileDialogScope
    {
        bool nested = std::exchange(showingFileDialog, true);
        std::optional<PreferredAppMode> previous = nested ? std::nullopt :
            ApplyNativeMenuTheme(PreferredAppMode::AllowDark);

        ~FileDialogScope()
        {
            if (previous)
                ApplyNativeMenuTheme(*previous);
            showingFileDialog = nested;
        }
    } scope;

    return dialog->Show(owner);
}

void DarkTheme::ExeStart_DrakThemeHooks()
{
    ExtConfigs::AutoDarkMode = STDHelpers::IsTrue(DarkTheme::ReadIniString("FAData.ini", "ExtConfigs", "AutoDarkMode", "true").c_str());
    ExtConfigs::AutoDarkMode = STDHelpers::IsTrue(DarkTheme::ReadIniString("FinalAlert.ini", "Options",
        "AutoDarkMode", ExtConfigs::AutoDarkMode ? "true" : "false").c_str());
    if (ExtConfigs::AutoDarkMode)
    {
        ExtConfigs::AutoDarkMode_SwitchTimeA =
            GetDouble(DarkTheme::ReadIniString("FAData.ini", "ExtConfigs", "AutoDarkMode.StartTime", "-1.0"), -1.0);
        ExtConfigs::AutoDarkMode_SwitchTimeB =
            GetDouble(DarkTheme::ReadIniString("FAData.ini", "ExtConfigs", "AutoDarkMode.EndTime", "-1.0"), -1.0);
        ExtConfigs::EnableDarkMode = FA2sp::IsDarkMode();
    }
    else
    {
        ExtConfigs::EnableDarkMode_Init = STDHelpers::IsTrue(DarkTheme::ReadIniString("FAData.ini", "ExtConfigs", "EnableDarkMode", "false").c_str());
        ExtConfigs::EnableDarkMode_Init = STDHelpers::IsTrue(DarkTheme::ReadIniString("FinalAlert.ini", "Options",
            "EnableDarkMode", ExtConfigs::EnableDarkMode_Init ? "true" : "false").c_str());
        ExtConfigs::EnableDarkMode = ExtConfigs::EnableDarkMode_Init;
    }

    const auto mode = ExtConfigs::EnableDarkMode ? PreferredAppMode::ForceDark : PreferredAppMode::ForceLight;
    useNativePopupMenus = ApplyNativeMenuTheme(mode).has_value() && ExtConfigs::EnableDarkMode;

    if (ExtConfigs::EnableDarkMode)
    {
        DarkTheme::InitDarkThemeBrushes();
        //RunTime::ResetMemoryContentAt(0x5914C4, DarkTheme::MyFillRect);
        //RunTime::ResetMemoryContentAt(0x591094, DarkTheme::MyPatBlt);
        //RunTime::ResetMemoryContentAt(0x591074, DarkTheme::MyTextOutA);
        RunTime::ResetMemoryContentAt(0x59108C, DarkTheme::MySetBkColor);
        //RunTime::ResetMemoryContentAt(0x5910E0, DarkTheme::MyExtTextOutA);
        RunTime::ResetMemoryContentAt(0x591588, DarkTheme::MyGetSysColor);
        RunTime::ResetMemoryContentAt(0x5913CC, DarkTheme::MyGetSysColorBrush);
        RunTime::ResetMemoryContentAt(0x59107C, DarkTheme::MyGetStockObject);
        //RunTime::ResetMemoryContentAt(0x591070, DarkTheme::MyCreatePen);
        //RunTime::ResetMemoryContentAt(0x591078, DarkTheme::MySetTextColor);
        RunTime::SetJump(0x5636C0, (DWORD)DarkTheme::MyOnEraseBkgnd);
        //RunTime::ResetMemoryContentAt(0x591060, DarkTheme::MySetPixel);
    }
    RunTime::ResetMemoryContentAt(0x591448, DarkTheme::MyDefWindowProcA);
    RunTime::ResetMemoryContentAt(0x591464, DarkTheme::MyCallWindowProcA);
    RunTime::ResetMemoryContentAt(0x5915D4, DarkTheme::MyGetOpenFileNameA);
    RunTime::ResetMemoryContentAt(0x5915DC, DarkTheme::MyGetSaveFileNameA);
    RunTime::ResetMemoryContentAt(0x591364, DarkTheme::MyLoadStringA);
    //RunTime::ResetMemoryContentAt(0x59155C, DarkTheme::MyGetWindowRect);
}
