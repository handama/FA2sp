#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <vector>

namespace Chess
{
    enum Piece { Pawn = 1, Knight, Bishop, Rook, Queen, King };
    enum Rights { WhiteShort = 1, WhiteLong = 2, BlackShort = 4, BlackLong = 8 };
    constexpr int White = 1, Black = -1;

    struct Move
    {
        int from = -1, to = -1, promotion = 0, order = 0;
        bool operator==(const Move& m) const
        {
            return from == m.from && to == m.to && promotion == m.promotion;
        }
    };

    inline Move chooseOpening(std::mt19937& rng, Move previous)
    {
        // Prefer central pawns, but give flank openings and knights a turn.
        static constexpr Move moves[] = {
            {52, 36}, // e4
            {51, 35}, // d4
            {62, 45}, // Nf3
            {50, 34}, // c4
            {54, 46}, // g3
            {57, 42}  // Nc3
        };
        std::array weights{36, 28, 14, 12, 6, 4};
        static_assert(weights.size() == std::size(moves));
        for (size_t i = 0; i < weights.size(); ++i)
            if (moves[i] == previous) weights[i] = 0;

        std::discrete_distribution<int> pick(weights.begin(), weights.end());
        return moves[pick(rng)];
    }

    struct Board
    {
        using Move = Chess::Move;
        // a8 = 0, h1 = 63. White pieces are positive.
        std::array<int8_t, 64> squares = {
            -Rook,-Knight,-Bishop,-Queen,-King,-Bishop,-Knight,-Rook,
            -Pawn,-Pawn,-Pawn,-Pawn,-Pawn,-Pawn,-Pawn,-Pawn,
            0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,
            0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,
            Pawn,Pawn,Pawn,Pawn,Pawn,Pawn,Pawn,Pawn,
            Rook,Knight,Bishop,Queen,King,Bishop,Knight,Rook
        };
        int turn = White, rights = 15, ep = -1, halfMoves = 0;

        static constexpr int rays[][2] = {
            {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}
        };
        static constexpr int jumps[][2] = {
            {2,1},{2,-1},{-2,1},{-2,-1},{1,2},{1,-2},{-1,2},{-1,-2}
        };
        static bool inside(int r, int c) { return unsigned(r) < 8 && unsigned(c) < 8; }

        int king(int side) const
        {
            return int(std::find(squares.begin(), squares.end(), side * King) - squares.begin());
        }

        bool attacked(int square, int by) const
        {
            int r = square / 8, c = square % 8;
            for (auto [dr, dc] : jumps)
                if (inside(r + dr, c + dc) && squares[(r + dr)*8 + c + dc] == by * Knight)
                    return true;
            for (auto [dr, dc] : rays)
            {
                bool diagonal = dr && dc;
                for (int y = r + dr, x = c + dc; inside(y,x); y += dr, x += dc)
                {
                    int p = by * squares[y*8 + x];
                    if (!p) continue;
                    if (p == Queen || p == (diagonal ? Bishop : Rook)) return true;
                    if (y == r + dr && x == c + dc &&
                        (p == King || (p == Pawn && diagonal && dr == by))) return true;
                    break;
                }
            }
            return false;
        }

        bool checked() const { return attacked(king(turn), -turn); }

        static int lostRights(int sq)
        {
            switch (sq)
            {
            case 0: return BlackLong;
            case 4: return BlackLong | BlackShort;
            case 7: return BlackShort;
            case 56: return WhiteLong;
            case 60: return WhiteLong | WhiteShort;
            case 63: return WhiteShort;
            default: return 0;
            }
        }

        void doMove(const Move& move)
        {
            int from = move.from, to = move.to, p = squares[from];
            halfMoves = abs(p) == Pawn || squares[to] ? 0 : halfMoves + 1;
            if (abs(p) == Pawn && to == ep) squares[to + 8*turn] = 0;
            if (abs(p) == King && abs(from - to) == 2)
            {
                int rook = to > from ? from + 3 : from - 4;
                squares[(from + to)/2] = squares[rook];
                squares[rook] = 0;
            }
            rights &= ~(lostRights(from) | lostRights(to));
            squares[to] = int8_t(move.promotion ? turn * move.promotion : p);
            squares[from] = 0;
            ep = abs(p) == Pawn && abs(from - to) == 16 ? (from + to)/2 : -1;
            turn = -turn;
        }

        // Return whether ANY legal move exists, including quiet moves when
        // collecting only tactical continuations for quiescence search.
        bool generate(std::vector<Move>& out, bool capturesOnly = false) const
        {
            out.clear();
            bool legal = false;
            int k = king(turn);
            for (int from = 0; from < 64; ++from)
            {
                int p = turn * squares[from];
                if (p <= 0) continue;
                int r = from / 8, c = from % 8;
                auto add = [&](int to) {
                    if (turn * squares[to] > 0 || abs(squares[to]) == King) return;
                    bool promotes = p == Pawn && (to < 8 || to >= 56);
                    bool tactical = promotes || squares[to] || (p == Pawn && to == ep);
                    if (capturesOnly && legal && !tactical) return;
                    Board trial = *this;
                    trial.doMove({from, to});
                    if (trial.attacked(p == King ? to : k, -turn)) return;
                    legal = true;
                    if (promotes)
                        for (int piece : {Queen, Rook, Bishop, Knight}) out.push_back({from, to, piece});
                    else if (!capturesOnly || tactical) out.push_back({from, to});
                };
                if (p == Pawn)
                {
                    int one = from - 8*turn;
                    if (unsigned(one) >= 64) continue;
                    if (!squares[one])
                    {
                        add(one);
                        if (r == (turn == White ? 6 : 1) && !squares[one - 8*turn])
                            add(one - 8*turn);
                    }
                    for (int dx : {-1, 1})
                        if (inside(r, c + dx) && (squares[one + dx]*turn < 0 || one + dx == ep))
                            add(one + dx);
                }
                else if (p == Knight)
                {
                    for (auto [dr, dc] : jumps)
                        if (inside(r + dr, c + dc)) add((r + dr)*8 + c + dc);
                }
                else
                {
                    for (auto [dr, dc] : rays)
                    {
                        if (p == Bishop && (!dr || !dc)) continue;
                        if (p == Rook && dr && dc) continue;
                        for (int y = r + dr, x = c + dc; inside(y,x); y += dr, x += dc)
                        {
                            add(y*8 + x);
                            if (squares[y*8 + x] || p == King) break;
                        }
                    }
                    if (p == King && !capturesOnly && from == (turn == White ? 60 : 4))
                    {
                        for (int dir : {-1, 1})
                        {
                            int rook = dir > 0 ? from + 3 : from - 4;
                            if (!(rights & lostRights(rook)) || squares[rook] != turn * Rook
                                || squares[from + dir] || squares[from + 2*dir]
                                || (dir < 0 && squares[from - 3])) continue;
                            if (!attacked(from, -turn) && !attacked(from + dir, -turn))
                                add(from + 2*dir);
                        }
                    }
                }
            }
            return legal;
        }

        int effectiveEp() const
        {
            if (ep < 0) return -1;
            // An unusable target does not change the legal moves for repetition.
            for (int dx : {-1, 1})
            {
                int from = ep + 8*turn + dx;
                if (unsigned(ep % 8 + dx) >= 8 || squares[from] != turn * Pawn) continue;
                Board trial = *this;
                trial.doMove({from, ep});
                if (!trial.attacked(trial.king(turn), -turn)) return ep;
            }
            return -1;
        }

        uint64_t key() const
        {
            uint64_t h = 14695981039346656037ULL;
            for (auto p : squares) h = (h ^ uint8_t(p)) * 1099511628211ULL;
            return (h ^ ((effectiveEp() + 1) * 32 + rights * 2 + (turn == White))) * 1099511628211ULL;
        }
        uint64_t cacheKey(uint64_t position) const { return position ^ (halfMoves * 0x9e3779b97f4a7c15ULL); }

        bool drawn() const
        {
            if (halfMoves >= 100) return true;
            int knights = 0, colors = 0;
            for (int i = 0; i < 64; ++i)
            {
                switch (abs(squares[i]))
                {
                case Pawn: case Rook: case Queen: return false;
                case Knight: ++knights; break;
                case Bishop: colors |= 1 << ((i/8 + i%8) & 1); break;
                }
            }
            return knights ? knights == 1 && !colors : colors != 3;
        }

        int noMoves(bool check, int mate) const { return check ? -mate : 0; }
        int repetition(int) const { return 0; }
        static constexpr int values[] = {0,100,320,335,500,930,10000};

        int priority(const Move& m) const
        {
            int p = abs(squares[m.from]);
            int victim = abs(squares[m.to]);
            if (p == Pawn && m.to == ep) victim = Pawn;
            if (victim || m.promotion)
                return 20000 + 16 * values[victim] + values[m.promotion] - values[p];
            return p == King && abs(m.to - m.from) == 2 ? 100 : 0;
        }

        int evaluate() const
        {
            int score = 0, material = 0;
            int bishops[2]{};
            for (int i = 0; i < 64; ++i)
            {
                int p = abs(squares[i]);
                if (!p || p == King) continue;
                int side = squares[i] > 0 ? White : Black;
                int rank = side == White ? 7 - i/8 : i/8;
                int center = 14 - abs(2*(i%8) - 7) - abs(2*rank - 7);
                int v = values[p];
                switch (p)
                {
                case Pawn: v += rank*rank*2 + center*2; break;
                case Knight: v += center*5; break;
                case Bishop: v += center*2; ++bishops[side == White]; break;
                case Rook: if (rank == 6) v += 20; break;
                }
                score += side*v;
                material += values[p];
            }
            for (int side : {White, Black})
            {
                int k = king(side);
                if (bishops[side == White] >= 2) score += side*25;
                if (material < 2400)
                    score -= side*4*(abs(2*(k%8)-7) + abs(2*(k/8)-7));
                else if (k/8 == (side == White ? 7 : 0) && (k%8 == 6 || k%8 == 2))
                    score += side*35;
            }
            return turn * score;
        }
    };
}
