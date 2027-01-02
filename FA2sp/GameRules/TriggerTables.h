#pragma once
#include "Registry.h"

namespace TriggerRegistry
{
    enum class Source { Rules, Art, Ai, Sound, Theme, Eva, Map };
    struct Input
    {
        Source source;
        bool map;
        bool operator==(const Input&) const = default;
    };

    inline std::optional<Input> ParseSource(std::string_view name)
    {
        if (name=="2") return Input{Source::Rules,true};
        if (name=="7") return Input{Source::Ai,true};
        if (name=="3" || name=="map") return Input{Source::Map,true};
        const bool map = name.ends_with("+map");
        if (map) name.remove_suffix(4);
        if (name=="1" || name=="rules") return Input{Source::Rules,map};
        if (name=="4" || name=="art") return Input{Source::Art,map};
        if (name=="5" || name=="sound") return Input{Source::Sound,map};
        if (name=="6" || name=="theme") return Input{Source::Theme,map};
        if (name=="8" || name=="eva") return Input{Source::Eva,map};
        if (name=="10" || name=="ai") return Input{Source::Ai,map};
        return std::nullopt;
    }

    struct Profile
    {
        GameRules::Engine engine;
        std::string directory, rules, art, mode;
        unsigned revision;
        bool optionalMode = false;
        std::string ai, sound, eva, theme;
        bool multiplayer = false;
        GameRules::Features features;
        std::optional<Input> input; // Empty only for full game replays.
        bool operator==(const Profile&) const = default;
    };

    // One baseline per game profile. Ini holds a Session reference, so keep its address stable.
    class Tables
    {
        GameRules::Reader reader_;
        std::string snapshot_;
        GameRules::Session session_;
        GameRules::Ini art_, ai_;
        GameRules::Registry base_, current_;
        unsigned plus_ = 0;
        std::array<bool,GameRules::Registry::count> missing_{};
        bool reusable_ = false;
    public:
        const Profile profile;
        Tables(Profile p, GameRules::Reader read) :
            reader_(std::move(read)),
            session_{p.engine, [this](std::string_view file) -> std::optional<std::string> {
                if (file == "<current-map>") return snapshot_;
                return reader_(file);
            }, 0, p.features}, art_(session_), ai_(session_), profile(std::move(p)) {}
        Tables(const Tables&) = delete;
        Tables& operator=(const Tables&) = delete;

        bool Available(GameRules::Type type) const { return !missing_.at(static_cast<size_t>(type)); }

        bool Initialize()
        {
            using enum GameRules::Type;
            auto media = [&](GameRules::Type type, const std::string& file) {
                GameRules::Ini ini(session_);
                if (!file.empty() && ini.load(file)) base_.registerList(ini,type,file);
                else missing_[static_cast<size_t>(type)] = true;
            };
            if (profile.input)
            {
                switch (profile.input->source)
                {
                case Source::Sound: media(SoundList,profile.sound); return Available(SoundList);
                case Source::Theme: media(Themes,profile.theme); return Available(Themes);
                case Source::Eva: media(DialogList,profile.eva); return Available(DialogList);
                case Source::Art:
                    if (!art_.load(profile.art)) return false;
                    base_.registerList(art_,Movies,"art");
                    base_.registerList(art_,LaserTrailTypes,"art");
                    plus_=session_.nextPlus;
                    return true;
                case Source::Ai:
                    if (!ai_.load(profile.ai)) return false;
                    plus_=session_.nextPlus;
                    if (!profile.input->map)
                    {
                        GameRules::Ini empty(session_);
                        base_.scenario(empty,&ai_,true);
                    }
                    return true;
                case Source::Map: return true;
                case Source::Rules: break;
                }
            }
            else
            {
                media(SoundList,profile.sound);
                media(DialogList,profile.eva);
                media(Themes,profile.theme);
            }
            GameRules::Ini rules(session_), mode(session_);
            if (!rules.load(profile.rules) || !art_.load(profile.art)) return false;
            base_.registerList(art_,Movies,"art");
            base_.registerList(art_,LaserTrailTypes,"art");
            base_.apply(rules, art_, "rules");
            if (!profile.input && !profile.mode.empty())
            {
                if (mode.load(profile.mode)) base_.apply(mode, art_, "mode");
                else if (!profile.optionalMode) return false;
            }
            plus_ = session_.nextPlus;
            return true;
        }

        const GameRules::Registry& ForMap(std::string bytes, GameRules::Reader included = {})
        {
            if (profile.input && !profile.input->map) return base_;
            if (bytes.empty() && !profile.input) return base_;
            if (reusable_ && bytes == snapshot_) return current_;
            reusable_ = false;
            snapshot_ = std::move(bytes);
            session_.nextPlus = plus_;
            auto mapSession = session_;
            if (included)
                mapSession.read = [&](std::string_view file) -> std::optional<std::string> {
                    if (file == "<current-map>") return snapshot_;
                    return included(file);
                };
            GameRules::Ini map(mapSession);
            if (!snapshot_.empty() && !map.load("<current-map>", true)) return base_;
            session_.nextPlus = mapSession.nextPlus;
            auto art = art_;
            current_ = base_;
            const auto source = profile.input ? profile.input->source : Source::Rules;
            const bool multiplayer = profile.multiplayer || map.getBool("Basic","MultiplayerOnly");
            if (source==Source::Rules || source==Source::Map)
                current_.apply(map,art,"map");
            if (source==Source::Ai)
            {
                auto ai=ai_;
                current_.scenario(map,&ai,multiplayer);
            }
            else if (source==Source::Rules || source==Source::Map)
            {
                GameRules::Ini ai(session_);
                bool loaded = !profile.input && !profile.ai.empty() && ai.load(profile.ai);
                current_.scenario(map,loaded ? &ai : nullptr,multiplayer);
            }
            else
            {
                using enum GameRules::Type;
                auto type = source==Source::Sound ? SoundList : source==Source::Theme ? Themes :
                    source==Source::Eva ? DialogList : Movies;
                current_.registerList(map,type,"map");
                if (source==Source::Art) current_.registerList(map,LaserTrailTypes,"map");
            }
            // A loose include may change independently of the editor's document.
            reusable_ = map.files().size() == 1 && map.warnings().empty();
            return current_;
        }
    };
}
