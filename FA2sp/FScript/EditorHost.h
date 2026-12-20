#pragma once

#include "Interpreter.h"
#include "../MapObjects/ObjectStore.h"

namespace FScript
{
    // Everything below is scoped to one synchronous invocation on the editor
    // thread. In particular, permissions and interrupted edits never leak into
    // another run or document.
    class EditorHost final : public Host
    {
    public:
        EditorHost(HWND window, HWND report) : window_(window), report_(report) {}
        Result Execute(const Program& program, const std::string& name);

    private:
        HWND window_, report_;
        size_t displayed_ = 0;
        std::unordered_map<std::string_view, FString> labels_;
        const FString& Text(const char* key, const char* fallback);
        FString Describe(MapObjects::Kind kind, const char* key, const char* fallback);
        bool reload_ = false, keepPosition_ = true, redraw_ = false, variablesChanged_ = false;
        struct EditState
        {
            MapObjects::Pool::ScriptEdit Edit;
            FString Key;
            int Slot = -1;
        };
        std::array<EditState, MapObjects::Index(MapObjects::Kind::Terrain)> edits_;

        std::string Read(Builtin name) override;
        void Invoke(Context& context, Op code, Arguments args) override;
        LoopChoice ConfirmLoop() override;
        void ShowReport(const std::string& text) override;
        void Input(Context& context, Op code, Arguments args);
        void Ini(Context& context, Op code, Arguments args);
        void Object(Context& context, Op code, Arguments args);
        void Tile(Context& context, Op code, Arguments args);
        bool Add(MapObjects::Kind kind, const FString& row);
    };
}
