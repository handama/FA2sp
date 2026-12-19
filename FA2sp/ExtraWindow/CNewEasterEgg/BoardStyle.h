#pragma once

#include <algorithm>
#include <windows.h>

namespace BoardStyle
{
    constexpr COLORREF Wood = RGB(220, 200, 160);
    constexpr COLORREF GridLine = RGB(80, 60, 40);
    constexpr COLORREF Notation = RGB(100, 70, 40);
    constexpr COLORREF Ivory = RGB(250, 245, 230);
    constexpr COLORREF Navy = RGB(40, 40, 90);
    constexpr COLORREF LastMove = RGB(255, 190, 138);
    constexpr COLORREF LastOutline = RGB(255, 127, 39);
    constexpr COLORREF Selection = RGB(255, 255, 200);
    constexpr COLORREF SelectionOutline = RGB(200, 150, 0);
    constexpr COLORREF Target = RGB(62, 135, 102);
    constexpr COLORREF TargetOutline = RGB(31, 98, 76);

    inline void DrawCircle(HDC hdc, int cx, int cy, int r, COLORREF fill, COLORREF frame) {
        HBRUSH b = CreateSolidBrush(fill); HBRUSH oldb = (HBRUSH)SelectObject(hdc, b);
        HPEN p = CreatePen(PS_SOLID, 2, frame); HPEN oldp = (HPEN)SelectObject(hdc, p);
        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        SelectObject(hdc, oldb); DeleteObject(b);
        SelectObject(hdc, oldp); DeleteObject(p);
    }

    struct Grid
    {
        int left, top, cell;

        // Count full cells, including the two half-cells beyond the outer
        // intersections on a Gomoku or Xiangqi board.
        Grid(int width, int height, int header, int margin, int columns, int rows)
        {
            cell = std::max(1, std::min((width - 2*margin) / columns,
                (height - header - 2*margin) / rows));
            left = (width - columns*cell) / 2;
            top = header + (height - header - rows*cell) / 2;
        }
    };

    struct Header
    {
        HFONT font = nullptr;
        RECT bounds{};
        static constexpr UINT flags = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX;

        void clear()
        {
            if (font) DeleteObject(font);
            font = nullptr;
        }

        void resize(HWND hwnd, int width, int height, const char* instructions)
        {
            clear();
            LOGFONTW lf{};
            lf.lfHeight = -std::clamp(MulDiv(std::min(width, height), 15, 645), 13, 22);
            lf.lfWeight = FW_NORMAL;
            wcscpy_s(lf.lfFaceName, L"Cambria");
            font = CreateFontIndirectW(&lf);

            int inset = std::max(8L, -lf.lfHeight / 2);
            bounds = {inset, inset, std::max(inset + 1, width - inset), inset};
            HDC dc = GetDC(hwnd);
            auto old = SelectObject(dc, font);
            RECT measure = bounds;
            DrawTextA(dc, instructions, -1, &measure, flags | DT_CALCRECT);
            bounds.bottom = measure.bottom;
            SelectObject(dc, old);
            ReleaseDC(hwnd, dc);
        }

        Grid grid(int width, int height, int columns, int rows, bool coordinates = false) const
        {
            int margin = std::max(12, std::min(width, height) / 48);
            if (coordinates) margin = std::max(margin, int(bounds.left) * 3);
            return Grid(width, height, bounds.bottom, margin, columns, rows);
        }

        void draw(HDC dc, const char* text) const
        {
            auto old = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(0, 0, 0));
            RECT rect = bounds;
            DrawTextA(dc, text, -1, &rect, flags);
            SelectObject(dc, old);
        }
    };
}
