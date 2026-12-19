#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <stop_token>
#include <unordered_map>
#include <vector>

namespace BoardGames
{
    using Visits = std::unordered_map<uint64_t, int>;

    // Both games score from the side to move. Their terminal and repetition
    // rules differ, so the position supplies those scores.
    template<class Board>
    class Search
    {
        using Move = typename Board::Move;
        using Clock = std::chrono::steady_clock;
        static constexpr int Mate = 30000;
        static constexpr int Limit = 32000;
        static constexpr int MaxDepth = 10;
        static constexpr int Extra = 5;
        enum Bound { Exact, Lower, Upper };
        struct Entry
        {
            uint64_t key;
            Move move;
            int depth, score;
            Bound bound;
        };
        std::vector<Entry> table = std::vector<Entry>(32768);
        std::vector<Move> lists[MaxDepth + Extra + 1];
        uint64_t path[MaxDepth + Extra + 1]{};
        const Visits& history;
        Clock::time_point deadline;
        std::stop_token stop;
        bool aborted = false;
        int nodes = 0;

        int visit(const Board& board, int depth, int ply, int alpha, int beta)
        {
            if ((++nodes & 127) == 0 && (stop.stop_requested() || Clock::now() >= deadline))
            {
                aborted = true;
                return 0;
            }

            const auto key = board.key();
            int repeats = 0;
            if (ply)
            {
                if (auto it = history.find(key); it != history.end()) repeats = it->second;
                // History includes the root. Count only ancestors after it.
                for (int i = ply - 2; i > 0; i -= 2) repeats += path[i] == key;
                if (repeats >= 2) return board.repetition(Mate - ply);
            }
            path[ply] = key;
            const auto cacheKey = board.cacheKey(key);
            auto& slot = table[cacheKey % table.size()];
            bool hit = slot.depth && slot.key == cacheKey;
            if (ply && depth > 0 && !repeats && hit && slot.depth >= depth
                && abs(slot.score) < Mate - 100)
            {
                if (slot.bound == Exact || (slot.bound == Lower && slot.score >= beta)
                    || (slot.bound == Upper && slot.score <= alpha)) return slot.score;
            }

            bool check = board.checked();
            bool capturesOnly = depth <= 0 && !check;
            auto& moves = lists[ply];
            if (!board.generate(moves, capturesOnly))
                return board.noMoves(check, Mate - ply);
            if (board.drawn()) return 0;
            if (depth <= -Extra) return board.evaluate();

            int best = -Limit;
            const int initialAlpha = alpha;
            if (capturesOnly)
            {
                best = board.evaluate();
                if (best >= beta) return best;
                alpha = std::max(alpha, best);
            }
            for (auto& m : moves)
                m.order = hit && m == slot.move ? 1000000 : board.priority(m);
            std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) {
                return a.order > b.order;
            });

            Move choice{};
            for (const auto& m : moves)
            {
                Board next = board;
                next.doMove(m);
                int value = -visit(next, depth - 1, ply + 1, -beta, -alpha);
                if (aborted) return 0;
                if (value > best)
                {
                    best = value;
                    choice = m;
                }
                alpha = std::max(alpha, best);
                if (alpha >= beta) break;
            }
            if (depth > 0 && !repeats)
                slot = { cacheKey, choice, depth, best,
                    best <= initialAlpha ? Upper : best >= beta ? Lower : Exact };
            return best;
        }

    public:
        explicit Search(const Visits& visits) : history(visits) {}

        Move choose(const Board& board, std::stop_token token = {},
            std::chrono::milliseconds budget = std::chrono::milliseconds(150),
            int depthLimit = MaxDepth)
        {
            deadline = Clock::now() + budget;
            stop = token;
            aborted = false;
            auto& moves = lists[0];
            if (!board.generate(moves, false)) return {};
            Move result = moves.front();
            if (moves.size() == 1 || token.stop_requested() || budget.count() <= 0) return result;
            for (int depth = 1; depth <= std::min(MaxDepth, depthLimit); ++depth)
            {
                int value = visit(board, depth, 0, -Limit, Limit);
                if (aborted || board.drawn()) break;
                result = table[board.cacheKey(board.key()) % table.size()].move;
                if (abs(value) >= Mate - 100 || Clock::now() >= deadline || token.stop_requested()) break;
            }
            return result;
        }
    };
}
