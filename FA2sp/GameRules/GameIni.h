#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace GameRules
{
    enum class Engine { Vanilla, Ares, Phobos };

    struct Features
    {
        std::optional<Engine> include, inherit;
        std::optional<bool> plus;
        bool editor = false;
        std::optional<bool> aresIni, phobosNumbers, aresOrder;
        bool defaultProjectile = false, aresMix = false, automaticLists = false;
        bool operator==(const Features&) const = default;
    };

    // Supply the effective bytes from loose files or the editor's MIX search path.
    using Reader = std::function<std::optional<std::string>(std::string_view)>;
    struct Session
    {
        Engine engine;
        Reader read;
        unsigned nextPlus = 0;
        Features features;
        Engine includes() const { return features.include.value_or(engine); }
        Engine inherits() const { return features.inherit.value_or(engine); }
    };

    struct Entry
    {
        std::string key, value;
        bool appended = false;
    };

    namespace Detail
    {
        struct Index
        {
            struct Node { std::int32_t hash; size_t position; };
            std::vector<Node> slots;
            std::optional<Node> archive;
            bool sorted = true;
            void append(std::int32_t hash, size_t pos);
            void erase(size_t pos);
            std::optional<size_t> find(std::int32_t hash, bool ares = false, bool phobos = false);
        };
    }

    struct Section
    {
        std::string name;
        std::vector<Entry> entries;
        Detail::Index index;
    };

    // One instance per CCINI object. Queries mutate the engine's lookup state.
    class Ini
    {
    public:
        explicit Ini(Session& session) : session_(session) {}
        bool load(std::string_view file, bool map = false, std::optional<Ini>* root = nullptr);
        bool mergeBytes(std::string_view data);
        bool hasSection(std::string_view name);
        bool exists(std::string_view name, std::string_view key);
        std::string get(std::string_view name, std::string_view key,
            std::string_view fallback = {}, size_t capacity = 512);
        int getInt(std::string_view name, std::string_view key, int fallback = 0);
        bool getBool(std::string_view name, std::string_view key, bool fallback = false);
        double getDouble(std::string_view name, std::string_view key, double fallback = 0.0);
        // Call when the caller reuses a game buffer across consecutive reads.
        void readInto(std::string& buffer, std::string_view name, std::string_view key,
            std::string_view fallback = {}, size_t capacity = 512);
        std::vector<Entry> enumerate(std::string_view name, size_t capacity = 32);
        // Project lookup winners into the editor's single-value dictionary.
        std::vector<Entry> effective(std::string_view name, bool inherited = true);
        const auto& physical() const { return sections_; }
        const auto& files() const { return files_; }
        const auto& warnings() const { return warnings_; }
        Engine engine() const { return session_.engine; }
        bool aresIni() const { return session_.features.aresIni.value_or(engine()==Engine::Ares); }
        bool phobosNumbers() const { return session_.features.phobosNumbers.value_or(engine()==Engine::Phobos); }
        bool aresOrder() const { return session_.features.aresOrder.value_or(engine()==Engine::Ares); }
        bool defaultProjectile() const { return session_.features.defaultProjectile; }
        bool extensionLists() const { return session_.features.automaticLists || engine()==Engine::Phobos; }
        static std::string_view trimAres(std::string_view value);
        static bool parseBool(std::string_view value, bool fallback);
        static int parseInt(const std::string& value, int fallback, bool phobosNumbers);
        static double parseDouble(const std::string& value, double fallback, bool phobosNumbers);
        static std::int32_t hash(std::string_view name);

    private:
        Session& session_;
        std::vector<Section> sections_;
        Detail::Index index_;
        std::vector<std::string> files_, warnings_;
        Section* section(std::string_view name, bool fast = false);
        void attach(Section section);
        Section& ensure(std::string_view name);
        void write(Section& target, Entry entry, bool merging);
        std::string resolve(Section& target, std::string_view key, std::string_view fallback,
            size_t capacity, std::vector<std::int32_t>& path);
    };
}
