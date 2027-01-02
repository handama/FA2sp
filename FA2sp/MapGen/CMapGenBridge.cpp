#include "CMapGenBridge.h"
#include "CMapGenPatch.h"
#include "NewGeneratorResult.h"
#include "../Ext/CLoading/AssetLookup.h"
#include "../Ext/CMapData/Body.h"
#include "../FA2sp.h"

#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <string_view>

namespace
{
    namespace fs = std::filesystem;

    struct Job
    {
        fs::path path;
        Job()
        {
            GUID id{};
            wchar_t name[40]{};
            if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, name, 40))
                throw std::runtime_error("Unable to allocate generator job");
            std::error_code ec;
            const auto temp = fs::temp_directory_path(ec);
            if (!ec && fs::create_directory(temp / name, ec))
            {
                path = temp / name;
                return;
            }
            path = fs::absolute(name);
            if (!fs::create_directory(path))
                throw std::runtime_error("Unable to create generator directory");
        }
        ~Job()
        {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    };

    // Use the editor's active theater, including assets inside game MIX files.
    template<class Save>
    void CollectAssets(Save save)
    {
        AssetLookup::Batch batch;
        auto extract = [&](const std::string& name) {
            std::string bytes, source, archive;
            if (AssetLookup::ReadLocated(name, false, bytes, source, archive))
                save(name, std::move(bytes));
        };
        extract("rulesmd.ini");
        extract("rmgmd.ini");
        CINI* theater = CINI::CurrentTheater;
        if (!theater)
            theater = &CINI::Temperate();
        std::ostringstream ini;
        ini.exceptions(std::ios::badbit | std::ios::failbit);
        for (auto& [section, entries] : theater->Dict)
        {
            const char* name = section.GetString();
            const bool tiles = !_strnicmp(name, "TileSet", 7);
            if (!tiles && _stricmp(name, "General")) continue;
            ini << '[' << name << "]\r\n";
            for (const auto& [key, value] : entries.GetEntities())
                // FA2 inserts blank defaults for missing theater keys.
                if (value.GetLength() != 0)
                    ini << key.GetString() << '=' << value.GetString() << "\r\n";
            if (!tiles) continue;
            const std::string prefix = entries.GetString("FileName", "").GetString();
            if (prefix.empty() || prefix.find_first_of("/\\:") != std::string::npos) continue;
            const int count = theater->GetInteger(name, "TilesInSet", 0);
            for (int i = 1; i <= count && i <= CMapDataExt::TileDataCount; ++i)
                extract(prefix + (i < 10 ? "0" : "") + std::to_string(i) + ".tem");
        }
        save("temperatmd.ini", ini.str());
    }

    void WriteAsset(const fs::path& path, const std::string& bytes)
    {
        std::ofstream out(path, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << bytes;
        out.close();
    }

    void ExportAssets(const fs::path& path)
    {
        CollectAssets([&](const std::string& name, const std::string& bytes) {
            WriteAsset(path / name, bytes);
        });
    }

    fs::path GeneratorPath()
    {
        wchar_t module[MAX_PATH]{};
        const auto length = GetModuleFileNameW(static_cast<HMODULE>(FA2sp::hInstance), module, MAX_PATH);
        if (!length || length >= MAX_PATH) throw std::runtime_error("Cannot locate FA2sp.dll");
        return fs::path(module).parent_path() / "NewGeneratorCli.exe";
    }

    std::string Generate(const fs::path& path, const std::string& args, const fs::path& exe = GeneratorPath())
    {
        auto command = NewGeneratorCommand(args);
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        // Keep the CLI's failure reason in memory for the dialog.
        HANDLE reader{}, writer{};
        if (!CreatePipe(&reader, &writer, &sa, 0))
            throw std::runtime_error("Cannot open generator output pipe");
        SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW start{sizeof(start)};
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = start.hStdError = writer;
        PROCESS_INFORMATION process{};
        const BOOL launched = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, path.c_str(), &start, &process);
        const DWORD error = GetLastError();
        CloseHandle(writer);
        if (!launched)
        {
            CloseHandle(reader);
            throw std::runtime_error("Cannot run NewGeneratorCli.exe beside FA2sp.dll (Windows error "
                                     + std::to_string(error) + ")");
        }
        CloseHandle(process.hThread);
        std::string message;
        char buffer[1024];
        DWORD count{};
        while (ReadFile(reader, buffer, sizeof(buffer), &count, nullptr) && count)
            message.append(buffer, count);
        CloseHandle(reader);
        DWORD result = 1;
        if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0)
            GetExitCodeProcess(process.hProcess, &result);
        CloseHandle(process.hProcess);
        if (result)
        {
            // Keep the potentially large coordinate records out of the error dialog.
            std::istringstream lines(message);
            std::string line;
            message.clear();
            while (std::getline(lines, line))
                if (!line.starts_with("NG_SCOPE1 ") && !line.starts_with("NG_SEAL1 ") &&
                    !line.empty() && line != "\r") message += line + "\n";
            throw std::runtime_error(message.empty() ? "NewGenerator exit code " + std::to_string(result) : message);
        }
        return message;
    }

    MapGenError CheckMap(std::string* failureDetail)
    {
        if (failureDetail) failureDetail->clear();
        if (CMapData::Instance->MapNotLoaded)
            return MapGenError::NoMap;
        const auto theater = CMapData::Instance->INI.GetString("Map", "Theater", "TEMPERATE");
        if (_stricmp(theater.GetString(), "TEMPERATE") != 0)
            return MapGenError::Theater;
        if (CMapDataExt::TileData == nullptr || CMapDataExt::TileDataCount <= 0)
            return MapGenError::NoTileData;
        if (CMapData::Instance->Size.Width + CMapData::Instance->Size.Height >= 512)
            return MapGenError::RegionTooLarge;
        return MapGenError::None;
    }

    void WriteSelection(const fs::path& path, const MapGenSelection& selection)
    {
        std::ofstream out(path / "selection.tsv", std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        selection.Write(out);
        out.close();
    }

    using Snapshot = std::shared_ptr<const MapGenSelection>;
    using Assets = std::vector<std::pair<std::string, std::string>>;

    Snapshot CaptureCurveMap(int stride)
    {
        return std::make_shared<MapGenSelection>(
            CaptureMapGenSelection({1, 1, stride - 1, stride - 1}, true));
    }

    MapGenCurveIndex BuildCurveIndex(const fs::path& path, const Snapshot& selection, Assets assets,
                                     const fs::path& exe, const std::string& args)
    {
        VEHGuard guard(false);
        for (const auto& [name, bytes] : assets)
            WriteAsset(path / name, bytes);
        assets.clear();
        WriteSelection(path, *selection);
        fs::remove(path / "curves.tsv");
        Generate(path, args, exe);
        MapGenCurveIndex index;
        std::ifstream input(path / "curves.tsv");
        std::string line;
        while (std::getline(input, line))
            index.Add(std::move(line), selection);
        if (!input.eof() || input.bad()) throw std::runtime_error("invalid_curve_index");
        return index;
    }

    struct CurveSession
    {
        Job job;
        const CTileTypeClass* tiles = CMapDataExt::TileData;
        const int tileCount = CMapDataExt::TileDataCount;
        const CINI* theater = CINI::CurrentTheater.get();
        Snapshot snapshot;
        std::shared_future<MapGenCurveIndex> pending;

        bool Current() const
        {
            return tiles == CMapDataExt::TileData && tileCount == CMapDataExt::TileDataCount
                && theater == CINI::CurrentTheater.get();
        }

        void Prepare(const Snapshot& selection, int width, int height)
        {
            Assets assets;
            if (pending.valid())
            {
                if (*snapshot == *selection) return;
                // Serialize users of the same job directory. A failed export
                // must invalidate the entire session before we reuse it.
                pending.get();
            }
            else
                CollectAssets([&](const std::string& name, std::string bytes) {
                    assets.emplace_back(name, std::move(bytes));
                });
            MapGenRequest request;
            request.withTech = false;
            auto args = NewGeneratorArguments(request, width, height) + " --trace-index 1";
            pending = std::async(std::launch::async, BuildCurveIndex, job.path, selection,
                                 std::move(assets), GeneratorPath(), std::move(args)).share();
            snapshot = selection;
        }
    };

    // The UI owns this from page entry through page exit. Never join a
    // worker in a DLL static destructor while the loader lock is held.
    CurveSession* session = nullptr;

}

MapGenPublication::Completed::Completed(const std::filesystem::path& path,
    std::shared_ptr<const MapGenSelection> snapshot, MapGenRequest req, int width, int height,
    MapGenTarget area, const MapGenCurve* source, int wave)
    : original(std::move(snapshot)),
      previous(source ? std::optional<MapGenCurve>(*source) : std::nullopt),
      receipt([&]() -> std::optional<MapGenRedrawReceipt> {
          if (!original || (previous && (req.wholeMap || !previous->snapshot || *previous->snapshot != *original)))
              throw std::runtime_error("stale_generator_request");
          if (!req.wholeMap) WriteSelection(path, *original);
          auto args = NewGeneratorArguments(req, width, height);
          if (previous)
          {
              WriteAsset(path / "reference.tsv", previous->reference);
              args += " --redraw-receipt 1 --redraw-curve " + std::to_string(std::clamp(wave, -100, 100));
          }
          const auto output = Generate(path, args);
          if (!previous) return std::nullopt;
          return MapGenRedrawReceipt(output, *original, *previous);
      }()),
      result([&] {
          std::ifstream file(path / "result.yrm");
          return NewGeneratorImport::ReadResult(file, width + height);
      }()),
      request([&] {
          if (receipt) req.selected = receipt->Mask();
          return req;
      }()),
      target(GetMapGenTarget(request, width, height, area.left, area.top, area.right, area.bottom))
{
}

MapGenError MapGenPublication::RunCurve(MapGenCurve& curve, std::optional<MapCoord> click,
                         int wave, unsigned seed, std::string* failureDetail,
                         MapGenCurvePick mode)
{
    if (const auto error = CheckMap(failureDetail); error != MapGenError::None)
    {
        curve = {};
        return error;
    }
    VEHGuard guard(false);
    try
    {
        const auto size = CMapData::Instance->Size;
        const int stride = size.Width + size.Height;
        const auto selection = CaptureCurveMap(stride);
        if (!click && MapGenCurveHasStart(curve, *selection))
        {
            return MapGenError::PlayerStartBlocked;
        }
        if (!click && (!curve.snapshot || *selection != *curve.snapshot || curve.reference.empty()))
        {
            if (failureDetail) *failureDetail = "curve_selection_stale";
            return MapGenError::PatchRejected;
        }
        if (click && !selection->Contains(click->X, click->Y) && mode != MapGenCurvePick::Extend)
            throw std::runtime_error("invalid_curve_click");
        if (session && !session->Current())
            CMapGenBridge::ReleaseCurveIndex();
        if (!session && mode != MapGenCurvePick::Whole) session = new CurveSession;
        if (session)
        {
            try
            {
                if (click) session->Prepare(selection, size.Width, size.Height);
                const auto& index = session->pending.get();
                if (click)
                {
                    const auto result = index.Pick(*click, mode, curve);
                    if (failureDetail && result == MapGenError::GenFailed)
                        *failureDetail = "point is not on a complete ordinary curve piece";
                    if (failureDetail && result == MapGenError::PatchRejected)
                        *failureDetail = "curve_selection_stale";
                    return result;
                }
            }
            catch (const std::exception&)
            {
                // An unavailable index must not disable single-curve tracing.
                CMapGenBridge::ReleaseCurveIndex();
                if (mode != MapGenCurvePick::Whole) throw;
            }
        }
        std::optional<Job> fallback;
        const Job& job = session ? session->job : fallback.emplace();
        if (fallback) ExportAssets(job.path);
        for (const auto* file : {"curve.tsv", "allowed.tsv", "result.yrm", "reference.tsv"})
            fs::remove(job.path / file);
        MapGenRequest request;
        request.seed = seed;
        request.withTech = false;
        MapGenCurve next;
        if (click)
        {
            WriteSelection(job.path, *selection);
            auto args = NewGeneratorArguments(request, size.Width, size.Height);
            args += " --trace-curve " + std::to_string(click->Y) + "," + std::to_string(click->X);
            Generate(job.path, args);
            std::ifstream input(job.path / "curve.tsv", std::ios::binary);
            std::ostringstream reference;
            reference << input.rdbuf();
            next = ReadMapGenCurve(reference.str(), *selection);
            if (MapGenCurveHasStart(next, *selection)) return MapGenError::PlayerStartBlocked;
            if (!next.cells.contains(*click)) throw std::runtime_error("curve_misses_click");
            next.snapshot = selection;
        }
        else
        {
            const Completed completed(job.path, selection, request, size.Width, size.Height, {}, &curve, wave);
            const auto error = Apply(completed, failureDetail, &next);
            if (error != MapGenError::None) return error;
        }
        curve = std::move(next);
        return MapGenError::None;
    }
    catch (const std::exception& ex)
    {
        if (failureDetail) *failureDetail = ex.what();
        if (std::string_view(ex.what()).find("curve_player_start_blocked") != std::string_view::npos)
            return MapGenError::PlayerStartBlocked;
        return MapGenError::GenFailed;
    }
}

void CMapGenBridge::PrepareCurveIndex()
{
    VEHGuard guard(false);
    try
    {
        if (CheckMap(nullptr) != MapGenError::None)
            return ReleaseCurveIndex();
        if (session && !session->Current()) ReleaseCurveIndex();
        if (!session) session = new CurveSession;
        const auto size = CMapData::Instance->Size;
        session->Prepare(CaptureCurveMap(size.Width + size.Height), size.Width, size.Height);
    }
    catch (const std::exception&)
    {
        ReleaseCurveIndex();
    }
}

void CMapGenBridge::ReleaseCurveIndex()
{
    // Wait before removing the job directory, including on early page exit.
    std::unique_ptr<CurveSession> owner(std::exchange(session, nullptr));
    if (owner && owner->pending.valid()) owner->pending.wait();
}

MapGenError CMapGenBridge::TraceCurve(MapCoord click, MapGenCurve& curve, std::string* failureDetail)
{
    curve = {};
    return MapGenPublication::RunCurve(curve, click, 0, 0, failureDetail);
}

MapGenError CMapGenBridge::BeginCurveRange(MapCoord click, MapGenCurve& curve, std::string* failureDetail)
{
    return MapGenPublication::RunCurve(curve, click, 0, 0, failureDetail, MapGenCurvePick::Begin);
}

MapGenError CMapGenBridge::FinishCurveRange(MapCoord click, MapGenCurve& curve, std::string* failureDetail)
{
    return MapGenPublication::RunCurve(curve, click, 0, 0, failureDetail, MapGenCurvePick::Extend);
}

MapGenError CMapGenBridge::RedrawCurve(MapGenCurve& curve, int wave, unsigned seed, std::string* failureDetail)
{
    return MapGenPublication::RunCurve(curve, std::nullopt, wave, seed, failureDetail);
}

MapGenError CMapGenBridge::Run(const MapGenRequest& req,
                               int ax1, int ay1, int ax2, int ay2,
                               std::string* failureDetail)
{
    return MapGenPublication::Run(req, ax1, ay1, ax2, ay2, failureDetail);
}

MapGenError MapGenPublication::Run(const MapGenRequest& req, int ax1, int ay1, int ax2, int ay2,
                                   std::string* failureDetail)
{
    if (const auto error = CheckMap(failureDetail); error != MapGenError::None)
        return error;
    const int mapWidth = CMapData::Instance->Size.Width;
    const int mapHeight = CMapData::Instance->Size.Height;
    // Let the local catch handle generator errors before the host fatal handler.
    VEHGuard guard(false);
    try
    {
        const auto target = GetMapGenTarget(req, mapWidth, mapHeight, ax1, ay1, ax2, ay2);
        const auto original = std::make_shared<const MapGenSelection>(CaptureMapGenSelection(target));
        if (!req.wholeMap && !original->HasEditableCells()) return MapGenError::None;
        Job job;
        ExportAssets(job.path);
        const Completed completed(job.path, original, req, mapWidth, mapHeight, target);
        return Apply(completed, failureDetail);
    }
    catch (const std::exception& ex)
    {
        if (failureDetail) *failureDetail = ex.what();
        return MapGenError::GenFailed;
    }
}
