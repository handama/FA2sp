#include "../Miscs/Hooks.INI.h"
#include "../Miscs/SaveMap.h"
#include <CMapData.h>
#include "../Ext/CLoading/AssetLookup.h"
#include "../Logger.h"
#include "../MapObjects/ObjectIni.h"
#include "TriggerRegistry.h"

namespace TriggerRegistry
{
    static std::optional<std::string> Read(std::string_view file)
    {
        std::string bytes, source, archive;
        if (file.empty() || file.front() == '\\' || file.front() == '/' ||
            file.find(':') != file.npos || file.find("..") != file.npos) return std::nullopt;
        if (!AssetLookup::ReadLocated(std::string(file), false, bytes, source, archive))
            return std::nullopt;
        return bytes;
    }

    const GameRules::Registry* Current(GameRules::Type type, std::string_view loadFrom) try
    {
        if (!CLoading::HasMdFile()) return nullptr;
        const auto input = ParseSource(loadFrom);
        if (!input) return nullptr;
        const auto features = Settings();
        Profile profile{GameRules::Engine::Vanilla, CFinalSunApp::FilePath(),
            CINI::FAData->GetString("Filenames", "RulesYR", "rulesmd.ini").GetString(),
            CINI::FAData->GetString("Filenames", "ArtYR", "artmd.ini").GetString(),
            "", generation, false,
            CINI::FAData->GetString("Filenames", "AIYR", "aimd.ini").GetString(),
            CINI::FAData->GetString("Filenames", "SoundYR", "soundmd.ini").GetString(),
            CINI::FAData->GetString("Filenames", "EVAYR", "evamd.ini").GetString(),
            CINI::FAData->GetString("Filenames", "ThemeYR", "thememd.ini").GetString(),
            input->map && !!CMapData::Instance->IsMultiOnly(), features, input};
        static std::array<std::unique_ptr<Tables>, 14> cache;
        auto& tables = cache.at(static_cast<size_t>(input->source)*2 + input->map);
        AssetLookup::Batch batch;
        if (!tables || tables->profile != profile)
        {
            auto next = std::make_unique<Tables>(profile, Read);
            if (!next->Initialize())
            {
                Logger::Error("GameRules: could not load source %s, using editor lists.\n", std::string(loadFrom).c_str());
                return nullptr;
            }
            tables = std::move(next);
        }
        if (!tables->Available(type)) return nullptr;
        if (!input->map) return &tables->ForMap({});
        auto& doc = CINIExt::CurrentDocument();
        if (type != GameRules::Type::OverlayTypes) MapObjects::BeforeDocument(&doc);
        auto included = SaveMapExt::LoadIncludedEntries(&doc);
        return &tables->ForMap(Snapshot(doc, included.get(), ExtConfigs::SaveMap_PreserveINISorting,
            ExtConfigs::SaveMap_AdaptiveSorting));
    }
    catch (const std::exception& e)
    {
        Logger::Error("GameRules: %s\n", e.what());
        return nullptr;
    }
}
