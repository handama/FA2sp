#include "CNewEasterEgg.h"
#include "ComputerTurn.h"
#include "BoardStyle.h"
#include "../../FA2sp/FA2sp.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <windowsx.h>
#include <mmsystem.h>
#include "../../Helpers/Translations.h"
#pragma comment(lib, "winmm.lib")

HWND CGoBang::m_hwnd = nullptr;
CFinalSunDlg* CGoBang::m_parent = nullptr;
bool CGoBang::initialized = false;
TransparencyHelper CGoBang::m_transparency;

Gomoku::Board CGoBang::board;
int CGoBang::cellSize = 32;
int CGoBang::boardLeft = 0;
int CGoBang::boardTop = 0;
int CGoBang::boardRight = 0;
int CGoBang::boardBottom = 0;
int CGoBang::clientW = 500;
int CGoBang::clientH = 500;

bool CGoBang::playerTurn = false;
bool CGoBang::gameOver = false;
int CGoBang::aiLastMoveR = -1;
int CGoBang::aiLastMoveC = -1; 

std::vector<CGoBang::Move> CGoBang::history;
static BoardStyle::Header gomokuHeader;
static BoardStyle::Header xiangqiHeader;

using BoardStyle::DrawCircle;

static void TextCenter(HDC hdc, int x, int y, const wchar_t* s) {
    SIZE sz{}; GetTextExtentPoint32W(hdc, s, (int)wcslen(s), &sz);
    TextOutW(hdc, x - sz.cx / 2, y - sz.cy / 2, s, (int)wcslen(s));
}

void CGoBang::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        reinterpret_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(326),
        pWnd ? pWnd->MyViewFrame.GetSafeHwnd() : nullptr,
        CGoBang::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else {
        Logger::Error("Failed to create CGoBang.\n");
        m_parent = nullptr;
    }
}

void CGoBang::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("EasterEggTitle", buffer))
        SetWindowText(hWnd, buffer);

    RECT rc; GetClientRect(hWnd, &rc);
    clientW = rc.right - rc.left; clientH = rc.bottom - rc.top;
    RecalcLayout();

    ResetGame();
    InvalidateRect(hWnd, nullptr, TRUE); 
    initialized = true;
}

void CGoBang::Close(HWND& hWnd)
{
    DestroyWindow(hWnd);
}

void CGoBang::RecalcLayout()
{
    if (!m_hwnd || clientW <= 0 || clientH <= 0) return;
    gomokuHeader.resize(m_hwnd, clientW, clientH, Translations::TranslateOrDefault(
        "EasterEggPlayingMessage", "You found the easter egg :-)     Press R to restart, press Z to retract a move"));
    auto grid = gomokuHeader.grid(clientW, clientH, BOARD_N, BOARD_N);
    cellSize = grid.cell;
    int total = cellSize * (BOARD_N - 1);
    boardLeft = grid.left + cellSize / 2;
    boardTop = grid.top + cellSize / 2;
    boardRight = boardLeft + total;
    boardBottom = boardTop + total;
}

void CGoBang::Render(HDC hdc)
{
    RECT rc; GetClientRect(m_hwnd, &rc);
    HBRUSH bk = CreateSolidBrush(BoardStyle::Wood);
    FillRect(hdc, &rc, bk);
    DeleteObject(bk);

    HPEN pen = CreatePen(PS_SOLID, 1, RGB(40, 40, 40));
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    for (int i = 0; i < BOARD_N; ++i) {
        int x = boardLeft + i * cellSize;
        int y1 = boardTop;
        int y2 = boardBottom;
        MoveToEx(hdc, x, y1, nullptr);
        LineTo(hdc, x, y2);
    }
    for (int j = 0; j < BOARD_N; ++j) {
        int y = boardTop + j * cellSize;
        int x1 = boardLeft;
        int x2 = boardRight;
        MoveToEx(hdc, x1, y, nullptr);
        LineTo(hdc, x2, y);
    }

    SelectObject(hdc, oldPen);
    DeleteObject(pen);


    HBRUSH dot = CreateSolidBrush(RGB(40, 40, 40));
    auto oldDot = SelectObject(hdc, dot);
    for (int dr = 3; dr <= 11; dr += 4) {
        for (int dc = 3; dc <= 11; dc += 4) {
            int x = boardLeft + dc * cellSize;
            int y = boardTop + dr * cellSize;
            Ellipse(hdc, x - 3, y - 3, x + 3, y + 3);
        }
    }
    SelectObject(hdc, oldDot);
    DeleteObject(dot);

    for (int r = 0; r < BOARD_N; ++r) {
        for (int c = 0; c < BOARD_N; ++c) {
            int who = board.cells[r][c];
            if (who == 0) continue;
            int cx = boardLeft + c * cellSize;
            int cy = boardTop + r * cellSize;
            int rad = cellSize / 2 - 2;
        
            if (who == 1 && r == aiLastMoveR && c == aiLastMoveC) {
                DrawCircle(hdc, cx, cy, cellSize / 2, BoardStyle::LastMove, BoardStyle::LastOutline);
            }

            HBRUSH b = CreateSolidBrush(who == 1 ? RGB(10, 10, 10) : RGB(245, 245, 245));
            HGDIOBJ oldb = SelectObject(hdc, b);
            Ellipse(hdc, cx - rad, cy - rad, cx + rad, cy + rad);
            SelectObject(hdc, oldb);
            DeleteObject(b);
        }
    }

    std::string status;
    if (gameOver) {
        status = Translations::TranslateOrDefault("EasterEggGameOverMessage", "Game over - press R to reset");
    }
    else {
        status = Translations::TranslateOrDefault("EasterEggPlayingMessage", 
            "You found the easter egg :-)     Press R to restart, press Z to retract a move");
    }
    gomokuHeader.draw(hdc, status.c_str());
}

void CGoBang::AIMove()
{
    auto [r, c] = board.bestMove();
    if (r < 0) return;
    board.set(r, c, 1);
    history.push_back({r, c, 1});
    aiLastMoveR = r;
    aiLastMoveC = c;

    if (board.won(r, c)) {
        gameOver = true;
        InvalidateRect(m_hwnd, nullptr, TRUE);
        MessageBox(m_hwnd, Translations::TranslateOrDefault("EasterEggGoBangAIWin", "AI wins"),
            Translations::TranslateOrDefault("EasterEggGameOverTitle", "Game over"), MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (history.size() + 1 == BOARD_N * BOARD_N) {
        gameOver = true;
        InvalidateRect(m_hwnd, nullptr, TRUE);
        MessageBox(m_hwnd, Translations::TranslateOrDefault("EasterEggGoBangDraw", "Draw! The board is full."),
            Translations::TranslateOrDefault("EasterEggGameOverTitle", "Game over"), MB_OK | MB_ICONINFORMATION);
        return;
    }

    playerTurn = true;
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void CGoBang::UndoLastRound()
{
    if (history.empty()) return;
    do {
        auto last = history.back();
        history.pop_back();
        board.set(last.r, last.c, 0);
        if (last.who == 2) break;
    } while (!history.empty());
    aiLastMoveR = history.empty() ? BOARD_N / 2 : history.back().r;
    aiLastMoveC = history.empty() ? BOARD_N / 2 : history.back().c;
    gameOver = false;
    playerTurn = true;
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void CGoBang::ResetGame()
{
    board = {};
    history.clear();
    gameOver = false;
    aiLastMoveR = -1;
    aiLastMoveC = -1;

    int cr = BOARD_N / 2, cc = BOARD_N / 2;
    board.set(cr, cc, 1);
    aiLastMoveR = cr;
    aiLastMoveC = cc;
    InvalidateRect(m_hwnd, nullptr, TRUE);

    playerTurn = true;
}

BOOL CALLBACK CGoBang::DlgProc(HWND hwnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg) {
    case WM_INITDIALOG:
        m_hwnd = hwnd;
        Initialize(hwnd);
        m_transparency.Init(hwnd, "GoBangOpacity");
        return TRUE;

    case WM_SIZE:
    {
        RECT rc; GetClientRect(hwnd, &rc);
        clientW = rc.right - rc.left;
        clientH = rc.bottom - rc.top;
        RecalcLayout();
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    return TRUE;

    case WM_LBUTTONUP:
        if (gameOver) break;
        if (!playerTurn) break;
        {
            int mx = GET_X_LPARAM(lParam);
            int my = GET_Y_LPARAM(lParam);
            int r = (my - boardTop + cellSize / 2) / cellSize;
            int c = (mx - boardLeft + cellSize / 2) / cellSize;
            if (my < boardTop - cellSize / 2 || mx < boardLeft - cellSize / 2
                || !board.inside(r, c) || board.cells[r][c]) return TRUE;
            board.set(r, c, 2);
            history.push_back({r, c, 2});
            playerTurn = false;
            InvalidateRect(hwnd, nullptr, TRUE);
            if (board.won(r, c)) {
                gameOver = true;
                MessageBox(hwnd, Translations::TranslateOrDefault("EasterEggGoBangYouWin", "You win!"),
                    Translations::TranslateOrDefault("EasterEggGameOverTitle", "Game over"), MB_OK | MB_ICONINFORMATION);
            }
            else AIMove();
        }
        return TRUE;

    case WM_KEYUP:
        if (wParam == 'R' || wParam == 'r') {
            ResetGame();
            return TRUE;
        }
        else if (wParam == 'Z' || wParam == 'z') {
            UndoLastRound();
            return TRUE;
        }
        break;

    case WM_PAINT:
    {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        Render(hdc);
        EndPaint(hwnd, &ps);
    }
    return TRUE;

    case WM_DESTROY:
        gomokuHeader.clear();
        m_hwnd = nullptr;
        m_parent = nullptr;
        initialized = false;
        return TRUE;
    case WM_CLOSE:
        Close(hwnd);
        return TRUE;
    default:
        if (m_transparency.HandleMessage(hwnd, Msg, wParam, lParam, "GoBangOpacity"))
            return TRUE;
        break;
    }
    return FALSE;
}

using namespace Xiangqi;

namespace
{
    BoardGames::ComputerTurn<Board> computer;
    BoardGames::Visits positions;
    std::vector<std::pair<Move, uint64_t>> movesPlayed;
}

HWND CChineseChess::m_hwnd = nullptr;
CFinalSunDlg* CChineseChess::m_parent = nullptr;
bool CChineseChess::initialized = false;
TransparencyHelper CChineseChess::m_transparency;
int CChineseChess::clientW = 500, CChineseChess::clientH = 500;
int CChineseChess::leftX = 10, CChineseChess::topY = 10, CChineseChess::cell = 36, CChineseChess::boardW = 0, CChineseChess::boardH = 0;
HFONT CChineseChess::hfText = nullptr;

Board CChineseChess::bd;
bool  CChineseChess::gameOver = false;
int   CChineseChess::selR = -1, CChineseChess::selC = -1;
int CChineseChess::aiLastMoveFromR = -1;
int CChineseChess::aiLastMoveFromC = -1;
int CChineseChess::aiLastMoveToR = -1;
int CChineseChess::aiLastMoveToC = -1;

int (&Board::getEndGame())[10][9]
{
    static int board[10][9];

    memset(board, 0, sizeof(board));
    DWORD length = 0;
    auto bytes = static_cast<BYTE*>(CLoadingExt::ReadWholeFile("chessendgame.txt", &length));
    std::string data;
    if (bytes) {
        data.assign(reinterpret_cast<const char*>(bytes), length);
        GameDeleteArray(bytes, length);
    }
    else {
        data = "9/4N4/4k4/9/9/9/4P1P2/5K3/7C1/5n3 b\n"
"N4kC2/7c1/8b/8p/9/9/9/9/9/4K4 b\n"
"9/9/2P1ka1N1/9/9/9/9/5A3/4NK2p/5A3 b\n"
"5k3/8c/4ba3/9/9/9/9/3AK4/4AR3/9 b\n"
"3k1a3/2C6/9/9/9/1p6p/2P6/9/9/5K3 b\n"
"3R5/4a4/3k1a3/9/9/9/6P2/9/9/4KAB1c b\n"
"5k3/4a3r/5a2b/9/9/2P6/9/B2K5/9/R1B6 b\n"
"2c1k4/3C5/7P1/2c3C2/9/9/9/9/3K5/9 b\n"
"5Nb2/4k4/9/9/7C1/9/9/5K3/9/5n3 b\n"
"4k2c1/4a4/5a3/9/6b1R/9/9/5K3/4A1c2/5A3 b\n"
"4P4/4k4/5a2b/9/6b2/9/4p1P2/5K3/3NA4/9 b\n"
"5k3/9/4b4/9/9/9/4R4/4pAp2/9/3AK3n b\n"
"9/9/3k5/9/4R4/9/4P4/9/4c4/4KR3 b\n"
"3k5/6c2/b8/9/6b2/9/9/R1R1KA3/4A4/6B2 b\n"
"9/4N4/4bk3/9/9/1pP6/9/5A1p1/5K3/9 b\n"
"9/9/4k4/9/4P4/9/9/4BK2B/8R/7r1 b\n"
"9/9/4ka3/9/6b2/9/9/7R1/9/2BK3n1 b\n"
"3k5/9/3a5/7cP/9/9/9/3p1p3/4K4/5R3 b\n"
"4P4/5k3/3aba2b/9/9/9/6P2/3K5/4Ap3/9 b\n"
"3a1c3/3k1R3/3a5/5c3/9/P8/9/9/9/5K3 b\n"
"9/9/4k4/9/9/9/6P1P/9/5R3/5KBp1 b\n"
"9/9/1P2kP3/9/9/9/9/3pB4/9/3KCA3 b\n"
"9/3Ra4/3ak4/9/9/9/9/5K3/4AC3/5AB1n b\n"
"9/9/3kba3/9/6b2/9/4R3r/3A5/3RK4/3A5 b\n"
"5k3/9/3a4R/9/6b2/9/9/3A5/5Rp2/5K3 b\n"
"1P7/9/3a1k2P/9/9/9/9/9/9/3Kc3N b\n"
"5a3/9/3aRk3/4P4/6b2/9/9/p8/4K3p/9 b\n"
"5P3/5k3/3a1a2b/9/9/2Bp5/6P2/9/5K3/9 b\n"
"4k4/3N5/9/9/9/5cB2/9/B8/3K3n1/5N3 b\n"
"3N1P3/4a4/P4kc1P/9/9/9/9/9/9/3K5 b\n"
"5k3/4RN3/5a3/8p/9/9/9/9/9/5K3 b\n"
"9/9/4kaP2/9/9/9/9/5A3/4NK2p/5AB2 b\n"
"4k1b2/9/5a3/9/6N2/6B2/9/5A3/4NK2p/5AB2 b\n"
"4k4/4N4/9/9/9/9/9/5AR2/8n/5K1C1 b\n"
"9/4k4/5N3/2n6/8C/9/9/5K2p/9/9 b\n"
"4k4/4a4/3a5/9/9/1n3R3/9/4K4/5n3/9 b\n"
"9/5N3/3kCa3/9/9/9/5c3/5K3/9/2B2AB2 b\n"
"9/9/5k3/9/2b3b2/9/9/8C/5C2c/5KB2 b\n"
"5R3/4a4/3k1a3/9/9/9/5c3/5K2B/9/5AB1R b\n"
"4P4/4k4/5a2b/9/6b2/9/9/1p1K5/1CC6/9 b\n"
"9/3k5/5a3/4p4/9/5p3/9/6p2/1C7/5KC2 b\n"
"3k5/9/9/9/9/9/9/9/4K4/4RARcc b\n"
"2bC1kb2/9/3a1a3/9/9/9/P8/5K3/9/2c3B2 b\n"
"9/4a4/4kC3/9/9/9/2P6/8n/5K1R1/9 b\n"
"9/4C4/3kN4/8p/9/9/9/9/4AK2c/9 b\n"
"3a2b2/3ka1R2/8b/9/2c6/9/7c1/5K3/9/9 b\n"
"5Nb1c/9/4k4/9/9/9/9/5C3/5N3/5K3 b\n"
"3kCa3/4R4/5a3/9/9/9/9/3A1A3/9/4K1n2 b\n"
"3k5/9/5a3/9/9/1RP3n2/9/4K4/7n1/9 b\n"
"5k3/2c6/4b4/9/9/6B2/9/3AKRR2/4A4/9 b\n"
"9/3k5/3a5/p1p6/9/9/9/4BA3/4K4/5Rp2 b\n"
"3a1a3/9/4bk2b/9/9/9/6p2/3AK1c2/3RA4/9 b\n"
"4P4/3ka4/9/9/9/6B2/9/5K1R1/8n/6B2 b\n"
"9/2R2k3/b3n3b/8p/7N1/9/9/9/9/4K4 b\n"
"5kb1R/9/8C/9/9/9/7c1/9/9/3K4c b\n"
"5R3/9/3k5/1NP6/9/9/9/4K4/9/8r b\n"
"3k5/4aCR2/5a3/7n1/9/9/9/9/9/4K4 b\n"
"9/9/5k3/9/6b2/9/6P1P/3KB3B/3N5/7n1 b\n"
"3PCa3/4ak3/b7P/8p/6b2/9/9/9/9/4K4 b\n"
"9/9/3aka3/9/6b2/9/8P/9/5N3/2B2KBp1 b\n"
"9/4k4/8R/9/6b2/9/4p4/4BA3/4K4/9 b\n"
"3a5/3k5/4bR3/9/6b2/9/9/4p4/5K1Rp/9 b\n"
"5P3/9/4k3b/7C1/9/9/8n/5K3/9/5AB2 b\n"
"4Pa3/4R4/5k3/9/9/9/9/3A5/5Rp2/5K3 b\n"
"9/9/4k4/9/9/9/9/1R3K3/9/5nB2 b\n"
"5k3/4N4/9/8N/9/9/9/9/n8/3AKAn2 b\n"
"9/9/3P1k3/p8/9/6Bp1/P8/3K5/9/5A3 b\n"
"9/5R3/4kCP2/9/9/9/9/9/5c3/5K3 b\n"
"C7c/4a4/b2k1a3/9/9/9/9/5K2B/9/3A1CB2 b\n"
"4k4/9/5a3/9/9/9/9/3A1K3/9/2RA1cB2 b\n"
"4P4/4a4/3Nk4/9/9/6B2/8n/5K3/9/5AB2 b\n"
"3k5/9/3ab3r/9/6b2/6P2/9/5K2B/9/6B1R b\n"
"9/9/5k3/2n6/6n2/9/9/3K5/3RA4/9 b\n"
"9/4k4/3aRa3/p7p/6b2/9/9/9/4K4/5A3 b\n"
"4k4/4a4/4Ra3/9/2b3b2/9/9/9/5KRp1/9 b\n"
"9/9/4ka3/9/9/9/9/9/4N3n/2BAKAB1R b\n"
"9/3k5/9/9/9/2B2N3/9/4K1n2/4Ac3/4N1B2 b\n"
"7Nc/9/5k3/9/P1b6/9/9/9/4N4/3AKA3 b\n"
"9/9/5k3/9/6b1p/9/9/3A5/5Rp2/3A1KB2 b\n"
"3ak4/9/4ba3/8C/9/6B2/9/B2r5/8R/5K3 b\n"
"9/9/5k3/9/6b2/5p3/9/4BK3/4C4/3R5 b\n"
"3aCa3/4Nk3/4N4/8p/9/9/9/9/9/4K4 b\n"
"4k2r1/3Ca4/9/9/9/9/9/9/6p2/4K3R b\n"
"9/9/5k3/9/9/Rn7/5p3/B8/9/4K3n b\n"
"9/4kN3/5a3/9/9/9/4p4/4BK3/4A4/9 b\n"
"2bC5/9/3k5/9/9/9/4c4/4B4/4R4/4KA3 b\n"
"9/9/4k4/9/9/9/9/9/5N3/2B2KBp1 b\n"
"3a1C3/4a4/4kC3/9/9/p3p4/9/3AK4/9/9 b\n"
"8R/4ak3/4b3b/9/9/9/9/3ApA3/4nK3/9 b\n"
"9/4kC3/5a3/9/9/9/4p4/4BK3/4A4/9 b\n"
"9/9/4k4/4p4/8r/9/9/4NK3/4A1R2/9 b\n"
"1P3k3/2C6/5a3/9/9/2p6/9/9/5K3/3A1A2c b\n"
"4P4/4k4/5c3/9/3R2b2/9/9/5K3/8n/9 b\n"
"9/4Rk3/5a3/6p1p/6b2/9/9/9/9/4KA3 b\n"
"2b1Ra3/3ka4/3N4b/1n7/9/9/9/9/9/3K5 b\n"
"5a3/4kC3/5C3/9/9/9/9/4BK3/9/3c5 b\n"
"9/5k2c/3a1a2b/9/9/9/9/4cK3/9/2R6 b\n"
"9/9/3k1a3/9/9/9/3Rp4/3KB4/4N4/5A3 b\n"
"9/2P2k3/3a1a2P/9/9/9/9/3A1K3/9/1C3A2c b\n"
"4P4/3ka4/9/9/9/6B2/9/5K1C1/8n/6B2 b\n"
"3N5/3k5/9/9/9/9/7p1/2R1K4/5n3/6B2 b\n"
"5a3/4a4/b4k3/p7p/9/8p/9/5A3/9/5K1N1 b\n"
"9/9/5k3/9/2b3b2/5p3/9/4BK3/4C4/3R5 b\n"
"3k1a1n1/9/9/9/1R2n4/9/9/5K3/9/4cA3 b\n"
"4Nk2c/9/9/9/9/9/9/4C4/4N4/3AK4 b\n"
"9/9/3k5/9/9/9/2n6/9/4A4/3ARKBn1 b\n"
"9/9/5k3/9/2b3b2/9/9/4R3B/4R3c/4K1B2 b\n"
"9/3Rk4/3a5/2p6/9/9/9/4B4/8p/4K4 b\n"
"9/9/4k4/9/9/2P6/9/3KBA2B/8R/7r1 b\n"
"4k4/9/3a5/6n2/6b2/9/5c3/3R1K3/4A4/9 b\n"
"3kNa3/9/5a3/9/2b3b2/9/9/3ApA3/9/3K5 b\n"
"9/4a4/4k4/p8/9/9/5p3/5Ap1B/3K3N1/3A5 b\n"
"3C1P3/4a4/P4kc1P/9/9/9/9/9/9/3K5 b\n"
"9/9/5k3/9/9/9/8P/4KA3/4R4/6BcR b\n"
"8N/3k5/9/9/9/9/7p1/4K4/3nA2C1/5A3 b\n"
"3a1a3/9/4bk3/9/9/9/6p2/3AK1c2/3RA4/9 b\n"
"5Pb2/9/4k3R/8p/6b2/9/9/9/9/5K3 b\n"
"5NC2/9/3kba3/9/9/6B2/5c3/5K3/9/6B2 b\n"
"9/9/5k3/9/9/6P2/3R5/3KB4/3C5/6Bc1 b\n"
"9/9/5k3/9/2b3b2/9/8c/8B/5N3/4CKB2 b\n"
"4P4/4k4/5a3/5C3/9/6B2/8n/5K3/9/5AB2 b\n"
"2b6/3k2c2/9/9/9/9/6p2/B4K3/9/R3c4 b\n"
"2Ra5/5k3/9/9/9/9/2c6/3AKn3/9/7c1 b\n"
"6b2/5C3/4k4/9/8p/9/4p4/4BC3/4K4/9 b\n"
"9/8C/4k4/9/2b3b2/9/9/4Bp3/9/3ACKB2 b\n"
"9/5k3/5a3/9/9/9/6p2/4BK3/3RR4/5AB2 b\n"
"9/9/5k3/9/9/6B2/9/2rA1A2B/7R1/3K5 b\n"
"5a3/4k4/1P1a5/9/9/9/9/9/2R1A4/3KcAB2 b\n"
"4c4/4Rk2c/9/9/9/9/9/4R4/4K4/9 b\n"
"9/8c/2P1kN3/p8/9/9/5N3/9/5K3/9 b\n"
"9/9/4k4/9/9/9/4p4/4pA3/5K3/3C2B2 b\n"
"9/5C3/3ak2P1/9/4p4/9/9/5Ap2/9/3K5 b\n"
"9/3N5/3k5/3n5/9/9/3C5/3KB3B/9/n4A3 b\n"
"9/9/3k1a3/9/3P5/9/9/3KBA3/5R3/5A2r b\n"
"9/9/5k3/9/9/9/9/5A3/4AK3/4RRB1n b\n"
"9/5k3/b4N3/9/6b2/9/2P3P2/7pB/9/5K3 b\n"
"9/4a4/4ka3/9/9/6B2/9/5A3/4NK2p/2R2AB2 b\n"
"9/9/4Rk3/9/9/9/9/3pBA3/4K4/9 b\n"
"3a1N3/5k3/4N4/9/9/9/9/7n1/4K4/3A4n b\n"
"9/9/4k4/9/9/4p4/9/4KN3/3C1N3/2B3B2 b\n"
"9/9/3aka3/9/2b3b2/9/9/9/5C3/2B2KBp1 b\n"
"9/9/5k3/9/2b3b2/9/5Cp2/3A1K3/4C4/3A5 b\n"
"5P3/5k3/5a2P/9/6b2/9/9/9/p4K3/9 b\n"
"9/4a4/3k1a3/9/9/9/3Rp4/3K1A3/4C4/5R3 b\n"
"3a1kC2/6c2/b2a4R/9/6b2/9/9/3K5/9/9 b\n"
"6b2/5k3/3a5/9/9/9/9/4K3R/9/4RA2r b\n"
"3a1CN2/5k3/9/9/6b2/9/9/9/9/3KcAB2 b\n"
"9/9/4k1P2/7N1/6b2/9/9/5A3/4NK2p/5A3 b\n"
"4Ck2c/9/9/9/9/9/9/4C4/4A4/3AK4 b\n"
"9/9/5k3/9/R1bP5/6B2/9/3K5/9/8r b\n"
"9/2R1a4/4ka3/9/9/2n6/9/3A5/8n/5K1R1 b\n"
"9/4a4/3ak4/9/6b2/9/2p6/3K5/8R/5c3 b\n"
"9/3ka4/5a2b/9/6b2/9/6p2/3A1K3/6Rc1/9 b\n"
"4c4/9/3Rk4/9/9/9/9/4C4/4N4/4KA3 b\n"
"9/9/4ka3/9/9/9/9/4Bp3/3NKN3/6B2 b\n"
"9/7c1/4bk1P1/9/9/9/4P4/3AK4/4C4/9 b\n"
"5a3/4a4/5k1P1/9/9/9/9/5Ap2/4C4/3ACK3 b\n"
"2b6/3k1c3/4b3c/9/9/9/4R4/B8/9/5K3 b\n"
"3PPa3/4a4/b3k4/9/9/9/9/3ABAp2/4K4/9 b\n"
"9/9/5k3/9/9/9/8P/5Ap2/4NK3/3R5 b\n"
"4c4/9/3k1a1P1/9/9/9/9/7R1/5K2p/9 b\n"
"9/4a4/4ka3/9/9/6B2/9/5A3/4NK2p/2R2A3 b\n"
"9/4a4/4ka3/9/9/2Rp4p/9/9/1N7/5K3 b\n"
"4ca3/3k5/3a5/6p2/6b2/9/9/9/9/4KN1N1 b\n"
"3k5/9/1n7/9/5C3/2B6/9/5K3/7R1/2B2n3 b\n"
"9/9/3k1a3/9/9/9/9/4BK3/4AN3/5AB1n b\n"
"9/4k4/4Ra3/9/6b2/9/9/9/8p/4K4 b\n"
"9/9/4k3P/5P3/4P4/9/9/5K3/3R5/8r b\n"
"9/8c/4bk3/8p/9/9/9/4K4/9/4R4 b\n"
"9/9/4Nk3/9/9/9/4P4/9/9/4K3n b\n"
"3aNa3/4N4/4k4/9/2b3b2/9/4p4/4BA3/4K4/9 b\n"
"9/9/4k4/9/9/9/9/6n1B/4N4/3AKA2R b\n"
"9/9/5k3/9/2b3b2/5p3/9/4BK3/4R4/5AB2 b\n"
"5k3/4a4/8R/4p4/5R2r/9/9/5K3/9/6B2 b\n"
"9/5R3/4ka3/9/9/6N2/9/5A3/4NK2p/5A3 b\n"
"2c1C4/P3ak3/5a3/8P/9/9/9/9/9/5K3 b\n"
"9/5k3/9/9/9/1CB6/3C5/3A1A2B/n2K5/6n2 b\n"
"3k5/3N4c/5a2b/9/9/9/9/2NKB3B/9/9 b\n"
"1n1a5/5k3/3a5/9/9/7n1/8c/3K5/9/7R1 b\n"
"9/9/4k4/9/9/9/9/5AN2/4NK2p/2R2A3 b\n"
"6R2/5R3/3kba3/9/9/9/5c3/B4K2B/9/9 b\n"
"6c2/9/2P2k2b/6P2/9/9/9/9/4N4/3AKA3 b\n"
"9/9/5k3/9/2b3b2/9/9/9/5C1Nc/5KB2 b\n"
"9/3ka4/8b/9/6b2/9/7R1/4BK2B/8R/7r1 b\n"
"3k1nb2/3C5/8b/9/9/9/9/3K1R3/6n2/9 b\n"
"4P4/4a4/4k4/9/9/9/6R2/B8/5R3/3K3n1 b\n"
"9/5C3/5k3/8p/9/9/9/9/9/3Kn2C1 b\n"
"3Nk4/4a4/b2a5/9/6b2/8P/9/5K2B/9/6c2 b\n"
"5a3/4a4/5k3/9/9/9/5Np2/3ABK3/4N4/3A2B2 b\n"
"3kCa3/9/4b4/9/9/9/9/5A3/7n1/4KAB2 b\n"
"9/6c2/3k5/9/6b2/9/9/4KA3/4A4/2B3B1C b\n"
"3ak4/5R3/3a5/9/9/9/4P4/5A3/9/3K1c3 b\n"
"9/9/4ka3/9/9/6B2/5R3/5K1R1/8n/6B2 b\n"
"9/9/5k3/9/2b1P1b2/9/4P4/9/4c4/3RK4 b\n"
"8c/9/4bk2N/9/9/4R4/9/4Kc3/9/9 b\n"
"9/3ka4/3a1C1R1/9/9/9/9/4K3B/9/6Br1 b\n"
"9/9/5k3/9/6b2/9/5cP2/5C3/5R3/5K3 b\n"
"9/3ka4/8b/9/6b2/4R4/6R2/4K3B/4A2n1/9 b\n"
"4Pa3/3k5/5a3/9/9/4C4/9/4K4/4An1C1/9 b\n"
"9/5k3/3a1a3/9/9/9/9/3K1A2B/3RA4/6BcR b\n"
"3k5/9/8c/3C5/9/9/9/3A1A3/4K4/4R3r b\n"
"4C1b2/4k4/5a3/9/9/9/9/5K3/9/2RA4c b\n"
"9/3ka1R2/5a3/2P3P2/9/9/9/5K3/9/8r b\n"
"3Rk3c/9/9/9/9/4p4/3c5/3K5/9/5R3 b\n"
"3NCa3/4a4/4k4/9/2b3b2/9/9/9/4N4/3AKA3 b\n"
"4C1b2/4a4/3ak3b/p8/9/9/9/3K4B/1p7/3A5 b\n"
"3k5/9/8b/9/2bc5/9/2p6/3K2p2/9/4R4 b\n"
"9/9/5k2N/9/6b2/9/6P2/3ApA3/9/5K3 b\n"
"9/3ka4/5a3/9/6b2/9/7R1/4BK2B/8R/7r1 b\n"
"9/4kC3/5a3/9/6b2/9/4Rp3/4K4/4A4/9 b\n"
"9/9/5k3/9/4P4/9/4P4/4c3B/3NK4/9 b\n"
"9/9/4k4/9/9/9/9/8B/3CN3c/3AKA3 b\n"
"9/9/3k1a1N1/9/9/9/8r/5K3/6R2/8C b\n"
"9/4k4/5N3/9/9/6C2/9/5K1n1/9/5AB2 b\n"
"9/9/5k3/9/9/9/5Np2/4BK3/4N4/3A2B2 b\n"
"5k3/8c/4ba3/9/9/9/6c2/3AR3B/9/5K3 b\n"
"3n4c/4k4/9/6p2/9/9/9/2R2A3/5K3/9 b\n"
"9/5k3/9/9/9/3p3R1/2p6/2nK3p1/9/9 b\n"
"3N5/5k3/3aba3/5N3/9/9/3c5/3K4B/9/9 b\n"
"6N2/9/5k3/9/9/9/2C6/5n3/5K1n1/5A3 b\n"
"5k3/4aN3/3aN4/8p/6b2/9/9/9/5K3/9 b\n"
"3aPa3/4P4/5k3/9/9/9/9/3A5/5Rp2/5K3 b\n"
"9/9/5k3/8p/8R/9/9/8B/5Cp2/3A1KB2 b\n"
"9/1R1k5/3r4b/9/4p4/9/2P6/5K3/9/3A5 b\n"
"5k3/5N3/4b4/9/9/9/9/3ARp3/9/5K3 b\n"
"4k1b2/9/5a3/7N1/9/9/9/5A3/4NK2p/5A3 b\n"
"3R1k3/4a4/5a3/9/9/9/9/9/9/3K1RB1c b\n"
"9/4k4/5N3/9/9/9/9/6N2/8n/3A1K1C1 b\n"
"4P4/4a4/4ka3/9/9/9/6C2/B8/5C3/3K3n1 b\n"
"3a1k3/8c/4ba3/9/9/9/9/9/5K3/4R4 b\n"
"4k4/4a4/9/9/4n4/9/8n/5K3/4A2R1/4RA3 b\n"
"9/9/4k4/9/9/9/5R3/3K5/5R3/2rA1c3 b\n"
"8N/3k5/9/9/9/9/7p1/4K4/3nA2R1/5A3 b\n"
"9/4C4/4ka3/9/9/9/9/9/4N4/3AKA3 b\n"
"6b2/4a4/3ak4/9/4P4/9/9/4K4/9/3ARA2r b\n"
"4P4/4ak3/3a1N3/9/9/9/9/3A1N3/9/4K1n2 b\n"
"9/4kN3/3a1a3/9/2b3b2/9/9/3KBp3/4N4/9 b\n"
"9/9/5k3/9/9/9/9/9/4R4/4KABCc b\n"
"4ka3/C8/5a3/p8/4p4/9/5p3/3AK4/4A4/9 b\n"
"9/9/5k3/9/6b2/9/4P4/B2AK4/4C4/6B1c b\n"
"3kNa3/9/5a3/9/6b2/9/9/3ApA3/9/3K5 b\n"
"4kaR2/9/3a5/9/6b2/9/9/9/7N1/3K2c2 b\n"
"9/9/4k4/9/9/9/9/8B/5R2c/5KB2 b\n"
"9/9/4ka3/9/6b2/9/9/4Bp3/3NKN3/6B2 b\n"
"5k3/9/5aC2/5c3/9/9/8C/B7B/3n1K3/9 b\n"
"9/9/2P1k1P2/9/9/9/9/5A3/4NK2p/5AB2 b\n"
"4P4/5k3/5a3/9/9/9/9/3ApA3/9/5K3 b\n"
"9/9/5k3/9/9/p8/9/3K1Ap2/1N7/9 b\n"
"9/4a4/5k3/9/9/9/9/5Ap2/4C4/2RACK3 b\n"
"4PR3/4a4/4k4/9/2b3b2/6B2/9/5K1n1/9/6B2 b\n"
"5Cb2/9/5k3/9/9/9/4c4/4C4/4A4/3AK4 b\n"
"9/9/3aka2N/9/2b3b2/9/9/9/4N4/3AKA3 b\n"
"4Pa3/4k4/3a1N3/9/6b2/9/9/9/p4K3/9 b\n"
"3kNa3/9/4ba3/9/9/6B2/6P2/9/9/4K3n b\n"
"5k3/9/9/9/9/4R3r/2c6/4KA3/5R3/5A3 b\n"
"5P3/9/4k3b/7P1/9/9/9/5K3/8n/5AR2 b\n"
"5a3/9/2P1k4/9/9/9/9/9/3K5/3ANA2c b\n"
"9/4Nk3/4N4/9/6b2/9/9/3A5/5Rp2/5K3 b\n"
"9/4a4/4k4/9/9/6B1R/9/5A2B/4NK2p/5A3 b\n"
"3k5/8c/4b4/9/9/9/9/3RKA3/4AR3/9 b\n"
"9/9/5kC1b/6p2/6b2/9/9/7Cp/9/4K4 b\n"
"4P4/4k4/3a5/9/6b2/2B6/3C5/3K5/4n4/2B6 b\n"
"3a1Rb2/3Na4/3kb4/9/9/9/9/5K2B/5c3/9 b\n"
"9/9/4k4/9/9/9/6P1C/5n3/7C1/5KB2 b\n"
"9/9/5k3/9/6b2/5p3/9/3A1K3/4R4/2B2AB2 b\n"
"9/9/3k4b/9/2b6/2B2N3/9/5K3/1R7/3A1ABr1 b\n"
"4P4/9/5k3/9/6b2/p8/8P/4BAp2/5K3/5A3 b\n"
"4PP3/4a4/5k3/9/2b3b2/9/6P2/3ApA3/9/5K3 b\n"
"9/3k5/3N5/9/p8/6Bp1/8P/3K5/9/3A5 b\n"
"9/9/5k3/9/9/2P3P2/9/3KB4/3R5/6Bc1 b\n"
"6b2/5c3/5k3/9/2P6/9/9/9/4N4/3AKA3 b\n"
"9/5k3/5C2R/8p/9/9/9/4BK3/9/8c b\n"
"9/9/5k3/9/9/9/5Np2/4BK3/4C4/3A2B2 b\n"
"9/9/4k4/9/9/9/6p2/3ABK3/3RR4/5A3 b\n"
"9/4Ck3/4N4/8p/9/6B2/9/5Ap2/5K3/6B2 b\n"
"9/9/4ka3/9/6b2/6B2/5R3/5K1R1/8n/6B2 b\n"
"1N2k4/2c6/9/9/9/9/9/3K1n2B/9/5C3 b\n"
"9/3k5/3N5/9/6b2/4p1N2/8n/9/4K4/3A5 b\n"
"5k3/9/9/8p/9/9/9/B8/9/1R1KcAB2 b\n"
"9/9/5k3/9/6b2/5p3/9/4BK3/3R5/4RAB2 b\n"
"9/9/4Rk3/9/4c4/9/4P4/4Rc3/9/4K4 b\n"
"5a1N1/9/b2ak4/4p4/6p2/6B2/9/5K3/8p/9 b\n"
"9/9/4k4/9/9/9/9/9/5R1Nc/5KB2 b\n"
"3a1a3/9/4kC3/4p4/9/9/9/5A1C1/4nK3/9 b\n"
"9/3k5/9/9/2p6/2B6/9/5K1pB/7N1/9 b\n"
"9/8c/b4k2b/9/9/9/9/4C4/4N4/3AK4 b\n"
"9/9/5k3/9/2b3b2/9/5Np2/3A1K3/4C4/3A5 b\n"
"9/9/4k1P2/9/9/9/9/7cB/4AC3/3AK1B2 b\n"
"4P4/4C4/3k1a3/9/9/9/9/5A3/3Np4/3K5 b\n"
"4k1b2/4a2CC/5a3/9/9/9/8r/5K3/9/5R3 b\n"
"9/4Rk3/3aPa3/p8/9/9/9/9/9/5K3 b\n"
"5P3/9/4ka2b/9/9/9/6P2/9/4N4/3AKA3 b\n"
"9/4k4/4C4/8p/9/4p4/5C3/4KA3/9/9 b\n"
"3a5/4k2c1/9/9/9/9/9/5A3/3R1K1cR/9 b\n"
"9/4C4/3kb4/9/6b2/9/9/9/4c4/4KC3 b\n"
"9/2ck1R3/4b4/9/9/9/9/4Rc3/9/5K3 b\n"
"2b1C1b2/4ak3/9/9/9/9/9/5R3/9/3AKAn2 b\n"
"9/9/3aka3/8P/9/9/9/3K4B/9/4c3C b\n"
"4C4/4a4/b2ak3R/9/6b2/9/9/3K1A3/9/2r2A3 b\n"
"9/3ka4/4Ra3/9/6b2/9/9/3ApA3/9/3K5 b\n"
"3ak4/4a4/9/1P7/6b1R/9/8P/9/9/4K3c b\n"
"9/4a4/3abk2R/9/6b2/9/4P4/3K5/9/8n b\n"
"3a1k3/9/9/p8/9/9/5Cp2/3A1K2B/9/9 b\n"
"9/4a1C2/5k3/p8/9/8p/9/5A1pB/9/5KB2 b\n"
"5aC2/4ak3/8b/9/8c/9/4P4/9/9/4KA3 b\n"
"3Ck4/9/8c/9/9/2B5c/9/3K4N/9/2B6 b\n"
"3a1C3/5k3/5N2b/9/6b2/9/9/5K3/9/7n1 b\n"
"9/9/3k5/9/9/3p5/9/3K1A3/4A2n1/6R2 b\n"
"3aNk3/4aN3/9/9/6b2/9/9/B8/9/4cKB2 b\n"
"4k4/4a4/5a3/9/4n4/9/8n/5K3/4A2R1/4RA3 b\n"
"5k3/4a3R/b7b/9/9/9/8c/3K4B/9/3A5 b\n"
"4k4/8R/4ba2b/9/9/9/8c/B3KA2B/4A4/9 b\n"
"9/9/3aka2R/9/6b2/9/4p1P2/4BA3/4K4/9 b\n"
"9/9/5k3/8R/9/7n1/4P4/3K5/9/9 b\n"
"3aCa3/5k3/4bN3/9/9/9/9/7pB/5K3/9 b\n"
"9/9/3aka3/9/2b3b2/9/9/5A3/4AK3/2B2RB1n b\n"
"9/5k3/9/9/9/1CB6/3C5/3A4B/n2K5/6n2 b\n"
"9/4a4/3ak4/9/9/6P2/4P4/7N1/4K4/8n b\n"
"9/9/5k3/9/9/1R3p3/4n4/4BK3/9/9 b\n"
"9/9/4k1P2/9/9/9/9/7cB/4AN3/3AK1B2 b\n"
"2NC1a3/9/3kba3/9/9/9/9/4KA3/7n1/5A3 b\n"
"9/9/5k3/9/2b3b2/5p3/9/4BK3/4R4/5RB2 b\n"
"9/4a4/3a1k3/9/9/9/9/4K3R/9/4RA2r b\n"
"9/9/5k3/8p/9/9/4C4/5ARp1/9/5K3 b\n"
"9/3k5/3a1a3/9/9/9/9/4R4/4AK3/5C2r b\n"
"9/9/4k4/9/9/9/9/8R/5R1c1/5KB2 b\n"
"4PCb2/4k4/3a1a3/9/6bn1/9/9/9/5K3/9 b\n"
"2b1C1b2/4k4/3a1a3/9/9/9/3C5/5A3/3K5/5An2 b\n"
"9/4R4/3aka3/9/9/9/9/9/4N4/3AKA3 b\n"
"5P3/4k4/3aNa3/9/6b2/9/9/5A3/9/4KAn2 b\n"
"9/4a4/3a1k3/9/6b2/5p3/9/3A1K2B/4C4/3A2B2 b\n"
"8c/9/4k4/9/9/9/9/5C3/5N3/5K3 b\n"
"9/4k3C/4b4/9/9/6B2/8r/4KA2B/4R4/9 b\n"
"R3C4/4k4/5a3/9/6b2/9/9/5K3/9/8c b\n"
"9/8c/b4k2b/9/9/9/9/4C4/4A4/3AK4 b\n"
"4k4/9/P8/9/2p5p/6B2/8P/5K3/9/9 b\n"
"5Pb2/4k4/5N2b/9/9/6B2/8n/5K3/9/5AB2 b\n"
"6R2/4nk3/4ba2b/9/9/9/9/9/9/1C1K3n1 b\n"
"R1b2k3/9/b8/9/2P6/9/9/9/9/3K3Rr b\n"
"4k1b1R/9/8b/6n2/9/6B2/9/4cK3/4A4/9 b\n"
"9/3k5/8C/9/6b2/9/9/4BK3/4AC3/5A2n b\n"
"4k4/4aN3/3ab4/8p/6b2/9/9/9/5K3/9 b\n"
"9/4a4/3a1k3/9/6b2/5p3/9/4BK3/4C4/3A2B2 b\n"
"9/9/3aka3/9/6b2/9/8P/5A3/5K1p1/2B2AB2 b\n"
"4k4/4a4/9/9/9/9/9/4BK3/4AC3/5AB1n b\n"
"9/9/4k4/9/9/8R/6R2/5A2n/5K1C1/9 b\n"
"9/3k2P2/5a3/9/9/9/6p2/5K3/4ARR2/5A3 b\n"
"9/9/4k4/9/4C4/9/9/9/5K3/5A2n b\n"
"3N5/4k4/7cN/9/9/9/9/5K2B/9/3A4c b\n"
"9/4a4/5k3/9/9/5p3/9/3A1K3/4C4/3A2B2 b\n"
"3NkP3/4a4/5a3/9/9/9/9/4KA3/4A2n1/9 b\n"
"9/4k4/5a3/9/9/9/9/9/5K3/1CN5c b\n"
"9/9/3k5/6p2/4P4/9/p8/3A1K3/9/3A3Rp b\n"
"9/9/4k4/9/9/9/9/1C3K3/3N5/5nB2 b\n"
"4k4/2P6/4Na3/9/9/9/9/3AK4/9/4cAB2 b\n"
"4Nk3/4a4/4b4/9/9/9/9/3A1Ap2/5K3/9 b\n"
"4PP3/4k4/3a1a3/9/2b3b2/9/9/9/4N4/3AKA3 b\n"
"2b1Ra2N/4a4/5k3/8r/6b2/9/9/3K5/4A4/9 b\n"
"3aP1R2/9/3k4b/9/6b2/9/9/3A1A3/5K3/4n4 b\n"
"3kNa3/4a4/9/9/2b3b2/6B2/9/5K1C1/8n/6B2 b\n"
"5R3/5k3/5a2b/6p2/6b2/9/9/9/8p/4K1B2 b\n"
"9/3k5/3a5/9/6b2/6B2/9/5K1R1/8n/6B2 b\n"
"3a5/5k3/5a3/9/9/8p/4C1p2/7pB/9/5KB2 b\n"
"9/5k3/C7r/p8/9/9/9/5A3/3K1R3/5A3 b\n"
"9/R3k3c/5a3/9/9/9/9/4c4/5K3/5C3 b\n"
"3k5/7c1/4b4/9/9/2B6/9/2RRKA3/4A4/6B2 b\n"
"9/9/3k1a3/9/6b2/9/3Np4/3KB4/4N4/5A3 b\n"
"3k5/8C/9/9/7n1/9/9/3A1K2c/9/4NA3 b\n"
"3k5/2c6/3aR4/9/6b2/2B6/9/3K5/9/2B5p b\n"
"9/9/4k2P1/9/9/9/9/4Cp3/9/3ACK3 b\n"
"5R3/4a4/3k1a3/9/6PR1/9/9/5K2B/9/8r b\n"
"4Pa3/4k4/4ba3/9/9/9/3RP4/4K1n2/9/9 b\n"
"9/9/4k4/9/9/2R6/9/5K2c/6n2/6B2 b\n"
"2bRra3/9/4ka3/9/9/9/9/9/9/3ACKB2 b\n"
"3a1a3/8R/3k5/9/9/9/6p2/5K1p1/7p1/3A5 b\n"
"9/4a4/4ka3/9/9/2Bp4p/9/9/1N7/5K3 b\n"
"4P4/3Nk4/3a5/9/6b2/9/4p4/4BK3/4A4/9 b\n"
"5a3/4a4/3Nk4/9/9/9/6P2/9/5N3/3K3n1 b\n"
"9/9/5k3/9/2b3b2/5p3/9/3A1K3/4R4/5AB2 b\n"
"3C5/3kR4/5a3/9/9/9/9/4KA3/4A2n1/9 b\n"
"4P4/3k5/9/9/6b2/9/6P1R/4K4/3n5/9 b\n"
"9/4a4/3kRa3/2p5p/6b2/9/9/8B/9/4K1B2 b\n"
"9/9/5k3/9/9/9/4P4/B2AK4/4C4/6B1c b\n"
"9/5k3/5a2C/8p/6b2/9/9/9/5K3/3A1A2p b\n"
"9/4k4/5N3/9/9/9/8n/5K3/9/5AB2 b\n"
"3k5/3N5/5a3/9/9/9/9/9/9/2RKcA2N b\n"
"4k4/4a3N/5a3/9/8r/9/7R1/5A3/4K2p1/9 b\n"
"9/4a4/5k3/9/9/5p3/9/4BK3/4C4/3A2B2 b\n"
"9/9/4ka3/9/2b3b2/6B2/5R3/5K1R1/8n/6B2 b\n"
"9/3k5/4b4/8R/9/8R/9/8r/9/1n3K3 b\n"
"5k3/1R7/3a5/6p2/9/9/9/3K1n1n1/9/6B2 b\n"
"3P5/9/b2Ck4/9/9/9/4p4/4BK3/9/9 b\n"
"2b1C1b2/4ak3/9/9/9/9/9/5C3/9/3AKAn2 b\n"
"4P4/4k4/3Nb4/9/6b2/9/9/9/3K3n1/9 b\n"
"9/9/5k3/8p/9/9/9/3K5/4A4/3A1Rp1p b\n"
"9/3k5/3a5/9/9/8C/4P1P2/7n1/4K4/9 b\n"
"3aNk3/9/5aP2/9/9/9/9/4K4/4A4/3c1A3 b\n"
"3a5/4k4/5a3/9/9/9/9/5RC1c/3K1p3/9 b\n"
"4ka3/2P1a4/9/9/9/5C3/9/9/5K3/5R2r b\n"
"5k3/8P/9/9/9/9/4p1P2/B2A1Ap2/9/5KB2 b\n"
"3k1a3/5R3/5a3/9/8c/5p3/9/4KA3/4A4/6B2 b\n"
"2b2k3/4aN3/5a2N/9/6b2/9/5c3/5K3/9/5AB2 b\n"
"9/9/4k4/9/6b2/9/9/8B/4AC3/3AKRB1n b\n"
"9/9/4k4/9/4P4/9/8r/4KA3/5R3/9 b\n"
"9/9/5k3/9/9/9/6P2/9/4N3c/2RAKA3 b\n"
"9/9/4k4/9/9/9/6P1P/5A3/5K1p1/5A3 b\n"
"4k4/9/8P/9/9/9/Np7/5K2B/9/8c b\n"
"9/9/5k3/9/6b2/9/5cP2/5A3/5R3/5K3 b\n"
"9/3k5/c8/8C/9/9/9/3A1K2B/4A2N1/8c b\n"
"5k3/4R4/3a1a3/9/9/9/9/3ABK3/3R5/6B1r b\n"
"9/5k3/5c3/9/9/1R4B1c/9/4BK3/5N3/9 b\n"
"5k3/7c1/4R4/9/6b2/9/9/4K4/9/4R1B1c b\n"
"3aR1b2/3ka4/4b4/9/9/9/9/4K3B/3nA4/9 b\n"
"9/9/3k1a3/9/9/9/6p2/5K3/4ARR2/5A3 b\n"
"3aC1R2/9/4ka2b/9/9/9/9/5K2B/9/5c3 b\n"
"3P4c/9/b3k4/9/6b2/9/9/5N3/5R3/5K3 b\n"
"3aC4/5k3/4ba3/p8/9/9/9/5K3/9/3A1A2p b\n"
"4k4/4R4/3a1ac2/9/9/9/9/5A1pB/4K4/3A2B2 b\n"
"9/9/4k1P2/9/9/9/9/5K2p/4ANN2/9 b\n"
"9/9/4ka3/9/9/9/9/5N3/5K3/2B2RB1n b\n"
"4Ca3/4a4/4k4/9/2b3b2/9/9/9/4N4/3AKA3 b\n"
"9/9/5k3/9/9/9/9/9/4C4/2B1KABCc b\n"
"9/4aNR2/4ka3/7n1/9/9/9/9/9/5K3 b\n"
"9/4a4/3aNk3/9/9/2p5p/9/9/9/3KN4 b\n"
"9/9/3k5/9/9/9/3Rp4/3KB4/4N4/5R3 b\n"
"9/5k3/3ara3/9/9/9/9/3ABK3/3R5/6B2 b\n"
"3k5/4a4/4ba3/9/9/4R4/6R2/4K3B/4A2n1/9 b\n"
"9/9/5k3/9/8c/9/4P4/8B/9/3RK4 b\n"
"9/9/2P2k3/8p/9/9/9/3A5/3K5/4R1B1c b\n"
"3a1R3/9/4ka3/9/4p4/9/9/1n1K5/9/9 b\n"
"9/5k3/3aP4/5n3/9/9/9/3K1A3/9/1Np6 b\n"
"9/9/5k3/9/6b2/9/4p1P2/3ABA3/9/5K3 b\n"
"5k3/9/3a5/5C3/9/9/9/3R1K3/9/3r1R3 b\n"
"5k3/5N3/9/9/9/9/9/9/5K3/2C1n4 b\n"
"9/9/5k3/8N/9/9/9/5A3/4KR3/8r b\n"
"9/9/5k3/9/9/9/5Rp2/3A1K3/4R4/5A3 b\n"
"3k2b2/6R2/9/9/6b2/9/5n3/9/5K3/4nAB2 b\n"
"9/4P4/4k4/9/9/9/4Pp3/4KA3/9/9 b\n"
"9/9/3k5/9/7R1/4R4/6n2/5K3/9/9 b\n"
"5c3/9/4Rk3/9/9/9/9/5C3/5N3/5K3 b\n"
"9/4a4/3Rk4/2p6/4c4/2B6/9/3K5/9/3A2B2 b\n"
"4P4/4a4/4k4/9/9/9/9/4BRp2/9/4K4 b\n"
"4ka3/2r1a3N/9/9/9/9/1R7/9/6p2/3K5 b\n"
"9/4Nk3/4N4/8p/9/6B2/9/5Ap2/5K3/6B2 b\n"
"9/5k3/4bN2b/p7N/9/6Bp1/9/9/9/5K3 b\n"
"5kb2/9/4b4/9/8r/6P2/9/3K4B/8R/6B2 b\n"
"9/4k4/b3N3b/9/9/9/9/5KCp1/6C2/9 b\n"
"9/3k5/8C/9/9/6B2/9/4BK3/4AC3/5A2n b\n"
"9/9/4k3b/9/9/9/p8/2RA1K1p1/7p1/9 b\n"
"3c5/4a4/4ka3/9/9/9/6Rp1/5K3/9/8R b\n"
"4P4/4a4/4k4/9/9/9/4p4/3CBK3/9/9 b\n"
"9/3k5/3a5/9/9/4R4/7rn/3K5/9/4RA3 b\n"
"3ak4/5N3/3a4b/9/9/9/9/n8/p8/4NK3 b\n"
"3a1a3/5kC2/8R/6p2/6b2/9/9/8p/9/4K4 b\n"
"9/9/5k3/9/2b3b2/9/9/4KA3/4NN3/6c2 b\n"
"9/9/4k4/9/8P/6B2/4n3P/5K1R1/9/5AB2 b\n"
"9/4kC3/5a3/8p/9/9/9/3A1A3/9/5KRp1 b\n"
"9/3ka4/4ba3/9/9/3p3R1/9/3KB4/9/7n1 b\n"
"5P3/9/5k2b/9/9/9/9/3AK1C2/7n1/5A1C1 b\n"
"9/9/4bk3/6p2/2b6/2P3C2/9/5A1p1/9/5K3 b\n"
"3k1a3/9/9/9/9/9/9/8B/9/2RpcKB2 b\n"
"9/9/4k4/9/9/9/9/5K2B/4NNC2/8c b\n"
"3R1P3/4a4/P4kc1P/9/9/9/9/9/9/3K5 b\n"
"C5b2/4a4/3k1a3/P8/9/8P/9/5K3/9/3c5 b\n"
"9/5P3/5k3/9/9/9/4Pp3/4K4/9/9 b\n"
"9/8R/5k3/9/9/9/9/4BAp1B/9/3ACK3 b\n"
"9/2c6/3k5/9/2b3b2/9/9/3AKR3/4R4/9 b\n"
"9/9/4k3P/p8/9/9/4Pp3/9/9/3K4C b\n"
"4k4/4aC3/3a3P1/p8/9/9/9/5Ap2/9/3K5 b\n"
"3aPa3/5k3/9/9/2b3b2/9/9/B4R3/3K5/6n2 b\n"
"9/4Rk3/5a3/6p1p/6b2/9/9/9/4K4/6B2 b\n"
"9/9/5k3/9/4P1b1c/9/4P4/9/4N4/3AK4 b\n"
"3aCa3/4Rk3/4N4/9/9/9/9/9/4K4/8n b\n"
"9/9/4ka3/9/2b3b2/9/8P/9/5R3/2B2KBp1 b\n"
"3k5/3Na4/9/9/9/4C4/6n2/5K3/4A2C1/9 b\n"
"6N2/3k5/3a5/9/9/9/8R/9/4N3r/3AK4 b\n"
"6b2/3k5/5a3/5P3/9/9/9/8r/9/5KR2 b\n"
"3k5/3N5/5a3/9/9/9/9/9/9/2RKcA2R b\n"
"3R5/4a4/5k3/4p4/9/9/9/5A3/5K3/7Cn b\n"
"9/9/4k4/9/8C/9/4n3P/5K3/9/5AB2 b\n"
"9/9/3k5/N8/9/4p4/5N3/4K4/2c1A4/9 b\n"
"5a3/5R3/3k1a3/9/9/9/4P4/4R4/5c3/5K3 b\n"
"2b1Ra3/3ka4/3N4b/1n7/9/9/9/9/9/3K1A3 b\n"
"9/9/4k4/9/9/9/2P3P1P/5A3/5K1p1/5A3 b\n"
"5k3/5N3/9/9/2b3b2/9/9/5A3/7n1/3AK1B2 b\n"
"9/9/5k3/9/5P3/6B2/4P4/7R1/3K5/2rA2B2 b\n"
"9/4k4/4Na3/9/9/9/9/6R2/8n/5K1R1 b\n"
"5c3/9/b2Rk4/9/2b6/9/9/4B3p/9/4KA3 b\n"
"4C1b2/4k3N/5a2b/9/9/9/9/3A1K3/9/2c2A3 b\n"
"4k4/4aN3/4b4/8p/9/9/9/9/5K3/9 b\n"
"3kNa3/4a4/9/9/6b2/6B2/9/5K1C1/8n/6B2 b\n"
"3k5/3N5/5a3/9/9/9/9/9/4A4/2CKcAB2 b\n"
"5Nb2/5k3/3a5/1R7/9/9/4n4/3K5/9/9 b\n"
"9/9/5k3/9/9/9/5pP1P/9/4CK3/3R5 b\n"
"6b1R/7cP/4bk3/9/9/9/9/5n3/4K4/9 b\n"
"9/4a4/4ka3/9/9/R8/9/B2K5/6n2/8n b\n"
"4k4/4a4/4P4/9/6b2/9/4p1P2/4BA3/9/3K5 b\n"
"9/9/5k3/9/6b2/6B2/9/5C3/9/3AK1n2 b\n"
"9/9/3ak4/4p3p/9/9/9/8C/5K3/6p2 b\n"
"8C/9/3k1a3/9/9/9/9/B4K2B/9/8c b\n"
"9/4a4/5k3/9/9/5p3/9/4BK3/4N4/3R2B2 b\n"
"9/9/3a1k3/9/6b2/5p3/9/4BK3/4R4/5R3 b\n"
"3a1k3/9/5a3/9/9/8p/4p4/4BA3/4NK3/9 b\n"
"3a1CR2/4k4/5a2b/9/9/9/4p4/4BK3/4A4/9 b\n"
"9/9/5k3/9/9/9/4R4/3K5/9/8r b\n"
"9/9/4bk3/8p/9/9/5Cp2/3A1K3/9/3A1N3 b\n"
"5P3/4a4/4ka2P/9/6b2/9/6P2/9/4N4/3AKA3 b\n"
"2b1Ra3/4a4/3k5/9/6b2/9/9/9/9/4K2n1 b\n"
"9/9/4k4/9/6b2/9/6P2/4BRp2/9/4K4 b\n"
"5a3/9/3k1a3/9/9/9/6P2/3N4B/3K5/4c4 b\n"
"9/9/5k2b/9/9/1pB6/5Rp2/3A1K3/9/6B2 b\n"
"3a5/4a4/4k4/p8/9/9/5p3/5Ap1B/3K3N1/3A5 b\n";
    }

    std::vector<std::string> fens;
    std::istringstream lines(data);
    for (std::string line; std::getline(lines, line); )
        if (!line.empty() && line != "\r") fens.push_back(line);

    if (fens.empty()) {
        return init;
    }

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, fens.size() - 1);
    std::string fen = fens[dis(gen)];

    std::istringstream fenStream(fen);
    std::string boardPart;
    std::getline(fenStream, boardPart, ' ');
    std::string sidePart;
    std::getline(fenStream, sidePart);

    std::istringstream rowStream(boardPart);
    std::string row;
    int r = 0;
    while (std::getline(rowStream, row, '/') && r < 10) {
        int c = 0;
        for (char ch : row) {
            if (c >= 9) return init;
            if (ch >= '1' && ch <= '9') {
                c += (ch - '0');
            }
            else {
                int piece;
                switch (ch) {
                case 'k': piece = BK_JIANG; break;
                case 'a': piece = BK_SHI; break;
                case 'b': piece = BK_XIANG; break;
                case 'n': piece = BK_MA; break;
                case 'r': piece = BK_JU; break;
                case 'c': piece = BK_PAO; break;
                case 'p': piece = BK_BING; break;
                case 'K': piece = RD_SHUAI; break;
                case 'A': piece = RD_SHI; break;
                case 'B': piece = RD_XIANG; break;
                case 'N': piece = RD_MA; break;
                case 'R': piece = RD_JU; break;
                case 'C': piece = RD_PAO; break;
                case 'P': piece = RD_BING; break;
                default: return init;
                }
                board[r][c] = piece;
                c++;
            }
        }
        if (c != 9) {
            return init;
        }
        r++;
    }
    if (r != 10) {
        return init;
    }

    if (sidePart.empty() || sidePart[0] != 'b'
        || std::count(boardPart.begin(), boardPart.end(), 'k') != 1
        || std::count(boardPart.begin(), boardPart.end(), 'K') != 1) {
        return init;
    }

    return board;
}

void CChineseChess::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        reinterpret_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(326),
        pWnd ? pWnd->MyViewFrame.GetSafeHwnd() : nullptr,
        CChineseChess::DlgProc
    );
    if (m_hwnd) ShowWindow(m_hwnd, SW_SHOW);
    else       Logger::Error("Failed to create CChineseChess.\n");
}

void CChineseChess::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("EasterEggTitle", buffer))
        SetWindowText(hWnd, buffer);

    RECT rc; GetClientRect(hWnd, &rc);
    clientW = rc.right - rc.left; clientH = rc.bottom - rc.top;
    calcLayout();

    newGame();
    initialized = true;
}

void CChineseChess::Close(HWND& hWnd)
{
    DestroyWindow(hWnd);
}

void CChineseChess::calcLayout()
{
    if (!m_hwnd || clientW <= 0 || clientH <= 0) return;
    xiangqiHeader.resize(m_hwnd, clientW, clientH, Translations::TranslateOrDefault(
        "EasterEggChessPlayingMessage", "You found the easter egg :-)   Press R to restart, press Z to retract, press E to generate an end-game"));
    auto grid = xiangqiHeader.grid(clientW, clientH, 9, 10);
    cell = grid.cell;
    boardW = cell * 8;
    boardH = cell * 9;
    leftX = grid.left + cell / 2;
    topY = grid.top + cell / 2;

    if (hfText) DeleteObject(hfText);
    LOGFONTW lf{};
    lf.lfHeight = -std::max(10, cell / 3);
    lf.lfWeight = FW_SEMIBOLD;
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei");
    hfText = CreateFontIndirectW(&lf);
}

void DrawStar(HDC hdc, int x, int y, int cell, bool left, bool right, bool up, bool down)
{
    int d = std::max(2, cell / 16);
    int l = std::max(4, cell / 8);

    if (left && up) {
        MoveToEx(hdc, x - d, y - d, nullptr);
        LineTo(hdc, x - d - l, y - d);
        MoveToEx(hdc, x - d, y - d, nullptr);
        LineTo(hdc, x - d, y - d - l);
    }
    if (right && up) {
        MoveToEx(hdc, x + d, y - d, nullptr);
        LineTo(hdc, x + d + l, y - d);
        MoveToEx(hdc, x + d, y - d, nullptr);
        LineTo(hdc, x + d, y - d - l);
    }
    if (left && down) {
        MoveToEx(hdc, x - d, y + d, nullptr);
        LineTo(hdc, x - d - l, y + d);
        MoveToEx(hdc, x - d, y + d, nullptr);
        LineTo(hdc, x - d, y + d + l);
    }
    if (right && down) {
        MoveToEx(hdc, x + d, y + d, nullptr);
        LineTo(hdc, x + d + l, y + d);
        MoveToEx(hdc, x + d, y + d, nullptr);
        LineTo(hdc, x + d, y + d + l);
    }
}

void CChineseChess::draw(HDC hdc)
{
    RECT rc; GetClientRect(m_hwnd, &rc);
    HBRUSH bk = CreateSolidBrush(BoardStyle::Wood); FillRect(hdc, &rc, bk); DeleteObject(bk);

    HPEN p = CreatePen(PS_SOLID, 1, BoardStyle::GridLine); HPEN oldp = (HPEN)SelectObject(hdc, p);
    for (int c = 0; c < 9; ++c) {
        int x = leftX + c * cell;
        MoveToEx(hdc, x, topY, nullptr);
        if (c == 0 || c == 8) LineTo(hdc, x, topY + boardH);
        else {
            LineTo(hdc, x, topY + 4 * cell);
            MoveToEx(hdc, x, topY + 5 * cell, nullptr);
            LineTo(hdc, x, topY + boardH);
        }
    }

    for (int r = 0; r < 10; ++r) {
        int y = topY + r * cell;
        MoveToEx(hdc, leftX, y, nullptr);
        LineTo(hdc, leftX + boardW, y);
    }

    auto palaceX = [&](int col)->int { return leftX + col * cell; };
    auto palaceY = [&](int row)->int { return topY + row * cell; };

    MoveToEx(hdc, palaceX(3), palaceY(0), nullptr); LineTo(hdc, palaceX(5), palaceY(2));
    MoveToEx(hdc, palaceX(5), palaceY(0), nullptr); LineTo(hdc, palaceX(3), palaceY(2));

    MoveToEx(hdc, palaceX(3), palaceY(7), nullptr); LineTo(hdc, palaceX(5), palaceY(9));
    MoveToEx(hdc, palaceX(5), palaceY(7), nullptr); LineTo(hdc, palaceX(3), palaceY(9));
    SelectObject(hdc, oldp); DeleteObject(p);

    auto drawStarAt = [&](int r, int c, bool left, bool right) {
        int displayR = 9 - r;
        int cx = leftX + c * cell;
        int cy = topY + displayR * cell;
        DrawStar(hdc, cx, cy, cell, left, right, true, true);
    };

    drawStarAt(3, 0, false, true);
    drawStarAt(3, 2, true, true);
    drawStarAt(3, 4, true, true);
    drawStarAt(3, 6, true, true);
    drawStarAt(3, 8, true, false);

    drawStarAt(6, 0, false, true);
    drawStarAt(6, 2, true, true);
    drawStarAt(6, 4, true, true);
    drawStarAt(6, 6, true, true);
    drawStarAt(6, 8, true, false);

    drawStarAt(2, 1, true, true);
    drawStarAt(2, 7, true, true);

    drawStarAt(7, 1, true, true);
    drawStarAt(7, 7, true, true);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, BoardStyle::Notation);
    HFONT oldf = (HFONT)SelectObject(hdc, hfText);
    const wchar_t* ch1 = L"楚河"; const wchar_t* ch2 = L"汉界";
    int riverY = topY + boardH / 2;
    TextCenter(hdc, leftX + 3 * cell, riverY, ch1);
    TextCenter(hdc, leftX + 5 * cell, riverY, ch2);

    int pieceRadius = cell * 39 / 100;
    int markerRadius = pieceRadius + std::max(2, cell / 24);
    if (selR >= 0 && selC >= 0) {
        std::vector<Move> legal;
        bd.generate(legal);
        for (const auto& m : legal) {
            if (m.sr != selR || m.sc != selC) continue;
            int radius = m.capture ? markerRadius : cell / 12;
            DrawCircle(hdc, leftX + m.tc * cell, topY + (9 - m.tr) * cell,
                radius, BoardStyle::Target, BoardStyle::TargetOutline);
        }
        int displayR = 9 - selR; 
        int cx = leftX + selC * cell;
        int cy = topY + displayR * cell;
        DrawCircle(hdc, cx, cy, markerRadius, BoardStyle::Selection, BoardStyle::SelectionOutline);
    }

    if (aiLastMoveFromR >= 0 && aiLastMoveFromC >= 0) {
        int displayR = 9 - aiLastMoveFromR;
        int cx = leftX + aiLastMoveFromC * cell;
        int cy = topY + displayR * cell;
        DrawCircle(hdc, cx, cy, cell / 5, BoardStyle::LastMove, BoardStyle::LastOutline);
    }
    if (aiLastMoveToR >= 0 && aiLastMoveToC >= 0) {
        int displayR = 9 - aiLastMoveToR;
        int cx = leftX + aiLastMoveToC * cell;
        int cy = topY + displayR * cell;
        DrawCircle(hdc, cx, cy, markerRadius, BoardStyle::LastMove, BoardStyle::LastOutline);
    }

    for (int r = 0; r < 10; ++r) for (int c = 0; c < 9; ++c) {
        int p = bd.g[r][c];
        if (!p) continue;
        int displayR = 9 - r;
        int cx = leftX + c * cell;
        int cy = topY + displayR * cell;
        bool red = IsRed(p);
        COLORREF face = red ? BoardStyle::Ivory : RGB(235, 240, 245);
        COLORREF frame = red ? RGB(190, 40, 40) : BoardStyle::Navy;
        DrawCircle(hdc, cx, cy, pieceRadius, face, frame);

        const wchar_t* name = L"?";
        switch (p) {
        case BK_JU: name = L"車"; break; case RD_JU: name = L"俥"; break;
        case BK_MA: name = L"馬"; break; case RD_MA: name = L"傌"; break;
        case BK_XIANG: name = L"象"; break; case RD_XIANG: name = L"相"; break;
        case BK_SHI: name = L"士"; break; case RD_SHI: name = L"仕"; break;
        case BK_JIANG: name = L"將"; break; case RD_SHUAI: name = L"帥"; break;
        case BK_PAO: name = L"砲"; break; case RD_PAO: name = L"炮"; break;
        case BK_BING: name = L"卒"; break; case RD_BING: name = L"兵"; break;
        }
        SetTextColor(hdc, red ? RGB(200, 40, 40) : RGB(40, 60, 120));
        TextCenter(hdc, cx, cy, name);
    }

    std::string s;
    if (gameOver) s = Translations::TranslateOrDefault("EasterEggChessGameOverMessage", "Game over - press R to reset, press E to generate an end-game");
    else if (bd.sideToMove == RED) s = Translations::TranslateOrDefault("EasterEggThinking", "AI thinking...     Press R to restart, press Z to retract a move");
    else s = Translations::TranslateOrDefault("EasterEggChessPlayingMessage",
        "You found the easter egg :-)   Press R to restart, press Z to retract, press E to generate an end-game");
    SelectObject(hdc, oldf);
    xiangqiHeader.draw(hdc, s.c_str());
}

void CChineseChess::newGame() {
    computer.cancel();
    bd.reset();
    movesPlayed.clear();
    positions.clear();
    gameOver = false;
    selR = selC = -1;
    aiLastMoveFromR = aiLastMoveFromC = -1;
    aiLastMoveToR = aiLastMoveToC = -1;
    positions[bd.key()]++;
    playOpening();
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void CChineseChess::endWithMessage(const char* msg)
{
    gameOver = true;
    InvalidateRect(m_hwnd, nullptr, TRUE);
    MessageBox(m_hwnd, msg, Translations::TranslateOrDefault("EasterEggGameOverTitle", "Game over"), MB_OK | MB_ICONINFORMATION);
}

void CChineseChess::playOpening()
{
    static constexpr Move openings[] = {
        {7, 7, 7, 4, EMPTY}, {6, 2, 5, 2, EMPTY}, {7, 7, 7, 5, EMPTY},
        {9, 1, 7, 2, EMPTY}, {7, 1, 7, 2, EMPTY}
    };
    static std::mt19937 gen(std::random_device{}());
    std::discrete_distribution<> dis({40, 22, 12, 12, 12});
    Move m = openings[dis(gen)];
    if (std::bernoulli_distribution{}(gen)) {
        m.sc = 8 - m.sc;
        m.tc = 8 - m.tc;
    }
    applyMove(m);
}

void CChineseChess::applyMove(Move m)
{
    bool ai = bd.sideToMove == RED;
    if (ai)
    {
        aiLastMoveFromR = m.sr;
        aiLastMoveFromC = m.sc;
        aiLastMoveToR = m.tr;
        aiLastMoveToC = m.tc;
    }
    bd.doMove(m);
    movesPlayed.push_back({m, bd.key()});
    int count = ++positions[bd.key()];
    selR = selC = -1;
    InvalidateRect(m_hwnd, nullptr, TRUE);

    bool check = bd.checked();
    std::vector<Move> replies;
    if (!bd.generate(replies))
    {
        if (check)
            endWithMessage(ai ? Translations::TranslateOrDefault("EasterEggAICheckMate", "Checkmate! AI wins.")
                : Translations::TranslateOrDefault("EasterEggYouCheckMate", "Checkmate! You win!"));
        else
            endWithMessage(ai ? Translations::TranslateOrDefault("EasterEggYouCannotMove", "No moves. AI wins!")
                : Translations::TranslateOrDefault("EasterEggAICannotMove", "No moves. You win!"));
        return;
    }
    if (count >= 3)
    {
        if (!check) endWithMessage(Translations::TranslateOrDefault("EasterEggRepetition", "Draw by repetition."));
        else endWithMessage(ai ? Translations::TranslateOrDefault("EasterEggAIPerpetualCheckLose", "Perpetual check! AI loses.")
            : Translations::TranslateOrDefault("EasterEggPlayerPerpetualCheckLose", "Perpetual check! You lose."));
        return;
    }
    if (!ai) computer.start(m_hwnd, bd, positions);
    else if (check) PlaySoundW(L"SystemExclamation", NULL, SND_ALIAS | SND_ASYNC);
}

void CChineseChess::playerClick(int x, int y)
{
    if (gameOver || bd.sideToMove != BLACK || x < leftX - cell/2 || y < topY - cell/2) return;
    int c = (x - leftX + cell / 2) / cell;
    int r = 9 - (y - topY + cell / 2) / cell;
    if (!bd.inBoard(r, c)) return;
    if (selR >= 0)
    {
        std::vector<Move> moves;
        bd.generate(moves);
        for (auto m : moves)
            if (m.sr == selR && m.sc == selC && m.tr == r && m.tc == c)
            {
                applyMove(m);
                return;
            }
    }
    if (isPlayerPiece(bd.g[r][c]) && !(selR == r && selC == c))
    {
        selR = r;
        selC = c;
    }
    else selR = selC = -1;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void CChineseChess::undoRound() {
    if (movesPlayed.empty() || (movesPlayed.size() == 1 && bd.sideToMove == BLACK)) return;
    computer.cancel();
    auto pop1 = [&]() {
        if (movesPlayed.empty()) return;
        auto [m, key] = movesPlayed.back();
        movesPlayed.pop_back();
        positions[key]--;
        if (positions[key] == 0)
            positions.erase(key);
        bd.undoMove(m);
    };
    if (bd.sideToMove == RED) {
        pop1();
    }
    else {
        pop1();
        if (!movesPlayed.empty()) pop1();
    }
    gameOver = false;
    selR = selC = -1;
    aiLastMoveFromR = aiLastMoveFromC = -1;
    aiLastMoveToR = aiLastMoveToC = -1;
    if (!movesPlayed.empty())
    {
        auto& m = movesPlayed.back().first;
        aiLastMoveFromR = m.sr;
        aiLastMoveFromC = m.sc;
        aiLastMoveToR = m.tr;
        aiLastMoveToC = m.tc;
    }
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void CChineseChess::endGame()
{
    computer.cancel();
    bd.setEndGame(bd.getEndGame());
    movesPlayed.clear();
    positions.clear();
    gameOver = false;
    selR = selC = -1;
    aiLastMoveFromR = aiLastMoveFromC = -1;
    aiLastMoveToR = aiLastMoveToC = -1;
    positions[bd.key()]++;
    InvalidateRect(m_hwnd, nullptr, TRUE);
    std::vector<Move> legal;
    if (!bd.generate(legal))
        endWithMessage(bd.checked() ? Translations::TranslateOrDefault("EasterEggAICheckMate", "Checkmate! AI wins.")
            : Translations::TranslateOrDefault("EasterEggYouCannotMove", "No moves. AI wins!"));
}

BOOL CALLBACK CChineseChess::DlgProc(HWND hwnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg) {
    case WM_INITDIALOG:
        m_hwnd = hwnd; Initialize(hwnd); 
        m_transparency.Init(hwnd, "ChineseChessOpacity");
        return TRUE;

    case WM_SIZE: {
        RECT rc; GetClientRect(hwnd, &rc);
        clientW = rc.right - rc.left; clientH = rc.bottom - rc.top;
        calcLayout(); InvalidateRect(hwnd, nullptr, TRUE);
        return TRUE;
    }

    case WM_LBUTTONUP: {
        int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        playerClick(x, y);
        return TRUE;
    }

    case WM_KEYUP:
        if (wParam == 'R' || wParam == 'r') { newGame(); return TRUE; }
        if (wParam == 'Z' || wParam == 'z') { undoRound(); return TRUE; }
        if (wParam == 'E' || wParam == 'e') { endGame(); return TRUE; }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        draw(hdc);
        EndPaint(hwnd, &ps);
        return TRUE;
    }

    case BoardGames::ComputerTurn<Board>::Ready: {
        Move move{};
        if (computer.finish(wParam, move)) applyMove(move);
        return TRUE;
    }
    case WM_DESTROY:
        computer.cancel();
        DeleteObject(hfText);
        xiangqiHeader.clear();
        hfText = nullptr;
        m_hwnd = nullptr;
        m_parent = nullptr;
        initialized = false;
        return TRUE;
    case WM_CLOSE:
        Close(hwnd); return TRUE;

    default:
        if (m_transparency.HandleMessage(hwnd, Msg, wParam, lParam, "ChineseChessOpacity"))
            return TRUE;
        break;
    }

    return FALSE;
}