#pragma once

#include <string_view>

// The team editor stores labels in ID order. Sorting and filtering affect only
// the list of visible rows. Return an underlying row, including any None prefix.
template<typename TextAt>
int FindSortedMapLabel(std::string_view id, int count, bool hasNone, TextAt textAt)
{
    if (id.empty() || count <= 0)
        return -1;

    auto idAt = [&](int row) {
        std::string_view label = textAt(row);
        return label.substr(0, label.find(' '));
    };

    if (hasNone && idAt(0) == id)
        return 0;
    int first = hasNone ? 1 : 0;
    int last = count;
    while (first < last)
    {
        const int mid = first + (last - first) / 2;
        if (idAt(mid) < id)
            first = mid + 1;
        else
            last = mid;
    }
    return first < count && idAt(first) == id ? first : -1;
}
