#include "TestCommon.h"
#include <FScript/Interpreter.h>
#include <filesystem>
#include <fstream>
#include <set>

namespace
{
    using namespace FScript;

    struct ScriptHost final : Host
    {
        std::vector<std::string> Output;
        std::vector<std::vector<std::string>> Calls;
        int Reads = 0, Units = 0, Prompts = 0;
        LoopChoice Choice = LoopChoice::Cancel;

        std::string Read(Builtin id) override
        {
            ++Reads;
            EXPECT_EQ(Builtin::UnitCount, id);
            return std::to_string(Units);
        }

        void Invoke(Context& context, Op code, Arguments args) override
        {
            Calls.emplace_back(args.begin(), args.end());
            switch (code)
            {
            case Op::AddVehicle: ++Units; break;
            case Op::AllowAdd: context.AddAllowed = true; break;
            case Op::GetWaypointPos:
                context.Set(args[1], "30");
                context.Set(args[2], "41");
                break;
            case Op::GetIniKey: context.Set(args[0], args[2]); break;
            case Op::GetHouse: context.Set(args[0], "Americans"); break;
            default: break;
            }
        }

        LoopChoice ConfirmLoop() override { ++Prompts; return Choice; }
        void ShowReport(const std::string& text) override { Output.emplace_back(text); }
    };

    TEST(FScript, AllCommandsHaveUniqueExactNamesAndMinimumArity)
    {
        std::set<std::string_view> names;
        std::set<Op> codes;
        for (const auto& command : Commands())
        {
            SCOPED_TRACE(std::string(command.Name));
            EXPECT_TRUE(names.insert(command.Name).second);
            EXPECT_TRUE(codes.insert(command.Code).second);
            std::string line(command.Name);
            line += '(';
            for (size_t i = 0; i < command.Minimum; ++i)
                line += i == 0 ? "\"a\"" : ",\"a\"";
            line += ");";
            const auto program = Compile(line);
            ASSERT_EQ(1u, program.size());
            ASSERT_NE(nullptr, program[0].Function);
            EXPECT_EQ(&command, program[0].Function);
            EXPECT_TRUE(program[0].Error.empty());
            if (command.Minimum) EXPECT_FALSE(Compile(std::string(command.Name) + "()")[0].Error.empty());
        }
        EXPECT_EQ(96u, names.size());
    }

    TEST(FScript, BundledScriptsAndOptionalExternalCorpusCompileWithoutExecuting)
    {
        // The in-process test runner uses Supplementary as its working directory.
        // Use wide paths so the original filenames need no local codepage conversion.
        auto verify = [](const std::filesystem::path& folder) {
            unsigned count = 0;
            ASSERT_TRUE(std::filesystem::is_directory(folder));
            for (const auto& entry : std::filesystem::recursive_directory_iterator(folder))
            {
                if (!entry.is_regular_file() || _wcsicmp(entry.path().extension().c_str(), L".fscript")) continue;
                SCOPED_TRACE(entry.path().filename().wstring());
                std::ifstream file(entry.path(), std::ios::binary);
                ASSERT_TRUE(file.good());
                const std::string source(std::istreambuf_iterator<char>{file}, {});
                const auto program = Compile(source);
                ASSERT_FALSE(program.empty());
                for (const auto& command : program)
                {
                    SCOPED_TRACE(command.Line);
                    ASSERT_TRUE(command.Error.empty()) << command.Error;
                    if (command.Function->Code == Op::JumpTo) EXPECT_GE(command.Target, 0);
                }
                ++count;
            }
            EXPECT_GT(count, 0u);
        };
        verify(L"Scripts");
        wchar_t corpus[4096]{};
        const auto length = GetEnvironmentVariableW(L"FA2SP_FSCRIPT_CORPUS", corpus, std::size(corpus));
        ASSERT_LT(length, std::size(corpus));
        if (length) verify(corpus);
    }

    TEST(FScript, CommentsQuotesWhitespaceLabelsAndLineNumbers)
    {
        const auto program = Compile("\xef\xbb\xbf// heading\r\nJumpTo(\"go\");\nUnknown();\n:go:\r\n"
            "Print(\"a,;()//\"\"quoted\"\"\\n\\R\");Print ( \"b\" \"\" ) // tail\r\nPrint(\"c\nd\");\r\n");
        ASSERT_EQ(5u, program.size());
        EXPECT_EQ(2, program.front().Target);
        EXPECT_EQ(5, program[2].Line);
        ScriptHost host;
        const auto result = FScript::Run(program, host, "header\r\n");
        EXPECT_EQ(Status::Completed, result.State);
        EXPECT_EQ("header\r\na,;()//\"quoted\"\n\r\r\nb\r\nc\nd\r\n", result.Report);
        EXPECT_EQ(0, host.Reads);
    }

    TEST(FScript, OldSubstringSubstitutionIncludesBareKeysAndOrderedCascades)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            SetVariable("Used", "1");
            SetVariable("A#", "X");
            SetVariable("%a%", "%b%");
            SetVariable("%b%", "7");
            SetVariable("%n%", "12");
            Print("NotUsed AA# %a% 0RAING%n%% %missing%");
        )fs"), host);
        EXPECT_EQ("Not1 AX 7 0RAING12% %missing%\r\n", result.Report);
        EXPECT_EQ(0, host.Reads);
    }

    TEST(FScript, NewBindingsAndNewlyJoinedSubstringsRemainVisibleInLoops)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            SetVariable("%key%", "%later%");
            SetVariable("%part%", "join");
            SetVariable("joined", "full");
            SetVariable("%i%", "0");
            :again:
            Print("%later% %part%ed");
            Is("%i%", "=", "0", "%first%");
            GetHouse("%key%", "0", "%first%");
            Add("%i%", "1");
            Is("%i%", "<", "3", "%repeat%");
            JumpTo("again", "%repeat%");
        )fs"), host);
        ASSERT_EQ(Status::Completed, result.State);
        ASSERT_EQ(1u, host.Calls.size());
        EXPECT_EQ("%later%", host.Calls[0][0]);
        EXPECT_EQ("%later% full\r\nAmericans full\r\nAmericans full\r\n", result.Report);
    }

    TEST(FScript, FreshVariablesAndPermissionsOnEveryInvocation)
    {
        ScriptHost host;
        const auto program = Compile(R"fs(
            GetVariableInPool("%before%", "key");
            Print("%before% %SafeMode% %DeleteAllowed% %AddAllowed%");
            SetVariableInPool("key","OK");
            GetVariableInPool("%after%", "key");
            AllowAdd("test");
            Print("%after% %AddAllowed%");
        )fs");
        for (int i = 0; i < 2; ++i)
            EXPECT_EQ("ERR_NOT_FOUND 1 0 0\r\nOK 1\r\n", FScript::Run(program, host).Report);
    }

    TEST(FScript, OnlyUsedGlobalsAreReadAndReflectTheLatestMap)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            Print("%UnitCount%");
            AddVehicle("test");
            SetVariable("%UnitCount%", "999");
            Print("%UnitCount% %UnitCount%");
            Print("%UnitCount%", "false");
            SetVariable("%i%", "0");
            :again: Add("%i%", "1"); Is("%i%", "<", "280", "%go%"); JumpTo("again","%go%");
        )fs"), host);
        EXPECT_EQ("0\r\n1 1\r\n", result.Report);
        EXPECT_EQ(2, host.Reads);
        EXPECT_EQ(0, host.Prompts);
        EXPECT_EQ(1u, host.Output.size());
    }

    TEST(FScript, LiteralDestinationsAndConditionSlotsAreNotInterchangeable)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            SetVariable("%x%", "before");
            SetVariable("%y%", "before");
            GetWaypointPos("3", "%x%", "%y%");
            GetIniKey("%y%", "Tags", "%x%", "", "3");
            GetIniKey("%y%", "Tags", "blocked", "0", "3");
            KeyExists("%unused%", "Tags", "ignored", "", "3");
            Is("%x%", "=", "%y%", "%equal%");
            Print("%x%,%y%,%equal%");
        )fs"), host);
        EXPECT_EQ("30,30,1\r\n", result.Report);
        ASSERT_EQ(2u, host.Calls.size());
        EXPECT_EQ((std::vector<std::string>{"%y%", "Tags", "30", "", "3"}), host.Calls[1]);
    }

    TEST(FScript, HdmTileLoopSkipsInvalidCellsAndKeepsOptionalParameters)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            SetVariable("%n%", "4");
            :loop: Substract("%n%", "1");
            Is("%n%", ">", "0", "%valid%");
            RandomBetween("%tile%", "322", "323", "%valid%");
            PlaceTileAt("75", "%n%", "%tile%", "0", "-1", "%valid%");
            SetHeightAt("75", "%n%", "0", "1", "%valid%");
            JumpTo("loop", "%n%");
        )fs"), host);
        ASSERT_EQ(Status::Completed, result.State);
        ASSERT_EQ(6u, host.Calls.size());
        for (int i = 0; i < 3; ++i)
        {
            const auto y = std::to_string(3 - i);
            EXPECT_EQ((std::vector<std::string>{"75", y, "322", "0", "-1", "1"}), host.Calls[2 * i]);
            EXPECT_EQ((std::vector<std::string>{"75", y, "0", "1", "1"}), host.Calls[2 * i + 1]);
        }
    }

    TEST(FScript, NativeStringAndIntegerQuirks)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            Is("x","=","y","%eq%"); Is("x","!=","y","%ne%");
            StringEquals("%strict%","x","y");
            And("%all%","TRUE","yes","-1"); Or("%some%","false","0","2"); Not("%some%");
            Print("%eq% %ne% %strict% %all% %some%");
            SetVariable("%t%","abXYZ");
            Remove("%t%","1","2","0"); Remove("%t%","0","0","1");
            Insert("%t%","!","-1"); Insert("%t%","@","0");
            Print("%t%");
            SetVariable("%v%", "  aB  "); Trim("%v%"); UpperCase("%v%");
            Replace("%v%", "A", "aa"); LowerCase("%v%");
            Length("%l%", "%v%"); GetChar("%c%", "%v%", "2");
            Print("%v% %l% %c%");
        )fs"), host);
        EXPECT_EQ("1 1 0 1 0\r\n@aYZ!\r\naab 3 b\r\n", result.Report);
    }

    TEST(FScript, EmptyColumnsAndModFieldsSurviveParamEdits)
    {
        ScriptHost host;
        const auto result = FScript::Run(Compile(R"fs(
            SetVariable("%a%", "a,,c,");
            GetParamCount("%count%", "%a%");
            GetParam("%mid%", "%a%", "1"); GetParam("%past%", "%a%", "4");
            Print("%count% [%mid%][%past%]");
            SetParam("%a%", "1", "x"); SetParam("%a%", "6", "y");
            Print("%a%");
            SetParam("%a%", "3", ""); GetParam("%v%", "%a%", "6"); Print("%v%");
        )fs"), host);
        EXPECT_EQ("4 [][]\r\na,x,c,,,,y\r\ny\r\n", result.Report);
    }

    TEST(FScript, RandomBetweenUsesExclusiveUpperBoundAndIgnoresEmptyRanges)
    {
        ScriptHost host;
        const auto result = FScript::Run(Compile(R"fs(
            SetVariable("%i%", "12");
            RandomBetween("%i%", "7", "7"); Print("%i%");
            RandomBetween("%i%", "4", "3"); Print("%i%");
            RandomBetween("%i%", "-2", "-1"); Print("%i%");
            RandomBetween("%i%", "5", "10", "0"); Print("%i%");
        )fs"), host);
        EXPECT_EQ("12\r\n12\r\n-2\r\n-2\r\n", result.Report);
        EXPECT_TRUE(host.Calls.empty());
        for (int i = 0; i < 100; ++i)
        {
            const int n = RandomIndex(-2000000000, 2000000000);
            EXPECT_GE(n, -2000000000);
            EXPECT_LT(n, 2000000000);
        }
    }

    TEST(FScript, ArithmeticWrapsAsSignedX86AndInvalidDivisionStops)
    {
        ScriptHost host;
        auto result = FScript::Run(Compile(R"fs(
            SetVariable("%i%","2147483647"); Add("%i%", "1"); Print("%i%");
            Divide("%i%","-1"); Print("%i%");
            SetVariable("%i%", "6"); Multi("%i%", "7"); Substract("%i%","5");
            Mod("%i%", "10"); Print("%i%");
            Divide("%i%", "0"); Print("unreachable");
        )fs"), host);
        EXPECT_EQ(Status::Error, result.State);
        EXPECT_EQ(6, result.Line);
        EXPECT_EQ("-2147483648\r\n-2147483648\r\n7\r\n", result.Report);
    }

    TEST(FScript, JumpLimitAndReportUpdatesOnlyAtInteractionBoundaries)
    {
        const auto program = Compile(R"fs(
            SetVariable("%i%","0");
            :loop: Add("%i%","1"); Print("%i%");
            Is("%i%","<","700","%again%"); JumpTo("loop","%again%");
        )fs");
        for (const auto choice : {LoopChoice::Continue, LoopChoice::AskAgain, LoopChoice::Cancel})
        {
            ScriptHost host;
            host.Choice = choice;
            const auto result = FScript::Run(program, host);
            EXPECT_EQ(choice == LoopChoice::AskAgain ? 2 : 1, host.Prompts);
            EXPECT_EQ(host.Prompts + 1, host.Output.size());
            EXPECT_EQ(host.Output.back(), result.Report);
            EXPECT_TRUE(host.Output.front().ends_with("301\r\n"));
            EXPECT_EQ(choice == LoopChoice::Cancel ? Status::Cancelled : Status::Completed, result.State);
            EXPECT_TRUE(result.Report.ends_with(choice == LoopChoice::Cancel ? "301\r\n" : "700\r\n"));
        }
        ScriptHost quiet;
        FScript::Run(Compile("SetAutoUpdate(\"false\"); :loop: JumpTo(\"loop\");"), quiet);
        EXPECT_EQ(1, quiet.Prompts);
        EXPECT_EQ(1u, quiet.Output.size());
    }

    TEST(FScript, UnreachableErrorsAreIgnoredAndExecutedErrorsKeepPartialOutput)
    {
        ScriptHost host;
        for (const auto* invalid : {"JumpTo(\"missing\");", "NoSuchFunction();", "Print();",
            "GetChar(\"%v%\", \"abc\", \"3\");", "Print(\"unfinished"})
        {
            const auto result = FScript::Run(Compile(std::string("Print(\"first\");\r\n") + invalid), host);
            EXPECT_EQ(Status::Error, result.State);
            EXPECT_EQ(2, result.Line);
            EXPECT_FALSE(result.Error.empty());
            EXPECT_EQ("first\r\n", result.Report);
        }
        const auto result = FScript::Run(Compile("Cancel(\"1\");BadCall();"), host);
        EXPECT_EQ(Status::Cancelled, result.State);
    }
}
