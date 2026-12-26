#pragma once

#include "../../Miscs/CsfDocument.h"
#include <algorithm>
#include <optional>

namespace Csf
{
    inline Document NewDocument(const auto& files)
    {
        Document result;
        for (const auto& file : files)
        {
            if (Key(file.name) != "ra2md.csf")
                continue;
            result.language = file.data.language;
            // The loader uses the last definition of a label.
            const auto& entries = file.data.entries;
            auto it = std::find_if(entries.rbegin(), entries.rend(), [](const Entry& e) {
                return Key(e.label) == "csflang";
            });
            if (it != entries.rend())
                result.entries.emplace_back(*it).sourceLine = 0;
            break;
        }
        return result;
    }

    class EditState
    {
        std::optional<std::vector<Entry>> baseline;

        static bool Same(const Entry& a, const Entry& b)
        {
            return a.label == b.label && a.sourceLine == b.sourceLine &&
                std::equal(a.values.begin(), a.values.end(), b.values.begin(), b.values.end(),
                    [](const Value& x, const Value& y) {
                        return x.text == y.text && x.extended == y.extended && x.extra == y.extra;
                    });
        }

    public:
        // Snapshot only files that actually receive edits.
        auto& Edit(Document& doc)
        {
            if (!baseline)
                baseline = doc.entries;
            return doc.entries;
        }

        bool Changed(const Document& doc, size_t edited = std::string::npos) const
        {
            if (!baseline)
                return false;
            if (doc.entries.size() != baseline->size())
                return true;
            // Most keystrokes can be decided by looking at just the edited row.
            if (edited < doc.entries.size() && !Same(doc.entries[edited], (*baseline)[edited]))
                return true;
            return !std::equal(doc.entries.begin(), doc.entries.end(), baseline->begin(), Same);
        }
    };
}
