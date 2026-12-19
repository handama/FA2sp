#include "TestCommon.h"
#include <Helpers/CINIOrderTracker.h>
#include <Helpers/ReferenceIndex.h>
#include <Miscs/Hooks.INI.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>

namespace
{
    using namespace MapReferences;
    using Clock = std::chrono::steady_clock;

    // The replay compares two reference searches over the same rows. The
    // editor's own parser and write path are exercised in the host instead.
    struct ReplayTrigger
    {
        struct Event { FString EventNum, Params[3]; };
        struct Action { FString ActionNum, Params[7]; };
        std::vector<Event> Events;
        std::vector<Action> Actions;

        void Read(const FString& events, const FString& actions)
        {
            const auto fields = FString::SplitString(events);
            size_t pos = 1;
            const auto next = [&] { return pos < fields.size() ? fields[pos++] : FString("0"); };
            const int count = fields.empty() ? 0 : atoi(fields[0]);
            for (int i = 0; i < count && pos < fields.size(); ++i)
            {
                auto& event = Events.emplace_back();
                event.EventNum = next();
                event.Params[0] = next();
                event.Params[1] = next();
                if (atoi(event.Params[0]) == 2)
                    event.Params[2] = next();
            }
            const int actionCount = atoi(actions);
            if (actionCount <= 0 || static_cast<size_t>(actionCount) > actions.size())
                return;
            const auto values = FString::SplitStringAction(actions, actionCount * 8);
            pos = 1;
            for (int i = 0; i < actionCount && pos + 7 < values.size(); ++i)
            {
                auto& action = Actions.emplace_back();
                action.ActionNum = values[pos++];
                for (auto& param : action.Params)
                    param = values[pos++];
            }
        }
    };
    using TriggerTable = FHashMap<std::shared_ptr<ReplayTrigger>>;

    struct ReplayIni : CINIExt
    {
        ~ReplayIni() { CINIOrderTracker::Clear(this); }

        void ReadText(std::string text)
        {
            LoadINIExt(reinterpret_cast<uint8_t*>(text.data()), text.size(), nullptr, true, true, true);
        }
    };

    FString Translate(const char* name) { return FString("Chinese-") + name; }

    // Optional expanded map and local FAData definitions for performance runs.
    // Standard test runs use the small self-contained fixture below.
    std::string ReadInput(const wchar_t* variable)
    {
        wchar_t path[4096]{};
        auto n = GetEnvironmentVariableW(variable, path, 4096);
        if (!n || n >= 4096)
            return {};
        std::ifstream input(std::filesystem::path(path), std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    Hits Scan(CINI& map, const TriggerTable& triggers, CINI& data, const FString& key)
    {
        ReferenceParameters parameters(data, Translate);
        Hits hits;
        const int number = atoi(key);
        auto matches = [&](const FString& value) { return value == key; };
        constexpr auto waypoint = ReferenceParameters::Kind::Waypoint;
        for (const auto& [id, t] : triggers)
        {
            for (const auto& event : t->Events)
                if (parameters.MatchEvent(event.EventNum, event.Params, waypoint, matches))
                {
                    hits.push_back({Kind::Event, id});
                    break;
                }
            for (const auto& action : t->Actions)
            {
                const auto& type = parameters.GetAction(action.ActionNum);
                if (type.Matches(action.Params, waypoint, matches) || (type.waypoint7 &&
                    key == std::to_string(ReferenceParameters::DecodeWaypoint(action.Params[6]))))
                {
                    hits.push_back({Kind::Action, id});
                    break;
                }
            }
        }
        if (auto* list = map.GetSection("ScriptTypes"))
        {
            int row = 0;
            for (const auto& [_, id] : list->GetEntities())
            {
                ++row;
                if (auto* script = map.GetSection(id))
                    if (parameters.ScriptUsesWaypoint(*script, number))
                        hits.push_back({Kind::Script, id, row});
            }
        }
        if (auto* list = map.GetSection("TeamTypes"))
            for (const auto& [_, id] : list->GetEntities())
            {
                auto* team = map.GetSection(id);
                if (team && (ReferenceParameters::DecodeWaypoint(team->GetString("Waypoint")) == number ||
                    (map.GetBool(team, "UseTransportOrigin") &&
                        ReferenceParameters::DecodeWaypoint(team->GetString("TransportWaypoint")) == number)))
                    hits.push_back({Kind::Team, id});
            }
        return hits;
    }

    double Milliseconds(Clock::time_point begin)
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    }
}

TEST(MapReplayTest, OneTreeBuildMatchesFreshScansAndResolvesNamesAtReadTime)
{
    ReplayIni map, data;
    const bool external = GetEnvironmentVariableW(L"FA2SP_PERF_MAP", nullptr, 0) > 0;
    if (external)
    {
        auto input = ReadInput(L"FA2SP_PERF_MAP");
        auto definitions = ReadInput(L"FA2SP_PERF_DEFINITIONS");
        ASSERT_FALSE(input.empty());
        ASSERT_FALSE(definitions.empty());
        data.ReadText(std::move(definitions));
        const auto loadStart = Clock::now();
        map.ReadText(std::move(input));
        printf("[Replay] LoadINIExt %.3f ms\n", Milliseconds(loadStart));
    }
    else
    {
        data.ReadText("[Chinese-ParamTypes]\nP=Waypoint,1\n[Chinese-EventsRA2]\n1=Event,P,P\n"
            "[Chinese-ActionsRA2]\n2=Action,P,0,0,0,0,0,1\n[Chinese-ScriptsRA2]\n1=Both,W\n"
            "[Chinese-ScriptParams]\nW=Low,1,High,1\n");
        map.ReadText("[Waypoints]\n0=1001\n3=1003\n5=1005\n03=1005\n[Triggers]\nT=USA,<none>,One,0,1,1,1,0\n"
            "[Events]\nT=2,1,2,3,5,1,0,3\n[Actions]\nT=1,2,3,0,0,0,0,0,D\n"
            "[ScriptTypes]\n1=S\n[S]\n49=1,327683\nName=Script\n[TeamTypes]\n0=A\n"
            "[A]\nName=Team\nWaypoint=D\nUseTransportOrigin=yes\nTransportWaypoint=F\n");
    }

    auto* source = map.GetSection("Triggers");
    auto* points = map.GetSection("Waypoints");
    ASSERT_NE(source, nullptr);
    ASSERT_NE(points, nullptr);
    std::vector<FString> keys;
    for (const auto& [key, _] : points->GetEntities())
        keys.emplace_back(key);
    ASSERT_FALSE(keys.empty());

    const auto parseStart = Clock::now();
    TriggerTable triggers;
    for (const auto& [id, value] : source->GetEntities())
    {
        if (FString::SplitString(value).size() < 8)
            continue;
        auto row = std::make_shared<ReplayTrigger>();
        row->Read(map.GetString("Events", id), map.GetString("Actions", id));
        triggers.emplace(id, std::move(row));
    }
    const double parseMs = Milliseconds(parseStart);
    const auto buildStart = Clock::now();
    const Waypoints table(map, triggers, data, Translate);
    const double buildMs = Milliseconds(buildStart);
    std::vector<double> scans, lookups;
    size_t total = 0;
    const size_t iterations = external ? std::max<size_t>(100, keys.size()) : 100;
    for (size_t i = 0; i < iterations; ++i)
    {
        const auto& key = keys[i % keys.size()];
        const auto startScan = Clock::now();
        auto expected = Scan(map, triggers, data, key);
        std::vector<FString> names;
        for (const auto& hit : expected)
            names.push_back(CurrentName(map, hit));
        scans.push_back(Milliseconds(startScan));

        Hits actual;
        std::vector<FString> current;
        const auto startLookup = Clock::now();
        table.ForEach(key, [&](const Hit& hit) {
            actual.push_back(hit);
            current.push_back(CurrentName(map, hit));
        });
        lookups.push_back(Milliseconds(startLookup));
        ASSERT_EQ(actual.size(), expected.size());
        ASSERT_EQ(current, names);
        for (size_t j = 0; j < actual.size(); ++j)
        {
            ASSERT_EQ(actual[j].kind, expected[j].kind);
            ASSERT_EQ(actual[j].id, expected[j].id);
            ASSERT_EQ(actual[j].index, expected[j].index);
        }
        total += actual.size();
    }
    ASSERT_GT(total, 0u);
    std::sort(scans.begin(), scans.end());
    std::sort(lookups.begin(), lookups.end());
    if (external)
        printf("[Replay] triggers=%zu points=%zu queries=%zu hits=%zu parse=%.4f build=%.4f "
            "scan_p50=%.5f scan_p95=%.5f lookup_p50=%.5f lookup_p95=%.5f ms\n",
            triggers.size(), keys.size(), iterations, total, parseMs, buildMs, scans[iterations / 2],
            scans[(iterations * 95 - 1) / 100], lookups[iterations / 2], lookups[(iterations * 95 - 1) / 100]);
}
