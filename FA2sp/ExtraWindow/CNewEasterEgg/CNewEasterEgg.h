#pragma once
#include <vector>
#include <random>
#include <chrono>
#include "Gomoku.h"
#include "Xiangqi.h"
#include <FA2PP.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CLoading/Body.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/STDHelpers.h"
#include <CLoading.h>

#pragma warning(push)
#pragma warning(disable: 4154)
class CGoBang
{
public:
    static HWND GetHandle() { return CGoBang::m_hwnd; }
    static void Create(CFinalSunDlg* pWnd);

protected:
    static void Initialize(HWND& hWnd);
    static void Update();
    static void Close(HWND& hWnd);

    static BOOL CALLBACK DlgProc(HWND hwnd, UINT Msg, WPARAM wParam, LPARAM lParam);

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;
    static bool initialized;

    static TransparencyHelper m_transparency;

    static const int BOARD_N = 15;
    static Gomoku::Board board;

    static int cellSize;
    static int boardLeft, boardTop, boardRight, boardBottom;
    static int clientW, clientH;
    static bool playerTurn;
    static bool gameOver;
    static int aiLastMoveR;
    static int aiLastMoveC;
    struct Move { int r, c, who; };
    static std::vector<Move> history;
    static void AIMove();

    static void RecalcLayout();
    static void Render(HDC hdc);
    static void ResetGame();
    static void UndoLastRound(); 
};

class CChineseChess
{
public:
    static HWND GetHandle() { return CChineseChess::m_hwnd; }
    static void Create(CFinalSunDlg* pWnd);

protected:
    static void Initialize(HWND& hWnd);
    static void Close(HWND& hWnd);
    static BOOL CALLBACK DlgProc(HWND hwnd, UINT Msg, WPARAM wParam, LPARAM lParam);

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;
    static bool initialized;

    static TransparencyHelper m_transparency;

    static int clientW, clientH;
    static int leftX, topY, cell, boardW, boardH;
    static HFONT hfText;

    static Xiangqi::Board bd;
    static bool gameOver;
    static int  selR, selC;
    static int aiLastMoveFromR, aiLastMoveFromC;
    static int aiLastMoveToR, aiLastMoveToC;

    static void calcLayout();
    static void draw(HDC hdc);
    static void newGame();
    static void playOpening();
    static void applyMove(Xiangqi::Move move);
    static void playerClick(int x, int y);
    static bool isPlayerPiece(int p) { return Xiangqi::IsBlack(p); }
    static void endWithMessage(const char* msg);
    static void undoRound();
    static void endGame();
};
class CInternationalChess
{
public:
    static void Create(CFinalSunDlg* parent);
};
#pragma warning(pop)