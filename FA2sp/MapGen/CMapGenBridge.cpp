#include "CMapGenBridge.h"
#include "CMapGenPatch.h"
#include "NewGeneratorResult.h"
#include "../Ext/CLoading/AssetLookup.h"
#include "../Ext/CMapData/Body.h"
#include "../FA2sp.h"

#include <filesystem>
#include <fstream>
#include <optional>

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
    void ExportAssets(const fs::path& path)
    {
        AssetLookup::Batch batch;
        auto extract = [&](const std::string& name) {
            std::string bytes, source, archive;
            if (!AssetLookup::ReadLocated(name, false, bytes, source, archive))
                return;
            std::ofstream out(path / name, std::ios::binary);
            out.exceptions(std::ios::badbit | std::ios::failbit);
            out << bytes;
        };
        extract("rulesmd.ini");
        extract("rmgmd.ini");
        CINI* theater = CINI::CurrentTheater;
        if (!theater)
            theater = &CINI::Temperate();
        std::ofstream ini(path / "temperatmd.ini");
        ini.exceptions(std::ios::badbit | std::ios::failbit);
        for (auto& [section, entries] : theater->Dict)
        {
            const char* name = section.GetString();
            const bool tiles = !_strnicmp(name, "TileSet", 7);
            if (!tiles && _stricmp(name, "General")) continue;
            ini << '[' << name << "]\n";
            for (const auto& [key, value] : entries.GetEntities())
                // FA2 inserts blank defaults for missing theater keys.
                if (value.GetLength() != 0)
                    ini << key.GetString() << '=' << value.GetString() << '\n';
            if (!tiles) continue;
            const std::string prefix = entries.GetString("FileName", "").GetString();
            if (prefix.empty() || prefix.find_first_of("/\\:") != std::string::npos) continue;
            const int count = theater->GetInteger(name, "TilesInSet", 0);
            for (int i = 1; i <= count && i <= CMapDataExt::TileDataCount; ++i)
                extract(prefix + (i < 10 ? "0" : "") + std::to_string(i) + ".tem");
        }
    }

    void Generate(const fs::path& path, const std::string& args)
    {
        wchar_t module[MAX_PATH]{};
        const auto length = GetModuleFileNameW(static_cast<HMODULE>(FA2sp::hInstance), module, MAX_PATH);
        if (!length || length >= MAX_PATH) throw std::runtime_error("Cannot locate FA2sp.dll");
        const auto exe = fs::path(module).parent_path() / "NewGeneratorCli.exe";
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
            throw std::runtime_error(message.empty() ? "NewGenerator exit code " + std::to_string(result) : message);
        }
    }
}

MapGenError CMapGenBridge::Run(const MapGenRequest& req,
                               int ax1, int ay1, int ax2, int ay2,
                               std::string* failureDetail)
{
    if (failureDetail)
        failureDetail->clear();
    if (CMapData::Instance->MapNotLoaded)
        return MapGenError::NoMap;

    const auto theater = CMapData::Instance->INI.GetString("Map", "Theater", "TEMPERATE");
    if (_stricmp(theater.GetString(), "TEMPERATE") != 0)
        return MapGenError::Theater;

    if (CMapDataExt::TileData == nullptr || CMapDataExt::TileDataCount <= 0)
        return MapGenError::NoTileData;

    const int mapWidth = CMapData::Instance->Size.Width;
    const int mapHeight = CMapData::Instance->Size.Height;
    if (mapWidth + mapHeight >= 512)
        return MapGenError::RegionTooLarge;
    // Let the local catch handle generator errors before the host fatal handler.
    VEHGuard guard(false);
    try
    {
        const auto target = GetMapGenTarget(req, mapWidth, mapHeight, ax1, ay1, ax2, ay2);
        std::optional<MapGenSelection> selection;
        Job job;
        if (!req.wholeMap)
        {
            selection.emplace(CaptureMapGenSelection(target));
            if (!selection->HasEditableCells())
                return MapGenError::None;
            std::ofstream out(job.path / "selection.tsv", std::ios::binary);
            out.exceptions(std::ios::badbit | std::ios::failbit);
            selection->Write(out);
            out.close();
        }
        const auto args = NewGeneratorArguments(req, mapWidth, mapHeight);
        ExportAssets(job.path);
        Generate(job.path, args);
        std::ifstream result(job.path / "result.yrm");
        const auto map = NewGeneratorImport::ReadResult(result, mapWidth + mapHeight);
        return ApplyGeneratedMap(map, target, selection ? &*selection : nullptr, failureDetail);
    }
    catch (const std::exception& ex)
    {
        if (failureDetail) *failureDetail = ex.what();
        return MapGenError::GenFailed;
    }
}
