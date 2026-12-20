#pragma once

#include "../LogicObjects/GameTypes.h"
#include <algorithm>

// Win32 list boxes identify rows by position. Remember the displayed serials
// so an import or another editor can insert/reorder rows without moving the
// selection. The native editors expose at most 50 actions or six members.
class LogicRowList
{
    Logic::Handle owner_;
    std::vector<uint64_t> displayed_;

public:
    template<class Row, class Label>
    void Fill(HWND list, Logic::Handle owner, const std::vector<Row>& rows,
        int limit, int requested, Label label)
    {
        const auto caret = static_cast<int>(SendMessage(list, LB_GETCARETINDEX, 0, 0));
        const bool preserve = requested < 0 && owner == owner_ && SendMessage(list, LB_GETCOUNT, 0, 0) > 0;
        std::vector<uint64_t> selection;
        uint64_t active = 0;
        if (preserve)
        {
            for (int i = 0; i < static_cast<int>(displayed_.size()); ++i)
            {
                if (i == caret) active = displayed_[i];
                if (SendMessage(list, LB_GETSEL, i, 0) > 0) selection.push_back(displayed_[i]);
            }
        }
        owner_ = owner;
        displayed_.clear();
        SendMessage(list, LB_RESETCONTENT, 0, 0);
        int focused = -1;
        bool selected = false;
        for (const auto& row : rows)
        {
            if (row.Slot >= limit) break;
            const int i = static_cast<int>(displayed_.size());
            const FString text = label(row, i);
            SendMessage(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
            displayed_.push_back(row.Serial);
            if (row.Serial == active) focused = i;
            if (std::find(selection.begin(), selection.end(), row.Serial) != selection.end())
            {
                SendMessage(list, LB_SETSEL, TRUE, i);
                selected = true;
            }
        }
        if (displayed_.empty()) return;
        if (focused < 0)
            focused = std::clamp(preserve ? caret : requested, 0, static_cast<int>(displayed_.size()) - 1);
        if (!selected) SendMessage(list, LB_SETSEL, TRUE, focused);
        SendMessage(list, LB_SETCARETINDEX, focused, TRUE);
    }
};
