#pragma once

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

namespace Xiangqi
{
struct Move {
    int sr, sc, tr, tc;
    int capture;
    int order = 0;
    bool operator==(const Move& m) const { return sr == m.sr && sc == m.sc && tr == m.tr && tc == m.tc; }
};

enum Side { BLACK = 0, RED = 1 };
enum Piece {
    EMPTY = 0,
    BK_JU = 1, BK_MA = 2, BK_XIANG = 3, BK_SHI = 4, BK_JIANG = 5, BK_PAO = 6, BK_BING = 7,
    RD_JU = 9, RD_MA = 10, RD_XIANG = 11, RD_SHI = 12, RD_SHUAI = 13, RD_PAO = 14, RD_BING = 15
};
static inline bool IsRed(int p) { return p >= 9; }
static inline bool IsBlack(int p) { return p > 0 && p < 9; }
static inline Side PieceSide(int p) { return IsRed(p) ? RED : BLACK; }
static inline bool SameSide(int a, int b) { if (a == EMPTY || b == EMPTY) return false; return IsRed(a) == IsRed(b); }

struct Board
{
    using Move = Xiangqi::Move;
    int kingR[2]{0, 9}, kingC[2]{4, 4};
    int g[10][9]{};
    Side sideToMove = RED;
    uint64_t zobristKey = 0;
    static inline uint64_t zobristTable[16][10][9]{};
    static inline int init[10][9] = {
        { BK_JU, BK_MA, BK_XIANG, BK_SHI, BK_JIANG, BK_SHI, BK_XIANG, BK_MA, BK_JU },
        { EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY },
        { EMPTY, BK_PAO, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, BK_PAO, EMPTY },
        { BK_BING, EMPTY, BK_BING, EMPTY, BK_BING, EMPTY, BK_BING, EMPTY, BK_BING },
        { EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY },
        { EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY },
        { RD_BING, EMPTY, RD_BING, EMPTY, RD_BING, EMPTY, RD_BING, EMPTY, RD_BING },
        { EMPTY, RD_PAO, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, RD_PAO, EMPTY },
        { EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY },
        { RD_JU, RD_MA, RD_XIANG, RD_SHI, RD_SHUAI, RD_SHI, RD_XIANG, RD_MA, RD_JU }
    };

    static void initZobrist() {
        static const bool initialized = [] {
            std::mt19937_64 gen(20261219);
            for (auto& piece : zobristTable)
                for (auto& row : piece)
                    for (auto& square : row) square = gen();
            return true;
        }();
        (void)initialized;
    }

    void updateZobristKey() {
        initZobrist();
        zobristKey = 0;
        for (int r = 0; r < 10; ++r)
            for (int c = 0; c < 9; ++c)
            {
                int p = g[r][c];
                if (!p) continue;
                if ((p & 7) == BK_JIANG)
                {
                    kingR[PieceSide(p)] = r;
                    kingC[PieceSide(p)] = c;
                }
                zobristKey ^= zobristTable[p][r][c];
            }
        zobristKey ^= (sideToMove == RED ? 0 : 1);
    }

    void reset() {
        for (int r = 0; r < 10; ++r) for (int c = 0; c < 9; ++c) g[r][c] = init[r][c];
        sideToMove = RED;
        updateZobristKey();
    }

    bool inBoard(int r, int c) const { return r >= 0 && r < 10 && c >= 0 && c < 9; }

    static bool inPalace(Side s, int r, int c) {
        if (s == RED)   return (r >= 7 && r <= 9 && c >= 3 && c <= 5);
        else         return (r >= 0 && r <= 2 && c >= 3 && c <= 5);
    }
    static bool riverCrossed(Side s, int r) {
        return s == RED ? r <= 4 : r >= 5;
    }

    static constexpr int straight[][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    static constexpr int diagonal[][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
    static constexpr int knights[][2] = {{2,1},{2,-1},{-2,1},{-2,-1},{1,2},{1,-2},{-1,2},{-1,-2}};

    bool attacked(Side side, int r, int c) const
    {
        int enemy = side == RED ? 0 : 8;
        for (auto [dr, dc] : straight)
        {
            bool screen = false;
            for (int y = r + dr, x = c + dc; inBoard(y, x); y += dr, x += dc)
            {
                int p = g[y][x];
                if (!p) continue;
                if (screen)
                {
                    if (p == enemy + BK_PAO) return true;
                    break;
                }
                if (p == enemy + BK_JU || (!dc && p == enemy + BK_JIANG)) return true;
                if (p == enemy + BK_BING && y == r + dr && x == c + dc
                    && (dc ? riverCrossed(PieceSide(p), r) : dr == (side == RED ? -1 : 1)))
                    return true;
                screen = true;
            }
        }
        for (auto [dr, dc] : knights)
            if (inBoard(r + dr, c + dc) && g[r + dr][c + dc] == enemy + BK_MA
                && !g[r + dr - dr / 2][c + dc - dc / 2]) return true;
        return false;
    }

    bool inCheck(Side side) const
    {
        return attacked(side, kingR[side], kingC[side]);
    }

    bool generate(std::vector<Move>& out, bool capturesOnly = false) const
    {
        out.clear();
        bool legal = false;
        const auto s = sideToMove;
        Board trial = *this;
        for (int r = 0; r < 10; ++r) for (int c = 0; c < 9; ++c)
        {
            int p = g[r][c];
            if (!p || PieceSide(p) != s) continue;
            int type = p & 7;
            auto add = [&](int y, int x) {
                if (!inBoard(y, x)) return;
                int dst = g[y][x];
                if ((capturesOnly && legal && !dst) || SameSide(p, dst) || (dst & 7) == BK_JIANG) return;
                trial.g[r][c] = EMPTY;
                trial.g[y][x] = p;
                bool safe = type == BK_JIANG ? !trial.attacked(s, y, x) : !trial.inCheck(s);
                trial.g[r][c] = p;
                trial.g[y][x] = dst;
                if (!safe) return;
                legal = true;
                if (dst || !capturesOnly) out.push_back({r, c, y, x, dst});
            };

            switch (type)
            {
            case BK_JU:
            case BK_PAO:
                for (auto [dr, dc] : straight)
                {
                    bool screen = false;
                    for (int y = r + dr, x = c + dc; inBoard(y,x); y += dr, x += dc)
                    {
                        if (!g[y][x])
                        {
                            if (!screen) add(y, x);
                        }
                        else if (type == BK_JU || screen)
                        {
                            add(y, x);
                            break;
                        }
                        else screen = true;
                    }
                }
                break;
            case BK_MA:
                for (auto [dr, dc] : knights)
                    if (inBoard(r + dr, c + dc) && !g[r + dr/2][c + dc/2])
                        add(r + dr, c + dc);
                break;
            case BK_XIANG:
                for (auto [dr, dc] : diagonal)
                    if (inBoard(r + 2*dr, c + 2*dc) && !riverCrossed(s, r + 2*dr)
                        && !g[r + dr][c + dc]) add(r + 2*dr, c + 2*dc);
                break;
            case BK_SHI:
                for (auto [dr, dc] : diagonal)
                    if (inPalace(s, r + dr, c + dc)) add(r + dr, c + dc);
                break;
            case BK_JIANG:
                for (auto [dr, dc] : straight)
                    if (inPalace(s, r + dr, c + dc)) add(r + dr, c + dc);
                break;
            case BK_BING:
                add(r + (s == RED ? -1 : 1), c);
                if (riverCrossed(s, r))
                {
                    add(r, c - 1);
                    add(r, c + 1);
                }
                break;
            }
        }
        return legal;
    }

    void toggleKey(const Move& m, int p)
    {
        zobristKey ^= zobristTable[p][m.sr][m.sc] ^ zobristTable[p][m.tr][m.tc] ^ 1;
        if (m.capture) zobristKey ^= zobristTable[m.capture][m.tr][m.tc];
    }

    void doMove(const Move& m)
    {
        int p = g[m.sr][m.sc];
        toggleKey(m, p);
        if ((p & 7) == BK_JIANG)
        {
            kingR[sideToMove] = m.tr;
            kingC[sideToMove] = m.tc;
        }
        g[m.tr][m.tc] = p;
        g[m.sr][m.sc] = EMPTY;
        sideToMove = sideToMove == RED ? BLACK : RED;
    }

    void undoMove(const Move& m)
    {
        int p = g[m.tr][m.tc];
        toggleKey(m, p);
        sideToMove = sideToMove == RED ? BLACK : RED;
        if ((p & 7) == BK_JIANG)
        {
            kingR[sideToMove] = m.sr;
            kingC[sideToMove] = m.sc;
        }
        g[m.sr][m.sc] = p;
        g[m.tr][m.tc] = m.capture;
    }

    static constexpr int material[] = {0, 550, 270, 120, 120, 10000, 290, 75};

    int priority(const Move& m) const
    {
        int type = g[m.sr][m.sc] & 7;
        if (m.capture) return 20000 + 16 * material[m.capture & 7] - material[type];
        return abs(m.sc - 4) - abs(m.tc - 4) + (type == BK_MA ? 5 : 0);
    }

    int evaluate() const
    {
        int score = 0, horses = 0, cannons = 0, major = 0;
        for (int r = 0; r < 10; ++r) for (int c = 0; c < 9; ++c)
        {
            int p = g[r][c];
            if (!p) continue;
            int sign = IsRed(p) ? 1 : -1;
            int advance = IsRed(p) ? 9 - r : r;
            int center = 4 - abs(c - 4);
            int v = material[p & 7];
            switch (p & 7)
            {
            case BK_BING:
                if (advance >= 5) v += 35 + center * 6 + (advance >= 7 && advance < 9 ? 20 : 0);
                break;
            case BK_MA:
                v += center * 5 + std::min(advance, 9 - advance) * 4;
                horses += sign;
                ++major;
                break;
            case BK_PAO:
                cannons += sign;
                v += center * 2;
                ++major;
                break;
            case BK_JU:
                v += center * 2 + (advance > 0 ? 12 : 0);
                ++major;
                break;
            }
            score += sign * v;
        }
        if (major <= 7) score += 30 * (horses - cannons);
        return sideToMove == RED ? score : -score;
    }

    uint64_t key() const { return zobristKey; }
    uint64_t cacheKey(uint64_t position) const { return position; }
    bool checked() const { return inCheck(sideToMove); }
    bool drawn() const { return false; }
    int noMoves(bool, int mate) const { return -mate; }
    int repetition(int mate) const { return checked() ? mate : 0; }

    int (&getEndGame())[10][9];

    void setEndGame(int(&board)[10][9]) {
        for (int r = 0; r < 10; ++r) for (int c = 0; c < 9; ++c) g[r][c] = board[r][c];
        sideToMove = BLACK;
        updateZobristKey();
    }
};
}
