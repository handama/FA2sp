#pragma once

#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace AssetLookup
{
    enum class Source { Editor, High, Extra, Game, Pack, ExtendedMix, OriginalMix, Low, Missing };
    struct Location
    {
        Source source = Source::Missing;
        int index = -1; // Directory index, zero-based extended MIX or one-based host MIX.
        int MixResult() const
        {
            if (source == Source::Missing)
                return -2;
            if (source == Source::ExtendedMix || source == Source::OriginalMix)
                return index;
            return -1;
        }
    };

    // Probe and read share this order. A failed read (empty file, stale
    // directory entry, etc.) must still allow a lower priority source.
    template<class Try>
    Location Resolve(bool editor, int extraCount, Try attempt)
    {
        if (editor)
            return attempt({Source::Editor});
        if (auto hit = attempt({Source::High}); hit.source != Source::Missing)
            return hit;
        for (int i = 0; i < extraCount; ++i)
            if (auto hit = attempt({Source::Extra, i}); hit.source != Source::Missing)
                return hit;
        for (auto source : {Source::Game, Source::Pack, Source::ExtendedMix, Source::OriginalMix, Source::Low})
            if (auto hit = attempt({source}); hit.source != Source::Missing)
                return hit;
        return {};
    }

    inline const char* BaseName(const char* path)
    {
        const char* name = path;
        for (auto p = path; *p; ++p)
            if (*p == '\\' || *p == '/')
                name = p + 1;
        return name;
    }

    class ByteCache
    {
    public:
        static constexpr uint64_t LifetimeMs = 500;
        static constexpr size_t MaxBytes = 16 * 1024 * 1024;

        std::span<const uint8_t> Find(const std::string& path, bool editor, uint64_t now)
        {
            auto& files = entries[editor];
            const auto it = files.find(path);
            if (it == files.end())
                return {};
            // Fixed lifetime since read, including for repeatedly requested files.
            if (now - it->second.loaded <= LifetimeMs)
                return it->second.data;
            bytes -= it->second.data.size();
            files.erase(it);
            return {};
        }

        void Forget(const std::string& path, bool editor)
        {
            auto& files = entries[editor];
            if (auto it = files.find(path); it != files.end())
            {
                bytes -= it->second.data.size();
                files.erase(it);
            }
        }

        void Store(const std::string& path, bool editor, std::span<const uint8_t> data, uint64_t now)
        {
            auto& files = entries[editor];
            Forget(path, editor);
            if (data.empty() || data.size() > MaxBytes)
                return;

            if (now - cleanup >= 1000 || bytes + data.size() > MaxBytes)
            {
                for (auto& group : entries)
                    for (auto it = group.begin(); it != group.end(); )
                    {
                        if (now - it->second.loaded > LifetimeMs)
                        {
                            bytes -= it->second.data.size();
                            it = group.erase(it);
                        }
                        else
                            ++it;
                    }
                cleanup = now;
            }
            if (bytes + data.size() > MaxBytes || entries[0].size() + entries[1].size() >= 4096)
                Clear();
            files.emplace(path, Entry{now, {data.begin(), data.end()}});
            bytes += data.size();
        }

        size_t Size() const { return bytes; }

        void Clear()
        {
            entries[0].clear();
            entries[1].clear();
            bytes = 0;
            cleanup = 0;
        }

    private:
        struct Entry
        {
            uint64_t loaded;
            std::vector<uint8_t> data;
        };
        std::unordered_map<std::string, Entry> entries[2];
        size_t bytes = 0;
        uint64_t cleanup = 0;
    };

    enum class Work { Probe, Read, ShpDecode, Compose, Voxel, Bitmap, TreeItem, ObjectLoad, Count };

    // Aggregate only inside named batches. No per-file logging.
    class WorkTimer
    {
    public:
        explicit WorkTimer(Work work);
        ~WorkTimer();
        WorkTimer(const WorkTimer&) = delete;
        WorkTimer& operator=(const WorkTimer&) = delete;
    private:
        Work work;
        WorkTimer* parent = nullptr;
        std::chrono::steady_clock::time_point start;
    };

    // Sample between operations to subtract work already reported by WorkTimer.
    std::chrono::steady_clock::duration CompletedWork();

    // Only the outer scope owns a lookup snapshot. Unrelated requests and
    // hot reloads must be able to see new loose files immediately.
    class Batch
    {
    public:
        explicit Batch(const char* label = nullptr);
        ~Batch();
        Batch(const Batch&) = delete;
        Batch& operator=(const Batch&) = delete;
    };

    // Read without cached bytes so the location always describes the returned data.
    bool ReadLocated(const std::string& name, bool editor, std::string& bytes, std::string& path, std::string& archive);
    void BeginTerrain();
    void FinishTerrain();
    void Invalidate();
    bool Verbose();
}
