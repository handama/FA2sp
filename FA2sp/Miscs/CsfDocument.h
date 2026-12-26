#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <cstring>

namespace Csf
{
    inline std::string Key(std::string value)
    {
        for (auto& c : value)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        return value;
    }

    struct Value
    {
        std::wstring text;
        bool extended = false;
        std::string extra;
    };

    struct Entry
    {
        std::string label;
        std::vector<Value> values;
        size_t sourceLine = 0; // Original LLF/ECS/INI record, zero for new or binary labels.
        const std::wstring& Text() const
        {
            static const std::wstring empty;
            return values.empty() ? empty : values.front().text;
        }
        void SetText(std::wstring text)
        {
            if (values.empty())
                values.emplace_back();
            values.front().text = std::move(text);
        }
    };

    // Win32 CSF uses little-endian integers and inverted UTF-16 code units.
    struct Document
    {
        uint32_t version = 3, reserved = 0, language = 0;
        std::vector<Entry> entries;
        std::string trailer;

        bool Parse(std::string_view bytes)
        {
            static_assert(sizeof(wchar_t) == 2);
            Document result;
            auto integer = [&](uint32_t& out) {
                if (bytes.size() < 4)
                    return false;
                memcpy(&out, bytes.data(), 4);
                bytes.remove_prefix(4);
                return true;
            };
            auto blob = [&](std::string& out) {
                uint32_t n;
                if (!integer(n) || n > bytes.size())
                    return false;
                out.assign(bytes.substr(0, n));
                bytes.remove_prefix(n);
                return true;
            };
            uint32_t labels, strings;
            if (!bytes.starts_with(" FSC"))
                return false;
            bytes.remove_prefix(4);
            if (!integer(result.version) || !integer(labels) || !integer(strings)
                || !integer(result.reserved) || !integer(result.language) || labels > bytes.size() / 12)
                return false;
            for (uint32_t i = 0; i < labels; ++i)
            {
                if (!bytes.starts_with(" LBL"))
                    return false;
                bytes.remove_prefix(4);
                auto& entry = result.entries.emplace_back();
                uint32_t count;
                if (!integer(count) || !blob(entry.label) || count > bytes.size() / 8)
                    return false;
                for (uint32_t j = 0; j < count; ++j)
                {
                    auto& value = entry.values.emplace_back();
                    value.extended = bytes.starts_with("WRTS");
                    if (!value.extended && !bytes.starts_with(" RTS"))
                        return false;
                    bytes.remove_prefix(4);
                    uint32_t n;
                    if (!integer(n) || n > bytes.size() / 2)
                        return false;
                    value.text.resize(n);
                    memcpy(value.text.data(), bytes.data(), n * 2);
                    for (auto& ch : value.text)
                        ch = static_cast<wchar_t>(~ch);
                    bytes.remove_prefix(n * 2);
                    if (value.extended && !blob(value.extra))
                        return false;
                }
            }
            result.trailer.assign(bytes);
            *this = std::move(result);
            return true;
        }

        std::string Encode() const
        {
            std::string out(" FSC");
            auto integer = [&](uint32_t n) { out.append(reinterpret_cast<const char*>(&n), 4); };
            auto blob = [&](const std::string& s) { integer(s.size()); out += s; };
            uint32_t total = 0;
            for (auto& entry : entries)
                total += entry.values.size();
            integer(version);
            integer(entries.size());
            integer(total);
            integer(reserved);
            integer(language);
            for (auto& entry : entries)
            {
                out += " LBL";
                integer(entry.values.size());
                blob(entry.label);
                for (auto& value : entry.values)
                {
                    out += value.extended ? "WRTS" : " RTS";
                    integer(value.text.size());
                    for (auto ch : value.text)
                    {
                        out += static_cast<char>(~ch);
                        out += static_cast<char>(~(ch >> 8));
                    }
                    if (value.extended)
                        blob(value.extra);
                }
            }
            return out + trailer;
        }
    };
}
