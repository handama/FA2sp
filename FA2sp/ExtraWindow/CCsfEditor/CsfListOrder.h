#pragma once

#include <Windows.h>
#include <algorithm>
#include <string>
#include <vector>

namespace Csf
{
    struct ListRow
    {
        int file = -1, entry = -1;
        std::string key;
        int references = 0;
    };

    struct ListOrder
    {
        enum Column { Label, Text, Source, References };
        int column = Label;
        bool descending = false;

        void Click(int next)
        {
            descending = column == next ? !descending : next == References;
            column = next;
        }

        // Sort only the displayed indices. The underlying file order determines
        // overrides, and the cached label indices must stay sorted for filtering.
        template<class Files, class Count>
        int Apply(std::vector<ListRow>& rows, const Files& files, int selected, Count count) const
        {
            if (column == References)
                for (auto& row : rows)
                    row.references = count(row.key);

            const auto original = selected >= 0 ? rows[selected] : ListRow{};
            std::sort(rows.begin(), rows.end(), [&](const auto& a, const auto& b) {
                int cmp = 0;
                if (column == References)
                    cmp = a.references - b.references;
                else if (column == Label)
                    cmp = a.key.compare(b.key);
                else if (a.file < 0 || b.file < 0)
                {
                    if (a.file != b.file) return a.file >= 0; // Missing labels last.
                }
                else if (column == Source)
                    cmp = _stricmp(files[a.file].name.c_str(), files[b.file].name.c_str());
                else
                {
                    const auto& left = files[a.file].data.entries[a.entry].Text();
                    const auto& right = files[b.file].data.entries[b.entry].Text();
                    cmp = CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE,
                        left.c_str(), -1, right.c_str(), -1) - CSTR_EQUAL;
                }
                if (cmp) return descending ? cmp > 0 : cmp < 0;
                return a.key != b.key ? a.key < b.key : a.entry < b.entry;
            });
            if (selected < 0) return -1;
            for (int i = 0; i < rows.size(); ++i)
                if (rows[i].file == original.file && rows[i].entry == original.entry && rows[i].key == original.key)
                    return i;
            return -1;
        }
    };
}
