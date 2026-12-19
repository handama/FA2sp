#pragma once

#include <vector>

namespace MinimapObjects
{
    inline constexpr unsigned Building = 1, Unit = 2, Aircraft = 4, Infantry = 8;
    inline constexpr unsigned All = Building | Unit | Aircraft | Infantry;

    struct OccupiedCell
    {
        int index;
        unsigned slots;
    };

    // The field rebuild already paints new occupants. Only previously occupied
    // slots that disappear need a second update. Keep all three infantry slots.
    template<typename Cell>
    unsigned Slots(const Cell& cell, unsigned types)
    {
        unsigned slots = 0;
        if ((types & Building) && cell.Structure != -1) slots |= Building;
        if ((types & Unit) && cell.Unit != -1) slots |= Unit;
        if ((types & Aircraft) && cell.Aircraft != -1) slots |= Aircraft;
        if (types & Infantry)
            for (unsigned j = 0; j < 3; ++j)
                if (cell.Infantry[j] != -1) slots |= Infantry << j;
        return slots;
    }

    template<typename Cell>
    std::vector<OccupiedCell> Capture(const Cell* cells, int count, unsigned types)
    {
        std::vector<OccupiedCell> occupied;
        if (types & All)
            for (int i = 0; i < count; ++i)
                if (const auto slots = Slots(cells[i], types))
                    occupied.push_back({ i, slots });
        return occupied;
    }

    template<typename Cell, typename Redraw>
    void RedrawVacated(const Cell* cells, int count, const std::vector<OccupiedCell>& before, Redraw redraw)
    {
        for (const auto& [i, slots] : before)
            if (i < count && (slots & ~Slots(cells[i], All)))
                redraw(i);
    }
}
