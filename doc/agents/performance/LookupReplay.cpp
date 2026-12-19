// Standalone C++20 workload model. No host, UI, GPU or game resources required.
// Accepts a plain, expanded map with ASCII section IDs. See README.md for limits.
#include "../../../FA2sp/Helpers/MapLabelLookup.h"
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;
using Section = map<string, string>;
using Rows = vector<string>;
using Index = unordered_map<string, int>;

static string trim(const string& s) {
    auto pos = s.find_first_not_of(" \r\t");
    return pos == string::npos ? "" : s.substr(pos, s.find_last_not_of(" \r\t") - pos + 1);
}

static map<string, Section> readMap(const char* path) {
    ifstream in(path);
    if (!in) throw runtime_error("Cannot open map");
    map<string, Section> data;
    string section, line;
    while (getline(in, line)) {
        line = trim(line.substr(0, line.find(';')));
        if (line.starts_with('[') && line.find(']') != string::npos)
            section = line.substr(1, line.find(']') - 1);
        else if (auto eq = line.find('='); !section.empty() && eq != string::npos)
            data[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return data;
}

static string field(string s, int n) {
    for (int i = 0; i < n; ++i) {
        auto comma = s.find(',');
        if (comma == string::npos) return {};
        s.erase(0, comma + 1);
    }
    return s.substr(0, s.find(','));
}

template<class F>
static void timeMedian(const char* label, F run) {
    using namespace chrono;
    vector<double> times;
    const auto expected = run();
    for (int i = 0; i < 9; ++i) {
        auto start = steady_clock::now();
        auto value = run();
        auto end = steady_clock::now();
        if (value != expected) throw runtime_error("Inconsistent result");
        times.push_back(duration<double, milli>(end - start).count());
    }
    sort(times.begin(), times.end());
    printf("%-30s %9.4f ms\n", label, times[4]);
}

struct Lookup {
    Rows ids, queries;
    Index index;
    Index build() const {
        Index result;
        result.reserve(ids.size());
        for (int i = 0; i < static_cast<int>(ids.size()); ++i)
            result.try_emplace(ids[i], i);
        return result;
    }
    void replayLabels(const char* name, bool hasNone = false) const {
        Rows labels;
        for (const auto& id : ids)
            labels.push_back(hasNone && labels.empty() ? "None" : id + " (sample label)");
        const int count = static_cast<int>(labels.size());
        long long visits = 0;
        for (const auto& q : queries) {
            int row = FindSortedMapLabel(q, count, hasNone, [&](int i) {
                ++visits;
                return labels[i].c_str();
            });
            auto it = find(ids.begin(), ids.end(), q);
            if (row != (it == ids.end() ? -1 : static_cast<int>(it - ids.begin())))
                throw runtime_error("Sorted lookup differs from first match");
        }
        printf("%s binary label visits=%lld\n", name, visits);
        timeMedian("binary, formatted labels", [&] {
            long long sum = 0;
            for (const auto& q : queries)
                sum += FindSortedMapLabel(q, count, hasNone, [&](int i) { return labels[i].c_str(); });
            return sum;
        });
    }
    void replay(const char* name) {
        index = build();
        long long visits = 0;
        int missing = 0;
        for (const auto& q : queries) {
            auto it = find(ids.begin(), ids.end(), q);
            auto hit = index.find(q);
            if ((it == ids.end()) != (hit == index.end()) ||
                (it != ids.end() && it - ids.begin() != hit->second))
                throw runtime_error("Index differs from first match");
            missing += it == ids.end();
            visits += it - ids.begin() + (it != ids.end());
        }
        printf("%s rows=%zu queries=%zu missing=%d comparisons=%lld\n",
            name, ids.size(), queries.size(), missing, visits);
        timeMedian("linear, pre-extracted IDs", [&] {
            long long sum = 0;
            for (const auto& q : queries)
                sum += find(ids.begin(), ids.end(), q) - ids.begin();
            return sum;
        });
        auto query = [&](const Index& table) {
            long long sum = 0;
            for (const auto& q : queries) {
                auto it = table.find(q);
                sum += it == table.end() ? static_cast<int>(ids.size()) : it->second;
            }
            return sum;
        };
        timeMedian("index build + query", [&] { return query(build()); });
        timeMedian("index reused", [&] { return query(index); });
    }
};

int main(int argc, char** argv) try {
    if (argc != 2) throw runtime_error("Usage: LookupReplay.exe map-path");
    auto doc = readMap(argv[1]);
    if (!doc.contains("Triggers") || !doc.contains("TeamTypes"))
        throw runtime_error("Expected [Triggers] and [TeamTypes]");
    Lookup links, forces, scripts, tags;
    int events = 0, actions = 0, scriptLines = 0;
    for (const auto& [id, row] : doc["Triggers"]) {
        links.ids.push_back(id);
        auto attached = field(row, 1);
        if (!attached.empty() && attached != "<none>") links.queries.push_back(attached);
        events += atoi(doc["Events"][id].c_str());
        actions += atoi(doc["Actions"][id].c_str());
    }
    printf("attached=%zu events=%d actions=%d\n", links.queries.size(), events, actions);
    tags.ids.push_back("None");
    for (const auto& [id, row] : doc["Tags"]) {
        tags.ids.push_back(id);
        auto target = field(row, 2);
        if (!target.empty()) links.queries.push_back(target);
    }
    for (const auto& [_, id] : doc["TaskForces"]) forces.ids.push_back(id);
    for (const auto& [_, id] : doc["ScriptTypes"]) {
        scripts.ids.push_back(id);
        const auto& section = doc[id];
        for (int i = 0; i < 50; ++i) {
            auto it = section.find(to_string(i));
            if (it != section.end() && count(it->second.begin(), it->second.end(), ',') == 1)
                ++scriptLines;
        }
    }
    sort(forces.ids.begin(), forces.ids.end());
    sort(scripts.ids.begin(), scripts.ids.end());
    for (const auto& [_, id] : doc["TeamTypes"]) {
        auto& team = doc[id];
        forces.queries.push_back(team["TaskForce"]);
        scripts.queries.push_back(team["Script"]);
        tags.queries.push_back(team["Tag"]);
    }
    printf("script rows with one comma=%d, waypoint GetString model=%zu\n", scriptLines,
        3u * events + 7u * actions + 50u * scripts.ids.size() + 2u * scriptLines
        + 2u * tags.queries.size());
    links.replay("TagSort combined");
    forces.replay("TaskForce");
    scripts.replay("Script");
    tags.replay("Tag");
    forces.replayLabels("TaskForce");
    scripts.replayLabels("Script");
    tags.replayLabels("Tag", true);

    // Two passes over an identical set of nonexistent loose-file paths.
    Rows paths;
    for (int i = 0; i < 1000; ++i)
        paths.push_back("fa2sp_replay_missing_" + to_string(i) + ".tem");
    for (const auto& path : paths)
        if (ifstream(path)) throw runtime_error("Run in an empty temporary directory");
    timeMedian("2000 failed file opens", [&] {
        int hits = 0;
        for (int i = 0; i < 2; ++i)
            for (const auto& path : paths) hits += ifstream(path).is_open();
        return hits;
    });
    timeMedian("1000 opens + scoped cache", [&] {
        unordered_map<string, bool> exists;
        int hits = 0;
        for (int i = 0; i < 2; ++i)
            for (const auto& path : paths) {
                auto [it, added] = exists.try_emplace(path, false);
                if (added) it->second = ifstream(path).is_open();
                hits += it->second;
            }
        return hits;
    });
    return 0;
} catch (const exception& e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
}
