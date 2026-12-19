#include "CNewEasterEgg.h"
#include "Chess.h"
#include "ComputerTurn.h"
#include "BoardStyle.h"
#include "../../FA2sp/FA2sp.h"
#include "../../Helpers/Translations.h"
#include <windowsx.h>

namespace
{
    using namespace Chess;
    constexpr int PlayerSide = Black;

    HWND window = nullptr;
    TransparencyHelper transparency;
    BoardGames::ComputerTurn<Board> computer;
    BoardGames::Visits positions;
    struct State
    {
        Board board;
        Move last;
    };
    std::vector<State> history;
    std::vector<Move> legal;
    int selected = -1;
    bool gameOver = false;

    BoardStyle::Header header;

    void resize(HWND hwnd)
    {
        RECT rc;
        GetClientRect(hwnd, &rc);
        if (rc.right <= 0 || rc.bottom <= 0) return;
        header.resize(hwnd, rc.right, rc.bottom, Translations::TranslateOrDefault("EasterEggPlayingMessage",
            "You found the easter egg :-)     Press R to restart, press Z to retract a move"));
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    struct Layout : BoardStyle::Grid
    {
        explicit Layout(const RECT& client)
            : Grid(header.grid(client.right, client.bottom, 8, 8, true)) {}

        // The engine uses a8 = 0. With Black below, the top left is h1.
        // Rotating by 180 degrees is its own inverse for mouse input.
        static constexpr int rotate(int index) { return 63 - index; }

        RECT displaySquare(int i) const
        {
            int x = left + i%8 * cell, y = top + i/8 * cell;
            return {x, y, x + cell, y + cell};
        }

        RECT square(int index) const { return displaySquare(rotate(index)); }

        int squareAt(POINT point) const
        {
            if (point.x < left || point.y < top) return -1;
            int row = (point.y - top) / cell, col = (point.x - left) / cell;
            return Board::inside(row, col) ? rotate(row*8 + col) : -1;
        }
    };

    void fill(HDC dc, RECT rect, COLORREF color)
    {
        SetDCBrushColor(dc, color);
        FillRect(dc, &rect, (HBRUSH)GetStockObject(DC_BRUSH));
    }

    void draw(HDC dc, RECT client)
    {
        Layout layout(client);
        auto& [board, last] = history.back();
        int cell = layout.cell;
        int checkedKing = board.checked() ? board.king(board.turn) : -1;
        fill(dc, client, BoardStyle::Wood);
        const int flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
        std::string status;
        if (gameOver)
            status = Translations::TranslateOrDefault("EasterEggGameOverMessage", "Game over - press R to reset");
        else if (board.turn != PlayerSide)
            status = Translations::TranslateOrDefault("EasterEggThinking", "AI thinking...     Press R to restart, press Z to retract a move");
        else if (checkedKing >= 0)
            status = Translations::TranslateOrDefault("EasterEggChessCheck", "Check!     Press R to restart, press Z to retract a move");
        else
            status = Translations::TranslateOrDefault("EasterEggPlayingMessage",
                "You found the easter egg :-)     Press R to restart, press Z to retract a move");
        header.draw(dc, status.c_str());
        auto oldFont = SelectObject(dc, header.font);
        SetTextColor(dc, BoardStyle::Notation);
        for (int n = 0; n < 8; ++n)
        {
            wchar_t file = wchar_t('h' - n), rank = wchar_t('1' + n);
            RECT f = layout.displaySquare(56 + n), r = layout.displaySquare(n*8);
            f.top = f.bottom;
            f.bottom = std::min(client.bottom, f.top + 3 * header.bounds.left);
            r.left = std::max(0L, layout.left - 3 * header.bounds.left);
            r.right = layout.left;
            DrawTextW(dc, &file, 1, &f, flags);
            DrawTextW(dc, &rank, 1, &r, flags);
        }

        LOGFONTW font{};
        font.lfHeight = -cell * 80 / 100;
        font.lfWeight = FW_NORMAL;
        wcscpy_s(font.lfFaceName, L"Segoe UI Symbol");
        HFONT pieces = CreateFontIndirectW(&font);
        SelectObject(dc, pieces);
        RECT frame{layout.left - 1, layout.top - 1, layout.left + 8*cell + 1, layout.top + 8*cell + 1};
        fill(dc, frame, BoardStyle::GridLine);
        bool target[64]{};
        if (selected >= 0)
            for (const auto& move : legal)
                if (move.from == selected) target[move.to] = true;
        for (int i = 0; i < 64; ++i)
        {
            RECT rect = layout.square(i);
            bool dark = (i/8 + i%8) % 2;
            COLORREF color = dark ? RGB(185, 145, 98) : RGB(239, 221, 184);
            fill(dc, rect, color);
            int cx = rect.left + cell / 2, cy = rect.top + cell / 2;
            int radius = cell * 44 / 100;
            int p = board.squares[i];
            if (checkedKing == i)
                BoardStyle::DrawCircle(dc, cx, cy, radius, RGB(255, 199, 172), RGB(190, 40, 40));
            else if (selected == i)
                BoardStyle::DrawCircle(dc, cx, cy, radius, BoardStyle::Selection, BoardStyle::SelectionOutline);
            else if (target[i])
                BoardStyle::DrawCircle(dc, cx, cy, p ? radius : cell / 12,
                    p ? color : BoardStyle::Target, BoardStyle::TargetOutline);
            else if (last.from == i || last.to == i)
                BoardStyle::DrawCircle(dc, cx, cy, p ? radius : cell / 5,
                    BoardStyle::LastMove, BoardStyle::LastOutline);
            if (!p) continue;
            // Layer the outlined glyph over a solid silhouette for white.
            wchar_t glyph = wchar_t(0x2660 - abs(p));
            SetTextColor(dc, p > 0 ? BoardStyle::Ivory : BoardStyle::Navy);
            DrawTextW(dc, &glyph, 1, &rect, flags);
            if (p > 0)
            {
                glyph -= 6;
                SetTextColor(dc, BoardStyle::Navy);
                DrawTextW(dc, &glyph, 1, &rect, flags);
            }
        }
        SelectObject(dc, oldFont);
        DeleteObject(pieces);
    }

    void update()
    {
        selected = -1;
        const Board& board = history.back().board;
        bool canMove = board.generate(legal);
        bool repeated = positions.at(board.key()) >= 3;
        gameOver = !canMove || repeated || board.drawn();
        InvalidateRect(window, nullptr, FALSE);
        if (gameOver)
        {
            std::string message;
            if (!canMove && board.checked())
                message = board.turn != PlayerSide
                    ? Translations::TranslateOrDefault("EasterEggYouCheckMate", "Checkmate! You win!")
                    : Translations::TranslateOrDefault("EasterEggAICheckMate", "Checkmate! AI wins.");
            else if (!canMove)
                message = Translations::TranslateOrDefault("EasterEggStalemate", "Draw by stalemate.");
            else if (repeated)
                message = Translations::TranslateOrDefault("EasterEggRepetition", "Draw by repetition.");
            else
                message = Translations::TranslateOrDefault("EasterEggChessDraw", "Draw by insufficient material or the fifty-move rule.");
            MessageBox(window, message.c_str(), Translations::TranslateOrDefault("EasterEggGameOverTitle", "Game over"),
                MB_OK | MB_ICONINFORMATION);
        }
        else if (board.turn != PlayerSide) computer.start(window, board, positions);
    }

    void play(Move move)
    {
        Board next = history.back().board;
        next.doMove(move);
        history.push_back({next, move});
        ++positions[next.key()];
        update();
    }

    void reset()
    {
        computer.cancel();
        static std::mt19937 rng(std::random_device{}());
        const Move previous = history.size() >= 2 ? history[1].last : Move{};
        history = {State{}};
        positions.clear();
        ++positions[history.back().board.key()];
        play(chooseOpening(rng, previous));
    }

    void undo()
    {
        // Keep the initial position and White's opening move.
        if (history.size() <= 2) return;
        computer.cancel();
        do
        {
            auto key = history.back().board.key();
            if (!--positions[key]) positions.erase(key);
            history.pop_back();
        } while (history.size() > 2 && history.back().board.turn != PlayerSide);
        update();
    }

    int promotion(POINT point)
    {
        HMENU menu = CreatePopupMenu();
        AppendMenu(menu, MF_STRING, Queen, Translations::TranslateOrDefault("EasterEggQueen", "&Queen"));
        AppendMenu(menu, MF_STRING, Rook, Translations::TranslateOrDefault("EasterEggRook", "&Rook"));
        AppendMenu(menu, MF_STRING, Bishop, Translations::TranslateOrDefault("EasterEggBishop", "&Bishop"));
        AppendMenu(menu, MF_STRING, Knight, Translations::TranslateOrDefault("EasterEggKnight", "K&night"));
        ClientToScreen(window, &point);
        int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        return choice;
    }

    void click(POINT point)
    {
        const Board& board = history.back().board;
        if (gameOver || board.turn != PlayerSide) return;
        RECT client;
        GetClientRect(window, &client);
        int square = Layout(client).squareAt(point);
        if (square < 0) return;
        for (auto move : legal)
            if (move.from == selected && move.to == square)
            {
                if (move.promotion)
                {
                    move.promotion = promotion(point);
                    if (!move.promotion) return;
                }
                play(move);
                return;
            }
        selected = board.squares[square] * PlayerSide > 0 && selected != square ? square : -1;
        InvalidateRect(window, nullptr, FALSE);
    }

    BOOL CALLBACK dialog(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_INITDIALOG:
            window = hwnd;
            SetWindowText(hwnd, Translations::TranslateOrDefault("EasterEggTitle", "Easter Egg"));
            resize(hwnd);
            reset();
            transparency.Init(hwnd, "InternationalChessOpacity");
            return TRUE;
        case WM_SIZE:
            if (window) resize(hwnd);
            return TRUE;
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT client;
            GetClientRect(hwnd, &client);
            HDC buffer = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
            auto old = SelectObject(buffer, bitmap);
            if (!history.empty()) draw(buffer, client);
            BitBlt(dc, 0, 0, client.right, client.bottom, buffer, 0, 0, SRCCOPY);
            SelectObject(buffer, old);
            DeleteObject(bitmap);
            DeleteDC(buffer);
            EndPaint(hwnd, &ps);
            return TRUE;
        }
        case WM_LBUTTONUP:
            click({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return TRUE;
        case WM_KEYUP:
            if (wParam == 'Z') undo();
            if (wParam == 'R') reset();
            return TRUE;
        case BoardGames::ComputerTurn<Board>::Ready:
        {
            Move move;
            if (computer.finish(wParam, move)) play(move);
            return TRUE;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return TRUE;
        case WM_DESTROY:
            computer.cancel();
            header.clear();
            window = nullptr;
            break;
        }
        return transparency.HandleMessage(hwnd, msg, wParam, lParam, "InternationalChessOpacity");
    }
}

void CInternationalChess::Create(CFinalSunDlg* parent)
{
    if (!window)
        window = CreateDialog(reinterpret_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(326),
            parent ? parent->MyViewFrame.GetSafeHwnd() : nullptr, dialog);
    if (window)
    {
        ShowWindow(window, SW_SHOW);
        SetForegroundWindow(window);
    }
    else Logger::Error("Failed to create CInternationalChess.\n");
}
