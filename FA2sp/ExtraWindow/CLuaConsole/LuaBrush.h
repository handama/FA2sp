#pragma once

#include <cctype>
#include <string>
#include <string_view>

namespace LuaBrush
{
    // Consume a Lua long string or the bracketed part of a long comment.
    inline bool SkipLongBracket(std::string_view& source)
    {
        if (!source.starts_with('['))
            return false;

        size_t end = source.find_first_not_of('=', 1);
        if (end == source.npos || source[end] != '[')
            return false;

        std::string close = "]" + std::string(end - 1, '=') + "]";
        size_t pos = source.find(close, end + 1);
        source.remove_prefix(pos == source.npos ? source.size() : pos + close.size());
        return true;
    }

    // Only names and punctuation matter here. Keep literals opaque and skip comments.
    inline std::string_view NextToken(std::string_view& source)
    {
        while (!source.empty())
        {
            char c = source.front();
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                source.remove_prefix(1);
                continue;
            }
            if (source.starts_with("--"))
            {
                source.remove_prefix(2);
                if (!SkipLongBracket(source))
                {
                    auto end = source.find_first_of("\r\n");
                    source.remove_prefix(end == source.npos ? source.size() : end);
                }
                continue;
            }
            if (SkipLongBracket(source))
                return "<string>";

            auto start = source.data();
            source.remove_prefix(1);
            if (c == '"' || c == '\'')
            {
                while (!source.empty())
                {
                    char ch = source.front();
                    source.remove_prefix(1);
                    if (ch == c)
                        break;
                    if (ch == '\\' && !source.empty())
                        source.remove_prefix(1);
                }
                return "<string>";
            }

            auto isName = [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; };
            if (isName(c))
            {
                while (!source.empty() && isName(source.front()))
                    source.remove_prefix(1);
            }
            else if (c == '.' && source.starts_with('.'))
                source.remove_prefix(1); // concatenation, not a table field
            return std::string_view(start, source.data());
        }
        return {};
    }

    inline bool HasDeclaration(std::string_view script)
    {
        auto line = script.substr(0, script.find_first_of("\r\n"));
        if (NextToken(line) != "lua_brush" || NextToken(line) != "(" || NextToken(line) != ")")
            return false;
        auto tail = NextToken(line);
        return tail.empty() || (tail == ";" && NextToken(line).empty());
    }

    inline bool IsBrushScript(std::string_view script)
    {
        if (HasDeclaration(script))
            return true;
        if (script.find("running_lua_brush") == script.npos)
            return false;

        std::string_view previous;
        while (!script.empty())
        {
            auto token = NextToken(script);
            if (token == "running_lua_brush" && previous != "function" && previous != "." && previous != ":")
            {
                auto rest = script;
                if (NextToken(rest) == "(")
                    return true;
            }
            previous = token;
        }
        return false;
    }
}
