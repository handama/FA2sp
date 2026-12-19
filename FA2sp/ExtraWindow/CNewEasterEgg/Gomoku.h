#pragma once

#include <vector>
#include <bit>
#include <cstdlib>
#include <utility>

namespace Gomoku
{
    // Each line contains the eight neighbours within four intersections.
    // Two bits per intersection: empty, black, white, or edge of the board.
    struct Pattern
    {
        short value = 0;
        unsigned char wins = 0;
        unsigned char openThrees = 0;
        bool five = false;
    };

    inline Pattern classify(unsigned line, unsigned side)
    {
        int own = 1 << 4, blocked = 0;
        for (int i = 0; i < 9; ++i)
        {
            if (i == 4) continue;
            unsigned stone = line & 3;
            line >>= 2;
            if (stone == side) own |= 1 << i;
            else if (stone) blocked |= 1 << i;
        }

        Pattern result;
        unsigned winningSquares = 0;
        for (int start = 0; start <= 4; ++start)
        {
            int window = 31 << start;
            if (window & blocked) continue;
            int count = std::popcount(unsigned(own & window));
            if (count == 5) result.five = true;
            if (count == 4) winningSquares |= window & ~own;
            if (count == 3) result.value += 45;
            if (count == 2) result.value += 6;
        }
        result.wins = static_cast<unsigned char>(std::popcount(winningSquares));
        // An open three can become a straight four with both ends free.
        for (int start = 0; start <= 3; ++start)
            if (!(blocked & (63 << start)) && !(own & (33 << start))
                && std::popcount(unsigned(own & (30 << start))) == 3)
                result.openThrees = 1;
        return result;
    }

    inline int score(const Pattern& p)
    {
        if (p.five) return 10000000;
        if (p.wins >= 2) return 500000 + p.value;
        if (p.wins && p.openThrees) return 100000 + p.value;
        if (p.openThrees >= 2) return 30000 + p.value;
        return 4000 * p.wins + 600 * p.openThrees + p.value;
    }

    class Board
    {
        static constexpr int N = 15;
        static constexpr int directions[][2] = { {1,0}, {0,1}, {1,1}, {1,-1} };
        struct Line
        {
            Pattern sides[2];
        };
        // Identical neighbourhoods recur throughout a game. Build the lookup
        // once, then keep only the 16-bit line codes on the board.
        static const Line& lookup(unsigned code)
        {
            static const auto table = [] {
                std::vector<Line> entries(65536);
                for (unsigned i = 0; i < entries.size(); ++i)
                    entries[i] = {classify(i, 1), classify(i, 2)};
                return entries;
            }();
            return table[code];
        }

        unsigned short lines[N][N][4]{};
        int priorities[N][N]{};

        void refresh(int r, int c, int direction)
        {
            auto [dr, dc] = directions[direction];
            unsigned line = 0;
            for (int i = 4; i >= -4; --i)
            {
                if (!i) continue;
                int y = r + dr * i, x = c + dc * i;
                line = (line << 2) | (inside(y, x) ? cells[y][x] : 3);
            }
            lines[r][c][direction] = static_cast<unsigned short>(line);

            Pattern attacks[2]{};
            for (auto code : lines[r][c])
            {
                const auto& cached = lookup(code);
                for (int s = 0; s < 2; ++s)
                {
                    const auto& p = cached.sides[s];
                    attacks[s].five |= p.five;
                    attacks[s].value += p.value;
                    attacks[s].wins += p.wins;
                    attacks[s].openThrees += p.openThrees;
                }
            }
            int attack = score(attacks[0]), defence = score(attacks[1]);
            int centrality = 14 - abs(r - 7) - abs(c - 7);
            priorities[r][c] = 10 * attack + 9 * defence + centrality;
        }

    public:
        int cells[N][N]{};

        static bool inside(int r, int c)
        {
            return unsigned(r) < N && unsigned(c) < N;
        }

        void set(int r, int c, int stone)
        {
            cells[r][c] = stone;
            priorities[r][c] = -1;
            // Only empty intersections on a line through the changed stone can change.
            for (int k = 0; k < 4; ++k)
            {
                auto [dr, dc] = directions[k];
                for (int i = -4; i <= 4; ++i)
                {
                    int y = r + dr * i, x = c + dc * i;
                    if (inside(y, x) && !cells[y][x]) refresh(y, x, k);
                }
            }
        }

        bool won(int r, int c) const
        {
            if (!cells[r][c]) return false;
            for (auto [dr, dc] : directions)
            {
                int count = 1;
                for (int sign : {-1, 1})
                    for (int i = sign; inside(r + dr*i, c + dc*i)
                        && cells[r + dr*i][c + dc*i] == cells[r][c]; i += sign)
                        ++count;
                if (count >= 5) return true;
            }
            return false;
        }

        std::pair<int, int> bestMove() const
        {
            int best = -1;
            std::pair<int, int> move{-1, -1};
            for (int r = 0; r < N; ++r)
                for (int c = 0; c < N; ++c)
                    if (priorities[r][c] > best)
                    {
                        best = priorities[r][c];
                        move = {r, c};
                    }
            return move;
        }
    };
}
