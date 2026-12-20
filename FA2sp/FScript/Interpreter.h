#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace FScript
{
    enum class Op : uint8_t
    {
        Unknown,
#define FS_COMMAND(name, minArgs, condition, literal) name,
#include "Commands.inc"
#undef FS_COMMAND
    };

    struct Command
    {
        Op Code;
        std::string_view Name;
        unsigned Minimum;
        int Condition;
        unsigned LiteralMask;

        bool Literal(size_t i) const { return i < 8 && (LiteralMask & (1u << i)); }
    };

    std::span<const Command> Commands();
    struct Instruction
    {
        const Command* Function = nullptr;
        std::string Name;
        std::vector<std::string> Params;
        int Line = 1;
        int Target = -1;
        std::string Error;
    };

    using Program = std::vector<Instruction>;
    Program Compile(std::string_view text);

    enum class Builtin : uint8_t
    {
        Width, Height, IsoSize, WaypointCount, UnitCount, InfantryCount, StructureCount,
        AircraftCount, TerrainCount, Theater, PlayerCount, HousesCount, CountriesCount,
        DeleteAllowed, AddAllowed, SafeMode, Local
    };
    enum class LoopChoice { Continue, AskAgain, Cancel };
    enum class Status { Completed, Cancelled, Error };
    struct Result
    {
        Status State = Status::Completed;
        int Line = 0;
        std::string Report;
        std::string Error;
    };

    using Arguments = std::span<const std::string>;

    // One invocation, including permissions, output and the variable pool.
    // No window, INI pointer or state survives across runs.
    struct Context
    {
        bool SafeMode = true;
        bool AddAllowed = false;
        bool DeleteAllowed = false;
        bool AutoUpdate = true;
        Result Output;

        virtual void Set(const std::string& name, std::string value) = 0;
        void Print(std::string_view text) { Output.Report.append(text).append("\r\n"); }
        void Cancel() { Output.State = Status::Cancelled; }
        void Fail(std::string message) { Output.State = Status::Error; Output.Error = std::move(message); }
    };

    struct Host
    {
        virtual std::string Read(Builtin name) = 0;
        virtual void Invoke(Context& context, Op code, Arguments args) = 0;
        virtual LoopChoice ConfirmLoop() = 0;
        virtual void ShowReport(const std::string&) {}
    };

    Result Run(const Program& program, Host& host, std::string heading = {});
    bool IsTrue(std::string_view value);
    int RandomIndex(int first, int end);
    std::string_view Field(std::string_view row, int index);
}
