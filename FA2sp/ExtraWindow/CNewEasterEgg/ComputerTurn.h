#pragma once

#include "BoardSearch.h"
#include <thread>
#include <windows.h>

namespace BoardGames
{
    // Only the UI thread changes the live position. A generation number also
    // invalidates results already queued when the user undoes or restarts.
    template<class Board>
    class ComputerTurn
    {
        WPARAM generation = 0;
        typename Board::Move result{};
        std::jthread worker;

    public:
        static constexpr UINT Ready = WM_APP + 326;

        void cancel()
        {
            ++generation;
            if (worker.joinable())
            {
                worker.request_stop();
                worker.join();
            }
        }

        void start(HWND hwnd, const Board& position, const Visits& history)
        {
            cancel();
            worker = std::jthread([this, hwnd, id = generation, position, history](std::stop_token token) {
                result = Search<Board>(history).choose(position, token);
                if (!token.stop_requested()) PostMessage(hwnd, Ready, id, 0);
            });
        }

        bool finish(WPARAM id, typename Board::Move& move)
        {
            if (id != generation || !worker.joinable()) return false;
            worker.join();
            move = result;
            return true;
        }
    };
}
