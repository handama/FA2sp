#include "CLuaConsole.h"
#include "CMcpServer.h"
#include "LuaFunctions.cpp"
#include "../CNewTrigger/CNewTrigger.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/WinVer.h"
#include "../../Helpers/MultimapHelper.h"
#include "../CLuaDialog/CLuaDialog.h"
#include "../Common.h"
#include "../CNewAITrigger/CNewAITrigger.h"
#include "../CNewTeamTypes/CNewTeamTypes.h"
#include "../CNewScript/CNewScript.h"
#include "../CNewTaskforce/CNewTaskforce.h"
#include "../CNewAITrigger/CNewAITrigger.h"
#include "../CNewLocalVariables/CNewLocalVariables.h"
#include "../CObjectSearch/CObjectSearch.h"
#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CMapData/Body.h"
#include "../CObjectSearch/CObjectSearch.h"
#include <ctime>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../../Miscs/MultiSelection.h"
#include <Miscs/Miscs.h>
#include "../../Ext/CFinalSunApp/Body.h"
#include <windowsx.h>

namespace fs = std::filesystem;

HWND CLuaConsole::m_hwnd;
CFinalSunDlg* CLuaConsole::m_parent;
HWND CLuaConsole::hExecute;
HWND CLuaConsole::hRun;
HWND CLuaConsole::hOutputBox;
HWND CLuaConsole::hInputBox;
HWND CLuaConsole::hOutputText;
HWND CLuaConsole::hInputText;
HWND CLuaConsole::hScripts;
HWND CLuaConsole::hRunFile;
HWND CLuaConsole::hApply;
HWND CLuaConsole::hReset;
HWND CLuaConsole::hSearchText;
HWND CLuaConsole::hSplitter;
bool CLuaConsole::applyingScript = false;
bool CLuaConsole::applyingScriptFirst = true;
bool CLuaConsole::runFile = true;
//HWND CLuaConsole::hStop;
int CLuaConsole::origWndWidth;
int CLuaConsole::origWndHeight;
int CLuaConsole::minWndWidth;
int CLuaConsole::minWndHeight;
bool CLuaConsole::minSizeSet;
WNDPROC CLuaConsole::OriginalSplitterProc = nullptr;
int CLuaConsole::splitterY = 0;
bool CLuaConsole::isDragging = false;
int CLuaConsole::dragStartY = 0;

bool CLuaConsole::needRedraw = false;
bool CLuaConsole::recalculateOre = false;
bool CLuaConsole::updateBuilding = false;
bool CLuaConsole::updateUnit = false;
bool CLuaConsole::updateInfantry = false;
bool CLuaConsole::updateAircraft = false;
bool CLuaConsole::updateNode = false;
bool CLuaConsole::updateMinimap = false;
bool CLuaConsole::updateTrigger = false;
bool CLuaConsole::updateAITrigger = false;
bool CLuaConsole::updateScript = false;
bool CLuaConsole::updateTeam = false;
bool CLuaConsole::updateTaskforce = false;
bool CLuaConsole::updateCellTag = false;
bool CLuaConsole::updateVariable = false;
bool CLuaConsole::skipBuildingUpdate = false;
bool CLuaConsole::yoloMode = false;
std::string CLuaConsole::mcpOutput;
bool CLuaConsole::mcpRunning = false;
bool CLuaConsole::luaStateReady = false;
TransparencyHelper CLuaConsole::m_transparency;
sol::state CLuaConsole::Lua;
bool CLuaConsole::showingComment = false;
std::string CLuaConsole::backupOutputText;
using namespace::LuaFunctions;
const int splitterHeight = 4;

std::string CLuaConsole::CaptureScreenshotTemp()
{
    return screenshot_temp_path();
}

void CLuaConsole::Create(CFinalSunDlg* pWnd)
{
    HMODULE hModule = LoadLibrary(TEXT("Riched32.dll"));
    if (!hModule)
        MessageBox(NULL, Translations::TranslateOrDefault("FailedLoadRiched32DLL", "Could not Load Riched32.dll!"), Translations::TranslateOrDefault("Error", "Error"), MB_ICONERROR);

    HMODULE hScintilla = LoadLibrary(TEXT("Scintilla.dll"));
    if (!hScintilla)
        MessageBox(NULL, Translations::TranslateOrDefault("FailedLoadScintillaDLL",
            "Could not Load Scintilla.dll!"), Translations::TranslateOrDefault("Error", "Error"), MB_ICONERROR);

    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(320),
        pWnd->GetSafeHwnd(),
        CLuaConsole::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CLuaConsole.\n");
        m_parent = NULL;
        return;
    }
}

void CLuaConsole::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("LuaScriptConsoleTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };

    Translate(1005, "LuaScriptConsoleDescription");
    HWND hDesc = GetDlgItem(hWnd, 1005);
    buffer = Translations::TranslateOrDefault("LuaScriptConsoleDescription",
        "Check 'Run File' to read the selected Lua script; otherwise, the input window will be used. "
        "Click 'Run' to run the selected code. "
        "Click 'Lua Brush' to run the script at the specified coordinates on the map. "
        "Click 'Reset Lua' to reset Lua state. "
        "Scripts may damage the map, please save it or execute the snapshot function before running. "
        "Please refer to the documentation for available functions.");
    SetWindowText(hDesc, buffer);

    Translate(1006, "LuaScriptConsoleOuput");
    Translate(1007, "LuaScriptConsoleInput");
    Translate(1008, "LuaScriptConsoleScripts");
    Translate(1011, "Options.Search");
    Translate(Controls::Run, "LuaScriptConsoleRun");
    Translate(Controls::Apply, "LuaScriptConsoleBrush");
    Translate(Controls::RunFile, "LuaScriptConsoleRunFile");
    Translate(Controls::Reset, "LuaScriptConsoleReset");

    hExecute = GetDlgItem(hWnd, Controls::Execute);
    hRun = GetDlgItem(hWnd, Controls::Run);
    hOutputBox = GetDlgItem(hWnd, Controls::OutputBox);
    hInputBox = GetDlgItem(hWnd, Controls::InputBox);
    hScripts = GetDlgItem(hWnd, Controls::Scripts);
    hOutputText = GetDlgItem(hWnd, Controls::OutputText);
    hInputText = GetDlgItem(hWnd, Controls::InputText);
    hRunFile = GetDlgItem(hWnd, Controls::RunFile);
    hApply = GetDlgItem(hWnd, Controls::Apply);
    hReset = GetDlgItem(hWnd, Controls::Reset);
    hSearchText = GetDlgItem(hWnd, Controls::SearchText);
    hSplitter = GetDlgItem(hWnd, Controls::Splitter);
    //hStop = GetDlgItem(hWnd, Controls::Stop);

    if (hSplitter)
        OriginalSplitterProc = (WNDPROC)SetWindowLongPtr(hSplitter, GWLP_WNDPROC, (LONG_PTR)SplitterSubclassProc);
    
    SetupOutputBoxStyle(hOutputBox);
    SetupLuaHighlight(hInputBox);

    int tabWidth = 16;
    SendMessage(hInputBox, EM_SETTABSTOPS, 1, (LPARAM)&tabWidth);
    applyingScript = false;
    runFile = true;
    applyingScriptFirst = true;
    SendMessage(hRunFile, BM_SETCHECK, runFile, 0);
    CIsoView::ControlKeyIsDown() = false;

    EnsureLuaState();

    Update(hWnd);

    if (ExtConfigs::MCP_Enable)
    {
        if (!CMcpServer::IsRunning())
            CMcpServer::Start(ExtConfigs::MCP_Port);
        if (CMcpServer::IsRunning())
        {
            FString text;
            text.Format("MCP Server running at http://127.0.0.1:%d", ExtConfigs::MCP_Port);
            write_lua_console(text);
        }
    }
}

void CLuaConsole::EnsureLuaState()
{
    if (luaStateReady)
        return;
    InitializeLuaState();
}

void CLuaConsole::InitializeLuaState()
{
    Lua.collect_garbage();
    Lua = sol::state();

    Lua.open_libraries(sol::lib::base, sol::lib::package
        , sol::lib::string, sol::lib::os
        , sol::lib::math, sol::lib::table
        , sol::lib::debug, sol::lib::bit32
        , sol::lib::io);

    // variables
    Lua.set_function("iso_size", []() {return CMapData::Instance->MapWidthPlusHeight; });
    Lua.set_function("width", []() {return CMapData::Instance->Size.Width; });
    Lua.set_function("height", []() {return CMapData::Instance->Size.Height; });
    Lua.set_function("local_width", []() {return CMapData::Instance->LocalSize.Width; });
    Lua.set_function("local_height", []() {return CMapData::Instance->LocalSize.Height; });
    Lua.set_function("local_top", []() {return CMapData::Instance->LocalSize.Top; });
    Lua.set_function("local_left", []() {return CMapData::Instance->LocalSize.Left; });
    Lua.set_function("waypoint_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Waypoints"); });
    Lua.set_function("unit_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Units"); });
    Lua.set_function("infantry_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Infantry"); });
    Lua.set_function("building_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Structures"); });
    Lua.set_function("aircraft_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Aircraft"); });
    Lua.set_function("terrain_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Terrain"); });
    Lua.set_function("smudge_count", []() {return CINIExt::CurrentDocument->GetKeyCount("Smudge"); });
    Lua.set_function("player_count", []() {
        if (CMapData::Instance->IsMultiOnly())
        {
            int wp_count = 0;
            for (int i = 0; i < 8; i++)
            {
                FString key;
                key.Format("%d", i);
                if (CINIExt::CurrentDocument->TryGetString("Waypoints", key) != nullptr)
                    wp_count++;
            }
            return wp_count;
        }
        else
        {
            return 1;
        }
        });
    Lua.set_function("house_count", []() { return CINIExt::CurrentDocument->GetKeyCount("Houses"); });
    Lua.set_function("country_count", []() { return CINIExt::CurrentDocument->GetKeyCount("Countries"); });
    Lua.set_function("node_count", [](std::string house) {
        if (house == "")
        {
            if (auto pSection = CINIExt::CurrentDocument->GetSection("Houses"))
            {
                int count = 0;
                for (auto& [_, house] : pSection->GetEntities())
                {
                    count += CINIExt::CurrentDocument->GetInteger(house, "NodeCount");
                }
                return count;
            }
        }
        if (!CINIExt::CurrentDocument->TryGetString("Houses", house.c_str()))
        {
            house += " House";
        }
        if (auto pSection = CINIExt::CurrentDocument->GetSection(house.c_str()))
        {
            return pSection->GetInteger("NodeCount");
        }
        return 0; });
    Lua.set_function("trigger_count", []() { return CINIExt::CurrentDocument->GetKeyCount("Triggers"); });
    Lua.set_function("tile_count", []() { return CMapDataExt::TileDataCount; });
    Lua.set_function("tile_set_count", []() { return CMapDataExt::TileSet_starts.size() - 1; });
    Lua.set_function("tag_count", []() { return CINIExt::CurrentDocument->GetKeyCount("Tags"); });
    Lua.set_function("theater", []() {return CINIExt::CurrentDocument->GetString("Map", "Theater").GetString(); });
    Lua.set_function("is_multiplay", []() {return CMapData::Instance->IsMultiOnly(); });
    Lua.set_function("language", []() {return (std::string)FinalAlertConfig::Language; });
    Lua.set_function("exe_path", []() {return (std::string)CFinalSunAppExt::ExePathExt; });
    Lua.set_function("game_path", []() {return std::string(CFinalSunApp::Instance->FilePath); });
    Lua.set_function("map_path", []() {return std::string(CFinalSunApp::Instance->MapPath); });
    Lua.set_function("scale_factor", []() {return CFinalSunAppExt::ProgramScaleFactor; });
    Lua.set_function("available_houses", get_available_houses);

    // misc functions
    Lua.set_function("print", lua_print);
    Lua.set_function("clear", clear);
    Lua.set_function("avoid_time_out", avoid_time_out);
    Lua.set_function("sleep", sleep);
    Lua.set_function("message_box", message_box);
    Lua.set_function("get_file_encoding", get_file_encoding);
    Lua.set_function("to_ansi", to_ansi);
    Lua.set_function("to_utf8", to_utf8);
    Lua.set_function("exec", exec);
    Lua.new_usertype<multi_select_box>("multi_select_box",
        sol::constructors<multi_select_box(std::string)>(),
        //"options", sol::readonly(&multi_select_box::options),
        "caption", &multi_select_box::caption,
        "selected_keys", &multi_select_box::selected_keys,
        "selected_values", &multi_select_box::selected_values,
        "add_option", &multi_select_box::add_option,
        "sort_options", &multi_select_box::sort_options,
        "do_modal", &multi_select_box::do_modal
    );
    Lua.new_usertype<select_box>("select_box",
        sol::constructors<select_box(std::string)>(),
        //"options", sol::readonly(&select_box::options),
        "caption", &select_box::caption,
        "selected_key", &select_box::selected_key,
        "selected_value", &select_box::selected_value,
        "add_option", &select_box::add_option,
        "sort_options", &select_box::sort_options,
        "do_modal", &select_box::do_modal
    );
    Lua.set_function("input_box", input_box);
    Lua.set_function("read_input", read_input);
    
    // game objects
    Lua.set_function("place_terrain", place_terrain);
    Lua.set_function("remove_terrain", remove_terrain);
    Lua.set_function("place_smudge", place_smudge);
    Lua.set_function("remove_smudge", remove_smudge);
    Lua.set_function("get_tilesets", get_tilesets);
    Lua.set_function("get_tileset_info", get_tileset_info);
    Lua.set_function("place_overlay", [](int y, int x, int overlay, sol::optional<int> overlayData) {
        if (!overlayData) {
            overlayData = -1;
        }
        place_overlay(y, x, overlay, overlayData.value());
        });
    Lua.set_function("remove_overlay", remove_overlay);
    Lua.set_function("smooth_ore", smooth_ore);
    Lua.set_function("place_wall", place_wall);
    Lua.set_function("place_waypoint", [](int y, int x, sol::optional<int> index) {
        if (!index) {
            index = -1;
        }
        return place_waypoint(y, x, index.value());
        });
    Lua.set_function("remove_waypoint", remove_waypoint);
    Lua.set_function("remove_waypoint_at", remove_waypoint_at);
    Lua.set_function("get_waypoint", get_waypoint);
    Lua.new_usertype<infantry>("infantry",
        sol::constructors<infantry(std::string, std::string, int, int)>(),
        "house", &infantry::House,
        "type", &infantry::TypeID,
        "x", &infantry::Y,
        "y", &infantry::X,
        "health", &infantry::Health,
        "status", &infantry::Status,
        "tag", &infantry::Tag,
        "facing", &infantry::Facing,
        "veterancy", &infantry::VeterancyPercentage,
        "group", &infantry::Group,
        "above_ground", &infantry::IsAboveGround,
        "auto_no_recruit", &infantry::AutoNORecruitType,
        "auto_yes_recruit", &infantry::AutoYESRecruitType,
        "subcell", &infantry::SubCell,
        "place", &infantry::place,
        "remove", &infantry::remove
    );
    Lua.set_function("place_infantry", place_infantry);
    Lua.set_function("remove_infantry", [](int indexY, sol::optional<int> x, sol::optional<int> pos) {
        if (!x) {
            x = -1;
        }
        if (!pos) {
            pos = -1;
        }
        remove_infantry(indexY, x.value(), pos.value());
        });
    Lua.set_function("get_infantry", [](int indexY, sol::optional<int> x, sol::optional<int> pos) {
        if (!x) {
            x = -1;
        }
        if (!pos) {
            pos = -1;
        }
        return get_infantry(indexY, x.value(), pos.value());
        });
    Lua.set_function("get_infantries", get_infantries);
    Lua.new_usertype<unit>("unit",
        sol::constructors<unit(std::string, std::string, int, int)>(),
        "house", &unit::House,
        "type", &unit::TypeID,
        "x", &unit::Y,
        "y", &unit::X,
        "health", &unit::Health,
        "status", &unit::Status,
        "tag", &unit::Tag,
        "facing", &unit::Facing,
        "veterancy", &unit::VeterancyPercentage,
        "group", &unit::Group,
        "above_ground", &unit::IsAboveGround,
        "auto_no_recruit", &unit::AutoNORecruitType,
        "auto_yes_recruit", &unit::AutoYESRecruitType,
        "follow", &unit::FollowsIndex,
        "place", &unit::place,
        "remove", &unit::remove
    );
    Lua.set_function("place_unit", place_unit);
    Lua.set_function("remove_unit", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        remove_unit(indexY, x.value());
        });
    Lua.set_function("get_unit", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        return get_unit(indexY, x.value());
        });
    Lua.set_function("get_units", get_units);
    Lua.new_usertype<aircraft>("aircraft",
        sol::constructors<aircraft(std::string, std::string, int, int)>(),
        "house", &aircraft::House,
        "type", &aircraft::TypeID,
        "x", &aircraft::Y,
        "y", &aircraft::X,
        "health", &aircraft::Health,
        "status", &aircraft::Status,
        "tag", &aircraft::Tag,
        "facing", &aircraft::Facing,
        "veterancy", &aircraft::VeterancyPercentage,
        "group", &aircraft::Group,
        "auto_no_recruit", &aircraft::AutoNORecruitType,
        "auto_yes_recruit", &aircraft::AutoYESRecruitType,
        "place", &aircraft::place,
        "remove", &aircraft::remove
    );
    Lua.set_function("place_aircraft", place_aircraft);
    Lua.set_function("remove_aircraft", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        remove_aircraft(indexY, x.value());
        });
    Lua.set_function("get_aircraft", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        return get_aircraft(indexY, x.value());
        });
    Lua.set_function("get_aircrafts", get_aircrafts);
    Lua.new_usertype<building>("building",
        sol::constructors<building(std::string, std::string, int, int)>(),
        "house", &building::House,
        "type", &building::TypeID,
        "health", &building::Health,
        "x", &building::Y,
        "y", &building::X,
        "facing", &building::Facing,
        "tag", &building::Tag,
        "ai_sell", &building::AISellable,
        "ai_rebuild", &building::AIRebuildable,
        "powered", &building::PoweredOn,
        "upgrades", &building::Upgrades,
        "spot_light", &building::SpotLight,
        "upgrade1", &building::Upgrade1,
        "upgrade2", &building::Upgrade2,
        "upgrade3", &building::Upgrade3,
        "ai_repair", &building::AIRepairable,
        "nominal", &building::Nominal,
        "place", &building::place,
        "place_node", &building::place_node,
        "remove", &building::remove
    );
    Lua.set_function("place_building", [](std::string house, std::string type, int y, int x, sol::optional<bool> ignoreOverlap) {
        if (!ignoreOverlap) {
            ignoreOverlap = false;
        }
        place_building(house, type, y, x, ignoreOverlap.value() || CLuaConsole::yoloMode);
        });
    Lua.set_function("remove_building", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        remove_building(indexY, x.value());
        });
    Lua.set_function("get_building", [](int indexY, sol::optional<int> x) {
        if (!x) {
            x = -1;
        }
        return get_building(indexY, x.value());
        });
    Lua.set_function("get_buildings", get_buildings);
    Lua.set_function("get_building_foundation", get_building_foundation);
    Lua.set_function("get_building_cells", get_building_cells);
    Lua.set_function("set_yolo_mode", [](bool enable) {
        if (enable && !CLuaConsole::yoloMode)
        {
            ExtraWindow::DisableOtherWindows(CLuaConsole::GetHandle());          
            int result = MessageBox(CLuaConsole::GetHandle(),
                Translations::TranslateOrDefault("LuaConsole.YoloModeConfirm",
                    "YOLO mode will skip all confirmation dialogs during script execution.\n"
                    "This includes safety checks, snapshot restore confirmations, and building overlap warnings.\n"
                    "Message boxes explicitly called by the script (e.g. message_box) will still appear.\n\n"
                    "Are you sure you want to enable YOLO mode?"),
                Translations::TranslateOrDefault("LuaConsole.YoloModeTitle", "Enable YOLO Mode"),
                MB_YESNO | MB_ICONWARNING);
            ExtraWindow::RestoreDisabledWindows();
            if (result != IDYES)
                return CLuaConsole::yoloMode;
        }
        CLuaConsole::yoloMode = enable;
		return CLuaConsole::yoloMode;
        });
    Lua.set_function("screenshot", screenshot);
    Lua.set_function("screenshot_temp", screenshot_temp);
    Lua.set_function("capture_ddraw_render_state", capture_ddraw_render_state);
    Lua.set_function("get_tile_image", get_tile_image);
    Lua.set_function("place_node", [](std::string house, std::string type, int y, int x, sol::optional<int> index) {
        if (!index) {
            index = -1;
        }
        return place_node(house, type, y, x, index.value());
        });
    Lua.set_function("remove_node", remove_node);
    Lua.set_function("get_uiname", [](std::string id) { return std::string(CViewObjectsExt::QueryUIName(id.c_str())); });
    Lua.set_function("translate_house", [](std::string id, bool back = false) {
        return std::string(Translations::ParseHouseName(id.c_str(), !back));
        });

    // tiles
    Lua.new_usertype<cell>("cell",
        // use game coord
        "x", sol::readonly(&cell::Y),
        "y", sol::readonly(&cell::X),
        "unit", sol::readonly(&cell::Unit),
        "infantry_1", sol::readonly(&cell::Infantry_1),
        "infantry_2", sol::readonly(&cell::Infantry_2),
        "infantry_3", sol::readonly(&cell::Infantry_3),
        "aircraft", sol::readonly(&cell::Aircraft),
        "building", sol::readonly(&cell::Structure),
        //"TypeListIndex", &cell::TypeListIndex,
        "terrain", sol::readonly(&cell::Terrain),
        "terrain_type", sol::readonly(&cell::TerrainType),
        "smudge", sol::readonly(&cell::Smudge),
        "smudge_type", sol::readonly(&cell::SmudgeType),
        "waypoint", sol::readonly(&cell::Waypoint),
        "node_building", sol::readonly(&cell::BuildingID),
        "node_id", sol::readonly(&cell::BasenodeID),
        "node_house", sol::readonly(&cell::House),
        "overlay", &cell::Overlay,
        "overlay_data", &cell::OverlayData,
        "tile", &cell::TileIndex,
        //"TileIndexHiPart", &cell::TileIndexHiPart,
        "subtile", &cell::TileSubIndex,
        "height", &cell::Height,
        //"IceGrowth", &cell::IceGrowth,
        "cell_tag", sol::readonly(&cell::CellTag),
        "tube", sol::readonly(&cell::Tube),
        "tube_data", sol::readonly(&cell::TubeDataIndex),
        //"StatusFlag", &cell::StatusFlag,
        //"NotAValidCell", &cell::NotAValidCell,
        "hidden", &cell::IsHiddenCell,
        //"RedrawTerrain", &cell::RedrawTerrain,
        //"CliffHack", &cell::CliffHack,
        "alt_image", sol::readonly(&cell::AltIndex),
        "is_hidden", &cell::IsHidden,
        "is_multi_selected", &cell::IsMultiSelected,
        "apply", &cell::apply
    );
    Lua["cell"]["new"] = []() {
        write_lua_console("Creation of cell instances is forbidden.");
        return sol::nil;
        };
    Lua.set_function("get_cell", get_cell);
    Lua.set_function("get_cells", get_cells);
    Lua.set_function("get_multi_selected_cells", get_multi_selected_cells);
    Lua.set_function("get_hidden_cells", get_hidden_cells);
    Lua.new_usertype<tile>("tile",
        "x", sol::readonly(&tile::RelativeY),
        "y", sol::readonly(&tile::RelativeX),
        "valid", sol::readonly(&tile::Valid),
        "tile_index", sol::readonly(&tile::TileIndex),
        "tile_sub_index", sol::readonly(&tile::TileSubIndex),
        "height", sol::readonly(&tile::Height),
        "alt_count", sol::readonly(&tile::AltCount),
        "tile_set", sol::readonly(&tile::TileSet),
        "ramp_type", sol::readonly(&tile::RampType),
        "land_type", sol::readonly(&tile::LandType)
    );
    Lua["tile"]["new"] = []() {
        write_lua_console("Creation of tile instances is forbidden.");
        return sol::nil;
        };
    Lua.set_function("get_tile_block", tile::get_tile_block);
    Lua.set_function("get_whole_tile", tile::get_whole_tile);
    Lua.set_function("place_whole_tile", place_whole_tile);
    Lua.set_function("place_tile", [](int y, int x, tile tile, sol::optional<int> height, sol::optional<int> altType) {
        if (!height) {
            height = -1;
        }
        if (!altType) {
            altType = -1;
        }
        place_tile(y, x, tile, height.value(), altType.value());
        });
    Lua.set_function("set_height", set_height);
    Lua.set_function("hide_cell", [](int y, int x, sol::optional<int> type) {
        if (!type) {
            type = 1;
        }
        hide_tile(y, x, type.value());
        });
    Lua.set_function("hide_tile_set", [](int index, sol::optional<int> type) {
        if (!type) {
            type = 1;
        }
        hide_tile_set(index, type.value());
        });
    Lua.set_function("multi_select_cell", [](int y, int x, sol::optional<int> type) {
        if (!type) {
            type = 1;
        }
        multi_select_tile(y, x, type.value());
        });
    Lua.set_function("multi_select_tile_set", [](int index, sol::optional<int> type) {
        if (!type) {
            type = 1;
        }
        multi_select_tile_set(index, type.value());
        });
    Lua.set_function("create_shore", create_shore);
    Lua.set_function("smooth_lat", smooth_lat);
    Lua.set_function("create_slope", create_slope);

    // ini options
    Lua.set_function("get_string", [](std::string section, std::string key, sol::optional<std::string> def, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        if (!def) {
            def = "";
        }
        return get_string(section, key, def.value(), loadFrom.value());
        });
    Lua.set_function("get_sections", [](sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        auto&& result = get_sections(loadFrom.value());
        sol::table luaTable = Lua.create_table();
        int index = 1;
        for (const auto& str : result) {
            luaTable[index++] = str;
        }
        return luaTable;
        });
    Lua.set_function("get_keys", [](std::string section, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        return get_keys(section, loadFrom.value());
        });
    Lua.set_function("get_values", [](std::string section, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        return get_values(section, loadFrom.value());
        });
    Lua.set_function("get_key_value_pairs", [](std::string section, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        auto&& result = get_key_value_pairs(section, loadFrom.value());
        sol::table luaTable = Lua.create_table();
        for (const auto& [key, value] : result) {
            luaTable[key] = value;
        }
        return luaTable;
        });
    Lua.set_function("get_ordered_key_value_pairs", [](std::string section, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }

        auto&& result = get_key_value_pairs(section, loadFrom.value());

        sol::table luaTable = Lua.create_table();
        int i = 1;
        for (const auto& [key, value] : result) {
            sol::table kv = Lua.create_table();
            kv[1] = key;
            kv[2] = value;
            luaTable[i++] = kv;
        }
        return luaTable;
    }
    );
    Lua.set_function("get_ordered_values", [](std::string section, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        auto&& result = get_ordered_values(section, loadFrom.value());
        sol::table luaTable = Lua.create_table();
        for (const auto& [key, value] : result) {
            luaTable[key] = value;
        }
        return luaTable;
        });
    Lua.set_function("get_integer", [](std::string section, std::string key, sol::optional<int> def, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        if (!def) {
            def = 0;
        }
        return get_integer(section, key, def.value(), loadFrom.value());
        });
    Lua.set_function("get_float", [](std::string section, std::string key, sol::optional<float> def, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        if (!def) {
            def = 0.0f;
        }
        return get_float(section, key, def.value(), loadFrom.value());
        });
    Lua.set_function("get_bool", [](std::string section, std::string key, sol::optional<bool> def, sol::optional<std::string> loadFrom) {
        if (!loadFrom) {
            loadFrom = "map";
        }
        if (!def) {
            def = false;
        }
        return get_bool(section, key, def.value(), loadFrom.value());
        });
    Lua.set_function("write_string", write_string);
    Lua.set_function("delete_key", delete_key);
    Lua.set_function("delete_section", delete_section);
    Lua.set_function("get_free_waypoint", get_free_waypoint);
    Lua.set_function("get_free_key", get_free_key);
    Lua.set_function("get_free_id", [](int type = 0) {
        EIndexType t = EIndexType::Generic;
        switch (type)
        {
        case 1:
            t = EIndexType::Trigger;
            break;
        case 2:
            t = EIndexType::Tag;
            break;
        case 3:
            t = EIndexType::Team;
            break;
        case 4:
            t = EIndexType::Script;
            break;
        case 5:
            t = EIndexType::TaskForce;
            break;
        case 6:
            t = EIndexType::AITrigger;
            break;
        default:
            break;
        }

        return GetAvailableIndex(t);
    }); 
    Lua.set_function("split_string", [](std::string str, sol::optional<std::string> delimiter) {
        if (!delimiter) {
            delimiter = ",";
        }
        return split_string(str, delimiter.value());
        });
    Lua.set_function("get_param", [](std::string section, std::string key, int index
        , sol::optional<std::string> delimiter, sol::optional<std::string> loadFrom) {
            if (!loadFrom) {
                loadFrom = "map";
            }
            if (!delimiter) {
                delimiter = ",";
            }
            return get_param(section, key, index, delimiter.value(), loadFrom.value());
        });
    Lua.set_function("set_param", [](std::string section, std::string key, std::string value, int index, sol::optional<std::string> delimiter) {
        if (!delimiter) {
            delimiter = ",";
        }
        set_param(section, key, value, index, delimiter.value());
        });
    Lua.set_function("get_param_str", [](std::string string, int index, sol::optional<std::string> delimiter) {
            if (!delimiter) {
                delimiter = ",";
			}
            
            return get_param(string, index, delimiter.value());
        });
    Lua.set_function("set_param_str", [](std::string string, std::string value, int index, sol::optional<std::string> delimiter) {
        if (!delimiter) {
            delimiter = ",";
        }
        return set_param(string, value, index, delimiter.value());
        });
    Lua.set_function("trim_index", trim_index);
    Lua.set_function("waypoint_to_string", [](std::string wp) { return STDHelpers::WaypointToString(wp).ToStdString(); });
    Lua.set_function("string_to_waypoint", [](std::string str) { return STDHelpers::StringToWaypointStr(str).ToStdString(); });

    // fa2 logic
    Lua.set_function("update_building", []() {CMapData::Instance->UpdateFieldStructureData(FALSE); needRedraw = true; });
    Lua.set_function("update_infantry", []() {CMapData::Instance->UpdateFieldInfantryData(FALSE); needRedraw = true; });
    Lua.set_function("update_unit", []() {CMapData::Instance->UpdateFieldUnitData(FALSE); needRedraw = true; });
    Lua.set_function("update_aircraft", []() {CMapData::Instance->UpdateFieldAircraftData(FALSE); needRedraw = true; });
    Lua.set_function("update_terrain", []() {CMapData::Instance->UpdateFieldTerrainData(FALSE); needRedraw = true; });
    Lua.set_function("update_waypoint", []() {CMapData::Instance->UpdateFieldWaypointData(FALSE); needRedraw = true; });
    Lua.set_function("update_node", []() {CMapData::Instance->UpdateFieldBasenodeData(FALSE); needRedraw = true; });
    Lua.set_function("update_overlay", []() {CMapData::Instance->UpdateFieldOverlayData(FALSE); needRedraw = true; });
    Lua.set_function("update_tube", []() {CMapData::Instance->UpdateFieldTubeData(FALSE); needRedraw = true; });
    Lua.set_function("update_smudge", []() {CMapData::Instance->UpdateFieldSmudgeData(FALSE); needRedraw = true; });
    Lua.set_function("update_tiles", []() {CMapData::Instance->UpdateMapFieldData(FALSE); needRedraw = true; });
    Lua.set_function("update_trigger", []() {        
        bool noEditor = true;
        for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
        {
            if (CNewTrigger::Instance[i].GetHandle())
            {
                noEditor = false;
                ::SendMessage(CNewTrigger::Instance[i].GetHandle(), 114514, 0, 0);
            }
        }
        if (noEditor)
            CMapDataExt::UpdateTriggers(); });
    Lua.set_function("redraw_window", redraw_window);
    Lua.set_function("update_minimap", [](sol::optional<int> y, sol::optional<int> x) {
        if (!x || !y) {
            update_minimap();
        }
        else {
            update_minimap(y.value(), x.value());
        }
        });
    Lua.set_function("create_snapshot", create_snapshot);
    Lua.set_function("restore_snapshot", restore_snapshot);
    Lua.set_function("save_map", save_map);
    Lua.set_function("load_map", load_map);
    Lua.set_function("clear_snapshot", clear_snapshot);
    Lua.set_function("save_undo", save_undo);
    Lua.set_function("save_undo_objects", save_undo_objects);
    Lua.set_function("save_redo", save_redo);
    Lua.set_function("save_undo_all", save_undo_all);
    Lua.set_function("do_undo", do_undo);
    Lua.set_function("in_map", [](int y, int x) {return CMapData::Instance->IsCoordInMap(x, y); });
    Lua.set_function("in_view", is_coord_in_view);
    Lua.set_function("move_to", [](int yindex, sol::optional<int>x) {
        if (!x) {
            x = -1;
        }
        move_to(yindex, x.value()); 
        });
        
    // triggers & teams
    Lua.new_usertype<tag>("tag",
        sol::constructors<tag()>(),
        "id", sol::readonly(&tag::ID),
        "name", &tag::Name,
        "type", &tag::RepeatType
    );
    Lua["tag"]["new"] = []() {
        write_lua_console("Creation of tag instances is forbidden.");
        return sol::nil;
        };
    Lua.new_usertype<trigger>("trigger",
        sol::constructors<trigger(std::string), trigger()>(),
        "id", sol::readonly(&trigger::ID),
        "name", &trigger::Name,
        "house", &trigger::House,
        "country", &trigger::House,
        "tags", sol::readonly(&trigger::Tags),
        "attached_trigger", &trigger::AttachedTrigger,
        "disabled", &trigger::Disabled,
        "easy", &trigger::EasyEnabled,
        "medium", &trigger::MediumEnabled,
        "hard", &trigger::HardEnabled,
        "events", sol::readonly(&trigger::Events),
        "actions", sol::readonly(&trigger::Actions),
        "add_tag", &trigger::add_tag,
        "add_event", &trigger::add_event,
        "add_action", &trigger::add_action,
        "replace_event", &trigger::replace_event,
        "replace_action", &trigger::replace_action,
        "get_event_type", &trigger::get_event_type,
        "get_action_type", &trigger::get_action_type,
        "delete_tag", &trigger::delete_tag,
        "delete_tags", &trigger::delete_tags,
        "delete_event", &trigger::delete_event,
        "delete_action", &trigger::delete_action,
        "change_id", &trigger::change_id,
        "apply", &trigger::apply,
        "delete", &trigger::delete_trigger_self,
        "release_id", &trigger::release_id
    );
    Lua.set_function("delete_trigger", trigger::delete_trigger);
    Lua.set_function("delete_tag", trigger::delete_tag_static);
    Lua.set_function("get_trigger", trigger::get_trigger);
    Lua.set_function("get_triggers", trigger::get_triggers);
    Lua.set_function("place_celltag", place_celltag);
    Lua.set_function("remove_celltag", remove_celltag);
    Lua.set_function("remove_celltags", remove_celltags);
    Lua.set_function("int_to_float", trigger::int_to_float);
    Lua.set_function("float_to_int", trigger::float_to_int);

    CNewTrigger::RegisterHeadlessTriggerLua(Lua);

    Lua.set_function("csf_search", csf_search);

    Lua.new_usertype<ai_trigger>("ai_trigger",
        sol::constructors<ai_trigger(std::string), ai_trigger()>(),
        "id", sol::readonly(&ai_trigger::ID),
        "name", &ai_trigger::Name,
        "team1", &ai_trigger::Team1,
        "house", &ai_trigger::House,
        "country", &ai_trigger::House,
        "tech_level", &ai_trigger::TechLevel,
        "condition", &ai_trigger::ConditionType,
        "object", &ai_trigger::ComparisonObject,
        //"comparators", sol::readonly(&ai_trigger::Comparators),
        "init_weight", &ai_trigger::InitialWeight,
        "min_weight", &ai_trigger::MinWeight,
        "max_weight", &ai_trigger::MaxWeight,
        "is_for_skirmish", &ai_trigger::IsForSkirmish,
        //"unused", &ai_trigger::unused,
        "side", &ai_trigger::Side,
        "is_base_defense", &ai_trigger::IsBaseDefense,
        "team2", &ai_trigger::Team2,
        "easy", &ai_trigger::EnabledInE,
        "medium", &ai_trigger::EnabledInM,
        "hard", &ai_trigger::EnabledInH,
        "enabled", &ai_trigger::Enabled,
        "comparator", &ai_trigger::Comparator,
        "amount", &ai_trigger::Amount,
        "apply", &ai_trigger::apply,
        "change_id", &ai_trigger::change_id,
        "release_id", &ai_trigger::release_id,
        "delete", &ai_trigger::delete_ai_trigger_self
    );
    Lua.set_function("delete_ai_trigger", ai_trigger::delete_ai_trigger);
    Lua.set_function("get_ai_trigger", ai_trigger::get_ai_trigger);
    Lua.set_function("get_ai_triggers", ai_trigger::get_ai_triggers);

    Lua.new_usertype<script>("script",
        sol::constructors<script(std::string), script()>(),
        "id", sol::readonly(&script::ID),
        "name", &script::Name,
        "actions", sol::readonly(&script::Actions),
        "params", sol::readonly(&script::Params),
        "add_action", &script::add_action,
        "delete_action", &script::delete_action,
        "replace_action", &script::replace_action,
        "apply", &script::apply,
        "change_id", &script::change_id,
        "release_id", &script::release_id,
        "delete", &script::delete_script_self
        );
    Lua.set_function("delete_script", script::delete_script);
    Lua.set_function("get_script", script::get_script);
    Lua.set_function("get_scripts", script::get_scripts);
    Lua.set_function("get_script_type", script::get_script_type);
    Lua.set_function("script_has_extra", script::script_has_extra);
    Lua.set_function("get_script_extra", script::get_script_extra);
    Lua.set_function("combine_script_extra", script::combine_script_extra);
    
    Lua.new_usertype<task_force>("task_force",
        sol::constructors<task_force(std::string), task_force()>(),
        "id", sol::readonly(&task_force::ID),
        "name", &task_force::Name,
        "group", &task_force::Group,
        "numbers", sol::readonly(&task_force::Numbers),
        "units", sol::readonly(&task_force::Units),
        "add_number", &task_force::add_number,
        "delete_number", &task_force::delete_number,
        "replace_number", &task_force::replace_number,
        "apply", &task_force::apply,
        "change_id", &task_force::change_id,
        "release_id", &task_force::release_id,
        "delete", &task_force::delete_task_force_self
        );
    Lua.set_function("delete_task_force", task_force::delete_task_force);
    Lua.set_function("get_task_force", task_force::get_task_force);
    Lua.set_function("get_task_forces", task_force::get_task_forces);

    Lua.new_usertype<team>("team",
        sol::constructors<team(std::string), team()>(),
        "id", sol::readonly(&team::ID),
        "name", &team::Name,
        "house", &team::House,
        "country", &team::House,
        "task_force", &team::Taskforce,
        "script", &team::Script,
        "tag", &team::Tag,
        "veteran_level", &team::VeteranLevel,
        "priority", &team::Priority,
        "max", &team::Max,
        "techlevel", &team::Techlevel,
        "transport_waypoint", &team::TransportWaypoint,
        "group", &team::Group,
        "waypoint", &team::Waypoint,
        "mind_control_decision", &team::MindControlDecision,
        "full", &team::Full,
        "whiner", &team::Whiner,
        "droppod", &team::Droppod,
        "suicide", &team::Suicide,
        "loadable", &team::Loadable,
        "prebuild", &team::Prebuild,
        "annoyance", &team::Annoyance,
        "ion_immune", &team::IonImmune,
        "recruiter", &team::Recruiter,
        "reinforce", &team::Reinforce,
        "aggressive", &team::Aggressive,
        "autocreate", &team::Autocreate,
        "guard_slower", &team::GuardSlower,
        "on_trans_only", &team::OnTransOnly,
        "avoid_threats", &team::AvoidThreats,
        "loose_recruit", &team::LooseRecruit,
        "is_base_defense", &team::IsBaseDefense,
        "use_transport_origin", &team::UseTransportOrigin,
        "only_target_house_enemy", &team::OnlyTargetHouseEnemy,
        "transports_return_on_unload", &team::TransportsReturnOnUnload,
        "are_team_members_recruitable", &team::AreTeamMembersRecruitable,
        "apply", &team::apply,
        "change_id", &team::change_id,
        "release_id", &team::release_id,
        "delete", &team::delete_team_self
        );
    Lua.set_function("delete_team", team::delete_team);
    Lua.set_function("get_team", team::get_team);
    Lua.set_function("get_teams", team::get_teams);

    // terrain generator
    Lua.new_usertype<terrain_generator>("terrain_generator",
        sol::constructors<terrain_generator()>(),
        "override", &terrain_generator::bOverride,
        "ignore_landtypes", &terrain_generator::bIgnoreLandtypes,
        // preset management
        "list", &terrain_generator::list,
        "load", &terrain_generator::load,
        "add", &terrain_generator::add,
        "copy", &terrain_generator::copy,
        "remove", &terrain_generator::remove,
        "save", &terrain_generator::save,
        "reload", &terrain_generator::reload,
        "get_id", &terrain_generator::get_id,
        "get_name", &terrain_generator::get_name,
        "get_theaters", &terrain_generator::get_theaters,
        // apply / clear
        "apply", &terrain_generator::apply,
        "apply_selection", &terrain_generator::apply_selection,
        "clear", &terrain_generator::clear,
        "clear_selection", &terrain_generator::clear_selection,
        // preset parameters
        "set_name", &terrain_generator::set_name,
        "set_scale", &terrain_generator::set_scale,
        "set_theaters", &terrain_generator::set_theaters,
        "set_tileset", &terrain_generator::set_tileset,
        "remove_tileset", &terrain_generator::remove_tileset,
        "set_terrain", &terrain_generator::set_terrain,
        "remove_terrain", &terrain_generator::remove_terrain,
        "set_overlay", &terrain_generator::set_overlay,
        "remove_overlay", &terrain_generator::remove_overlay,
        "set_smudge", &terrain_generator::set_smudge,
        "remove_smudge", &terrain_generator::remove_smudge,
        "set_ramp", &terrain_generator::set_ramp,
        "disable_ramp", &terrain_generator::disable_ramp,
        "set_preserve_anchor_heights", &terrain_generator::set_preserve_anchor_heights,
        "set_avoid_nonmorphable_tiles", &terrain_generator::set_avoid_nonmorphable_tiles,
        // ramp anchors
        "get_anchors", &terrain_generator::get_anchors,
        "add_anchor", &terrain_generator::add_anchor,
        "remove_anchor", &terrain_generator::remove_anchor,
        "clear_anchors", &terrain_generator::clear_anchors,
        // query
        "get_scale", &terrain_generator::get_scale,
        "get_tileset_list", &terrain_generator::get_tileset_list,
        "get_tileset_chances", &terrain_generator::get_tileset_chances,
        "get_ramp_percent", &terrain_generator::get_ramp_percent,
        "get_ramp_min_height", &terrain_generator::get_ramp_min_height,
        "get_ramp_max_height", &terrain_generator::get_ramp_max_height
    );

    Lua.set_function("get_variable_value", get_variable_value);
    Lua.set_function("get_variable_name", get_variable_name);
    Lua.set_function("set_variable_value", set_variable_value);
    Lua.set_function("set_variable_name", set_variable_name);
    Lua.set_function("add_variable", add_variable);
    
    Lua.set_function("running_lua_brush", []() {return CLuaConsole::applyingScript; });

    Lua.set_function("open_file", OpenFileToString);
    Lua.set_function("save_file", SaveStringToFile);
    
    Lua.set_function("end_script", []() {
        lua_pushstring(Lua, "__SCRIPT_ABORT__");
        return lua_error(Lua);
    });

    Lua.new_usertype<CLuaDialog>("LuaDialog",
        sol::constructors<CLuaDialog(std::string), CLuaDialog(std::string, bool), CLuaDialog(std::string, bool, int, int)>(),
        "add_checkbox", &CLuaDialog::AddCheckBox,
        "add_edit", &CLuaDialog::AddEdit,
        "add_combobox", &CLuaDialog::AddComboBox,
        "do_modal", &CLuaDialog::DoModal,
        "add_listbox", &CLuaDialog::AddListBox,
        "add_multilistbox", &CLuaDialog::AddMultiListBox,
        "add_label", &CLuaDialog::AddLabel,
        "on_event", &CLuaDialog::OnEvent,
        "get_bool", &CLuaDialog::GetBool,
        "get_string", &CLuaDialog::GetString,
        "set_enabled", &CLuaDialog::SetEnabled,
        "set_visible", &CLuaDialog::SetVisible,
        "set_list_items", &CLuaDialog::SetListItems,
        "set_combo_items", &CLuaDialog::SetComboItems,
        "set_text", &CLuaDialog::SetText,
        "set_check", &CLuaDialog::SetCheck,
        "get_enabled", &CLuaDialog::GetEnabled,
        "get_visible", &CLuaDialog::GetVisible,
        "set_position", &CLuaDialog::SetPosition,
        "set_window_size", &CLuaDialog::SetWindowSize
    );

    luaStateReady = true;
}

void CLuaConsole::SetupLuaHighlight(HWND& hWnd)
{
    ::SendMessage(hWnd, SCI_SETMULTIPLESELECTION, TRUE, 0);
    ::SendMessage(hWnd, SCI_SETADDITIONALSELECTIONTYPING, TRUE, 0);
    ::SendMessage(hWnd, SCI_SETMULTIPASTE, SC_MULTIPASTE_EACH, 0);
    ::SendMessage(hWnd, SCI_SETVIRTUALSPACEOPTIONS, SCVS_RECTANGULARSELECTION, 0);
    ::SendMessage(hWnd, SCI_SETCODEPAGE, SC_CP_UTF8, 0);
    ::SendMessage(hWnd, SCI_STYLESETFONT, STYLE_DEFAULT, (LPARAM)"Consolas");
    ::SendMessage(hWnd, SCI_STYLESETSIZE, STYLE_DEFAULT, 11);
    ::SendMessage(hWnd, SCI_SETTABWIDTH, 4, 0);

    // set locale
	WCHAR wLocale[LOCALE_NAME_MAX_LENGTH];
	GetUserDefaultLocaleName(wLocale, LOCALE_NAME_MAX_LENGTH);

	char locale[LOCALE_NAME_MAX_LENGTH];
	WideCharToMultiByte(CP_UTF8, 0, wLocale, -1, locale, sizeof(locale), nullptr, nullptr);
	SendMessage(hWnd, SCI_SETFONTLOCALE, 0, reinterpret_cast<LPARAM>(locale));

    ::SendMessage(hWnd, SCI_SETILEXER, 0, (LPARAM)CreateLexer("lua"));
    ::SendMessage(hWnd, SCI_CLEARDOCUMENTSTYLE, 0, 0);

    const char* luaKeywords =
        "and       break     do        else      elseif    "
        "end       false     for       function  if        "
        "in        local     nil       not       or        "
        "repeat    return    then      true      until     "
        "while     goto";

    ::SendMessage(hWnd, SCI_SETKEYWORDS, 0, (LPARAM)luaKeywords);

    bool isDark = ExtConfigs::EnableDarkMode;

    ::SendMessage(hWnd, SCI_SETMARGINMASKN, 0, SC_MASK_FOLDERS);
    ::SendMessage(hWnd, SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);

    int marginWidth = 35;
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 0, marginWidth);
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINMASKN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINTYPEN, 1, SC_MARGIN_SYMBOL);
    ::SendMessage(hWnd, SCI_SETMARGINSENSITIVEN, 1, FALSE);

    ::SendMessage(hWnd, SCI_SETMARGINLEFT, 1, 0);
    ::SendMessage(hWnd, SCI_SETFOLDFLAGS, 0, 0); 
    ::SendMessage(hWnd, SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_NONE, 0);

    ::SendMessage(hWnd, SCI_SETMARGINMASKN, 0, 0); 
    ::SendMessage(hWnd, SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);

    ::SendMessage(hWnd, SCI_SETCARETFORE, isDark ? RGB(220, 220, 220) : RGB(0, 0, 0), 0);
    ::SendMessage(hWnd, SCI_SETCARETLINEVISIBLE, 1, 0);

    if (isDark)
    {
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_SETCARETLINEBACK, RGB(50, 70, 90), 0);

        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(220, 220, 230));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 1, RGB(100, 160, 100));
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 1, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 1, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 2, RGB(100, 160, 100));
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 2, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 2, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 3, RGB(140, 120, 180));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 3, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 4, RGB(180, 180, 255));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 4, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 5, RGB(138, 27, 255));
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 5, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 5, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 6, RGB(206, 145, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 6, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 7, RGB(206, 145, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 7, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 8, RGB(180, 180, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 8, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 9, RGB(200, 120, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 9, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 10, RGB(240, 120, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 10, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 11, RGB(220, 220, 230));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 11, RGB(32, 32, 32));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 12, RGB(255, 100, 100));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 12, RGB(80, 40, 40)); 

        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(60, 80, 120));
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(240, 240, 255));
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_LINENUMBER, RGB(140, 140, 160));
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_LINENUMBER, RGB(48, 48, 48));
    }
    else
    {
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_SETCARETLINEBACK, RGB(240, 245, 255), 0);


        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(0, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 1, RGB(0, 128, 0));
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 1, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 1, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 2, RGB(0, 128, 0));
        ::SendMessage(hWnd, SCI_STYLESETITALIC, 2, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 2, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 3, RGB(128, 0, 128));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 3, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 4, RGB(0, 0, 192));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 4, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 5, RGB(138, 27, 255));
        ::SendMessage(hWnd, SCI_STYLESETBOLD, 5, TRUE);
        ::SendMessage(hWnd, SCI_STYLESETBACK, 5, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 6, RGB(160, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 6, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 7, RGB(160, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 7, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 8, RGB(96, 96, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 8, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 9, RGB(128, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 9, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 10, RGB(160, 80, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 10, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 11, RGB(0, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 11, RGB(255, 255, 255));

        ::SendMessage(hWnd, SCI_STYLESETFORE, 12, RGB(255, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETBACK, 12, RGB(255, 220, 220));

        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(180, 210, 255));
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(0, 0, 0));
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_LINENUMBER, RGB(120, 120, 120));
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_LINENUMBER, RGB(240, 240, 240));
    }

    // color emoji support
    if (FA2sp::WinInfo.IsWindowsVistaOrGreater())
        SendMessage(hWnd, SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE, 0);

    ::SendMessage(hWnd, SCI_COLOURISE, 0, -1);
}

void CLuaConsole::SetupOutputBoxStyle(HWND& hWnd)
{
    // Set UTF-8 code page (enables emoji display)
    ::SendMessage(hWnd, SCI_SETCODEPAGE, SC_CP_UTF8, 0);

    // set locale
	WCHAR wLocale[LOCALE_NAME_MAX_LENGTH];
	GetUserDefaultLocaleName(wLocale, LOCALE_NAME_MAX_LENGTH);

	char locale[LOCALE_NAME_MAX_LENGTH];
	WideCharToMultiByte(CP_UTF8, 0, wLocale, -1, locale, sizeof(locale), nullptr, nullptr);
	SendMessage(hWnd, SCI_SETFONTLOCALE, 0, reinterpret_cast<LPARAM>(locale));

	// Set font
    ::SendMessage(hWnd, SCI_STYLESETFONT, STYLE_DEFAULT, (LPARAM)"Consolas");
    ::SendMessage(hWnd, SCI_STYLESETSIZE, STYLE_DEFAULT, 11);

    // Set read-only
    ::SendMessage(hWnd, SCI_SETREADONLY, TRUE, 0);

    // Disable line number margin (margin 0) and fold margin (margin 1)
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 0, 0);
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 2, 0);

    // Disable folding
    ::SendMessage(hWnd, SCI_SETFOLDFLAGS, 0, 0);
    ::SendMessage(hWnd, SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_NONE, 0);

    // Disable caret (since it's read-only output)
    ::SendMessage(hWnd, SCI_SETCARETWIDTH, 0, 0);
    ::SendMessage(hWnd, SCI_SETCARETLINEVISIBLE, 0, 0);

    // Set horizontal scroll width to auto
    ::SendMessage(hWnd, SCI_SETSCROLLWIDTH, 1, 0);
    ::SendMessage(hWnd, SCI_SETSCROLLWIDTHTRACKING, TRUE, 0);

    // Disable selection margin
    ::SendMessage(hWnd, SCI_SETMARGINMASKN, 1, 0);
    ::SendMessage(hWnd, SCI_SETMARGINWIDTHN, 1, 0);

    // Set left/right margins (text indent)
    ::SendMessage(hWnd, SCI_SETMARGINLEFT, 0, 2);
    ::SendMessage(hWnd, SCI_SETMARGINRIGHT, 0, 2);

    // Wrap mode - no wrap for code output
    ::SendMessage(hWnd, SCI_SETWRAPMODE, SC_WRAP_NONE, 0);

    bool isDark = ExtConfigs::EnableDarkMode;

    if (isDark)
    {
        // Default style (STYLE_DEFAULT) - base for all other styles
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(32, 32, 32));
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_DEFAULT, RGB(220, 220, 230));

        // Style 0: default text style (same as STYLE_DEFAULT)
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(32, 32, 32));
        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(220, 220, 230));

        // Selection colors (matching SetupLuaHighlight)
        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(60, 80, 120));
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(240, 240, 255));
    }
    else
    {
        // Default style (STYLE_DEFAULT)
        ::SendMessage(hWnd, SCI_STYLESETBACK, STYLE_DEFAULT, RGB(255, 255, 255));
        ::SendMessage(hWnd, SCI_STYLESETFORE, STYLE_DEFAULT, RGB(0, 0, 0));

        // Style 0: default text style
        ::SendMessage(hWnd, SCI_STYLESETBACK, 0, RGB(255, 255, 255));
        ::SendMessage(hWnd, SCI_STYLESETFORE, 0, RGB(0, 0, 0));

        // Selection colors (matching SetupLuaHighlight)
        ::SendMessage(hWnd, SCI_SETSELBACK, 1, RGB(180, 210, 255));
        ::SendMessage(hWnd, SCI_SETSELFORE, 1, RGB(0, 0, 0));
    }
    
    // color emoji support
    if (FA2sp::WinInfo.IsWindowsVistaOrGreater())
        SendMessage(hWnd, SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE, 0);
}

void CLuaConsole::Close(HWND& hWnd)
{
    EndDialog(hWnd, NULL);
    ShowWindow(hWnd, SW_HIDE);

    // The MCP server lifecycle is decoupled from the console window:
    // it keeps running even when the console is closed.
    CLuaConsole::m_hwnd = NULL;
    CLuaConsole::m_parent = NULL;
}

void CLuaConsole::Update(HWND& hWnd, const char* filter)
{
    ShowWindow(m_hwnd, SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    while (SendMessage(hScripts, LB_DELETESTRING, 0, NULL) != CB_ERR);
    std::string scriptPath = CFinalSunAppExt::ExePathExt;
    scriptPath += "\\Scripts\\";
    if (fs::exists(scriptPath) && fs::is_directory(scriptPath)) {

        LabelMatcher matcher(filter);
        for (const auto& entry : fs::directory_iterator(scriptPath)) {
            if (entry.is_regular_file() && entry.path().extension().string() == ".lua") {
                std::string filename = entry.path().filename().string();
                // Skip hidden scripts (dot-prefixed, e.g. .spec_lib.lua)
                if (!filename.empty() && filename[0] == '.')
                    continue;

                if ((strlen(filter) && matcher.Match(filename.c_str())) || !strlen(filter))
                    SendMessage(hScripts, LB_ADDSTRING, 0, (LPARAM)(LPCSTR)filename.c_str());
            }
        }
    }
}

LRESULT CALLBACK CLuaConsole::SplitterSubclassProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            SetCursor(LoadCursor(NULL, IDC_SIZENS));
            return TRUE;
        }
        break;

    case WM_LBUTTONDOWN:
        isDragging = true;
        POINT ptDown;
        GetCursorPos(&ptDown);
        dragStartY = ptDown.y;
        SetCapture(hSplitter);
        return 0;

    case WM_MOUSEMOVE:
        if (isDragging && (wParam & MK_LBUTTON))
        {
            POINT pt;
            GetCursorPos(&pt);
            int deltaY = pt.y - dragStartY; 

            RECT rcTop, rcSplit, rcBottom, rcText;
            GetWindowRect(hOutputBox, &rcTop);
            GetWindowRect(hSplitter, &rcSplit);
            GetWindowRect(hInputBox, &rcBottom);
            GetWindowRect(hInputText, &rcText);

            ScreenToClient(m_hwnd, (POINT*)&rcTop);
            ScreenToClient(m_hwnd, (POINT*)&rcTop + 1);
            ScreenToClient(m_hwnd, (POINT*)&rcSplit);
            ScreenToClient(m_hwnd, (POINT*)&rcSplit + 1);
            ScreenToClient(m_hwnd, (POINT*)&rcBottom);
            ScreenToClient(m_hwnd, (POINT*)&rcBottom + 1);
            ScreenToClient(m_hwnd, (POINT*)&rcText);
            ScreenToClient(m_hwnd, (POINT*)&rcText + 1);

            int currentTopHeight = rcTop.bottom - rcTop.top;
            int splitterHeight = rcSplit.bottom - rcSplit.top;
            int currentBottomHeight = rcBottom.bottom - rcBottom.top;

            int newTopHeight = currentTopHeight + deltaY;

            if (newTopHeight < 50) newTopHeight = 50;
            if (newTopHeight > currentTopHeight + currentBottomHeight - 50)
                newTopHeight = currentTopHeight + currentBottomHeight - 50;

            if (newTopHeight != currentTopHeight)
            {
                int deltaHeight = newTopHeight - currentTopHeight;
                int newBottomHeight = currentBottomHeight - deltaHeight;

                MoveWindow(hOutputBox, rcTop.left, rcTop.top,
                    rcTop.right - rcTop.left, newTopHeight, TRUE);

                int newSplitterY = rcSplit.top + deltaY;
                MoveWindow(hSplitter, rcSplit.left, newSplitterY,
                    rcSplit.right - rcSplit.left, splitterHeight, TRUE);

                int newTextY = rcText.top + deltaY;
                MoveWindow(hInputText, rcText.left, newTextY,
                    rcText.right - rcText.left, rcText.bottom - rcText.top, TRUE);

                int newBottomY = rcBottom.top + deltaY;
                MoveWindow(hInputBox, rcBottom.left, newBottomY,
                    rcBottom.right - rcBottom.left, newBottomHeight, TRUE);

                splitterY = newSplitterY;

                dragStartY = pt.y;
            }
        }
        return 0;

    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (isDragging)
        {
            isDragging = false;
            ReleaseCapture();
        }
        return 0;
    }

    return CallWindowProc(OriginalSplitterProc, hWnd, message, wParam, lParam);
}

BOOL CALLBACK CLuaConsole::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        CLuaConsole::Initialize(hWnd);
        m_transparency.Init(hWnd, "LuaConsoleOpacity");
        RECT rect;
        GetClientRect(hWnd, &rect);
        origWndWidth = rect.right - rect.left;
        origWndHeight = rect.bottom - rect.top;
        minSizeSet = false;
        return TRUE;
    }
    case WM_GETMINMAXINFO: {
        if (!minSizeSet) {
            int borderWidth = GetSystemMetrics(SM_CXBORDER);
            int borderHeight = GetSystemMetrics(SM_CYBORDER);
            int captionHeight = GetSystemMetrics(SM_CYCAPTION);
            minWndWidth = origWndWidth + 2 * borderWidth;
            minWndHeight = origWndHeight + captionHeight + 2 * borderHeight;
            minSizeSet = true;
        }
        MINMAXINFO* pMinMax = (MINMAXINFO*)lParam;
        pMinMax->ptMinTrackSize.x = minWndWidth;
        pMinMax->ptMinTrackSize.y = minWndHeight;
        return TRUE;
    }
    case WM_SIZE: {
        int newWndWidth = LOWORD(lParam);
        int newWndHeight = HIWORD(lParam);

        int heightOffset = newWndHeight - origWndHeight;
        int heightOffsetOutput = heightOffset / 2;
        int heightOffsetInput = heightOffset - heightOffsetOutput;

        RECT rect;
        GetWindowRect(hOutputBox, &rect);
        POINT topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);

        int newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        int newHeight = rect.bottom - rect.top + heightOffsetOutput;
        MoveWindow(hOutputBox, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hInputBox, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        newHeight = rect.bottom - rect.top + heightOffsetInput;
        MoveWindow(hInputBox, topLeft.x, topLeft.y + heightOffsetOutput, newWidth, newHeight, TRUE);

        GetWindowRect(hSplitter, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        MoveWindow(hSplitter, topLeft.x, topLeft.y + heightOffsetOutput, newWidth, rect.bottom - rect.top, TRUE);

        GetWindowRect(hInputText, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hInputText, topLeft.x, topLeft.y + heightOffsetOutput, newWidth, newHeight, TRUE);

        GetWindowRect(hScripts, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hScripts, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hRun, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hRun, topLeft.x + newWndWidth - origWndWidth, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hApply, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hApply, topLeft.x + newWndWidth - origWndWidth, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hReset, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hReset, topLeft.x + newWndWidth - origWndWidth, topLeft.y, newWidth, newHeight, TRUE);

        GetWindowRect(hRunFile, &rect);
        topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        newWidth = rect.right - rect.left;
        newHeight = rect.bottom - rect.top;
        MoveWindow(hRunFile, topLeft.x + newWndWidth - origWndWidth, topLeft.y, newWidth, newHeight, TRUE);

        origWndWidth = newWndWidth;
        origWndHeight = newWndHeight;
        break;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "LuaConsoleOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::Run:
            applyingScript = false;
            OnClickRun(runFile);
            break;
        case Controls::Apply:
            applyingScript = true;
            CLuaConsole::applyingScriptFirst = true;
            CIsoView::CurrentCommand->Command = 0x23;
            break;
        case Controls::RunFile:
            if (CODE == BN_CLICKED)
            {
                runFile = SendMessage(hRunFile, BM_GETCHECK, 0, 0);
            }
            break;
        case Controls::Reset:
            InitializeLuaState();
            write_lua_console("Lua state has been reset.");
            break;
        case Controls::SearchText:
            if (CODE == EN_CHANGE)
                OnEditchangeSearch(hWnd);
            break;
        case Controls::Scripts:
            if (CODE == LBN_SELCHANGE || CODE == LBN_DBLCLK)
                OnSelChangeScript(hWnd);
            break;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
    {
        CLuaConsole::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        OnEditchangeSearch(hWnd);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "LuaConsoleOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

void CLuaConsole::UpdateCoords(int x, int y, bool firstRun, bool holdingClick)
{
    if (firstRun)
    {
        CLuaConsole::applyingScriptFirst = false;
        Lua["first_run"] = true;
    }
    else
        Lua["first_run"] = false;
    Lua["control_down"] = CIsoView::ControlKeyIsDown();
    Lua["holding_click"] = holdingClick;
    Lua["X"] = y;
    Lua["Y"] = x;
}

void CLuaConsole::OnEditchangeSearch(HWND& hWnd)
{
    char buffer[512]{ 0 };
    GetWindowText(hSearchText, buffer, 511);
    Update(hWnd, buffer);
}

void CLuaConsole::RestoreOutput()
{
    if (!showingComment)
        return;

    showingComment = false;
    SendMessage(hOutputBox, SCI_SETREADONLY, FALSE, 0);
    SendMessage(hOutputBox, SCI_SETTEXT, 0, (LPARAM)backupOutputText.c_str());
    SendMessage(hOutputBox, SCI_SETREADONLY, TRUE, 0);
    backupOutputText.clear();
}

static std::string ExtractLuaTopComments(const std::string& content)
{
    std::istringstream stream(content);
    std::string line;
    std::string result;
    bool foundComment = false;
    bool inMultiLine = false;

    while (std::getline(stream, line))
    {
        std::string trimmed = line;
        trimmed.erase(0, trimmed.find_first_not_of(" \t\r"));

        if (!inMultiLine)
        {
            // Skip leading empty lines
            if (trimmed.empty())
            {
                if (foundComment)
                    break; // Empty line ends single-line comment block
                continue;
            }

            // Check for multi-line comment start: --[[
            if (trimmed.size() >= 4 && trimmed[0] == '-' && trimmed[1] == '-'
                && trimmed[2] == '[' && trimmed[3] == '[')
            {
                foundComment = true;
                inMultiLine = true;

                // Strip the --[[ prefix
                size_t startPos = line.find("--[[");
                std::string afterStart = line.substr(startPos + 4);
                // Check if ]] closes on the same line
                size_t endPos = afterStart.find("]]");
                if (endPos != std::string::npos)
                {
                    afterStart.erase(endPos);
                    inMultiLine = false;
                }
                // Trim whitespace
                afterStart.erase(0, afterStart.find_first_not_of(" \t\r"));
                afterStart.erase(afterStart.find_last_not_of(" \t\r") + 1);
                if (!afterStart.empty())
                    result += afterStart + "\r\n";
                continue;
            }

            // Check for single-line comment: --
            if (trimmed.size() >= 2 && trimmed[0] == '-' && trimmed[1] == '-')
            {
                foundComment = true;
                // Strip the -- prefix
                size_t startPos = line.find("--");
                std::string text = line.substr(startPos + 2);
                // Strip optional leading space/tab
                if (!text.empty() && (text[0] == ' ' || text[0] == '\t'))
                    text.erase(0, 1);
                result += text + "\r\n";
                continue;
            }

            // Hit non-comment content - stop
            break;
        }
        else
        {
            // Inside multi-line comment
            size_t endPos = line.find("]]");
            if (endPos != std::string::npos)
            {
                // Only include text before ]] 
                std::string beforeEnd = line.substr(0, endPos);
                beforeEnd.erase(beforeEnd.find_last_not_of(" \t\r") + 1);
                if (!beforeEnd.empty())
                    result += beforeEnd + "\r\n";
                inMultiLine = false;
                break;
            }
            result += line + "\r\n";
        }
    }

    // If we entered but never closed the multi-line comment, still return what we got
    return result;
}

void CLuaConsole::OnSelChangeScript(HWND& hWnd)
{
    if (runFile)
    {
        // If currently showing a temporary comment, restore the backup first
        if (showingComment)
            RestoreOutput();

        std::string scriptPath = CFinalSunAppExt::ExePathExt;
        scriptPath += "\\Scripts\\";
        int idx = SendMessage(hScripts, LB_GETCURSEL, NULL, NULL);
        if (idx == LB_ERR)
            return;
        char fileName[260]{ 0 };
        SendMessage(hScripts, LB_GETTEXT, idx, (LPARAM)fileName);
        scriptPath += fileName;
        std::ifstream file(scriptPath);
        if (file.fail())
            return;
        std::stringstream buffer;
        buffer << file.rdbuf();
        FString content = buffer.str();

        // Convert encoding if needed
        auto encoding = STDHelpers::GetFileEncoding((uint8_t*)content.data(), content.size());
        bool loadAsUTF8 = ExtConfigs::UTF8Support_InferEncoding && encoding == UTF8 || encoding == UTF8_BOM;
        if (loadAsUTF8)
        {
            content = CLuaConsole::EncodeUtf8ToAnsi(content);
        }

        // Extract top-of-file Lua comments
        std::string comments = ExtractLuaTopComments(content);
        if (!comments.empty())
        {
            // Backup current output content (UTF-8 from Scintilla)
            int len = SendMessage(hOutputBox, SCI_GETLENGTH, 0, 0);
            backupOutputText.resize(len + 1);
            SendMessage(hOutputBox, SCI_GETTEXT, len + 1, (LPARAM)&backupOutputText[0]);
            backupOutputText.resize(len);

            // Append comment below existing content (convert to UTF-8 for Scintilla)
            std::string display = backupOutputText;
            if (!display.empty())
                display += "\r\n";
            std::string ansiPart = "---- Script Comments ----\r\n";
            ansiPart += comments;
            display += CLuaConsole::DecodeEmojiPlaceholders(AnsiToUtf8(ansiPart));
            SendMessage(hOutputBox, SCI_SETREADONLY, FALSE, 0);
            SendMessage(hOutputBox, SCI_SETTEXT, 0, (LPARAM)display.c_str());
            SendMessage(hOutputBox, SCI_SETREADONLY, TRUE, 0);
            // Scroll to bottom
            int endLen = SendMessage(hOutputBox, SCI_GETLENGTH, 0, 0);
            SendMessage(hOutputBox, SCI_GOTOPOS, endLen, 0);
            showingComment = true;
        }
    }
}

// Scan script for high-risk operations and return {line_number, line_content} pairs
std::vector<std::pair<int, std::string>> CLuaConsole::ScanHighRiskOperations(const std::string& script)
{
    if (ExtConfigs::DisableLuaConsoleSafetyCheck || CLuaConsole::yoloMode)
        return {};

    std::vector<std::pair<int, std::string>> results;
    std::vector<std::regex> patterns = {
        std::regex(R"(os\.execute\s*\()"),
        std::regex(R"(os\.remove\s*\()"),
        std::regex(R"(os\.rename\s*\()"),
        std::regex(R"(os\.exit\s*\()"),
        std::regex(R"(io\.open\s*\()"),
        std::regex(R"(io\.popen\s*\()"),
        std::regex(R"(io\.output\s*\()"),
        std::regex(R"(exec\s*\()"),
        std::regex(R"(save_file\s*\()"),
        std::regex(R"(load_map\s*\()"),
        std::regex(R"(save_map\s*\()"),
        std::regex(R"(package\.loadlib\s*\()"),
    };

    std::istringstream stream(script);
    std::string line;
    int lineNum = 0;
    while (std::getline(stream, line))
    {
        ++lineNum;
        for (const auto& pattern : patterns)
        {
            if (std::regex_search(line, pattern))
            {
                // Trim the line for cleaner display
                std::string trimmed = line;
                auto start = trimmed.find_first_not_of(" \t\r\n");
                if (start != std::string::npos)
                    trimmed = trimmed.substr(start);
                auto end = trimmed.find_last_not_of(" \t\r\n");
                if (end != std::string::npos)
                    trimmed = trimmed.substr(0, end + 1);

                results.emplace_back(lineNum, trimmed);
                break;
            }
        }
    }

    return results;
}

void CLuaConsole::OnClickRun(bool fromFile)
{
    // If showing a temporary script comment, restore the backup first
    if (showingComment)
        RestoreOutput();

    FString script;
    if (fromFile)
    {
        std::string scriptPath = CFinalSunAppExt::ExePathExt;
        scriptPath += "\\Scripts\\";
        int idx = SendMessage(hScripts, LB_GETCURSEL, NULL, NULL);
        char fileName[260]{ 0 };
        SendMessage(hScripts, LB_GETTEXT, idx, (LPARAM)fileName);
        scriptPath += fileName;
        std::ifstream file(scriptPath);
        if (file.fail())
            return;
        std::stringstream buffer;
        buffer << file.rdbuf();
        std::string raw = buffer.str();

        auto encoding = STDHelpers::GetFileEncoding((uint8_t*)raw.data(), raw.size());
        bool loadAsUTF8 = ExtConfigs::UTF8Support_InferEncoding && encoding == UTF8 || encoding == UTF8_BOM;
        if (loadAsUTF8)
        {
            // Convert UTF-8 to ANSI, preserving non-ANSI chars (emoji) as <emoji:XXXXXX>
            script = CLuaConsole::EncodeUtf8ToAnsi(raw);
        }
        else
        {
            script = raw.c_str();
        }
    }
    else
    {
        // Read UTF-8 from Scintilla input box
        size_t len = SendMessage(hInputBox, SCI_GETLENGTH, 0, 0);
        std::string utf8(len, '\0');
        if (len > 0)
            SendMessage(hInputBox, SCI_GETTEXT, len + 1, (LPARAM)&utf8[0]);
        // Convert to ANSI, preserving non-ANSI chars (emoji) as <emoji:XXXXXX>
        script = CLuaConsole::EncodeUtf8ToAnsi(utf8);
    }

    // Static scan for high-risk operations before execution
    auto highRiskOps = ScanHighRiskOperations(std::string(script.data(), script.size()));
    if (!highRiskOps.empty())
    {
        std::ostringstream warnMsg;
        warnMsg << Translations::TranslateOrDefault("LuaHighRisk.Header",
            "The following high-risk operations were detected in the script:")
            << "\r\n\r\n";
        for (const auto& [lineNum, code] : highRiskOps)
        {
            warnMsg << "  [Line " << lineNum << "]  " << code << "\r\n";
        }
        warnMsg << "\r\n" << Translations::TranslateOrDefault("LuaHighRisk.Footer",
            "Are you sure you want to continue?");

        ExtraWindow::DisableOtherWindows(CLuaConsole::GetHandle());
        int result = MessageBox(CLuaConsole::GetHandle(), warnMsg.str().c_str(),
            Translations::TranslateOrDefault("LuaHighRisk.Title", "High-Risk Operation Confirmation"),
            MB_YESNO | MB_ICONWARNING);
        ExtraWindow::RestoreDisabledWindows();
        
        if (result != IDYES)
            return;
    }

    auto now = std::chrono::system_clock::now();
    std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    char* dt = ctime(&now_c);
    auto timeStart = duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::ostringstream oss;
    oss << "==============================\r\n   Lua Script Console for FA2SPHE\r\n   Time: " << dt << "   ==============================";
    std::string text = oss.str();

    write_lua_console(text);
    LuaFunctions::time = timeStart;
    skipBuildingUpdate = true;
    VEHGuard guard(false);
    if (IsDebuggerPresent())
    {
        Lua.script(script);
    }
    else
    {
        try {
            sol::protected_function_result result = Lua.script(script, sol::script_pass_on_error);
            if (!result.valid()) {
                sol::error err = result;
                std::string errorMessage = "Lua Error: " + std::string(err.what());
    
                std::string errStr = err.what();
                if (errStr.find("__SCRIPT_ABORT__") != std::string::npos) {
                    oss.str("");
                    auto timeEnd = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                    oss << "Script aborted.\r\n   Elapsed Time: " << timeEnd - timeStart << " ms.";
                    text = oss.str();
                    write_lua_console(text);
                }
                else
                {
                    
                    sol::call_status status = result.status();
                    switch (status) {
                    case sol::call_status::syntax:
                        errorMessage += " (Syntax Error)";
                        break;
                    case sol::call_status::runtime:
                        errorMessage += " (Runtime Error)";
                        break;
                    case sol::call_status::memory:
                        errorMessage += " (Memory Allocation Error)";
                        break;
                    case sol::call_status::handler:
                        errorMessage += " (Message Handler Error)";
                        break;
                    case sol::call_status::gc:
                        errorMessage += " (Garbage Collector Error)";
                        break;
                    case sol::call_status::file:
                        errorMessage += " (File Error)";
                        break;
                    default:
                        errorMessage += " (Unknown Error)";
                        break;
                    }
        
                    write_lua_console(errorMessage);
                }
            }
            else {
                oss.str("");
                auto timeEnd = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                oss << "Successfully executed script.\r\n   Elapsed Time: " << timeEnd - timeStart << " ms.";
                text = oss.str();
                write_lua_console(text);
            }
        }
        catch (const std::exception& e) {
            std::string errorMessage = "Critical Error: " + std::string(e.what());
            write_lua_console(errorMessage);
        }
        catch (...) {
            std::string errorMessage = "Critical Error: Unknown exception occurred.";
            write_lua_console(errorMessage);
        }
    }
  
    for (auto& ini : LoadedINIs)
    {
        GameDelete(ini.second);
    }
    LoadedINIs.clear();
    skipBuildingUpdate = false;
    if (updateBuilding)
    {
        updateBuilding = false;	
        CMapDataExt::UpdateFieldStructureData_RedrawMinimap();
    }
    if (updateUnit)
    {
        updateUnit = false;
        CMapDataExt::UpdateFieldUnitData_RedrawMinimap();
    }
    if (updateInfantry)
    {
        updateInfantry = false;
        CMapDataExt::UpdateFieldInfantryData_RedrawMinimap();
    }
    if (updateAircraft)
    {
        updateAircraft = false;
        CMapDataExt::UpdateFieldAircraftData_RedrawMinimap();
    }
    if (updateNode)
    {
        updateNode = false;
        CMapData::Instance->UpdateFieldBasenodeData(FALSE);
    }
    if (updateCellTag)
    {
        updateCellTag = false;
        CMapData::Instance->UpdateFieldCelltagData(FALSE);
    }
    if (updateTrigger)
    {
        updateTrigger = false;
        bool noEditor = true;
        for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
        {
            if (CNewTrigger::Instance[i].GetHandle())
            {
                noEditor = false;
                ::SendMessage(CNewTrigger::Instance[i].GetHandle(), 114514, 0, 0);
            }
        }
        if (noEditor)
            CMapDataExt::UpdateTriggers();
    }
    if (updateAITrigger)
    {
        updateAITrigger = false;
        if (CNewAITrigger::GetHandle())
            ::SendMessage(CNewAITrigger::GetHandle(), 114514, 0, 0);
    }
    if (updateScript)
    {
        updateScript = false;
        if (CNewScript::GetHandle())
            ::SendMessage(CNewScript::GetHandle(), 114514, 0, 0);
    }
    if (updateTeam)
    {
        updateTeam = false;
        if (CNewTeamTypes::GetHandle())
            ::SendMessage(CNewTeamTypes::GetHandle(), 114514, 0, 0);
    }
    if (updateTaskforce)
    {
        updateTaskforce = false;
        if (CNewTaskforce::GetHandle())
            ::SendMessage(CNewTaskforce::GetHandle(), 114514, 0, 0);
    }
    if (updateVariable)
    {
        updateVariable = false;
        if (CNewLocalVariables::GetHandle())
            ::SendMessage(CNewLocalVariables::GetHandle(), 114514, 0, 0);
    }
    if (updateMinimap)
    {
        updateMinimap = false;
        update_minimap();
    }
    if (recalculateOre)
    {
        auto pExt = CMapDataExt::GetExtension();
        pExt->MoneyCount = 0;
        for (int x = 0; x < pExt->MapWidthPlusHeight; ++x)
        {
            for (int y = 0; y < pExt->MapWidthPlusHeight; ++y)
            {
                if (pExt->IsCoordInMap(x, y))
                {
                    auto cell = pExt->GetCellAt(x, y);
                    if (pExt->IsOre(cell->Overlay))
                    {
                        pExt->MoneyCount += pExt->GetOreValue(cell->Overlay, cell->OverlayData);
                    }
                }
            }
        }
        recalculateOre = false;
    }
    if (needRedraw) {
        redraw_window();
        needRedraw = false;
    }
    CMapDataExt::DeleteBuildingByIniID = false;
}
