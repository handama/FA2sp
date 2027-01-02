#include "Body.h"
#include "AssetLookup.h"

#include "../../FA2sp.h"
#include "../../Logger.h"

#include <CFinalSunApp.h>
#include <CMixFile.h>
#include <CINI.h>
#include <chrono>

namespace AssetLookup
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        struct Timing
        {
            Clock::duration elapsed{};
            unsigned calls = 0;
            double Ms() const { return std::chrono::duration<double, std::milli>(elapsed).count(); }
        };

        struct Statistics
        {
            Timing timings[static_cast<int>(Work::Count)]{};
            unsigned requests = 0, hits = 0, byteHits = 0, probes = 0, failedProbes = 0;
            unsigned skipped = 0, listed = 0;
            unsigned sources[static_cast<int>(Source::Missing) + 1]{};
            uint64_t readBytes = 0, copiedBytes = 0;
            Clock::time_point start{};
        };

        // Never rule out subpaths, non-ASCII names or Win32-normalized suffixes
        // from a partial listing. Actual opens still decide every positive hit.
        bool FoldSimpleName(std::string& name)
        {
            if (name.empty() || name.back() == '.' || name.back() == ' ')
                return false;
            for (auto& ch : name)
            {
                if (static_cast<unsigned char>(ch) >= 128 || ch == '\\' || ch == '/' || ch == ':')
                    return false;
                if (ch >= 'a' && ch <= 'z')
                    ch -= 'a' - 'A';
            }
            return true;
        }

        struct Directory
        {
            unsigned requests = 0;
            bool complete = false;
            std::unordered_set<std::string> names;

            void List(const std::string& path)
            {
                WIN32_FIND_DATAA item{};
                HANDLE h = FindFirstFileA((path + "*").c_str(), &item);
                if (h == INVALID_HANDLE_VALUE)
                {
                    const DWORD error = GetLastError();
                    complete = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
                    return;
                }
                do
                {
                    for (const auto* value : {item.cFileName, item.cAlternateFileName})
                    {
                        std::string name(value);
                        if (FoldSimpleName(name))
                            names.insert(std::move(name));
                    }
                    if (names.size() > 16384)
                        break;
                }
                while (FindNextFileA(h, &item));
                complete = names.size() <= 16384 && GetLastError() == ERROR_NO_MORE_FILES;
                FindClose(h);
                if (!complete)
                    names.clear();
            }
        };

        struct LookupState
        {
            unsigned depth = 0;
            bool terrain = false;
            const char* label = nullptr;
            Statistics stats;
            ByteCache bytes;
            std::unordered_map<std::string, Location> locations;
            std::unordered_map<std::string, Directory> directories;

            void Begin(const char* name)
            {
                if (depth++ != 0)
                    return;
                label = name;
                stats = {};
                stats.start = Clock::now();
            }

            void End()
            {
                if (!depth || --depth != 0)
                    return;
                if (label)
                {
                    const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - stats.start);
                    const auto& s = stats.sources;
                    Logger::Debug("[Perf] %s %.2f ms: requests=%u paths=%u reuse=%u bytesHit=%u "
                        "directories=%u opens=%u failed=%u skipped=%u read=%s copied=%s "
                        "editor/high/extra/game/pack/ext/mix/low/miss=%u/%u/%u/%u/%u/%u/%u/%u/%u\n",
                        label, ms.count(), stats.requests, static_cast<unsigned>(locations.size()),
                        stats.hits, stats.byteHits, stats.listed, stats.probes, stats.failedProbes,
                        stats.skipped, std::to_string(stats.readBytes), std::to_string(stats.copiedBytes),
                        s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8]);
                    const auto& [probe, read, shp, compose, voxel, bitmap, tree, object] = stats.timings;
                    Logger::Debug("[Perf] %s (exclusive ms/calls) probe=%.3f/%u read=%.3f/%u "
                        "shpDecode=%.3f/%u compose=%.3f/%u voxel=%.3f/%u "
                        "bitmap=%.3f/%u treeItem=%.3f/%u objectLoad=%.3f/%u\n",
                        label, probe.Ms(), probe.calls, read.Ms(), read.calls, shp.Ms(), shp.calls,
                        compose.Ms(), compose.calls, voxel.Ms(), voxel.calls, bitmap.Ms(), bitmap.calls,
                        tree.Ms(), tree.calls, object.Ms(), object.calls);
                }
                label = nullptr;
                locations.clear();
                directories.clear();
            }

            bool MayExist(const std::string& path, std::string name)
            {
                if (!label || path.empty() || (path.back() != '\\' && path.back() != '/') ||
                    !FoldSimpleName(name))
                    return true;
                auto& folder = directories[path];
                // Avoid a full directory listing for small interactive loads.
                if (++folder.requests == 16)
                {
                    ++stats.listed;
                    folder.List(path);
                }
                if (!folder.complete || folder.names.contains(name))
                    return true;
                ++stats.skipped;
                return false;
            }
        };

        thread_local LookupState state;
        thread_local WorkTimer* activeTimer = nullptr;

        void CheckTheater()
        {
            static thread_local char previous = 0;
            const char current = CLoading::Instance() ? CLoading::Instance->TheaterIdentifier : char{};
            if (previous == current) return;
            previous = current;
            state.locations.clear();
            state.bytes.Clear();
            CLoadingExt::NotFoundFiles.clear();
        }

        struct ReadBuffer
        {
            std::string path;
            uint8_t* data = nullptr;
            size_t size = 0;
            uint8_t* Allocate(size_t length)
            {
                if (!length)
                    return nullptr;
                size = length;
                data = GameCreateArray<uint8_t>(size);
                return data;
            }
            bool Copy(const uint8_t* bytes, size_t length)
            {
                if (!bytes || !Allocate(length))
                    return false;
                memcpy(data, bytes, length);
                state.stats.copiedBytes += length;
                return true;
            }
            void Reset()
            {
                if (data)
                    GameDeleteArray(data, size);
                data = nullptr;
                size = 0;
            }
        };

        bool LooseFile(std::string directory, const std::string& path, ReadBuffer* read, bool cache)
        {
            if (cache && !state.MayExist(directory, path))
                return false;
            ++state.stats.probes;
            directory += path;
            std::ifstream file(directory, std::ios::binary);
            if (!file)
            {
                ++state.stats.failedProbes;
                return false;
            }
            if (!read)
                return true;
            file.seekg(0, std::ios::end);
            const auto length = static_cast<std::streamoff>(file.tellg());
            if (length <= 0 || length > INT_MAX)
                return false;
            file.seekg(0, std::ios::beg);
            if (!file.read(reinterpret_cast<char*>(read->Allocate(static_cast<size_t>(length))), length))
            {
                read->Reset();
                return false;
            }
            read->path = directory;
            return true;
        }

        Location Find(const std::string& path, bool editor, int mix, bool fullName,
            ReadBuffer* read, bool useCache)
        {
            CheckTheater();
            const auto* base = BaseName(path.c_str());
            const char* name = fullName ? path.c_str() : base;
            const bool cache = useCache && state.depth && !editor && mix == -114 &&
                (!fullName || base == path.c_str());
            const int extraCount = editor ? 0 : static_cast<int>(CLoadingExt::GetExtraDirectories().size());

            auto attempt = [&](Location loc) -> Location {
                bool found = false;
                switch (loc.source)
                {
                case Source::Editor:
                    found = LooseFile(CFinalSunApp::ExePath(), path, read, false);
                    break;
                case Source::High:
                    found = LooseFile(std::string(CFinalSunApp::ExePath()) + "Resources\\HighPriority\\", path, read, cache);
                    break;
                case Source::Extra:
                    found = LooseFile(CLoadingExt::GetExtraDirectories()[loc.index].c_str(), path, read, cache);
                    break;
                case Source::Game:
                    found = LooseFile(CFinalSunApp::FilePath(), path, read, cache);
                    break;
                case Source::Pack:
                    if (read)
                    {
                        size_t size = 0;
                        auto bytes = ResourcePackManager::instance().getFileData(name, &size);
                        found = read->Copy(bytes.get(), size);
                    }
                    else
                        found = ResourcePackManager::instance().hasFile(name);
                    break;
                case Source::ExtendedMix:
                    if (ExtConfigs::ExtMixLoader)
                    {
                        auto& manager = MixLoader::Instance();
                        if (read)
                        {
                            found = manager.LoadFileInto(name, [&](size_t n) { return read->Allocate(n); });
                            if (!found)
                                read->Reset();
                        }
                        else
                        {
                            loc.index = manager.QueryFileIndex(name, mix);
                            found = loc.index >= 0;
                        }
                    }
                    break;
                case Source::OriginalMix:
                    if (mix == -114)
                    {
                        if (loc.index < 0)
                            loc.index = CLoadingExt::GetExtension()->SearchFileExt(name, false);
                        found = loc.index > 0;
                    }
                    else
                    {
                        loc.index = mix;
                        found = CMixFile::HasFile(name, mix);
                    }
                    if (found && read)
                    {
                        Ccc_file file(true);
                        file.open(name, CMixFile::Array[loc.index - 1]);
                        found = file.get_size() > 0 && read->Copy(file.get_data(), file.get_size());
                        file.close();
                    }
                    break;
                case Source::Low:
                    found = LooseFile(std::string(CFinalSunApp::ExePath()) + "Resources\\LowPriority\\", path, read, cache);
                    break;
                default:
                    break;
                }
                return found ? loc : Location{};
            };

            if (cache)
            {
                auto it = state.locations.find(path);
                if (it != state.locations.end())
                {
                    ++state.stats.hits;
                    const Location previous = it->second;
                    if (!read || previous.source == Source::Missing)
                        return previous;
                    if (auto hit = attempt(previous); hit.source != Source::Missing)
                        return hit;
                    state.locations.erase(path);
                }
            }

            auto result = Resolve(editor, extraCount, attempt);
            // A read can legitimately bypass an empty or unreadable file. Do
            // not turn that fallback into a different answer to HasFileMix.
            if (cache && !read && state.locations.size() < 32768)
                state.locations.emplace(path, result);
            return result;
        }

        Location Probe(const char* path, int mix, bool fullName)
        {
            ++state.stats.requests;
            WorkTimer timer(Work::Probe);
            auto loc = Find(path, false, mix, fullName, nullptr, true);
            ++state.stats.sources[static_cast<int>(loc.source)];
            return loc;
        }

        void* Read(const std::string& path, DWORD* length, bool editor, bool useCache)
        {
            WorkTimer timer(Work::Read);
            CheckTheater();
            ++state.stats.requests;
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                Clock::now().time_since_epoch()).count();
            ReadBuffer buffer;
            if (useCache)
            {
                const auto cached = state.bytes.Find(path, editor, now);
                if (!cached.empty() && buffer.Copy(cached.data(), cached.size()))
                    ++state.stats.byteHits;
            }
            else
            {
                // An explicit reload also retires the previous bytes and probe.
                state.bytes.Forget(path, editor);
                if (!editor)
                    state.locations.erase(path);
            }
            if (!buffer.data)
            {
                auto loc = Find(path, editor, -114, false, &buffer, useCache);
                ++state.stats.sources[static_cast<int>(loc.source)];
                if (!buffer.data)
                    return nullptr;
                state.stats.readBytes += buffer.size;
                if (useCache)
                {
                    state.bytes.Store(path, editor, {buffer.data, buffer.size}, now);
                    if (buffer.size <= ByteCache::MaxBytes)
                        state.stats.copiedBytes += buffer.size;
                }
            }
            if (length)
                *length = static_cast<DWORD>(buffer.size);
            return buffer.data;
        }
    }

    Clock::duration CompletedWork()
    {
        Clock::duration sum{};
        for (const auto& timing : state.stats.timings)
            sum += timing.elapsed;
        return sum;
    }

    WorkTimer::WorkTimer(Work kind) : work(state.label ? kind : Work::Count)
    {
        if (work == Work::Count)
            return;
        // Pause the outer scope so e.g. a thumbnail read is not also charged to tree insertion.
        start = Clock::now();
        parent = activeTimer;
        if (parent)
            state.stats.timings[static_cast<int>(parent->work)].elapsed += start - parent->start;
        activeTimer = this;
    }

    WorkTimer::~WorkTimer()
    {
        if (work == Work::Count)
            return;
        auto& timing = state.stats.timings[static_cast<int>(work)];
        const auto end = Clock::now();
        timing.elapsed += end - start;
        activeTimer = parent;
        if (parent)
            parent->start = end;
        ++timing.calls;
    }

    bool ReadLocated(const std::string& name, bool editor, std::string& bytes, std::string& path, std::string& archive)
    {
        ReadBuffer buffer;
        WorkTimer timer(Work::Read);
        // Reuse the directory listing within this batch, never a cached byte buffer.
        ++state.stats.requests;
        auto loc = Find(name, editor, -114, false, &buffer, true);
        ++state.stats.sources[static_cast<int>(loc.source)];
        state.stats.readBytes += buffer.size;
        if (!buffer.data)
            return false;
        bytes.assign(reinterpret_cast<char*>(buffer.data), buffer.size);
        buffer.Reset();
        path = buffer.path;
        archive.clear();
        if (loc.source == Source::ExtendedMix)
        {
            auto& manager = MixLoader::Instance();
            archive = manager.ArchivePath(manager.QueryFileIndex(BaseName(name.c_str())));
            if (archive.empty())
                archive = "MIX";
        }
        else if (loc.source == Source::OriginalMix)
            archive = "MIX #" + std::to_string(loc.index);
        else if (loc.source == Source::Pack)
            archive = "Resource pack";
        return true;
    }

    Batch::Batch(const char* label) { state.Begin(label); }
    Batch::~Batch() { state.End(); }

    void BeginTerrain()
    {
        FinishTerrain();
        state.terrain = true;
        state.Begin("Terrain");
    }

    void FinishTerrain()
    {
        if (state.terrain)
        {
            state.terrain = false;
            state.End();
        }
    }

    void Invalidate()
    {
        FinishTerrain();
        state.locations.clear();
        state.directories.clear();
        state.bytes.Clear();
    }

    bool Verbose()
    {
#ifndef NDEBUG
        return true;
#else
        return CINI::FAData->GetBool("Debug", "LogAssetLoads", false);
#endif
    }
}

int CLoadingExt::HasFileMix(FString filename, int nMix)
{
    return AssetLookup::Probe(filename.c_str(), nMix, true).MixResult();
}

bool CLoadingExt::HasFileExt(ppmfc::CString filename, int nMix)
{
    return AssetLookup::Probe(filename.GetString(), nMix, false).source != AssetLookup::Source::Missing;
}

void* CLoadingExt::ReadWholeFile(const char* filename, DWORD* pDwSize, bool fa2path, bool useCache)
{
    return AssetLookup::Read(filename, pDwSize, fa2path, useCache);
}
