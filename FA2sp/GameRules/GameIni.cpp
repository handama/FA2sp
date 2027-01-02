#include "GameIni.h"
#include <algorithm>
#include <cstdlib>
#include <unordered_set>

namespace GameRules
{
    using namespace std;
    namespace
    {
        using Node = Detail::Index::Node;
        string_view trim(string_view v)
        {
            while (!v.empty() && static_cast<unsigned char>(v.front()) <= 32) v.remove_prefix(1);
            while (!v.empty() && static_cast<unsigned char>(v.back()) <= 32) v.remove_suffix(1);
            return v;
        }

        // The order of equal elements in the 1.001 CRT at 7C8B48 is observable.
        // Limit recursion to the shorter partition, as in the game.
        void gameSort(Node* a, size_t n)
        {
            while (n > 8)
            {
                swap(a[0], a[n/2]);
                auto pivot = a[0].hash;
                size_t i = 0, j = n;
                for (;;)
                {
                    do { ++i; } while (i < n && a[i].hash <= pivot);
                    do { --j; } while (j && a[j].hash >= pivot);
                    if (j < i) break;
                    swap(a[i], a[j]);
                }
                swap(a[0], a[j]);
                if (j < n-i)
                {
                    gameSort(a, j);
                    a += i;
                    n -= i;
                }
                else
                {
                    gameSort(a+i, n-i);
                    n = j;
                }
            }
            while (n > 1)
            {
                size_t largest = 0;
                for (size_t i = 1; i < n; ++i)
                    if (a[i].hash > a[largest].hash) largest = i;
                swap(a[largest], a[--n]);
            }
        }

        const Entry* lookup(Section& s, string_view key, bool fast, bool phobos = false)
        {
            auto pos = s.index.find(Ini::hash(key), fast, phobos);
            return pos ? &s.entries[*pos] : nullptr;
        }
    }

    int32_t Ini::hash(string_view name)
    {
        uint32_t crc = ~0u;
        auto feed = [&](unsigned char c) {
            crc ^= c;
            for (int i = 0; i != 8; ++i)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
        };
        for (auto c : name) feed(c);
        if (auto rest = name.size()%4)
        {
            feed(static_cast<unsigned char>(rest));
            for (auto i = rest+1; i < 4; ++i) feed(name[name.size()-rest]);
        }
        return static_cast<int32_t>(~crc);
    }

    void Detail::Index::append(int32_t hash, size_t pos)
    {
        if (slots.size() == slots.capacity())
        {
            slots.reserve(slots.empty() ? 10 : slots.size()*2);
            archive.reset();
        }
        slots.push_back({hash, pos});
        sorted = false;
    }

    void Detail::Index::erase(size_t pos)
    {
        erase_if(slots, [pos](const Node& s){ return s.position == pos; });
        for (auto& slot : slots)
            if (slot.position > pos) --slot.position;
        archive.reset();
    }

    optional<size_t> Detail::Index::find(int32_t hash, bool ares, bool phobos)
    {
        if (archive && archive->hash == hash) return archive->position;
        if (!sorted)
        {
            if (ares || phobos)
                sort(slots.begin(), slots.end(), [](Node a, Node b){ return a.hash < b.hash; });
            else
                gameSort(slots.data(), slots.size());
            sorted = true;
            archive.reset();
        }
        size_t lo = 0, hi = slots.size();
        while (lo < hi)
        {
            size_t mid = lo + (hi-lo-(phobos ? 1 : 0))/2;
            if (slots[mid].hash < hash) lo = mid+1;
            else if (!ares && slots[mid].hash == hash) { lo = mid; break; }
            else hi = mid;
        }
        if (lo == slots.size() || slots[lo].hash != hash) return nullopt;
        archive = slots[lo];
        return archive->position;
    }

    Section* Ini::section(string_view name, bool fast)
    {
        auto pos = index_.find(hash(name), fast);
        return pos ? &sections_[*pos] : nullptr;
    }

    void Ini::attach(Section s)
    {
        index_.append(hash(s.name), sections_.size());
        sections_.push_back(std::move(s));
    }

    Section& Ini::ensure(string_view name)
    {
        if (auto s = section(name)) return *s;
        attach({string(name), {}, {}});
        return sections_.back();
    }

    void Ini::write(Section& target, Entry entry, bool merging)
    {
        auto id = hash(entry.key);
        if (merging || aresIni())
        {
            if (auto pos = target.index.find(id, !merging))
            {
                target.index.erase(*pos);
                target.entries.erase(target.entries.begin()+*pos);
            }
        }
        target.index.append(id, target.entries.size());
        target.entries.push_back(std::move(entry));
    }

    bool Ini::mergeBytes(string_view data)
    {
        const bool merging = !sections_.empty();
        const bool editor = session_.features.editor;
        bool found = false;
        Section pending;
        auto flush = [&] {
            if (!merging && (!pending.entries.empty() || (editor && !pending.name.empty()))) attach(std::move(pending));
        };
        while (!data.empty())
        {
            size_t end = data.find('\n');
            if (!editor && end == string_view::npos && (!found || !merging)) break;
            auto bytes = data.substr(0, end);
            data.remove_prefix(end == string_view::npos ? data.size() : end+1);
            string line;
            for (char c : bytes)
            {
                if (!c || (!editor && line.size() == 511)) break;
                if (c != '\r') line += c;
            }
            auto v = trim(line);
            if (v.empty()) continue;
            auto close = v.find(']');
            if (v.front() == '[' && close != string_view::npos)
            {
                flush();
                pending = {string(v.substr(1, close-1)), {}, {}};
                auto suffix = trim(v.substr(close+1));
                if (session_.inherits() == Engine::Ares && (!merging || found) && suffix.starts_with(':'))
                {
                    auto parent = trim(suffix.substr(1));
                    auto stop = parent.find_first_of("];");
                    if (parent.starts_with('[') && stop != string_view::npos && parent[stop] == ']')
                    {
                        auto name = trim(parent.substr(1, stop-1));
                        if (!name.empty())
                        {
                            if (auto src = section(name))
                            {
                                // ensure() can grow the section vector. Snapshot before writes.
                                auto copy = src->entries;
                                if (hash(name) == hash(pending.name))
                                    warnings_.push_back("self copy: "+pending.name);
                                for (auto& e : copy) write(ensure(pending.name), std::move(e), true);
                            }
                        }
                    }
                }
                found = true;
                continue;
            }
            if (!found) continue;
            v = v.substr(0, v.find(';'));
            auto eq = v.find('=');
            if (eq == string_view::npos) continue;
            auto k = trim(v.substr(0, eq)), value = trim(v.substr(eq+1));
            if (k.empty() || (!editor && value.empty())) continue;
            const bool appended = k == "+" && session_.features.plus.value_or(aresIni());
            string key = appended ?
                "var_" + to_string(session_.nextPlus++) : string(k);
            write(merging ? ensure(pending.name) : pending, {std::move(key), string(value), appended}, merging);
        }
        flush();
        return found;
    }


    bool Ini::load(string_view file, bool map, optional<Ini>* root)
    {
        unordered_set<string> visited;
        if (session_.includes() == Engine::Ares) visited.emplace(file);
        size_t cursor = 0;
        auto consumeDigest = [&] {
            if (auto pos = index_.find(hash("Digest")))
            {
                index_.erase(*pos);
                sections_.erase(sections_.begin()+*pos);
            }
        };
        auto visit = [&](auto& self, string name, unsigned depth) -> bool {
            if (depth > 128 || visited.size() > 4096)
            {
                warnings_.push_back("include limit: "+name);
                return false;
            }
            auto bytes = session_.read(name);
            if (!bytes)
            {
                warnings_.push_back("missing file: "+name);
                return false;
            }
            files_.push_back(name);
            bool ok = mergeBytes(*bytes);
            // Keep the map's own entries before any recursive merge changes them.
            if (!depth && root && hasSection(session_.includes() == Engine::Phobos ? "$Include" : "#include"))
                root->emplace(*this);
            // CCINIClass::Load consumes the map digest before the Ares exit hook.
            if (map && !depth && ok && session_.includes() != Engine::Phobos) consumeDigest();
            if (session_.includes() == Engine::Ares)
            {
                auto s = section("#include");
                size_t count = s ? s->entries.size() : 0;
                while (cursor < count)
                {
                    s = section("#include", true);
                    if (!s || cursor >= s->entries.size()) break;
                    auto key = s->entries[cursor++].key;
                    auto child = get("#include", key, {}, 128);
                    if (!child.empty() && visited.insert(child).second) self(self, child, depth+1);
                }
            }
            if (session_.includes() == Engine::Phobos)
            {
                auto s = section("$Include");
                if (s)
                {
                    // Each recursive call chooses its own section. The caller keeps
                    // iterating its original entry index even if the winner changes.
                    size_t original = static_cast<size_t>(s - sections_.data());
                    size_t count = s->index.slots.size();
                    for (size_t i = 0; i < count; ++i)
                    {
                        s = &sections_[original];
                        if (i >= s->index.slots.size()) break;
                        auto child = s->entries[s->index.slots[i].position].value;
                        if (visited.insert(child).second) self(self, child, depth+1);
                    }
                }
            }
            if (map && !depth && ok && session_.includes() == Engine::Phobos) consumeDigest();
            return ok;
        };
        return visit(visit, string(file), 0);
    }

    bool Ini::hasSection(string_view name) { return section(name) != nullptr; }

    bool Ini::exists(string_view name, string_view key)
    {
        auto s = section(name);
        return s && lookup(*s, key, false);
    }

    string_view Ini::trimAres(string_view value)
    {
        // Antares IniIndex.cpp uses signed char comparisons before copying.
        while (!value.empty() && static_cast<signed char>(value.front()) <= 32) value.remove_prefix(1);
        while (!value.empty() && static_cast<signed char>(value.back()) <= 32) value.remove_suffix(1);
        return value;
    }

    string Ini::resolve(Section& target, string_view key, string_view fallback,
        size_t capacity, vector<int32_t>& path)
    {
        auto clipped = [this, capacity](string_view s) {
            return string(aresIni() ? trimAres(s).substr(0,capacity-1) : trim(s.substr(0,capacity-1)));
        };
        if (auto entry = lookup(target, key, aresIni(), !path.empty()))
            return clipped(entry->value);
        if (session_.inherits() != Engine::Phobos || key == "$Inherits") return clipped(fallback);
        auto link = lookup(target, "$Inherits", false, true);
        if (!link) return clipped(fallback);
        auto id = hash(target.name);
        if (path.size() >= 128 || find(path.begin(), path.end(), id) != path.end())
        {
            warnings_.push_back("inheritance cycle or depth limit: "+target.name);
            return clipped(fallback);
        }
        path.push_back(id);
        auto parents = string_view(link->value).substr(0,255);
        string result;
        while (!parents.empty())
        {
            auto comma = parents.find(',');
            auto name = parents.substr(0,comma);
            if (!name.empty())
            {
                auto parentPos = index_.find(hash(name), false, true);
                auto p = parentPos ? &sections_[*parentPos] : nullptr;
                result = p ? resolve(*p, key, fallback, capacity, path) : clipped(fallback);
                if (!result.empty()) break;
            }
            if (comma == string_view::npos) break;
            parents.remove_prefix(comma+1);
        }
        path.pop_back();
        return result.empty() ? clipped(fallback) : result;
    }

    void Ini::readInto(string& buffer, string_view name, string_view key, string_view fallback, size_t capacity)
    {
        if (capacity < 2) { buffer.clear(); return; }
        if (auto s = section(name, aresIni()))
        {
            if (session_.inherits() == Engine::Phobos && key == "$Inherits" && !lookup(*s,key,false) && !buffer.empty())
            {
                buffer = buffer.substr(0, capacity-1);
                return;
            }
            vector<int32_t> path;
            buffer = resolve(*s, key, fallback, capacity, path);
        }
        else buffer = aresIni() ? trimAres(fallback).substr(0,capacity-1) : trim(fallback.substr(0,capacity-1));
    }

    string Ini::get(string_view name, string_view key, string_view fallback, size_t capacity)
    {
        string buffer;
        readInto(buffer, name, key, fallback, capacity);
        return buffer;
    }

    int Ini::getInt(string_view name, string_view key, int fallback)
    {
        return parseInt(get(name,key),fallback,phobosNumbers());
    }

    int Ini::parseInt(const string& value, int fallback, bool phobos)
    {
        if (value.empty()) return fallback;
        bool dollar = value.front() == '$';
        bool hex = dollar ? !phobos : value.ends_with('h') || value.ends_with('H');
        auto start = value.c_str() + (dollar ? 1 : 0);
        char* end = nullptr;
        auto result = static_cast<int32_t>(strtoul(start,&end,hex ? 16 : 10));
        if (end == start && (hex || phobos)) return fallback;
        return result;
    }

    bool Ini::getBool(string_view name, string_view key, bool fallback)
    {
        return parseBool(get(name,key),fallback);
    }

    bool Ini::parseBool(string_view value, bool fallback)
    {
        if (!value.empty())
        {
            switch (value.front())
            {
            case 'Y': case 'y': case 'T': case 't': case '1': return true;
            case 'N': case 'n': case 'F': case 'f': case '0': return false;
            }
        }
        return fallback;
    }

    double Ini::getDouble(string_view name, string_view key, double fallback)
    {
        return parseDouble(get(name,key),fallback,phobosNumbers());
    }

    double Ini::parseDouble(const string& value, double fallback, bool phobos)
    {
        // The game CRT only accepts a decimal prefix here, unlike modern strtof.
        auto digits = string_view(value);
        if (digits.starts_with('+') || digits.starts_with('-')) digits.remove_prefix(1);
        if (digits.starts_with("0x") || digits.starts_with("0X")) return 0;
        char* end = nullptr;
        auto number = strtof(value.c_str(),&end);
        if (end == value.c_str()) return fallback;
        if (value.find('%')==string::npos) return number;
        return phobos ? number*0.01f : number/100.0;
    }

    vector<Entry> Ini::effective(string_view name, bool inherited)
    {
        vector<Entry> result;
        auto* root = section(name, aresIni());
        if (!root) return result;
        unordered_set<string_view> seen;
        unordered_set<const Section*> visited;
        auto collect = [&](auto& self, Section& current, unsigned depth) -> void {
            if (depth >= 128 || !visited.insert(&current).second) return;
            for (const auto& e : current.entries)
            {
                if (depth && e.key == "$Inherits") continue;
                if (!seen.emplace(e.key).second) continue;
                if (!depth)
                {
                    auto* winner = lookup(current,e.key,aresIni());
                    if (winner) result.push_back({e.key,winner->value,winner->appended});
                }
                else
                {
                    auto value = get(name,e.key);
                    if (!value.empty()) result.push_back({e.key,std::move(value)});
                }
            }
            if (!inherited || session_.inherits()!=Engine::Phobos) return;
            auto link = lookup(current,"$Inherits",false,true);
            if (!link) return;
            auto parents = string_view(link->value).substr(0,255);
            while (!parents.empty())
            {
                auto comma=parents.find(',');
                auto parent=parents.substr(0,comma);
                if (!parent.empty())
                    if (auto pos=index_.find(hash(parent),false,true)) self(self,sections_[*pos],depth+1);
                if (comma==parents.npos) break;
                parents.remove_prefix(comma+1);
            }
        };
        collect(collect,*root,0);
        return result;
    }

    vector<Entry> Ini::enumerate(string_view name, size_t capacity)
    {
        vector<Entry> out;
        auto s = section(name);
        if (!s) return out;
        string buffer;
        for (const auto& e : s->entries)
        {
            readInto(buffer, name, e.key, {}, capacity);
            out.push_back({e.key, buffer});
        }
        return out;
    }
}
