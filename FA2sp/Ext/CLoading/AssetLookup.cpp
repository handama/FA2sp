#include "Body.h"
#include "AssetLookup.h"

#include "../../FA2sp.h"

#include <CFinalSunApp.h>
#include <CMixFile.h>
#include <CINI.h>
#include <chrono>

namespace AssetLookup
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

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
            bool listDirectories = false;
            ByteCache bytes;
            std::unordered_map<std::string, Location> locations;
            std::unordered_map<std::string, Directory> directories;

            void Begin(Batch::Mode mode)
            {
                if (depth++ != 0)
                    return;
                listDirectories = mode == Batch::Mode::Bulk;
            }

            void End()
            {
                if (!depth || --depth != 0)
                    return;
                listDirectories = false;
                locations.clear();
                directories.clear();
            }

            bool MayExist(const std::string& path, std::string name)
            {
                if (!listDirectories || path.empty() || (path.back() != '\\' && path.back() != '/') ||
                    !FoldSimpleName(name))
                    return true;
                auto& folder = directories[path];
                // Avoid a full directory listing for small interactive loads.
                if (++folder.requests == 16)
                    folder.List(path);
                return !folder.complete || folder.names.contains(name);
            }
        };

        thread_local LookupState state;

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
            directory += path;
            std::ifstream file(directory, std::ios::binary);
            if (!file)
                return false;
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
            return Find(path, false, mix, fullName, nullptr, true);
        }

        void* Read(const std::string& path, DWORD* length, bool editor, bool useCache)
        {
            CheckTheater();
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                Clock::now().time_since_epoch()).count();
            ReadBuffer buffer;
            if (useCache)
            {
                const auto cached = state.bytes.Find(path, editor, now);
                if (!cached.empty())
                    buffer.Copy(cached.data(), cached.size());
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
                Find(path, editor, -114, false, &buffer, useCache);
                if (!buffer.data)
                    return nullptr;
                if (useCache)
                    state.bytes.Store(path, editor, {buffer.data, buffer.size}, now);
            }
            if (length)
                *length = static_cast<DWORD>(buffer.size);
            return buffer.data;
        }
    }

    bool ReadLocated(const std::string& name, bool editor, std::string& bytes, std::string& path, std::string& archive)
    {
        ReadBuffer buffer;
        // Reuse the directory listing within this batch, never a cached byte buffer.
        auto loc = Find(name, editor, -114, false, &buffer, true);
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

    Batch::Batch(Mode mode) { state.Begin(mode); }
    Batch::~Batch() { state.End(); }

    void BeginTerrain()
    {
        FinishTerrain();
        state.terrain = true;
        state.Begin(Batch::Mode::Bulk);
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
