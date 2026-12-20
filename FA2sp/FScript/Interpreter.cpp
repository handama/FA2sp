#include "Interpreter.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <map>
#include <random>
#include <unordered_map>
#include <utility>

namespace FScript
{
    namespace
    {
        bool EqualNoCase(std::string_view value, std::string_view lower)
        {
            return value.size() == lower.size() && std::equal(value.begin(), value.end(), lower.begin(),
                [](unsigned char a, unsigned char b) { return std::tolower(a) == b; });
        }

        int Number(const std::string& text) { return std::atoi(text.c_str()); }

        void ReplaceAll(std::string& text, const std::string& key, const std::string& value)
        {
            if (key.empty() || key == value) return;
            size_t at = 0;
            while ((at = text.find(key, at)) != std::string::npos)
            {
                text.replace(at, key.size(), value);
                at += value.size();
            }
        }

        void SetField(std::string& text, int index, std::string_view value)
        {
            if (index < 0) return;
            size_t pos = 0;
            while (index > 0)
            {
                auto comma = text.find(',', pos);
                if (comma == std::string::npos)
                {
                    text.append(static_cast<size_t>(index), ',').append(value);
                    return;
                }
                pos = comma + 1;
                --index;
            }
            text.replace(pos, text.find(',', pos) - pos, value);
        }

        bool Compare(const std::string& a, const std::string& op, const std::string& b)
        {
            // Native Is tests numeric and string relations independently.
            // For example "02" and "2" satisfy BOTH '=' and '!='.
            const auto x = Number(a), y = Number(b);
            if (op == "=") return x == y || a == b;
            if (op == "!=") return x != y || a != b;
            if (op == "<") return x < y;
            if (op == ">") return x > y;
            if (op == "<=") return x <= y;
            if (op == ">=") return x >= y;
            return false;
        }

        struct Variable
        {
            Builtin Id = Builtin::Local;
            std::string Value;
            bool Defined = false;
        };
        using Table = std::map<std::string, Variable, std::less<>>;
        using Symbol = Table::value_type;

        struct Binding
        {
            size_t Revision = 0;
            Symbol* First = nullptr;
        };

        class Execution final : public Context
        {
            Host& host_;
            Table variables_;
            std::array<std::vector<Symbol*>, 256> prefixes_;
            std::unordered_map<std::string, std::string> pool_;
            std::vector<std::string> args_;
            unsigned jumps_ = 0;
            bool unlimited_ = false;

            Symbol& Declare(const std::string& name)
            {
                auto [it, added] = variables_.try_emplace(name);
                if (added && !name.empty())
                    prefixes_[static_cast<unsigned char>(name[0])].push_back(&*it);
                return *it;
            }

            void Set(const std::string& name, std::string value) override
            {
                auto& var = Declare(name).second;
                var.Value = std::move(value);
                var.Defined = true;
            }

            const std::string& Read(Variable& var)
            {
                switch (var.Id)
                {
                case Builtin::Local: break;
                case Builtin::SafeMode: var.Value = SafeMode ? "1" : "0"; break;
                case Builtin::AddAllowed: var.Value = AddAllowed ? "1" : "0"; break;
                case Builtin::DeleteAllowed: var.Value = DeleteAllowed ? "1" : "0"; break;
                default: var.Value = host_.Read(var.Id); break;
                }
                return var.Value;
            }

            // FA2 accepts arbitrary substrings as variables ("Used", "A#", ...).
            // Replace in key order, not token order. A replacement can introduce
            // another matching key, including across a newly formed boundary.
            Symbol* Match(std::string_view text, const Symbol* after) const
            {
                Symbol* first = nullptr;
                for (size_t i = 0; i < text.size(); ++i)
                    for (auto* candidate : prefixes_[static_cast<unsigned char>(text[i])])
                    {
                        const auto& name = candidate->first;
                        if (name.size() > text.size() - i) continue;
                        if (after && (name <= after->first || !candidate->second.Defined)) continue;
                        if ((!first || name < first->first) && text.substr(i).starts_with(name))
                            first = candidate;
                    }
                return first;
            }

            void Expand(const std::string& raw, Binding& binding, std::string& out)
            {
                // Static destinations are registered before the first iteration.
                // Only dynamically named outputs can invalidate an existing binding.
                if (binding.Revision != variables_.size())
                    binding = { variables_.size(), Match(raw, nullptr) };
                out.assign(raw);
                for (auto* sym = binding.First; sym; sym = Match(out, sym))
                    if (sym->second.Defined)
                        ReplaceAll(out, sym->first, Read(sym->second));
            }

            void Jump(const Instruction& item, size_t& next)
            {
                if (!unlimited_ && ++jumps_ > 300)
                {
                    if (AutoUpdate) host_.ShowReport(Output.Report);
                    switch (host_.ConfirmLoop())
                    {
                    case LoopChoice::Continue: unlimited_ = true; break;
                    case LoopChoice::AskAgain: jumps_ = 0; break;
                    case LoopChoice::Cancel: Cancel(); return;
                    }
                }
                if (item.Target < 0) Fail("Unknown label " + item.Params[0]);
                else next = static_cast<size_t>(item.Target);
            }

            void Execute(const Instruction& item, size_t& next)
            {
                const auto& p = args_;
                const auto code = item.Function->Code;
                auto store = [&](std::string value) { Set(p[0], std::move(value)); };
                auto current = [&]() -> const std::string& { return Read(Declare(p[0]).second); };
                switch (code)
                {
                case Op::SetVariable: store(p[1]); break;
                case Op::GetRandom: store(std::to_string(std::rand())); break;
                case Op::RandomBetween:
                {
                    const int low = Number(p[1]), high = Number(p[2]);
                    if (high > low) store(std::to_string(RandomIndex(low, high)));
                    break;
                }
                case Op::Add:
                case Op::Substract:
                case Op::Multi:
                case Op::Divide:
                case Op::Mod:
                {
                    // Preserve x86 32-bit wraparound without signed overflow.
                    const int a = Number(current()), b = Number(p[1]);
                    int value = 0;
                    if (code == Op::Add) value = static_cast<int>(unsigned(a) + unsigned(b));
                    else if (code == Op::Substract) value = static_cast<int>(unsigned(a) - unsigned(b));
                    else if (code == Op::Multi) value = static_cast<int>(unsigned(a) * unsigned(b));
                    else if (!b) return Fail("Division by zero");
                    else if (code == Op::Divide) value = static_cast<int>(int64_t(a) / b);
                    else value = static_cast<int>(int64_t(a) % b);
                    store(std::to_string(value));
                    break;
                }
                case Op::Is: Set(p[3], Compare(p[0], p[1], p[2]) ? "1" : "0"); break;
                case Op::StringEquals: store(p[1] == p[2] ? "1" : "0"); break;
                case Op::Not: store(IsTrue(current()) ? "0" : "1"); break;
                case Op::And: store(std::all_of(p.begin() + 1, p.end(), IsTrue) ? "1" : "0"); break;
                case Op::Or: store(std::any_of(p.begin() + 1, p.end(), IsTrue) ? "1" : "0"); break;
                case Op::Print: Print(p[0]); break;
                case Op::SetAutoUpdate: AutoUpdate = IsTrue(p[0]); break;
                case Op::Cancel: Cancel(); break;
                case Op::JumpTo: Jump(item, next); break;
                case Op::Length: store(std::to_string(p[1].size())); break;
                case Op::GetChar:
                {
                    const auto pos = static_cast<size_t>(Number(p[2]));
                    if (pos >= p[1].size()) return Fail("Invalid GetChar index");
                    store(p[1].substr(pos, 1));
                    break;
                }
                case Op::GetParam: store(std::string(Field(p[1], Number(p[2])))); break;
                case Op::GetParamCount: store(std::to_string(1 + std::count(p[1].begin(), p[1].end(), ','))); break;
                case Op::SetParam:
                case Op::Replace:
                case Op::Insert:
                case Op::Remove:
                case Op::Trim:
                case Op::LowerCase:
                case Op::UpperCase:
                {
                    auto value = current();
                    if (code == Op::SetParam) SetField(value, Number(p[1]), p[2]);
                    else if (code == Op::Replace) ReplaceAll(value, p[1], p[2]);
                    else if (code == Op::Insert)
                        value.insert(std::min(value.size(), static_cast<size_t>(Number(p[2]))), p[1]);
                    else if (code == Op::Remove)
                    {
                        const auto pos = static_cast<size_t>(Number(p[1]));
                        const int length = Number(p[2]);
                        if (pos >= value.size() || length < 0) return Fail("Invalid Remove index or length");
                        value.erase(pos, length);
                    }
                    else if (code == Op::Trim)
                    {
                        constexpr const char* spaces = " \r\t\n\f\v";
                        value.erase(0, value.find_first_not_of(spaces));
                        value.erase(value.find_last_not_of(spaces) + 1);
                    }
                    else
                    {
                        for (char& c : value)
                        {
                            const auto ch = static_cast<unsigned char>(c);
                            c = static_cast<char>(code == Op::LowerCase ? std::tolower(ch) : std::toupper(ch));
                        }
                    }
                    store(std::move(value));
                    break;
                }
                case Op::SetVariableInPool: pool_[p[0]] = p[1]; break;
                case Op::GetVariableInPool:
                {
                    const auto it = pool_.find(p[1]);
                    store(it != pool_.end() ? it->second : "ERR_NOT_FOUND");
                    break;
                }
                default: host_.Invoke(*this, code, p); break;
                }
            }

        public:
            explicit Execution(Host& host) : host_(host)
            {
                static constexpr const char* globals[] = {
                    "%Width%", "%Height%", "%IsoSize%", "%WaypointCount%", "%UnitCount%",
                    "%InfantryCount%", "%StructureCount%", "%AircraftCount%", "%TerrainCount%",
                    "%Theater%", "%PlayerCount%", "%HousesCount%", "%CountriesCount%",
                    "%DeleteAllowed%", "%AddAllowed%", "%SafeMode%"
                };
                static_assert(std::size(globals) == static_cast<size_t>(Builtin::Local));
                for (size_t i = 0; i < std::size(globals); ++i)
                {
                    auto& var = Declare(globals[i]).second;
                    var.Id = static_cast<Builtin>(i);
                    var.Defined = true;
                }
            }

            Result Run(const Program& program, std::string heading)
            {
                Output.Report = std::move(heading);
                std::vector<std::vector<Binding>> bindings;
                bindings.reserve(program.size());
                for (const auto& item : program)
                {
                    bindings.emplace_back(item.Params.size());
                    if (!item.Function || item.Function->Code == Op::JumpTo) continue;
                    for (size_t i = 0; i < item.Params.size(); ++i)
                        if (item.Function->Literal(i)) Declare(item.Params[i]);
                }

                for (size_t next = 0; next < program.size() && Output.State == Status::Completed;)
                {
                    auto& bound = bindings[next];
                    const auto& item = program[next++];
                    Output.Line = item.Line;
                    if (!item.Error.empty()) { Fail(item.Error); break; }

                    const auto& fn = *item.Function;
                    const auto& params = item.Params;
                    args_.resize(params.size());
                    const auto condition = static_cast<size_t>(fn.Condition);
                    if (condition < params.size())
                    {
                        auto& test = args_[condition];
                        Expand(params[condition], bound[condition], test);
                        // The original built-ins treat an empty Execute as omitted.
                        if ((!test.empty() || fn.Code >= Op::RequireFA2SPHE) && !IsTrue(test)) continue;
                    }
                    for (size_t i = 0; i < params.size(); ++i)
                        if (fn.Literal(i)) args_[i] = params[i];
                        else if (i != condition) Expand(params[i], bound[i], args_[i]);
                    Execute(item, next);
                }
                host_.ShowReport(Output.Report);
                return std::move(Output);
            }
        };
    }

    int RandomIndex(int first, int end)
    {
        // Direct sampling avoids allocating one integer per possible value and
        // seeding a new generator at every iteration (including tile variants).
        if (end <= first) return first;
        static std::mt19937 generator(std::random_device{}());
        return std::uniform_int_distribution<int>(first, end - 1)(generator);
    }

    bool IsTrue(std::string_view value)
    {
        if (EqualNoCase(value, "true") || EqualNoCase(value, "yes")) return true;
        size_t i = 0;
        while (i < value.size() && std::isspace(static_cast<unsigned char>(value[i]))) ++i;
        if (i < value.size() && (value[i] == '+' || value[i] == '-')) ++i;
        while (i < value.size() && value[i] == '0') ++i;
        return i < value.size() && value[i] >= '1' && value[i] <= '9';
    }

    std::string_view Field(std::string_view row, int index)
    {
        if (index < 0) return {};
        while (index-- > 0)
        {
            const auto comma = row.find(',');
            if (comma == std::string_view::npos) return {};
            row.remove_prefix(comma + 1);
        }
        return row.substr(0, row.find(','));
    }

    Result Run(const Program& program, Host& host, std::string heading)
    {
        return Execution(host).Run(program, std::move(heading));
    }
}
