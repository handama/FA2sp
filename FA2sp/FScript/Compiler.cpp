#include "Interpreter.h"

#include <algorithm>
#include <map>

namespace FScript
{
    namespace
    {
        constexpr Command CommandsTable[] = {
#define FS_COMMAND(name, minArgs, condition, literal) { Op::name, #name, minArgs, condition, literal },
#include "Commands.inc"
#undef FS_COMMAND
        };

        bool Word(char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        }

        const Command* FindCommand(std::string_view name)
        {
            static const auto byName = [] {
                std::map<std::string_view, const Command*> table;
                for (const auto& item : CommandsTable)
                    table.emplace(item.Name, &item);
                return table;
            }();
            const auto it = byName.find(name);
            return it != byName.end() ? it->second : nullptr;
        }
    }

    std::span<const Command> Commands() { return CommandsTable; }

    Program Compile(std::string_view text)
    {
        Program result;
        std::map<std::string_view, int> labels;
        int line = 1;
        size_t pos = 0;
        if (text.starts_with("\xef\xbb\xbf")) pos = 3;
        const auto peek = [&] { return pos < text.size() ? text[pos] : '\0'; };
        const auto consume = [&] {
            char c = text[pos++];
            if (c == '\r' && peek() == '\n') c = text[pos++];
            if (c == '\n') ++line;
            return c;
        };
        const auto spaces = [&] {
            while (peek() == ' ' || peek() == '\t' || peek() == '\r') consume();
        };
        while (pos < text.size())
        {
            if (text.substr(pos, 2) == "//")
            {
                while (pos < text.size() && peek() != '\n') ++pos;
                continue;
            }
            if (peek() == ':')
            {
                const auto begin = ++pos;
                while (pos < text.size() && peek() != ':' && peek() != '\n') ++pos;
                if (peek() == ':')
                {
                    labels[text.substr(begin, pos - begin)] = static_cast<int>(result.size());
                    ++pos;
                }
                continue;
            }
            if (!Word(peek())) { consume(); continue; }

            auto& item = result.emplace_back();
            item.Line = line;
            const auto begin = pos;
            while (Word(peek())) ++pos;
            item.Name = text.substr(begin, pos - begin);
            item.Function = FindCommand(item.Name);
            spaces();
            if (peek() != '(')
            {
                item.Error = "Expected '(' after " + item.Name;
                while (pos < text.size() && peek() != '\n') ++pos;
                continue;
            }

            ++pos;
            bool quoted = false, closed = false;
            while (pos < text.size())
            {
                const char c = consume();
                if (!quoted)
                {
                    // FA2 uses only quoted parameters. Whitespace, commas and
                    // semicolons are optional. Quoted text can span lines.
                    if (c == ')') { closed = true; break; }
                    if (c == '"') { quoted = true; item.Params.emplace_back(); }
                }
                else if (c == '"' && peek() != '"') quoted = false;
                else if (c == '\\')
                {
                    if (peek() == 'n' || peek() == 'N') { ++pos; item.Params.back() += '\n'; }
                    else if (peek() == 'r' || peek() == 'R') { ++pos; item.Params.back() += '\r'; }
                }
                else
                {
                    if (c == '"') ++pos;
                    item.Params.back() += c;
                }
            }
            if (!closed) item.Error = "Unterminated call to " + item.Name;
            else if (!item.Function) item.Error = "Unknown function " + item.Name;
            else if (item.Params.size() < item.Function->Minimum)
                item.Error = "Missing arguments for " + item.Name;
        }

        // Errors are reported only on reaching an instruction. Some scripts
        // jump over templates or commands only understood by another edition.
        for (auto& item : result)
            if (item.Function && item.Function->Code == Op::JumpTo && !item.Params.empty())
                if (auto it = labels.find(item.Params.front()); it != labels.end())
                    item.Target = it->second;
        return result;
    }
}
