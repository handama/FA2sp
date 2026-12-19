#include "Body.h"
#include "../CFinalSunDlg/Body.h"
#include "../CFinalSunApp/Body.h"

WNDPROC CMinimapExt::g_pfnOriginalMinimapProc = NULL;
double CMinimapExt::ASPECT_RATIO = 1.0;
int CMinimapExt::InitWidth = 100;
double CMinimapExt::CurrentScale = 1.0;

namespace
{
    constexpr UINT LayoutMessage = WM_APP + 100;
    bool layoutQueued = false;

    void __fastcall MinimapPostNcDestroy(CMinimap* minimap, void*)
    {
        const auto* dialog = CFinalSunDlg::Instance();
        if (dialog && minimap == &dialog->MyViewFrame.Minimap)
        {
            // CMyViewFrame owns the embedded minimap and destroys it as a member.
            return;
        }

        using PostNcDestroyFn = void(__thiscall*)(CMinimap*);
        const auto viewPostNcDestroy = reinterpret_cast<PostNcDestroyFn>(0x558F1D);
        viewPostNcDestroy(minimap);
    }
}

void CMinimapExt::ProgramStartupInit()
{
    RunTime::ResetMemoryContentAt(0x594EF4, &MinimapPostNcDestroy);
}

void CMinimapExt::QueueLayout()
{
    // Loading a map can request several updates in the same message loop turn.
    const HWND minimap = CFinalSunDlg::Instance->MyViewFrame.Minimap.GetSafeHwnd();
    if (minimap && !layoutQueued)
        layoutQueued = ::PostMessage(minimap, LayoutMessage, 0, 0) != FALSE;
}

LRESULT CALLBACK CMinimapExt::MinimapWndProc(
    HWND hWnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (uMsg)
    {
    case LayoutMessage:
    {
        layoutQueued = false;
        const auto& size = CMapData::Instance->Size;
        if (!CFinalSunDlgExt::HasMinimap || !CMapData::Instance->MapWidthPlusHeight
            || size.Width <= 0 || size.Height <= 0)
            return 0;

        InitWidth = size.Width * 2;
        CurrentScale = CFinalSunAppExt::ProgramScaleFactor;
        const int width = static_cast<int>(InitWidth * CurrentScale);
        const int height = static_cast<int>(size.Height * CurrentScale);
        ASPECT_RATIO = static_cast<double>(width) / height;

        // The initial popup has a zero-sized client and frame. Compute its
        // borders from the style so it can be shown in one positioning call.
        RECT frame{ 0, 0, width, height };
        ::AdjustWindowRectEx(&frame, ::GetWindowLong(hWnd, GWL_STYLE), FALSE,
            ::GetWindowLong(hWnd, GWL_EXSTYLE));
        RECT position{};
        ::GetWindowRect(hWnd, &position);
        static bool firstLayout = true;
        if (firstLayout)
            position.top -= height - size.Height;

        const HWND editor = CFinalSunDlg::Instance->GetSafeHwnd();
        UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        if (!::IsIconic(editor))
            flags |= SWP_SHOWWINDOW;
        if (::GetForegroundWindow() != editor)
            flags |= SWP_NOZORDER;

        if (::SetWindowPos(hWnd, HWND_TOP, position.left, position.top,
            frame.right - frame.left, frame.bottom - frame.top, flags))
        {
            firstLayout = false;
            ::RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
        }
        return 0;
    }
    case WM_SIZING:
    {
        RECT* r = (RECT*)lParam;
        UINT edge = (UINT)wParam;

        DWORD style = GetWindowLongPtr(hWnd, GWL_STYLE);
        DWORD exStyle = GetWindowLongPtr(hWnd, GWL_EXSTYLE);
        BOOL hasMenu = ::GetMenu(hWnd) != NULL;

        RECT rcClient = { 0,0,InitWidth,(LONG)(InitWidth / ASPECT_RATIO + 0.5) };
        RECT rcWindow = rcClient;
        AdjustWindowRectEx(&rcWindow, style, hasMenu, exStyle);

        LONG ncW = (rcWindow.right - rcWindow.left) - (rcClient.right - rcClient.left);
        LONG ncH = (rcWindow.bottom - rcWindow.top) - (rcClient.bottom - rcClient.top);

        LONG winW = r->right - r->left;
        LONG winH = r->bottom - r->top;

        LONG clientW = winW - ncW;
        LONG clientH = winH - ncH;

        LONG newClientW = clientW;
        LONG newClientH = clientH;

        if (edge == WMSZ_LEFT || edge == WMSZ_RIGHT)
        {
            newClientH = (LONG)(clientW / ASPECT_RATIO + 0.5);
        }
        else if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM)
        {
            newClientW = (LONG)(clientH * ASPECT_RATIO + 0.5);
        }
        else
        {
            newClientH = (LONG)(clientW / ASPECT_RATIO + 0.5);
        }

        LONG minW = InitWidth / 2;
        LONG maxW = InitWidth * 4;

        if (newClientW < minW)
        {
            newClientW = minW;
            newClientH = (LONG)(newClientW / ASPECT_RATIO + 0.5);
        }

        if (newClientW > maxW)
        {
            newClientW = maxW;
            newClientH = (LONG)(newClientW / ASPECT_RATIO + 0.5);
        }

        LONG newWinW = newClientW + ncW;
        LONG newWinH = newClientH + ncH;

        LONG centerX = (r->left + r->right) / 2;
        LONG centerY = (r->top + r->bottom) / 2;

        if (edge == WMSZ_LEFT || edge == WMSZ_RIGHT)
        {
            r->top = centerY - newWinH / 2;
            r->bottom = r->top + newWinH;
        }

        if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM)
        {
            r->left = centerX - newWinW / 2;
            r->right = r->left + newWinW;
        }

        switch (edge)
        {
        case WMSZ_LEFT:
        case WMSZ_TOPLEFT:
        case WMSZ_BOTTOMLEFT:
            r->left = r->right - newWinW;
            break;

        case WMSZ_RIGHT:
        case WMSZ_TOPRIGHT:
        case WMSZ_BOTTOMRIGHT:
            r->right = r->left + newWinW;
            break;
        }

        switch (edge)
        {
        case WMSZ_TOP:
        case WMSZ_TOPLEFT:
        case WMSZ_TOPRIGHT:
            r->top = r->bottom - newWinH;
            break;

        case WMSZ_BOTTOM:
        case WMSZ_BOTTOMLEFT:
        case WMSZ_BOTTOMRIGHT:
            r->bottom = r->top + newWinH;
            break;
        }

        CurrentScale = (double)newClientW / InitWidth;

        return TRUE;
    }
    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* pMMI = (MINMAXINFO*)lParam;

        if (pMMI && InitWidth > 0)
        {
            DWORD style = GetWindowLongPtr(hWnd, GWL_STYLE);
            DWORD exStyle = GetWindowLongPtr(hWnd, GWL_EXSTYLE);
            BOOL hasMenu = ::GetMenu(hWnd) != NULL;

            RECT rcClient = { 0,0,InitWidth,(LONG)(InitWidth / ASPECT_RATIO + 0.5) };
            RECT rcWindow = rcClient;
            AdjustWindowRectEx(&rcWindow, style, hasMenu, exStyle);

            LONG ncW = (rcWindow.right - rcWindow.left) - (rcClient.right - rcClient.left);
            LONG ncH = (rcWindow.bottom - rcWindow.top) - (rcClient.bottom - rcClient.top);

            LONG minW = InitWidth / 2;
            LONG maxW = InitWidth * 4;

            pMMI->ptMinTrackSize.x = minW + ncW;
            pMMI->ptMinTrackSize.y = (LONG)(minW / ASPECT_RATIO + 0.5) + ncH;

            pMMI->ptMaxTrackSize.x = maxW + ncW;
            pMMI->ptMaxTrackSize.y = (LONG)(maxW / ASPECT_RATIO + 0.5) + ncH;
        }

        break;
    }
    default:
        if (g_pfnOriginalMinimapProc)
            return CallWindowProc(g_pfnOriginalMinimapProc, hWnd, uMsg, wParam, lParam);
        else
            return ::DefWindowProc(hWnd, uMsg, wParam, lParam);
    }

    return ::DefWindowProc(hWnd, uMsg, wParam, lParam);
}