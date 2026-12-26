#pragma once

#include "CsfDocument.h"
#include <Windows.h>
#include <algorithm>
#include <map>

namespace Csf
{
    enum class Format { Binary, Llf, Ecs, Ini, Unknown };

    inline Format FileFormat(const std::string& name)
    {
        auto lower = Key(name);
        if (lower.ends_with(".csf")) return Format::Binary;
        if (lower.ends_with(".llf")) return Format::Llf;
        if (lower.ends_with(".ecs")) return Format::Ecs;
        if (lower.ends_with(".ini")) return Format::Ini;
        return Format::Unknown;
    }

    inline bool Auxiliary(std::string name)
    {
        name = Key(name.substr(0, name.rfind('.')));
        return name == "fa2extra" || name == "fa2civilian" ||
            name.ends_with("-fa2extra") || name.ends_with("-fa2civilian");
    }

    // Files are merged in load order. Detached exports do not override loaded tables.
    template<class Files>
    std::vector<int> Priority(const Files& files)
    {
        std::vector<int> order;
        for (bool detached : {false, true})
            for (int i = static_cast<int>(files.size()) - 1; i >= 0; --i)
                if (files[i].detached == detached)
                    order.push_back(i);
        return order;
    }

    template<class Files, class Writable>
    int DefaultTarget(const Files& files, Writable writable)
    {
        for (int i : Priority(files))
            if (!Auxiliary(files[i].name) && writable(files[i]))
                return i;
        return -1;
    }

    inline bool Decode(std::string_view bytes, UINT page, std::wstring& out)
    {
        if (bytes.empty()) { out.clear(); return true; }
        int n = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, bytes.data(), bytes.size(), nullptr, 0);
        if (!n) return false;
        out.resize(n);
        return MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, bytes.data(), bytes.size(), out.data(), n) == n;
    }

    inline std::string EncodeString(std::wstring_view text, UINT page)
    {
        if (text.empty()) return {};
        std::string result(WideCharToMultiByte(page, 0, text.data(), text.size(), nullptr, 0, nullptr, nullptr), '\0');
        WideCharToMultiByte(page, 0, text.data(), text.size(), result.data(), result.size(), nullptr, nullptr);
        return result;
    }

    // Only the save path needs the line layout. Views refer to this object's source.
    class TextTable
    {
        using View = std::wstring_view;
        struct Line
        {
            View raw, comment;
            size_t owner = 0;
            bool header = false;
            bool hasMetadata = false;
        };
        Format format;
        UINT page = CP_UTF8;
        bool bom = false;
        std::wstring source;
        std::vector<Line> lines;
        View newline = L"\r\n";

        static View Trim(View s)
        {
            auto start = s.find_first_not_of(L" \t");
            return start == View::npos ? View{} : s.substr(start, s.find_last_not_of(L" \t") - start + 1);
        }

        static bool Equal(View a, View b)
        {
            return a.size() == b.size() && !_wcsnicmp(a.data(), b.data(), a.size());
        }

        bool Read(std::string_view bytes, Document& doc, bool layout)
        {
            lines.clear();
            page = CP_UTF8;
            newline = L"\r\n";
            bom = bytes.starts_with("\xef\xbb\xbf");
            if (bom) bytes.remove_prefix(3);
            if (!Decode(bytes, CP_UTF8, source))
            {
                if (bom || !Decode(bytes, CP_ACP, source)) return false;
                page = CP_ACP;
            }
            if (source.find(L'\0') != std::wstring::npos) return false;
            if (source.find(L'\n') != std::wstring::npos && source.find(L"\r\n") == std::wstring::npos)
                newline = L"\n";

            size_t number = 0, section = 0;
            View sectionName;
            Entry* current = nullptr;
            bool multiline = false, first = false;
            int nextLine = 2;
            auto begin = [&](View label, size_t id, View text) {
                auto& entry = doc.entries.emplace_back();
                entry.sourceLine = id;
                entry.label = EncodeString(label, CP_ACP);
                std::wstring check;
                if (entry.label.empty() || !Decode(entry.label, CP_ACP, check) || check != label)
                    return false;
                entry.SetText(std::wstring(text));
                current = &entry;
                return true;
            };

            View rest(source);
            while (!rest.empty())
            {
                auto end = rest.find(L'\n');
                auto raw = rest.substr(0, end == View::npos ? rest.size() : end + 1);
                rest.remove_prefix(raw.size());
                ++number;
                Line scratch{raw};
                auto& line = layout ? lines.emplace_back(scratch) : scratch;
                View s = raw;
                if (s.ends_with(L'\n')) s.remove_suffix(1);
                if (s.ends_with(L'\r')) s.remove_suffix(1);

                if (format == Format::Ini)
                {
                    auto comment = s.find(L';');
                    if (comment != View::npos)
                    {
                        line.comment = s.substr(comment);
                        s = s.substr(0, comment);
                    }
                    s = Trim(s);
                    if (s.starts_with(L"[") && s.ends_with(L"]"))
                    {
                        current = nullptr;
                        sectionName = Trim(s.substr(1, s.size() - 2));
                        section = number;
                        nextLine = 2;
                        continue;
                    }
                    auto split = s.find(L'=');
                    if (!section || split == View::npos) continue;
                    auto key = Trim(s.substr(0, split));
                    auto text = Trim(s.substr(split + 1));
                    if (Equal(key, L"Value"))
                    {
                        if (current || !begin(sectionName, section, text)) return false;
                        if (layout)
                        {
                            lines[section - 1].owner = section;
                            lines[section - 1].header = true;
                        }
                    }
                    else if (current && Equal(key, L"ValueLine" + std::to_wstring(nextLine)))
                    {
                        ++nextLine;
                        current->values.front().text.append(L"\n").append(text);
                    }
                    else
                    {
                        if (layout) lines[section - 1].hasMetadata = true;
                        continue;
                    }
                    line.owner = section;
                    continue;
                }

                if (s.empty() || s.starts_with(L"#")) continue;
                if (format == Format::Llf)
                {
                    auto comment = s.find(L" #");
                    if (comment != View::npos)
                    {
                        line.comment = s.substr(comment + 1);
                        s = s.substr(0, comment);
                    }
                }
                if (s.starts_with(L"  ") && current && multiline)
                {
                    auto& text = current->values.front().text;
                    if (!first) text += L'\n';
                    first = false;
                    text.append(s.substr(2));
                    line.owner = current->sourceLine;
                    continue;
                }
                bool llf = format == Format::Llf;
                auto split = s.find(llf ? L": " : L"> ");
                auto block = llf ? View::npos : s.find(L">>");
                bool ecsBlock = block != View::npos && block < split;
                if (ecsBlock) split = block;
                if (split == View::npos || !split) continue;
                auto text = s.substr(split + 2);
                first = ecsBlock || (llf && Trim(text) == L">-");
                multiline = llf || ecsBlock;
                if (!begin(s.substr(0, split), number, first ? View{} : text)) return false;
                line.owner = number;
                line.header = true;
            }
            return true;
        }

        std::wstring Render(const Entry& entry, bool headerOnly = false) const
        {
            std::wstring result;
            Decode(entry.label, CP_ACP, result);
            View text(entry.Text());
            bool multi = text.find(L'\n') != View::npos;
            if (format == Format::Ini)
            {
                if (headerOnly) return L"[" + result + L"]";
                result = L"Value=";
            }
            else if (format == Format::Llf)
            {
                result += L": ";
                if (multi || Trim(text) == L">-")
                    result.append(L">-").append(newline).append(L"  ");
            }
            else if (multi)
                result.append(L">>").append(newline).append(L"  ");
            else
                result += L"> ";

            int i = 2;
            for (auto ch : text)
            {
                if (ch != L'\n')
                    result += ch;
                else
                {
                    result += newline;
                    if (format == Format::Ini)
                        result += L"ValueLine" + std::to_wstring(i++) + L"=";
                    else
                        result += L"  ";
                }
            }
            return result;
        }

    public:
        explicit TextTable(Format type) : format(type) {}

        static bool Parse(Format type, std::string_view bytes, Document& out)
        {
            if (type == Format::Binary || type == Format::Unknown) return out.Parse(bytes);
            Document doc;
            if (!TextTable(type).Read(bytes, doc, false)) return false;
            out = std::move(doc);
            return true;
        }

        // Preserve untouched records and comments, and validate the complete result
        // before replacing a user file. New entries have no source line.
        bool Encode(const Document& doc, std::string_view original, std::string& bytes)
        {
            Document before;
            if (!Read(original, before, true)) return false;
            std::map<size_t, const Entry*> existing;
            for (auto& e : doc.entries)
                if (e.sourceLine && !existing.emplace(e.sourceLine, &e).second)
                    return false;
            std::wstring output;
            size_t last = 0;
            for (auto& prev : before.entries)
            {
                auto it = existing.find(prev.sourceLine);
                const auto* e = it == existing.end() ? nullptr : it->second;
                if (e && e->label == prev.label && e->Text() == prev.Text()) continue;
                size_t start = prev.sourceLine - 1;
                while (last < start) output += lines[last++].raw;
                bool wrote = false;
                for (; last < lines.size(); ++last)
                {
                    auto& line = lines[last];
                    if (line.owner != prev.sourceLine)
                    {
                        if (line.owner || (format == Format::Ini && Trim(line.raw).starts_with(L"["))) break;
                        output += line.raw;
                        continue;
                    }
                    bool iniHeader = format == Format::Ini && line.header;
                    // Keep an INI section around unrelated keys when its label is deleted.
                    if (!e && iniHeader && line.hasMetadata)
                    {
                        output += line.raw;
                        continue;
                    }
                    if (e && !wrote)
                    {
                        output += Render(*e, iniHeader);
                        wrote = !iniHeader;
                        if (!line.comment.empty()) output += L' ';
                    }
                    else if (line.comment.empty()) continue;
                    output += line.comment;
                    if (line.raw.ends_with(L"\n")) output += newline;
                }
            }
            while (last < lines.size()) output += lines[last++].raw;

            for (auto& e : doc.entries)
                if (!e.sourceLine)
                {
                    if (!output.empty() && !output.ends_with(L"\n")) output += newline;
                    if (format == Format::Ini) output.append(Render(e, true)).append(newline);
                    output.append(Render(e)).append(newline);
                }
            if (output.empty()) output = format == Format::Ini ? L";\r\n" : L"#\r\n";
            bytes = EncodeString(output, page);
            if (bom || (original.empty() && format == Format::Ini)) bytes.insert(0, "\xef\xbb\xbf");

            std::wstring roundtrip;
            if (!Decode(std::string_view(bytes).substr(bytes.starts_with("\xef\xbb\xbf") ? 3 : 0), page, roundtrip)
                || roundtrip != output) return false;
            Document check;
            if (!Parse(format, bytes, check) || check.entries.size() != doc.entries.size()) return false;
            for (size_t i = 0; i < doc.entries.size(); ++i)
                if (doc.entries[i].label != check.entries[i].label || doc.entries[i].Text() != check.entries[i].Text())
                    return false;
            return true;
        }
    };
}
