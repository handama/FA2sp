#pragma once

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

#pragma pack(push, 1)
struct StringField
{
    uint32_t Offset;
    uint16_t Length;
};
#pragma pack(pop)

// The first row remains a C string for older FA2sp builds. Additional
// rows use NUL separators. A double NUL introduces 64 bits of metadata
// (building placement or vehicle source ordinal + 1). The final terminator
// remains outside the length.
namespace ClipboardRows
{
    inline void Append(std::string& rows, std::string_view value, uint64_t metadata = 0)
    {
        if (!rows.empty()) rows.push_back('\0');
        rows.append(value);
        if (metadata)
        {
            rows.append(2, '\0');
            rows.append(reinterpret_cast<const char*>(&metadata), sizeof(metadata));
        }
    }

    inline size_t Bytes(std::string_view rows)
    {
        return rows.size() + 1 + (rows.size() >= UINT16_MAX ? sizeof(uint32_t) : 0);
    }

    inline void Write(char* base, char*& cursor, StringField& field, std::string_view rows)
    {
        const auto length = static_cast<uint32_t>(rows.size());
        if (length >= UINT16_MAX)
        {
            std::memcpy(cursor, &length, sizeof(length));
            cursor += sizeof(length);
            field.Length = UINT16_MAX;
        }
        else field.Length = static_cast<uint16_t>(length);
        field.Offset = static_cast<uint32_t>(cursor - base);
        std::memcpy(cursor, rows.data(), length);
        cursor += length;
        *cursor++ = 0;
    }

    inline uint32_t Length(const char* base, const StringField& field)
    {
        if (field.Length < UINT16_MAX) return field.Length;
        uint32_t result;
        std::memcpy(&result, base + field.Offset - sizeof(result), sizeof(result));
        return result;
    }

    template<class Fn>
    bool VisitWithMetadata(const char* base, const StringField& field, Fn&& fn)
    {
        if (!field.Length) return true;
        std::string_view text(base + field.Offset, Length(base, field));
        while (!text.empty())
        {
            const auto end = text.find('\0');
            const auto row = text.substr(0, end);
            text.remove_prefix(row.size());
            uint64_t metadata = 0;
            if (text.starts_with(std::string_view("\0\0", 2)))
            {
                if (text.size() < 2 + sizeof(metadata)) return false;
                std::memcpy(&metadata, text.data() + 2, sizeof(metadata));
                text.remove_prefix(2 + sizeof(metadata));
            }
            if (!text.empty())
            {
                if (text.front()) return false;
                text.remove_prefix(1);
            }
            if (!row.empty()) fn(row, metadata);
        }
        return true;
    }

    inline bool Valid(std::span<const char> buffer, const StringField& field, size_t tableBytes)
    {
        if (!field.Length) return true;
        if (field.Offset < tableBytes || field.Offset >= buffer.size()) return false;
        if (field.Length == UINT16_MAX && field.Offset - tableBytes < sizeof(uint32_t)) return false;
        const auto length = Length(buffer.data(), field);
        if (length >= buffer.size() - field.Offset || buffer[field.Offset + length]) return false;
        // Check embedded metadata sizes before an overriding paste erases any cells.
        return VisitWithMetadata(buffer.data(), field, [](std::string_view, uint64_t) {});
    }

    template<class Fn>
    void Visit(const char* base, const StringField& field, Fn&& fn)
    {
        VisitWithMetadata(base, field, [&](std::string_view row, uint64_t) { fn(row); });
    }
}
