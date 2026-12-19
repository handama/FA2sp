#include "CLuaConsole.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"
#include "../Common.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CMapData/Body.h"
#include "../../Ext/CIsoView/Body.h"
#include "../../Ext/CTileSetBrowserView/Body.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../CObjectSearch/CObjectSearch.h"
#include "../CTerrainGenerator/CTerrainGenerator.h"
#include "../../Sol/sol.hpp"
#include <cctype>
#include <chrono>
#include <shobjidl.h> 
#include <string>
#include <fstream>
#include <filesystem>
#include <sstream>
#include "../../Miscs/MultiSelection.h"
#include <unordered_set>
#include "../CNewComboUInputDlg/CNewComboUInputDlg.h"
#include "../CNewAITrigger/CNewAITrigger.h"
#include "../CListUInputDlg/CListUInputDlg.h"
#include <CInputMessageBox.h>
#include "../../Ext/CIsoView/DirectXCore.h"
#include "../../Miscs/StringtableLoader.h"
#include "../../Miscs/SaveMap.h"
#include "../../Miscs/DialogStyle.h"

namespace LuaFunctions
{
	static long long time = 0;
	static FMap<CINI*> LoadedINIs;
	static std::unordered_set<std::string> UsedINIIndices;

	// Convert ANSI string to UTF-8 for Scintilla output
	static std::string AnsiToUtf8(const std::string& ansi)
	{
		if (ansi.empty()) return {};
		int wideLen = MultiByteToWideChar(CP_ACP, 0, ansi.c_str(), -1, nullptr, 0);
		if (wideLen <= 0) return ansi;
		std::wstring wide(wideLen, L'\0');
		MultiByteToWideChar(CP_ACP, 0, ansi.c_str(), -1, &wide[0], wideLen);
		int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
		if (utf8Len <= 0) return ansi;
		std::string utf8(utf8Len, '\0');
		WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, &utf8[0], utf8Len, nullptr, nullptr);
		if (!utf8.empty() && utf8.back() == '\0') utf8.pop_back();
		return utf8;
	}
}

// Convert text to UTF-8: use directly if already valid UTF-8, otherwise convert from ANSI
inline FString CLuaConsole::EnsureUtf8(const FString& text)
{
	if (text.empty()) return {};
	// Check if already valid UTF-8
	int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
	if (wlen > 0)
		return text; // Already valid UTF-8, use as-is
	// Not valid UTF-8, convert from ANSI
	return LuaFunctions::AnsiToUtf8(text);
}

// Convert UTF-8 to ANSI, replacing non-representable codepoints with ASCII placeholders
// e.g. <emoji:1F5A5> so they survive the ANSI pipeline
inline FString CLuaConsole::EncodeUtf8ToAnsi(const FString& utf8)
	{
		if (utf8.empty()) return {};
		FString result;
		size_t i = 0;
		while (i < utf8.size())
		{
			unsigned char c = static_cast<unsigned char>(utf8[i]);
			uint32_t cp = c;
			size_t len = 1;

			if (c >= 0xF0) { cp = c & 0x07; len = 4; }
			else if (c >= 0xE0) { cp = c & 0x0F; len = 3; }
			else if (c >= 0xC0) { cp = c & 0x1F; len = 2; }

			if (i + len > utf8.size()) { result += '?'; i++; continue; }

			for (size_t j = 1; j < len; j++)
				cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + j]) & 0x3F);

			uint32_t origCp = cp; // Save for placeholder hex output

			// Convert codepoint to UTF-16 for WideCharToMultiByte
			// wchar_t on Windows is 16-bit, must use surrogate pairs for > U+FFFF
			wchar_t wc[2] = { 0 };
			int wlen = 1;
			if (cp < 0x10000) {
				wc[0] = static_cast<wchar_t>(cp);
			}
			else {
				cp -= 0x10000;
				wc[0] = static_cast<wchar_t>(0xD800 + (cp >> 10));
				wc[1] = static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
				wlen = 2;
			}

			char ansiBuf[8] = { 0 };
			BOOL usedDefaultChar = FALSE;
			int ansiLen = WideCharToMultiByte(CP_ACP, 0, wc, wlen, ansiBuf, 8, nullptr, &usedDefaultChar);

			if (ansiLen > 0 && !usedDefaultChar)
			{
				result.append(ansiBuf, ansiLen);
			}
			else
			{
				// Non-representable: store as <emoji:XXXXXX> placeholder
				char placeholder[32];
				sprintf_s(placeholder, "<emoji:%X>", origCp);
				result += placeholder;
			}
			i += len;
		}
		return result;
	}

	// Replace <emoji:XXXXXX> placeholders with actual UTF-8 emoji characters
	inline FString CLuaConsole::DecodeEmojiPlaceholders(const FString& text)
	{
		if (text.empty()) return {};
		FString result;
		size_t i = 0;
		while (i < text.size())
		{
			// Look for <emoji:XXXXXX> pattern
			if (text[i] == '<' && (i + 7 <= text.size()) && text.substr(i, 7) == "<emoji:")
			{
				size_t end = text.find('>', i);
				if (end != std::string::npos)
				{
					std::string hex = text.substr(i + 7, end - i - 7);
					if (!hex.empty())
					{
						char* endp = nullptr;
						uint32_t cp = strtoul(hex.c_str(), &endp, 16);
						if (*endp == '\0' && cp > 0)
						{
							// Convert codepoint to UTF-8 via UTF-16
							// wchar_t on Windows is 16-bit, use surrogate pairs for > U+FFFF
							wchar_t wc[2] = { 0 };
							int wlen = 1;
							if (cp < 0x10000) {
								wc[0] = static_cast<wchar_t>(cp);
							}
							else {
								cp -= 0x10000;
								wc[0] = static_cast<wchar_t>(0xD800 + (cp >> 10));
								wc[1] = static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
								wlen = 2;
							}

							char utf8Buf[8] = { 0 };
							int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wc, wlen, utf8Buf, 8, nullptr, nullptr);
							if (utf8Len > 0)
							{
								result.append(utf8Buf, utf8Len);
								i = end + 1;
								continue;
							}
						}
					}
				}
			}
			result += text[i];
			i++;
		}
		return result;
	}

namespace LuaFunctions
{

	static void write_lua_console(std::string text)
	{
		CLuaConsole::RestoreOutput();
		std::string prefix = CLuaConsole::mcpRunning ? "MCP >> " : ">> ";
		std::string msg = prefix + text + "\r\n";

		// Capture output for MCP if an MCP request is active
		if (CLuaConsole::mcpRunning)
			CLuaConsole::mcpOutput += text + "\r\n";

		// Convert ANSI text to UTF-8 for Scintilla (preserving emoji if already UTF-8)
		FString utf8Msg = CLuaConsole::EnsureUtf8(msg);
		// Decode <emoji:XXXXXX> placeholders back to actual UTF-8 emoji
		utf8Msg = CLuaConsole::DecodeEmojiPlaceholders(utf8Msg);

		// Temporarily unset read-only to allow modification, then restore
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, FALSE, 0);

		// Append text to Scintilla output box
		SendMessage(
			CLuaConsole::hOutputBox,
			SCI_APPENDTEXT,
			utf8Msg.length(),
			(LPARAM)utf8Msg.c_str());

		// Re-enable read-only
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, TRUE, 0);

		// Scroll to end
		int endLen = SendMessage(CLuaConsole::hOutputBox, SCI_GETLENGTH, 0, 0);
		SendMessage(CLuaConsole::hOutputBox, SCI_GOTOPOS, endLen, 0);

		auto&& now = duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		if (now - time > 2000)
		{
			time = now;
			MSG msg;
			while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}
	}

	bool TriggerLua_IsUsed(const std::string& id)
	{
		return UsedINIIndices.find(id) != UsedINIIndices.end();
	}

	void TriggerLua_RegisterUsedIndex(const std::string& id)
	{
		if (!id.empty())
			UsedINIIndices.insert(id);
	}

	void TriggerLua_UnregisterUsedIndex(const std::string& id)
	{
		UsedINIIndices.erase(id);
	}

	void TriggerLua_Report(const std::string& msg)
	{
		write_lua_console(msg);
	}

	// Write raw text to output box without prefix or extra newline
	static void write_lua_console_raw(const std::string& text)
	{
		CLuaConsole::RestoreOutput();
		// Capture output for MCP if an MCP request is active
		if (CLuaConsole::mcpRunning)
			CLuaConsole::mcpOutput += text;

		// Convert ANSI text to UTF-8 for Scintilla (preserving emoji if already UTF-8)
		FString utf8Text = CLuaConsole::EnsureUtf8(text);
		// Decode <emoji:XXXXXX> placeholders back to actual UTF-8 emoji
		utf8Text = CLuaConsole::DecodeEmojiPlaceholders(utf8Text);

		// Temporarily unset read-only to allow modification, then restore
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, FALSE, 0);

		// Append text to Scintilla output box
		SendMessage(
			CLuaConsole::hOutputBox,
			SCI_APPENDTEXT,
			utf8Text.length(),
			(LPARAM)utf8Text.c_str());

		// Re-enable read-only
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, TRUE, 0);

		// Scroll to end
		int endLen = SendMessage(CLuaConsole::hOutputBox, SCI_GETLENGTH, 0, 0);
		SendMessage(CLuaConsole::hOutputBox, SCI_GOTOPOS, endLen, 0);
		RedrawWindow(CLuaConsole::hOutputBox, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);

		auto&& now = duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		if (now - time > 2000)
		{
			time = now;
			MSG msg;
			while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}
	}

	static void clear()
	{
		CLuaConsole::RestoreOutput();
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, FALSE, 0);
		SendMessage(CLuaConsole::hOutputBox, SCI_SETTEXT, 0, (LPARAM)"");
		SendMessage(CLuaConsole::hOutputBox, SCI_SETREADONLY, TRUE, 0);
	}

	static void lua_print(sol::variadic_args args)
	{
		std::string output = "";
		for (auto arg : args) {
			switch (arg.get_type()) {
			case sol::type::nil:
				output += "nil ";
				break;
			case sol::type::string:
			case sol::type::number:
				output += arg.get<std::string>() + " ";
				break;
			case sol::type::boolean:
				output += (arg.as<bool>() ? "true " : "false ");
				break;
			default:
				output += "[unsupported type] ";
				break;
			}
		}
		write_lua_console(output);
	}

	static void avoid_time_out()
	{
		auto&& now = duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		if (now - time > 2000)
		{
			time = now;
			MSG msg;
			if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
			{
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}
	}

	static void sleep(int ms)
	{
		Sleep(ms);
	}

	static int message_box(std::string text, std::string title, int format) {
		static const std::unordered_map<int, UINT> formatMap = {
			{0, MB_OK},                       // OK button
			{1, MB_OKCANCEL},                 // OK/Cancel buttons
			{2, MB_YESNO},                    // Yes/No buttons
			{3, MB_YESNOCANCEL},              // Yes/No/Cancel buttons
			{4, MB_RETRYCANCEL},              // Retry/Cancel buttons
			{5, MB_ABORTRETRYIGNORE},         // Abort/Retry/Ignore buttons
			{6, MB_CANCELTRYCONTINUE},        // Cancel/Retry/Continue buttons

			{7, MB_OK | MB_ICONINFORMATION}, // OK button with Information icon
			{8, MB_OK | MB_ICONWARNING},     // OK button with Warning icon
			{9, MB_OK | MB_ICONERROR},       // OK button with Error icon
			{10, MB_YESNO | MB_ICONQUESTION}, // Yes/No buttons with Question icon

			{11, MB_OKCANCEL | MB_ICONINFORMATION}, // OK/Cancel with Information icon
			{12, MB_OKCANCEL | MB_ICONWARNING},     // OK/Cancel with Warning icon
			{13, MB_OKCANCEL | MB_ICONERROR},       // OK/Cancel with Error icon
			{14, MB_OKCANCEL | MB_ICONQUESTION},    // OK/Cancel with Question icon

			{15, MB_RETRYCANCEL | MB_ICONERROR}, // Retry/Cancel buttons with Error icon
			{16, MB_ABORTRETRYIGNORE | MB_ICONERROR} // Abort/Retry/Ignore buttons with Error icon
		};

		static const std::unordered_map<int, std::vector<int>> returnValueMap = {
			{MB_OK,                  {IDOK}},                     // OK -> [0]
			{MB_OKCANCEL,            {IDOK, IDCANCEL}},           // OK/Cancel -> [0,1]
			{MB_YESNO,               {IDYES, IDNO}},              // Yes/No -> [0,1]
			{MB_YESNOCANCEL,         {IDYES, IDNO, IDCANCEL}},    // Yes/No/Cancel -> [0,1,2]
			{MB_RETRYCANCEL,         {IDRETRY, IDCANCEL}},        // Retry/Cancel -> [0,1]
			{MB_ABORTRETRYIGNORE,    {IDABORT, IDRETRY, IDIGNORE}}, // Abort/Retry/Ignore -> [0,1,2]
			{MB_CANCELTRYCONTINUE,   {IDCANCEL, IDTRYAGAIN, IDCONTINUE}} // Cancel/Try Again/Continue -> [0,1,2]
		};

		auto it = formatMap.find(format);
		UINT style = (it != formatMap.end()) ? it->second : MB_OK;

		ExtraWindow::DisableOtherWindows(CLuaConsole::GetHandle());
		int result = MessageBoxA(CLuaConsole::GetHandle(), text.c_str(), title.c_str(), style);

		auto returnIt = returnValueMap.find(style & ~(MB_ICONMASK));
		if (returnIt != returnValueMap.end()) {
			const std::vector<int>& buttons = returnIt->second;
			for (size_t i = 0; i < buttons.size(); ++i) {
				if (result == buttons[i]) {
					ExtraWindow::RestoreDisabledWindows();
					return static_cast<int>(i+1); // to fit lua
				}
			}
		}
		
		ExtraWindow::RestoreDisabledWindows();
		return -1;
	}

	class select_box
	{
	public:
		std::vector<std::pair<std::string, std::string>> options;
		std::string caption;
		std::string selected_key;
		std::string selected_value;

		select_box(std::string cap)
		{
			caption = cap;
		}
		void add_option(std::string key, std::string value)
		{
			options.push_back(std::make_pair(key, value));
		}
		void sort_options(bool second = false) {
			ExtraWindow::SortRawStrings(options, !second);
		}
		std::string do_modal()
		{
			DisableOtherWindowsScope scope(CLuaConsole::GetHandle());
			CNewComboUInputDlg dlg;
			dlg.m_type = COMBOUINPUT_ALL_CUSTOM;
			dlg.m_Caption = caption.c_str();
			for (const auto& [key, value] : options)
			{
				if (value == "")
					dlg.m_CustomStrings.push_back(key);
				else
					dlg.m_CustomStrings.push_back(key + " - " + value);
			}
			dlg.DoModal();
			for (const auto& [key, value] : options)
			{
				if (value == "")
				{
					if (dlg.m_ComboOri == key)
					{
						selected_key = key;
						selected_value = value;
						return selected_key;
					}
				}
				else
				{
					if (key + " - " + value == (std::string)dlg.m_ComboOri)
					{
						selected_key = key;
						selected_value = value;
						return selected_key;
					}
				}
			}
			return "";
		}
	};

	class multi_select_box
	{
	public:
		std::vector<std::pair<std::string, std::string>> options;
		std::string caption;
		std::vector<std::string> selected_keys;
		std::vector<std::string> selected_values;

		multi_select_box(std::string cap)
		{
			caption = cap;
		}
		void add_option(std::string key, std::string value)
		{
			options.push_back(std::make_pair(key, value));
		}
		void sort_options(bool second = false) {
			ExtraWindow::SortRawStrings(options, !second);
		}
		std::vector<std::string> do_modal()
		{	
			DisableOtherWindowsScope scope(CLuaConsole::GetHandle());
			std::vector<std::string> ret;
			CListUInputDlg dlg;
			dlg.m_Caption = caption.c_str();
			for (const auto& [key, value] : options)
			{
				if (value == "")
					dlg.m_CustomStrings.push_back(key.c_str());
				else
					dlg.m_CustomStrings.push_back((key + " - " + value).c_str());
			}
			dlg.DoModal();
			for (const auto& text : dlg.m_selectedTexts)
			{
				for (const auto& [key, value] : options)
				{
					if (value == "")
					{
						if (key == text.GetString())
						{
							ret.push_back(key);
							selected_keys.push_back(key);
							selected_values.push_back(value);
							break;
						}
					}
					else
					{
						if (key + " - " + value == text.GetString())
						{
							ret.push_back(key);
							selected_keys.push_back(key);
							selected_values.push_back(value);
							break;
						}
					}
				}
			}
			return ret;
		}
	};

	// Terrain generator wrapper: exposes CTerrainGenerator's preset management and
	// generation logic to Lua scripts. Self-contained (owns its own ini object),
	// so it works whether or not the terrain generator window is open.
	class terrain_generator
	{
	public:
		FMap<std::shared_ptr<TerrainGeneratorPreset>> presets;
		std::shared_ptr<TerrainGeneratorPreset> current;
		std::string current_id;
		bool bOverride = false;
		bool bIgnoreLandtypes = false;

	private:
		std::unique_ptr<CINI, GameUniqueDeleter<CINI>> ini;
		// Snapshot of the global ramp anchors, restored when this instance is destroyed.
		std::set<VertexHeight> saved_anchors;

		static FString GetINIPath()
		{
			FString path = CFinalSunAppExt::ExePathExt();
			path += "\\TerrainGenerator.ini";
			return path;
		}

		void rebuild_current()
		{
			if (!current) return;
			FString id = current->ID;
			if (auto pSection = ini->GetSection(id))
			{
				current = std::shared_ptr<TerrainGeneratorPreset>(TerrainGeneratorPreset::create(id, pSection));
			}
		}

		void sync()
		{
			if (!current) return;
			CTerrainGenerator::WritePresetToINI(current, ini.get());
			rebuild_current();
			if (!current_id.empty() && current)
			{
				presets[current->ID] = current;
			}
		}

		void ensure_tileset_indexes_size(int index)
		{
			if ((int)current->TileSetAvailableIndexesText.size() <= index)
				current->TileSetAvailableIndexesText.resize(index + 1);
		}

		void ensure_overlay_data_size(int index)
		{
			if ((int)current->OverlayAvailableDataText.size() <= index)
				current->OverlayAvailableDataText.resize(index + 1);
		}

		void redraw()
		{
			::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
		}

	public:
		terrain_generator()
		{
			saved_anchors = CMapDataExt::RampGeneratorAnchors;
			reload();
		}

		// Restore the global ramp anchors recorded at construction time.
		~terrain_generator()
		{
			CMapDataExt::RampGeneratorAnchors = saved_anchors;
		}

		// Reload presets from TerrainGenerator.ini. Only presets whose Theaters
		// match the current map's theater are loaded (same as the window's Update).
		void reload()
		{
			if (!ini)
			{
				ini = MakeGameUnique<CINI>();
			}
			ini->ClearAndLoad(GetINIPath());
			presets.clear();
			auto currentTheater = CINIExt::CurrentDocument->GetString("Map", "Theater");
			auto itr = ini->Dict.begin();
			for (size_t i = 0, sz = ini->Dict.size(); i < sz; ++i, ++itr)
			{
				auto preset = std::shared_ptr<TerrainGeneratorPreset>(TerrainGeneratorPreset::create(itr->first, &itr->second));
				bool skip = true;
				for (const auto& t : preset->Theaters)
				{
					if (t == currentTheater)
					{
						skip = false;
						break;
					}
				}
				if (skip)
					continue;
				presets[preset->ID] = preset;
			}
			current = nullptr;
			current_id = "";
		}

		// List loaded presets (only those matching the current map's theater).
		// Each entry is a table: { id = "...", name = "...", theaters = {...} }.
		sol::table list()
		{
			sol::table ret = CLuaConsole::Lua.create_table();
			int i = 1;
			for (auto& [id, preset] : presets)
			{
				sol::table entry = CLuaConsole::Lua.create_table();
				entry["id"] = id.ToStdString();
				entry["name"] = preset->Name.ToStdString();
				sol::table th = CLuaConsole::Lua.create_table();
				for (int j = 0; j < (int)preset->Theaters.size(); j++)
				{
					th[j + 1] = preset->Theaters[j].ToStdString();
				}
				entry["theaters"] = th;
				ret[i++] = entry;
			}
			return ret;
		}

		std::string get_id()
		{
			return current_id;
		}

		std::string get_name()
		{
			if (!current) return "";
			return current->Name.ToStdString();
		}

		// Return the current preset's theaters (map types).
		std::vector<std::string> get_theaters()
		{
			std::vector<std::string> ret;
			if (!current) return ret;
			for (auto& t : current->Theaters)
			{
				ret.push_back(t.ToStdString());
			}
			return ret;
		}

		// Load a preset by ID as the current preset.
		bool load(std::string id)
		{
			auto it = presets.find(FString(id.c_str()));
			if (it == presets.end())
			{
				write_lua_console("terrain_generator: preset not found: " + id);
				return false;
			}
			current = it->second;
			current_id = id;
			return true;
		}

		// Create a new preset with the given name and make it current. Returns the new ID.
		std::string add(std::string name)
		{
			for (int i = 0; i < 9999; i++) {
				FString ID;
				ID.Format("%03d", i);
				if (!ini->SectionExists(ID)) {
					ini->WriteString(ID, "Name", name.c_str());
					ini->WriteString(ID, "Scale", "25");
					ini->WriteString(ID, "Theaters", CINIExt::CurrentDocument->GetString("Map", "Theater"));
					auto preset = std::shared_ptr<TerrainGeneratorPreset>(TerrainGeneratorPreset::create(ID, ini->GetSection(ID)));
					presets[ID] = preset;
					current = preset;
					current_id = ID.ToStdString();
					save();
					return current_id;
				}
			}
			return "";
		}

		// Clone an existing preset under a new ID and make it current. Returns the new ID.
		std::string copy(std::string id)
		{
			auto it = presets.find(FString(id.c_str()));
			if (it == presets.end())
			{
				write_lua_console("terrain_generator: preset not found: " + id);
				return "";
			}
			for (int i = 0; i < 9999; i++) {
				FString ID;
				ID.Format("%03d", i);
				if (!ini->SectionExists(ID)) {
					auto preset = std::shared_ptr<TerrainGeneratorPreset>(TerrainGeneratorPreset::create(it->first, ini->GetSection(it->first)));
					preset->ID = ID;
					preset->Name = ExtraWindow::GetCloneName(preset->Name);
					presets[ID] = preset;
					current = preset;
					current_id = ID.ToStdString();
					save();
					return current_id;
				}
			}
			return "";
		}

		// Delete a preset from the ini file.
		bool remove(std::string id)
		{
			auto it = presets.find(FString(id.c_str()));
			if (it == presets.end())
			{
				write_lua_console("terrain_generator: preset not found: " + id);
				return false;
			}
			ini->DeleteSection(FString(id.c_str()));
			presets.erase(it);
			if (current_id == id)
			{
				current = nullptr;
				current_id = "";
			}
			ini->WriteToFile(GetINIPath());
			notify_window_refresh();
			return true;
		}

		// If the terrain generator window is open, ask it to reload presets from the file.
		void notify_window_refresh()
		{
			if (HWND hwnd = CTerrainGenerator::GetHandle())
			{
				::SendMessage(hwnd, 114514, 0, 0);
			}
		}

		// Write the current preset back to the ini file (rebuilds available tiles/overlay data).
		void save()
		{
			if (!current) return;
			sync();
			ini->WriteToFile(GetINIPath());
			notify_window_refresh();
		}

		// ----- preset parameters -----

		void set_name(std::string name)
		{
			if (!current) return;
			current->Name = name.c_str();
			sync();
		}

		void set_scale(int scale)
		{
			if (!current) return;
			current->Scale = scale;
			sync();
		}

		void set_theaters(std::vector<std::string> theaters)
		{
			if (!current) return;
			current->Theaters.clear();
			for (auto& t : theaters)
			{
				current->Theaters.push_back(t.c_str());
			}
			sync();
		}

		// Set a tileset group. index must be <= current group count (0-based, max 9).
		// available_indexes is a comma/space separated list of indexes relative to the tileset start.
		void set_tileset(int index, int tileset, double chance, sol::optional<std::string> available_indexes)
		{
			if (!current) return;
			if (index < 0 || index > (int)current->TileSets.size())
			{
				write_lua_console("terrain_generator: tileset index must be <= current group count (" + std::to_string(current->TileSets.size()) + ")");
				return;
			}
			TerrainGeneratorGroup group;
			group.Chance = chance;
			group.Items.push_back(STDHelpers::IntToString(tileset, "%04d"));
			ensure_tileset_indexes_size(index);
			if (available_indexes && !available_indexes->empty())
			{
				group.HasExtraIndex = true;
				current->TileSetAvailableIndexesText[index] = available_indexes->c_str();
			}
			else
			{
				group.HasExtraIndex = false;
				current->TileSetAvailableIndexesText[index] = "";
			}
			if (index == (int)current->TileSets.size())
				current->TileSets.push_back(group);
			else
				current->TileSets[index] = group;
			sync();
		}

		void remove_tileset(int index)
		{
			if (!current) return;
			if (index < 0 || index >= (int)current->TileSets.size()) return;
			current->TileSets.erase(current->TileSets.begin() + index);
			if (index < (int)current->TileSetAvailableIndexesText.size())
				current->TileSetAvailableIndexesText.erase(current->TileSetAvailableIndexesText.begin() + index);
			sync();
		}

		// Set a terrain group. items are terrain type IDs.
		void set_terrain(int index, std::vector<std::string> items, double chance)
		{
			if (!current) return;
			if (index < 0 || index > (int)current->TerrainTypes.size())
			{
				write_lua_console("terrain_generator: terrain group index must be <= current group count (" + std::to_string(current->TerrainTypes.size()) + ")");
				return;
			}
			TerrainGeneratorGroup group;
			group.Chance = chance;
			for (auto& item : items)
			{
				group.Items.push_back(item.c_str());
			}
			if (index == (int)current->TerrainTypes.size())
				current->TerrainTypes.push_back(group);
			else
				current->TerrainTypes[index] = group;
			sync();
		}

		void remove_terrain(int index)
		{
			if (!current) return;
			if (index < 0 || index >= (int)current->TerrainTypes.size()) return;
			current->TerrainTypes.erase(current->TerrainTypes.begin() + index);
			sync();
		}

		// Set an overlay group. overlays are overlay type indexes; available_data is an
		// optional comma/space separated list of allowed overlay data (image) indexes.
		void set_overlay(int index, std::vector<int> overlays, double chance, sol::optional<std::string> available_data)
		{
			if (!current) return;
			if (index < 0 || index > (int)current->Overlays.size())
			{
				write_lua_console("terrain_generator: overlay group index must be <= current group count (" + std::to_string(current->Overlays.size()) + ")");
				return;
			}
			TerrainGeneratorGroup group;
			group.Chance = chance;
			for (auto& ov : overlays)
			{
				TerrainGeneratorOverlay ovr;
				ovr.Overlay = (WORD)ov;
				group.Overlays.push_back(ovr);
			}
			ensure_overlay_data_size(index);
			if (available_data && !available_data->empty())
			{
				group.HasExtraIndex = true;
				current->OverlayAvailableDataText[index] = available_data->c_str();
			}
			else
			{
				group.HasExtraIndex = false;
				current->OverlayAvailableDataText[index] = "";
			}
			if (index == (int)current->Overlays.size())
				current->Overlays.push_back(group);
			else
				current->Overlays[index] = group;
			sync();
		}

		void remove_overlay(int index)
		{
			if (!current) return;
			if (index < 0 || index >= (int)current->Overlays.size()) return;
			current->Overlays.erase(current->Overlays.begin() + index);
			if (index < (int)current->OverlayAvailableDataText.size())
				current->OverlayAvailableDataText.erase(current->OverlayAvailableDataText.begin() + index);
			sync();
		}

		// Set a smudge group. items are smudge type IDs.
		void set_smudge(int index, std::vector<std::string> items, double chance)
		{
			if (!current) return;
			if (index < 0 || index > (int)current->Smudges.size())
			{
				write_lua_console("terrain_generator: smudge group index must be <= current group count (" + std::to_string(current->Smudges.size()) + ")");
				return;
			}
			TerrainGeneratorGroup group;
			group.Chance = chance;
			for (auto& item : items)
			{
				group.Items.push_back(item.c_str());
			}
			if (index == (int)current->Smudges.size())
				current->Smudges.push_back(group);
			else
				current->Smudges[index] = group;
			sync();
		}

		void remove_smudge(int index)
		{
			if (!current) return;
			if (index < 0 || index >= (int)current->Smudges.size()) return;
			current->Smudges.erase(current->Smudges.begin() + index);
			sync();
		}

		// Enable ramp generation. All three values must be >= 0.
		void set_ramp(int percent, int min_height, int max_height)
		{
			if (!current) return;
			current->RampPercent = std::clamp(percent, 0, 100);
			current->RampMinHeight = std::clamp(min_height, 0, 13);
			current->RampMaxHeight = std::clamp(max_height, 1, 14);
			sync();
		}

		void disable_ramp()
		{
			if (!current) return;
			current->RampPercent = -1;
			current->RampMinHeight = -1;
			current->RampMaxHeight = -1;
			sync();
		}

		void set_preserve_anchor_heights(bool preserve)
		{
			if (!current) return;
			current->bPreserveAnchorHeights = preserve;
			sync();
		}

		void set_avoid_nonmorphable_tiles(bool avoid)
		{
			if (!current) return;
			current->bAvoidNonmorphableTiles = avoid;
			sync();
		}

		// ----- apply / clear -----

		void apply(int x1, int y1, int x2, int y2)
		{
			if (!current)
			{
				write_lua_console("terrain_generator: no preset loaded");
				return;
			}
			CTerrainGenerator::ApplyPreset(current, x1, y1, x2, y2, bOverride, bIgnoreLandtypes, false, {}, false, -1);
			redraw();
		}

		void apply_selection()
		{
			if (!current)
			{
				write_lua_console("terrain_generator: no preset loaded");
				return;
			}
			if (MultiSelection::SelectedCoords.empty())
			{
				write_lua_console("terrain_generator: no multi-selection on the map");
				return;
			}
			CTerrainGenerator::ApplyPreset(current, 0, 0, 0, 0, bOverride, bIgnoreLandtypes, true, MultiSelection::SelectedCoords, false, -1);
			redraw();
		}

		// onlyClearTab: -1 = all categories; 0 = tiles, 1 = terrain types, 2 = overlays, 3 = smudges.
		void clear(int x1, int y1, int x2, int y2, sol::optional<int> onlyClearTab)
		{
			if (!current)
			{
				write_lua_console("terrain_generator: no preset loaded");
				return;
			}
			int tab = onlyClearTab ? onlyClearTab.value() : -1;
			CTerrainGenerator::ApplyPreset(current, x1, y1, x2, y2, bOverride, bIgnoreLandtypes, false, {}, true, tab);
			redraw();
		}

		// onlyClearTab: -1 = all categories; 0 = tiles, 1 = terrain types, 2 = overlays, 3 = smudges.
		void clear_selection(sol::optional<int> onlyClearTab)
		{
			if (!current)
			{
				write_lua_console("terrain_generator: no preset loaded");
				return;
			}
			if (MultiSelection::SelectedCoords.empty())
			{
				write_lua_console("terrain_generator: no multi-selection on the map");
				return;
			}
			int tab = onlyClearTab ? onlyClearTab.value() : -1;
			CTerrainGenerator::ApplyPreset(current, 0, 0, 0, 0, bOverride, bIgnoreLandtypes, true, MultiSelection::SelectedCoords, true, tab);
			redraw();
		}

		// ----- ramp anchors (global state shared with the terrain generator window) -----

		// Return all ramp anchors as an array of { x = ..., y = ..., height = ... }.
		sol::table get_anchors()
		{
			sol::table ret = CLuaConsole::Lua.create_table();
			int i = 1;
			for (const auto& a : CMapDataExt::RampGeneratorAnchors)
			{
				sol::table entry = CLuaConsole::Lua.create_table();
				entry["x"] = a.X;
				entry["y"] = a.Y;
				entry["height"] = a.Height;
				ret[i++] = entry;
			}
			return ret;
		}

		void add_anchor(int x, int y, int height)
		{
			CMapDataExt::RampGeneratorAnchors.insert({ x, y, height });
			redraw();
		}

		void remove_anchor(int x, int y)
		{
			CMapDataExt::RampGeneratorAnchors.erase({ x, y, 0 });
			redraw();
		}

		void clear_anchors()
		{
			CMapDataExt::RampGeneratorAnchors.clear();
			redraw();
		}

		// ----- query -----

		int get_scale()
		{
			return current ? current->Scale : -1;
		}

		std::vector<int> get_tileset_list()
		{
			std::vector<int> ret;
			if (!current) return ret;
			for (auto& group : current->TileSets)
			{
				ret.push_back(group.Items.empty() ? 0 : atoi(group.Items[0]));
			}
			return ret;
		}

		std::vector<double> get_tileset_chances()
		{
			std::vector<double> ret;
			if (!current) return ret;
			for (auto& group : current->TileSets)
			{
				ret.push_back(group.Chance);
			}
			return ret;
		}

		int get_ramp_percent()
		{
			return current ? current->RampPercent : -1;
		}

		int get_ramp_min_height()
		{
			return current ? current->RampMinHeight : -1;
		}

		int get_ramp_max_height()
		{
			return current ? current->RampMaxHeight : -1;
		}
	};

	static std::string input_box(std::string message)
	{
		DisableOtherWindowsScope scope(CLuaConsole::GetHandle());
		return CInputMessageBox::GetString(message.c_str(), Translations::TranslateOrDefault("LuaConsole.InputBoxTitle", "Please enter")).GetString();
	}
	
	static std::string read_input()
	{
		return ExtraWindow::GetScintillaText(CLuaConsole::hInputBox);
	}

	struct TimePoint {
		int year, month, day, hour, minute, second;
		std::chrono::system_clock::time_point time;
	};

	static TimePoint getCurrentTime() {
		auto now = std::chrono::system_clock::now();
		std::time_t now_c = std::chrono::system_clock::to_time_t(now);
		std::tm local_time = *std::localtime(&now_c);

		return TimePoint{
			local_time.tm_year + 1900,
			local_time.tm_mon + 1,
			local_time.tm_mday,
			local_time.tm_hour,
			local_time.tm_min,
			local_time.tm_sec,
			now
		};
	}

	static std::string formatTime(const TimePoint& time) {
		std::ostringstream oss;
		oss << std::setfill('0')
			<< time.year << "-"
			<< std::setw(2) << time.month << "-"
			<< std::setw(2) << time.day << " "
			<< std::setw(2) << time.hour << ":"
			<< std::setw(2) << time.minute << ":"
			<< std::setw(2) << time.second;
		return oss.str();
	}

	static std::string formatTimeInterval(std::chrono::seconds interval) {
		int hours = interval.count() / 3600;
		int minutes = (interval.count() % 3600) / 60;
		int seconds = interval.count() % 60;

		std::ostringstream oss;
		if (hours > 0) {
			oss << hours << "h ";
		}
		oss << minutes << "m " << seconds << "s";
		return oss.str();
	}

	static std::vector<std::string> split_string(std::string s, std::string delimiter = ",") {
		char deli = delimiter[0];
		std::vector<std::string> tokens;
		std::stringstream ss(s);
		std::string token;
		while (getline(ss, token, deli)) {
			tokens.push_back(token);
		}
		return tokens;
	}

	class infantry
	{
	public:
		infantry(std::string house, std::string type, int y, int x)
			: House(house), TypeID(type), X(x), Y(y) 
		{
			SubCell = "-1";
			Status = ExtConfigs::DefaultInfantryProperty.Status;
			Tag = ExtConfigs::DefaultInfantryProperty.Tag;
			Facing = ExtConfigs::DefaultInfantryProperty.Facing;
			VeterancyPercentage = ExtConfigs::DefaultInfantryProperty.VeterancyPercentage;
			Group = ExtConfigs::DefaultInfantryProperty.Group;
			IsAboveGround = ExtConfigs::DefaultInfantryProperty.IsAboveGround;
			AutoNORecruitType = ExtConfigs::DefaultInfantryProperty.AutoNORecruitType;
			AutoYESRecruitType = ExtConfigs::DefaultInfantryProperty.AutoYESRecruitType;
			Health = ExtConfigs::DefaultInfantryProperty.Health;
		}
		std::string House;
		std::string TypeID;
		std::string Health;
		int Y;
		int X;
		std::string SubCell;
		std::string Status;
		std::string Facing;
		std::string Tag;
		std::string VeterancyPercentage;
		std::string Group;
		std::string IsAboveGround;
		std::string AutoNORecruitType;
		std::string AutoYESRecruitType;
		bool operator==(const infantry& another)
		{
			return House == another.House &&
				TypeID == another.TypeID &&
				Health == another.Health &&
				X == another.X &&
				Y == another.Y &&
				SubCell == another.SubCell &&
				Status == another.Status &&
				Facing == another.Facing &&
				Tag == another.Tag &&
				VeterancyPercentage == another.VeterancyPercentage &&
				Group == another.Group &&
				IsAboveGround == another.IsAboveGround &&
				AutoNORecruitType == another.AutoNORecruitType &&
				AutoYESRecruitType == another.AutoYESRecruitType;
		};
		void place() const
		{
			if (!CMapData::Instance->IsCoordInMap(X, Y))
				return;
			CInfantryData inf;
			inf.House = this->House.c_str();
			inf.TypeID = this->TypeID.c_str();
			inf.Health = this->Health.c_str();
			inf.Y.Format("%d", this->Y);
			inf.X.Format("%d", this->X);
			inf.SubCell = this->SubCell.c_str();
			inf.Status = this->Status.c_str();
			inf.Facing = this->Facing.c_str();
			inf.Tag = this->Tag.c_str();
			inf.VeterancyPercentage = this->VeterancyPercentage.c_str();
			inf.Group = this->Group.c_str();
			inf.IsAboveGround = this->IsAboveGround.c_str();
			inf.AutoNORecruitType = this->AutoNORecruitType.c_str();
			inf.AutoYESRecruitType = this->AutoYESRecruitType.c_str();
			CMapData::Instance->SetInfantryData(&inf, nullptr, nullptr, 0, -1);
			CLuaConsole::needRedraw = true;
		}
		static infantry convert(CInfantryData& obj)
		{
			infantry ret{ "","" ,0 ,0 };
			ret.House = obj.House.GetString();
			ret.TypeID = obj.TypeID.GetString();
			ret.Health = obj.Health.GetString();
			ret.Y = atoi(obj.Y);
			ret.X = atoi(obj.X);
			ret.SubCell = obj.SubCell.GetString();
			ret.Status = obj.Status.GetString();
			ret.Facing = obj.Facing.GetString();
			ret.Tag = obj.Tag.GetString();
			ret.VeterancyPercentage = obj.VeterancyPercentage.GetString();
			ret.Group = obj.Group.GetString();
			ret.IsAboveGround = obj.IsAboveGround.GetString();
			ret.AutoNORecruitType = obj.AutoNORecruitType.GetString();
			ret.AutoYESRecruitType = obj.AutoYESRecruitType.GetString();
			return ret;
		}
		void remove() const
		{
			for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Infantry"); ++i)
			{
				CInfantryData obj;
				CMapData::Instance->GetInfantryData(i, obj);
				if (*this == convert(obj))
				{
					//CINIExt::CurrentDocument->DeleteKey("Infantry", CINIExt::CurrentDocument->GetKeyAt("Infantry", i));
					CMapData::Instance->DeleteInfantryData(i);
					CLuaConsole::needRedraw = true;
					CLuaConsole::updateInfantry = true;
					CLuaConsole::updateMinimap = true;
					break;
				}
			}
		}
	};
	
	class unit
	{
	public:
		unit(std::string house, std::string type, int y, int x)
			: House(house), TypeID(type), X(x), Y(y) 
		{
			Facing = ExtConfigs::DefaultUnitProperty.Facing;
			Health = ExtConfigs::DefaultUnitProperty.Health;
			Status = ExtConfigs::DefaultUnitProperty.Status;
			Tag = ExtConfigs::DefaultUnitProperty.Tag;
			VeterancyPercentage = ExtConfigs::DefaultUnitProperty.VeterancyPercentage;
			Group = ExtConfigs::DefaultUnitProperty.Group;
			IsAboveGround = ExtConfigs::DefaultUnitProperty.IsAboveGround;
			FollowsIndex = ExtConfigs::DefaultUnitProperty.FollowsIndex;
			AutoNORecruitType = ExtConfigs::DefaultUnitProperty.AutoNORecruitType;
			AutoYESRecruitType = ExtConfigs::DefaultUnitProperty.AutoYESRecruitType;
		}
		std::string House;
		std::string TypeID;
		std::string Health;
		int Y;
		int X;
		std::string FollowsIndex;
		std::string Status;
		std::string Facing;
		std::string Tag;
		std::string VeterancyPercentage;
		std::string Group;
		std::string IsAboveGround;
		std::string AutoNORecruitType;
		std::string AutoYESRecruitType;

		bool operator==(const unit& another)
		{
			return House == another.House &&
				TypeID == another.TypeID &&
				Health == another.Health &&
				X == another.X &&
				Y == another.Y &&
				FollowsIndex == another.FollowsIndex &&
				Status == another.Status &&
				Facing == another.Facing &&
				Tag == another.Tag &&
				VeterancyPercentage == another.VeterancyPercentage &&
				Group == another.Group &&
				IsAboveGround == another.IsAboveGround &&
				AutoNORecruitType == another.AutoNORecruitType &&
				AutoYESRecruitType == another.AutoYESRecruitType;
		};
		void place() const
		{
			if (!CMapData::Instance->IsCoordInMap(this->X, this->Y))
				return;
			CUnitData unit;
			unit.House = this->House.c_str();
			unit.TypeID = this->TypeID.c_str();
			unit.Health = this->Health.c_str();
			unit.Y.Format("%d", this->Y);
			unit.X.Format("%d", this->X);
			unit.FollowsIndex = this->FollowsIndex.c_str();
			unit.Status = this->Status.c_str();
			unit.Facing = this->Facing.c_str();
			unit.Tag = this->Tag.c_str();
			unit.VeterancyPercentage = this->VeterancyPercentage.c_str();
			unit.Group = this->Group.c_str();
			unit.IsAboveGround = this->IsAboveGround.c_str();
			unit.AutoNORecruitType = this->AutoNORecruitType.c_str();
			unit.AutoYESRecruitType = this->AutoYESRecruitType.c_str();
			CMapData::Instance->SetUnitData(&unit, nullptr, nullptr, 0, "");
			CLuaConsole::needRedraw = true;
		}
		static unit convert(CUnitData& obj)
		{
			unit ret{ "","" ,0 ,0 };
			ret.House = obj.House.GetString();
			ret.TypeID = obj.TypeID.GetString();
			ret.Health = obj.Health.GetString();
			ret.Y = atoi(obj.Y);
			ret.X = atoi(obj.X);
			ret.FollowsIndex = obj.FollowsIndex.GetString();
			ret.Status = obj.Status.GetString();
			ret.Facing = obj.Facing.GetString();
			ret.Tag = obj.Tag.GetString();
			ret.VeterancyPercentage = obj.VeterancyPercentage.GetString();
			ret.Group = obj.Group.GetString();
			ret.IsAboveGround = obj.IsAboveGround.GetString();
			ret.AutoNORecruitType = obj.AutoNORecruitType.GetString();
			ret.AutoYESRecruitType = obj.AutoYESRecruitType.GetString();
			return ret;
		}
		void remove() const
		{
			for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Units"); ++i)
			{
				CUnitData obj;
				CMapData::Instance->GetUnitData(i, obj);
				if (*this == convert(obj))
				{
					CINIExt::CurrentDocument->DeleteKey("Units", CINIExt::CurrentDocument->GetKeyAt("Units", i));
					CLuaConsole::needRedraw = true;
					CLuaConsole::updateUnit = true;
					CLuaConsole::updateMinimap = true;
					break;
				}
			}
		}
	};
	
	class aircraft
	{
	public:
		aircraft(std::string house, std::string type, int y, int x)
			: House(house), TypeID(type), X(x), Y(y) 
		{
			Facing = ExtConfigs::DefaultAircraftProperty.Facing;
			Health = ExtConfigs::DefaultAircraftProperty.Health;
			Status = ExtConfigs::DefaultAircraftProperty.Status;
			Tag = ExtConfigs::DefaultAircraftProperty.Tag;
			VeterancyPercentage = ExtConfigs::DefaultAircraftProperty.VeterancyPercentage;
			Group = ExtConfigs::DefaultAircraftProperty.Group;
			AutoNORecruitType = ExtConfigs::DefaultAircraftProperty.AutoNORecruitType;
			AutoYESRecruitType = ExtConfigs::DefaultAircraftProperty.AutoYESRecruitType;
		}
		std::string House;
		std::string TypeID;
		std::string Health;
		int Y;
		int X;
		std::string Status;
		std::string Facing;
		std::string Tag;
		std::string VeterancyPercentage;
		std::string Group;
		std::string AutoNORecruitType;
		std::string AutoYESRecruitType;

		bool operator==(const aircraft& another)
		{
			return House == another.House &&
				TypeID == another.TypeID &&
				Health == another.Health &&
				X == another.X &&
				Y == another.Y &&
				Status == another.Status &&
				Facing == another.Facing &&
				Tag == another.Tag &&
				VeterancyPercentage == another.VeterancyPercentage &&
				Group == another.Group &&
				AutoNORecruitType == another.AutoNORecruitType &&
				AutoYESRecruitType == another.AutoYESRecruitType;
		};
		void place() const
		{
			if (!CMapData::Instance->IsCoordInMap(this->X, this->Y))
				return;
			CAircraftData air;
			air.House = this->House.c_str();
			air.TypeID = this->TypeID.c_str();
			air.Health = this->Health.c_str();
			air.Y.Format("%d", this->Y);
			air.X.Format("%d", this->X);
			air.Status = this->Status.c_str();
			air.Facing = this->Facing.c_str();
			air.Tag = this->Tag.c_str();
			air.VeterancyPercentage = this->VeterancyPercentage.c_str();
			air.Group = this->Group.c_str();
			air.AutoNORecruitType = this->AutoNORecruitType.c_str();
			air.AutoYESRecruitType = this->AutoYESRecruitType.c_str();
			CMapData::Instance->SetAircraftData(&air, nullptr, nullptr, 0, "");
			CLuaConsole::needRedraw = true;
		}
		static aircraft convert(CAircraftData& obj)
		{
			aircraft ret{ "","" ,0 ,0 };
			ret.House = obj.House.GetString();
			ret.TypeID = obj.TypeID.GetString();
			ret.Health = obj.Health.GetString();
			ret.Y = atoi(obj.Y);
			ret.X = atoi(obj.X);
			ret.Status = obj.Status.GetString();
			ret.Facing = obj.Facing.GetString();
			ret.Tag = obj.Tag.GetString();
			ret.VeterancyPercentage = obj.VeterancyPercentage.GetString();
			ret.Group = obj.Group.GetString();
			ret.AutoNORecruitType = obj.AutoNORecruitType.GetString();
			ret.AutoYESRecruitType = obj.AutoYESRecruitType.GetString();
			return ret;
		}
		void remove() const
		{
			for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Aircraft"); ++i)
			{
				CAircraftData obj;
				CMapData::Instance->GetAircraftData(i, obj);
				if (*this == convert(obj))
				{
					CINIExt::CurrentDocument->DeleteKey("Aircraft", CINIExt::CurrentDocument->GetKeyAt("Aircraft", i));
					CLuaConsole::needRedraw = true;
					CLuaConsole::updateAircraft = true;
					CLuaConsole::updateMinimap = true;
					break;
				}
			}
		}
	};
	
	class building
	{
	public:
		building(std::string house, std::string type, int y, int x)
			: House(house), TypeID(type), X(x), Y(y) 
		{
			auto defaultFacing = Variables::RulesMap.TryGetString(type.c_str(), "FA2DefaultFacing");
			Facing = defaultFacing ? *defaultFacing : ExtConfigs::DefaultBuildingProperty.Facing;
			Health = ExtConfigs::DefaultBuildingProperty.Health;
			Tag = ExtConfigs::DefaultBuildingProperty.Tag;
			AISellable = ExtConfigs::DefaultBuildingProperty.AISellable;
			AIRebuildable = ExtConfigs::DefaultBuildingProperty.AIRebuildable;
			PoweredOn = ExtConfigs::DefaultBuildingProperty.PoweredOn;
			Upgrades = ExtConfigs::DefaultBuildingProperty.Upgrades;
			SpotLight = ExtConfigs::DefaultBuildingProperty.SpotLight;
			Upgrade1 = ExtConfigs::DefaultBuildingProperty.Upgrade1;
			Upgrade2 = ExtConfigs::DefaultBuildingProperty.Upgrade2;
			Upgrade3 = ExtConfigs::DefaultBuildingProperty.Upgrade3;
			AIRepairable = ExtConfigs::DefaultBuildingProperty.AIRepairable;
			Nominal = ExtConfigs::DefaultBuildingProperty.Nominal;
		}
		std::string House;
		std::string TypeID;
		std::string Health;
		int Y;
		int X;
		std::string Facing;
		std::string Tag;
		std::string AISellable;
		std::string AIRebuildable;
		std::string PoweredOn;
		std::string Upgrades;
		std::string SpotLight;
		std::string Upgrade1;
		std::string Upgrade2;
		std::string Upgrade3;
		std::string AIRepairable;
		std::string Nominal;

		bool operator==(const building& another)
		{
			return House == another.House &&
				TypeID == another.TypeID &&
				Health == another.Health &&
				Y == another.Y &&
				X == another.X &&
				Facing == another.Facing &&
				Tag == another.Tag &&
				AISellable == another.AISellable &&
				AIRebuildable == another.AIRebuildable &&
				PoweredOn == another.PoweredOn &&
				Upgrades == another.Upgrades &&
				SpotLight == another.SpotLight &&
				Upgrade1 == another.Upgrade1 &&
				Upgrade2 == another.Upgrade2 &&
				Upgrade3 == another.Upgrade3 &&
				AIRepairable == another.AIRepairable;
		};
		void place() const
		{
			if (!CMapData::Instance->IsCoordInMap(this->X, this->Y))
				return;

			ppmfc::CString id = CINI::GetAvailableKey("Structures");

			FString value;
			value.Format("%s,%s,%s,%d,%d,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s", 
				this->House, this->TypeID, this->Health, this->Y, this->X,
				this->Facing, this->Tag, this->AISellable, this->AIRebuildable,
				this->PoweredOn, this->Upgrades, this->SpotLight, this->Upgrade1,
				this->Upgrade2, this->Upgrade3, this->AIRepairable, this->Nominal);
				
			CINIExt::CurrentDocument->WriteString("Structures", id, value);
			CLuaConsole::needRedraw = true;
			CLuaConsole::updateBuilding = true;
		}
		void place_node(bool deleteBuilding = false) const
		{
			if (CMapData::Instance->IsMultiOnly())
				return;
			if (this->X == -1 || this->Y == -1)
				return;
			auto cell = CMapData::Instance->TryGetCellAt(this->X, this->Y);
			if (auto pHouse = CINIExt::CurrentDocument->GetSection(this->House.c_str()))
			{
				for (int i = 0; i < 1000; ++i)
				{
					FString key;
					key.Format("%03d", i);
					if (!CINIExt::CurrentDocument->KeyExists(this->House.c_str(), key))
					{
						FString count;
						FString value;
						count.Format("%d", i + 1);
						value.Format("%s,%d,%d", this->TypeID, this->Y, this->X);
						CINIExt::CurrentDocument->WriteString(this->House.c_str(), "NodeCount", count);
						CINIExt::CurrentDocument->WriteString(this->House.c_str(), key, value);
						CLuaConsole::updateNode = true;
						CLuaConsole::needRedraw = true;
						if (deleteBuilding && cell->Structure > -1)
						{
							remove();
						}
						break;
					}
				}
			}

		}
		void remove() const
		{
			for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Structures"); ++i)
			{
				CBuildingData obj;
				CMapDataExt::GetBuildingDataByIniID(i, obj);
				if (*this == convert(obj))
				{
					CINIExt::CurrentDocument->DeleteKey("Structures", CINIExt::CurrentDocument->GetKeyAt("Structures", i));
					CLuaConsole::needRedraw = true;
					CLuaConsole::updateBuilding = true;
					CLuaConsole::updateMinimap = true;
					break;
				}
			}
		}
		static building convert(CBuildingData& obj)
		{
			building ret{ "","" ,0 ,0 };
			ret.House = obj.House.GetString();
			ret.TypeID = obj.TypeID.GetString();
			ret.Health = obj.Health.GetString();
			ret.Y = atoi(obj.Y);
			ret.X = atoi(obj.X);
			ret.Facing = obj.Facing.GetString();
			ret.Tag = obj.Tag.GetString();
			ret.AISellable = obj.AISellable.GetString();
			ret.AIRebuildable = obj.AIRebuildable.GetString();
			ret.PoweredOn = obj.PoweredOn.GetString();
			ret.Upgrades = obj.Upgrades.GetString();
			ret.SpotLight = obj.SpotLight.GetString();
			ret.Upgrade1 = obj.Upgrade1.GetString();
			ret.Upgrade2 = obj.Upgrade2.GetString();
			ret.Upgrade3 = obj.Upgrade3.GetString();
			ret.AIRepairable = obj.AIRepairable.GetString();
			ret.Nominal = obj.Nominal.GetString();
			return ret;
		}
		CBuildingData convert() const
		{
			CBuildingData ret;
			ret.House = House.c_str();
			ret.TypeID = TypeID.c_str();
			ret.Health = Health.c_str();
			ret.Y.Format("%d", Y);
			ret.X.Format("%d", X);
			ret.Facing = Facing.c_str();
			ret.Tag = Tag.c_str();
			ret.AISellable = AISellable.c_str();
			ret.AIRebuildable = AIRebuildable.c_str();
			ret.PoweredOn = PoweredOn.c_str();
			ret.Upgrades = Upgrades.c_str();
			ret.SpotLight = SpotLight.c_str();
			ret.Upgrade1 = Upgrade1.c_str();
			ret.Upgrade2 = Upgrade2.c_str();
			ret.Upgrade3 = Upgrade3.c_str();
			ret.AIRepairable = AIRepairable.c_str();
			ret.Nominal = Nominal.c_str();
			return ret;
		}
	};

	class cell
	{
	public:
		bool IsHidden() const
		{
			return (CMapDataExt::IsHiddenCell(CMapData::Instance->GetCellAt(X, Y)));
		}
		bool IsMultiSelected() const
		{
			return MultiSelection::IsSelected(X, Y);
		}

		void apply() const
		{
			// X/Y come from the script; GetCoordIndex() turns an out-of-range pair into a
			// negative index, which then walks off both arrays.
			if (!CMapDataExt::IsCoordInFullMap(this->X, this->Y))
				return;

			int pos = CMapData::Instance->GetCoordIndex(this->X, this->Y);
			auto pCell = CMapData::Instance->GetCellAt(pos);
			auto& pCellExt = CMapDataExt::CellDataExts[pos];
			//pCell->Unit = this->Unit;
			//pCell->Infantry[0] = this->Infantry[0];
			//pCell->Infantry[1] = this->Infantry[1];
			//pCell->Infantry[2] = this->Infantry[2];
			//pCell->Aircraft = this->Aircraft;
			//pCell->Structure = this->Structure;
			//pCell->TypeListIndex = this->TypeListIndex;
			//pCell->Terrain = this->Terrain;
			//pCell->TerrainType = this->TerrainType;
			//pCell->Smudge = this->Smudge;
			//pCell->SmudgeType = this->SmudgeType;
			//pCell->Waypoint = this->Waypoint;
			//pCell->BaseNode.BuildingID = this->BuildingID;
			//pCell->BaseNode.BasenodeID = this->BasenodeID;
			//pCell->BaseNode.House = this->House.c_str();
			if (pCellExt.NewOverlay != this->Overlay || pCell->OverlayData != this->OverlayData)
			{
				int olyPos = this->Y + this->X * CMapDataExt::X_PLUS_Y_LIMIT;
				if (olyPos < CMapDataExt::X_PLUS_Y_LIMIT * CMapDataExt::X_PLUS_Y_LIMIT)
				{
					CMapDataExt::NewOverlay[olyPos] = this->Overlay ;
					CMapDataExt::NewOverlayData[olyPos] = this->OverlayData;
				}
				CLuaConsole::recalculateOre = true;
			}
			pCell->Overlay = this->Overlay > 0xff ? 0xff : this->Overlay;
			pCellExt.NewOverlay = this->Overlay;
			pCell->OverlayData = this->OverlayData;
			pCell->TileIndex = this->TileIndex;
			//pCell->TileIndexHiPart = this->TileIndexHiPart;
			pCell->TileSubIndex = this->TileSubIndex;
			pCell->Height = this->Height;
			//pCell->IceGrowth = this->IceGrowth;
			//pCell->CellTag = this->CellTag;
			//pCell->Tube = this->Tube;
			//pCell->TubeDataIndex = this->TubeDataIndex;
			//pCell->StatusFlag = this->StatusFlag;
			//pCell->Flag.NotAValidCell = this->NotAValidCell;
			pCell->Flag.IsHiddenCell = this->IsHiddenCell;
			//pCell->Flag.RedrawTerrain = this->RedrawTerrain;
			//pCell->Flag.CliffHack = this->CliffHack;
			//pCell->Flag.AltIndex = this->AltIndex;
			CMapData::Instance->UpdateMapPreviewAt(this->X, this->Y);
			CLuaConsole::needRedraw = true;
		}

		short X;
		short Y;
		short Unit;
		short Infantry_1;
		short Infantry_2;
		short Infantry_3;
		short Aircraft;
		short Structure;
		short TypeListIndex;
		short Terrain;
		int TerrainType;
		short Smudge;
		int SmudgeType;
		short Waypoint;

		int BuildingID;
		int BasenodeID;
		std::string House;

		unsigned short Overlay;
		unsigned char OverlayData;
		unsigned short TileIndex;
		unsigned short TileIndexHiPart;
		unsigned char TileSubIndex;
		unsigned char Height;
		unsigned char IceGrowth;
		short CellTag;
		short Tube;
		unsigned char TubeDataIndex;
		unsigned char StatusFlag;
		bool NotAValidCell;
		bool IsHiddenCell;
		bool RedrawTerrain;
		bool CliffHack;
		char AltIndex;
	};

	class tile 
	{
	public:
		bool Valid = false;
		short TileIndex;
		short TileSubIndex;
		short Height;
		short AltCount;
		short RelativeX;
		short RelativeY;

		short TileSet;
		short RampType;
		std::string LandType;

		static tile get_tile_block(int tileIdx, int tileSubIdx)
		{
			tile ret{};
			tileIdx = CMapDataExt::GetSafeTileIndex(tileIdx);
			ret.TileIndex = tileIdx;
			ret.TileSubIndex = tileSubIdx;
			if (tileIdx > CMapDataExt::TileDataCount)
				return ret;
			const auto& tileData = CMapDataExt::TileData[tileIdx];
			ret.AltCount = tileData.AltTypeCount;
			if (tileSubIdx > tileData.TileBlockCount)
				return ret;
			const auto& tileBlock = tileData.TileBlockDatas[tileSubIdx];
			if (tileBlock.ImageData == NULL)
				return ret;
			ret.Height = tileBlock.Height;
			ret.RelativeY = tileSubIdx % tileData.Width;
			ret.RelativeX = tileSubIdx / tileData.Width;
			ret.TileSet = tileData.TileSet;
			ret.RampType = tileBlock.RampType;

			if (tileBlock.TerrainType == 0x0)
				ret.LandType = "clear";
			else if (tileBlock.TerrainType == 0xd)
				ret.LandType = "clear";
			else if (tileBlock.TerrainType == 0xb)
				ret.LandType = "road";
			else if (tileBlock.TerrainType == 0xc)
				ret.LandType = "road";
			else if (tileBlock.TerrainType == 0x9)
				ret.LandType = "water";
			else if (tileBlock.TerrainType == 0x7)
				ret.LandType = "rock";
			else if (tileBlock.TerrainType == 0x8)
				ret.LandType = "rock";
			else if (tileBlock.TerrainType == 0xf)
				ret.LandType = "rock";
			else if (tileBlock.TerrainType == 0xa)
				ret.LandType = "beach";
			else if (tileBlock.TerrainType == 0xe)
				ret.LandType = "rough";
			else if (tileBlock.TerrainType == 0x1)
				ret.LandType = "ice";
			else if (tileBlock.TerrainType == 0x2)
				ret.LandType = "ice";
			else if (tileBlock.TerrainType == 0x3)
				ret.LandType = "ice";
			else if (tileBlock.TerrainType == 0x4)
				ret.LandType = "ice";
			else if (tileBlock.TerrainType == 0x6)
				ret.LandType = "railroad";
			else if (tileBlock.TerrainType == 0x5)
				ret.LandType = "tunnel";

			ret.Valid = true;
			return ret;
		}
		static std::vector<tile> get_whole_tile(int tileIdx)
		{
			std::vector<tile> ret;
			if (tileIdx > CMapDataExt::TileDataCount)
				return ret;
			const auto& tileData = CMapDataExt::TileData[tileIdx];
			for (int i = 0; i < tileData.Width * tileData.Height; ++i)
			{
				auto&& t = get_tile_block(tileIdx, i);
				if (t.Valid)
				{
					ret.push_back(t);
				}
			}
			return ret;
		}
	};

	class snapshot
	{
	public:
		TimePoint savedTime;
		std::string fileName;
		FMap<FMap<FString>> INI;
		std::vector<unsigned short> Overlay;
		std::vector<unsigned char> OverlayData;
		std::vector<CellData> CellDatas;
	};
	static std::map<int, snapshot> snapshots;

	static std::string GetAvailableIndex(EIndexType type)
	{
		if (!ExtConfigs::UseSeparateIndexing)
			type = EIndexType::Generic;

		auto v = VEHGuard(false);
		auto& ini = CINIExt::CurrentDocument;
		const int initNumber = 1000000;

		const char* suffix = "";
		switch (type) {
		case EIndexType::Trigger:   suffix = "TR"; break;
		case EIndexType::Tag:       suffix = "TG"; break;
		case EIndexType::Script:    suffix = "SC"; break;
		case EIndexType::Team:      suffix = "TM"; break;
		case EIndexType::TaskForce: suffix = "TF"; break;
		case EIndexType::AITrigger: suffix = "AT"; break;
		default: break;
		}

		struct SectionInfo { const char* name; bool idIsKey; };
		const std::vector<SectionInfo> allSections = {
			{"ScriptTypes", false}, {"TaskForces", false}, {"TeamTypes", false},
			{"Triggers", true},     {"Events", true},     {"Tags", true},
			{"Actions", true},      {"AITriggerTypes", true}
		};

		std::unordered_set<std::string> usedIDs;
		int maxID = 0;

		auto extractNumber = [suffix](const std::string& id) -> int {
			if (suffix && *suffix) {
				size_t dash = id.find('-');
				if (dash != std::string::npos) {
					if (id.substr(dash + 1) != suffix)
						return -1;
					try { return std::stoi(id.substr(0, dash)); }
					catch (...) { return -1; }
				}
			}
			else {
				if (id.find('-') == std::string::npos) {
					try { return std::stoi(id); }
					catch (...) { return -1; }
				}
			}
			return -1;
		};

		for (const auto& sec : allSections) {
			if (auto pSection = ini->GetSection(sec.name)) {
				for (const auto& [k, v] : pSection->GetEntities()) {
					std::string id = sec.idIsKey ? k.GetString() : v.GetString();
					usedIDs.insert(id);
					int val = extractNumber(id);
					if (val >= 0) maxID = std::max(maxID, val);
				}
			}
			for (const auto& [section, _] : ini->Dict) {
				usedIDs.insert(section.GetString());
			}
		}

		if (ExtConfigs::UseSequentialIndexing) {
			for (auto& id : UsedINIIndices)
			{
				int val = extractNumber(id);
				if (val >= 0) maxID = std::max(maxID, val);
			}

			int nextID = (maxID >= initNumber) ? maxID + 1 : initNumber;
			char idBuffer[9];
			while (true) {
				std::sprintf(idBuffer, "%08d", nextID);
				std::string fullID = idBuffer;
				if (suffix && *suffix) {
					fullID += "-";
					fullID += suffix;
				}
				if (usedIDs.find(fullID) == usedIDs.end()) {
					return fullID.c_str();
				}
				++nextID;
			}
		}

		int candidate = initNumber;
		char idBuffer[9];
		while (true) {
			std::sprintf(idBuffer, "%08d", candidate);
			std::string fullID = idBuffer;
			if (suffix && *suffix) {
				fullID += "-";
				fullID += suffix;
			}
			if (usedIDs.find(fullID) == usedIDs.end() 
				&& UsedINIIndices.find(fullID) == UsedINIIndices.end()
				&& !ini->SectionExists(fullID.c_str())) {
				return fullID.c_str();
			}
			++candidate;
		}

		return "";
	}

	struct tag
	{
		std::string ID;
		std::string Name;
		std::string RepeatType;
	};

	class trigger
	{
	public:
		std::string ID;
		std::string Name;
		std::string House;
		std::vector<tag> Tags;
		std::string AttachedTrigger;
		std::string Obsolete;
		bool Disabled;
		bool EasyEnabled;
		bool MediumEnabled;
		bool HardEnabled;
		std::vector<std::string> Events;
		std::vector<std::string> Actions;

		trigger()
		{
			CLuaConsole::Lua.collect_garbage();
			ID = GetAvailableIndex(EIndexType::Trigger);
			Name = "New Trigger";
			House = "Neutral";
			AttachedTrigger = "<none>";
			Obsolete = "0";
			Disabled = false;
			EasyEnabled = true;
			MediumEnabled = true;
			HardEnabled = true;
			UsedINIIndices.insert(ID);
		}
		trigger(std::string id)
			: ID(id)
		{
			Name = "New Trigger";
			House = "Neutral";
			AttachedTrigger = "<none>";
			Obsolete = "0";
			Disabled = false;
			EasyEnabled = true;
			MediumEnabled = true;
			HardEnabled = true;
			UsedINIIndices.insert(id);
		}
		~trigger() {
			release_id();
		}
		void add_tag(std::string id, std::string name, int repeat)
		{
			if (id == "")
				id = GetAvailableIndex(EIndexType::Tag);
			if (name == "")
				name = Name + " 1";
			auto& tag = Tags.emplace_back();
			tag.ID = id;
			tag.Name = name;
			tag.RepeatType = repeat == 2 ? "2" : repeat == 1 ? "1" : "0";
			UsedINIIndices.insert(id);
		}
		void add_event(std::string value, int index = 0)
		{
			auto&& splits = split_string(value);
			if (splits.size() < 3 || splits.size() > 4 || (splits.size() == 4 && splits[1] != "2"))
			{
				write_lua_console("Ill-formed event " + value);
				return;
			}
		
			const int size = static_cast<int>(Events.size());
		
			if (index == 0)
			{
				Events.push_back(value);
			}
			else if (index >= 1 && index <= size + 1)
			{
				Events.insert(Events.begin() + (index - 1), value);
			}
			else
			{
				write_lua_console(
					"Event index out of range: " + std::to_string(index) +
					" (valid: 1-" + std::to_string(size + 1) + ", or 0 for append)"
				);
				Events.push_back(value);
			}
		}	
		void add_action(std::string value, int index = 0)
		{
			auto&& splits = split_string(value);
			if (splits.size() != 8)
			{
				write_lua_console("Ill-formed action " + value);
				return;
			}
		
			const int size = static_cast<int>(Actions.size());
		
			if (index == 0)
			{
				Actions.push_back(value);
			}
			else if (index >= 1 && index <= size + 1)
			{
				Actions.insert(Actions.begin() + (index - 1), value);
			}
			else
			{
				write_lua_console(
					"Action index out of range: " + std::to_string(index) +
					" (valid: 1-" + std::to_string(size + 1) + ", or 0 for append)"
				);
				Actions.push_back(value);
			}
		}
		void replace_event(std::string value, int index)
		{
			auto&& splits = split_string(value);
			if (splits.size() < 3 || splits.size() > 4 || (splits.size() == 4 && splits[1] != "2"))
			{
				write_lua_console("Ill-formed event " + value);
				return;
			}

			const int size = static_cast<int>(Events.size());

			if (index >= 1 && index <= size)
			{
				Events[index - 1] = value;
			}
			else
			{
				write_lua_console(
					"Event index out of range: " + std::to_string(index) +
					" (valid: 1-" + std::to_string(size) + ")"
				);
			}
		}
		void replace_action(std::string value, int index)
		{
			auto&& splits = split_string(value);
			if (splits.size() != 8)
			{
				write_lua_console("Ill-formed action " + value);
				return;
			}

			const int size = static_cast<int>(Actions.size());

			if (index >= 1 && index <= size)
			{
				Actions[index - 1] = value;
			}
			else
			{
				write_lua_console(
					"Action index out of range: " + std::to_string(index) +
					" (valid: 1-" + std::to_string(size) + ")"
				);
			}
		}
		void delete_tag(int index, bool removeIni)
		{
			index--;
			if (0 <= index && index < Tags.size())
			{
				if (removeIni)
					CINIExt::CurrentDocument->DeleteKey("Tags", Tags[index].ID.c_str());
				UsedINIIndices.erase(Tags[index].ID);
				Tags.erase(Tags.begin() + index);
			}
		}		
		void delete_tags(bool removeIni)
		{
			for (int i = 0; i < Tags.size(); ++i)
			{
				if (removeIni)
					CINIExt::CurrentDocument->DeleteKey("Tags", Tags[i].ID.c_str());
				UsedINIIndices.erase(Tags[i].ID);
			}
			Tags.clear();
		}
		void delete_event(int index)
		{
			index--;
			if (0 <= index && index < Events.size())
				Events.erase(Events.begin() + index);
		}
		void delete_action(int index)
		{
			index--;
			if (0 <= index && index < Actions.size())
				Actions.erase(Actions.begin() + index);
		}
		void change_id(std::string id)
		{
			UsedINIIndices.erase(ID);
			UsedINIIndices.insert(id);
			ID = id;
		}
		std::string get_event_type(int eventIdx, int paramIdx)
		{
			const int size = static_cast<int>(Events.size());
			if (eventIdx >= 1 && eventIdx <= size)
			{
				auto eventInfo = Events[eventIdx - 1];
				auto atoms = split_string(eventInfo);
				while (atoms.size() < 4)
				{
					atoms.push_back("");
				}

				auto& eventStr = atoms[0];
				auto eventNum = atoi(eventStr.c_str());
				const int size_p = 4;
				if (paramIdx >= 1 && paramIdx <= size_p - 1)
				{
					auto& target_param = atoms[paramIdx];
					FString param_type;
					auto& params = CNewTrigger::EventParamAffectedParams;
					for (const auto& param : params)
					{
						if (param.Index == eventNum)
						{
							int AffectedParam = param.AffectedParam;
							int SourceParam = param.SourceParam;
							if (atoms[1] == "2")
							{
								AffectedParam++;
								SourceParam++;
							}
							if (AffectedParam == paramIdx - 1)
							{
								if (SourceParam >= 0 && SourceParam <= 2)
								{
									auto sourceStr = atoms[SourceParam + 1];
									auto itr = param.ParamMap.find(sourceStr);
									if (itr != param.ParamMap.end())
										param_type = itr->second;
								}
							}
						}
					}
					
					auto& fadata = CINI::FAData();
					if (param_type.IsEmpty())
					{
						auto eventInfos = FString::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("EventsRA2"), eventStr.c_str(), "MISSING,0,0,0,0,MISSING,0,1,0"), 8);
						FString paramType[2];
						paramType[0] = eventInfos[1];
						paramType[1] = eventInfos[2];
						if (atoms[1] == "2")
						{
							if (paramIdx >= 2 && paramIdx <= 3)
							{
								param_type = paramType[paramIdx - 2];
							}
						}
						else
						{
							if (paramIdx >= 1 && paramIdx <= 2)
							{
								param_type = paramType[paramIdx - 1];
							}
						}
					}

					if (param_type.IsEmpty() || atoi(param_type) <= 0)
						return {};

					auto newParams = FString::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), param_type, "MISSING,0"), 1);

					if (newParams[1] == "1")
						return "WAYPOINT_NUM";
					if (newParams[1] == "3" 
						|| newParams[1] == "4" 
						|| newParams[1] == "5" 
						|| newParams[1] == "6"
						|| newParams[1] == "7"
						|| newParams[1] == "13"
						|| newParams[1] == "14"
					)
						return "COUNTRY";
					if (newParams[1] == "8")
						return "TECHNO";
					if (newParams[1] == "9")
						return "TRIGGER";
					if (newParams[1] == "10")
						return "CSF";
					if (newParams[1] == "11")
						return "TAG";
					if (newParams[1] == "12")
						return "FLOAT";
					if (newParams[1] == "15")
						return "TEAM";
					if (newParams[1] == "16")
						return "AIRCRAFT";
					if (newParams[1] == "17")
						return "INFANTRY";
					if (newParams[1] == "18")
						return "UNIT";
					if (newParams[1] == "19")
						return "STRUCTURE";
					if (newParams[1] == "20")
						return "SCENARIO";

					auto newParamInfos = FString::SplitString(fadata.GetString("NewParamTypes", newParams[1], "MISSING,0,0,0,0"), 4);
					
					if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "1")
						return "VARIABLE_GLOBAL";
					if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "3")
						return "VARIABLE_LOCAL";
					if (newParamInfos[0] == "Countries" && (newParamInfos[1] == "2" || newParamInfos[1] == "1") && newParamInfos[2] == "1")
						return "COUNTRY";

					return std::string(newParams[1]);
				}
				else
				{
					write_lua_console(
						"Event param index out of range: " + std::to_string(paramIdx) +
						" (valid: 1-3)"
					);
					return {};
				}
			}
			else
			{
				write_lua_console(
					"Event index out of range: " + std::to_string(eventIdx) +
					" (valid: 1-" + std::to_string(size) + ")"
				);
				return {};
			}
		}
		std::string get_action_type(int actionIdx, int paramIdx)
		{
			const int size = static_cast<int>(Actions.size());
			if (actionIdx >= 1 && actionIdx <= size)
			{
				auto actionInfo = Actions[actionIdx - 1];
				auto atoms = split_string(actionInfo);
				while (atoms.size() < 4)
				{
					atoms.push_back("");
				}

				auto& actionStr = atoms[0];
				auto actionNum = atoi(actionStr.c_str());
				const int size_p = 8;
				if (paramIdx >= 1 && paramIdx <= size_p - 1)
				{
					auto& target_param = atoms[paramIdx];
					FString param_type;
					
					auto& fadata = CINI::FAData();

					auto actionInfos = FString::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ActionsRA2"), actionStr.c_str(), 
					"MISSING,0,0,0,0,0,0,0,0,0,MISSING,0,1,0"), 13);
					FString paramType[7];
					for (int i = 0; i < 7; i++)
						paramType[i] = actionInfos[i + 1];
				
					std::vector<FString> pParamTypes[7];
					for (int i = 0; i < 7; i++)
						pParamTypes[i] = FString::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[i], "MISSING,0"));
										
					param_type = paramType[paramIdx - 1];
					if (paramIdx == 7 && param_type != "0")
					{
						bool Param7isWP = true;
						if (auto pSection = fadata.GetSection("DontSaveAsWP"))
						{
							for (auto& pair : pSection->GetEntities())
							{
								if (atoi(pair.second) == -atoi(paramType[0]))
									Param7isWP = false;
							}
						}
						if (Param7isWP)
						{
							param_type = "WP";
						}
					}

					auto& params = CNewTrigger::ActionParamAffectedParams;
					std::vector<int> availableParams;
					for (const auto& param : params)
					{
						if (param.Index == actionNum)
						{
							if (availableParams.empty())
							{
								for (int i = 0; i < 7; i++)
								{
									if (atoi(paramType[i]) > 0)
									{
										availableParams.push_back(i);
									}
								}
							}
							int AffectedParam = param.AffectedParam;
							int SourceParam = param.SourceParam;
							if (AffectedParam >= 0 && AffectedParam < availableParams.size())
								AffectedParam = availableParams[AffectedParam];
							if (SourceParam >= 0 && SourceParam < availableParams.size())
								SourceParam = availableParams[SourceParam];

							if (AffectedParam == paramIdx - 1)
							{
								if (SourceParam >= 0 && SourceParam <= 6)
								{
									auto sourceStr = atoms[SourceParam + 1];
									auto itr = param.ParamMap.find(sourceStr);
									if (itr != param.ParamMap.end())
										param_type = itr->second;
								}
							}
						}
					}
					
					if (param_type == "WP")
						return "WAYPOINT_STR";

					if (param_type.IsEmpty() || atoi(param_type) <= 0)
						return {};

					auto newParams = FString::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), param_type, "MISSING,0"), 1);

					if (newParams[1] == "1")
						return "WAYPOINT_NUM";
					if (newParams[1] == "3" 
						|| newParams[1] == "4" 
						|| newParams[1] == "5" 
						|| newParams[1] == "6"
						|| newParams[1] == "7"
						|| newParams[1] == "13"
						|| newParams[1] == "14"
					)
						return "COUNTRY";
					if (newParams[1] == "8")
						return "TECHNO";
					if (newParams[1] == "9")
						return "TRIGGER";
					if (newParams[1] == "10")
						return "CSF";
					if (newParams[1] == "11")
						return "TAG";
					if (newParams[1] == "12")
						return "FLOAT";
					if (newParams[1] == "15")
						return "TEAM";
					if (newParams[1] == "16")
						return "AIRCRAFT";
					if (newParams[1] == "17")
						return "INFANTRY";
					if (newParams[1] == "18")
						return "UNIT";
					if (newParams[1] == "19")
						return "STRUCTURE";
					if (newParams[1] == "20")
						return "SCENARIO";

					auto newParamInfos = FString::SplitString(fadata.GetString("NewParamTypes", newParams[1], "MISSING,0,0,0,0"), 4);
					
					if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "1")
						return "VARIABLE_GLOBAL";
					if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "3")
						return "VARIABLE_LOCAL";
					if (newParamInfos[0] == "Countries" && (newParamInfos[1] == "2" || newParamInfos[1] == "1") && newParamInfos[2] == "1")
						return "COUNTRY";

					return std::string(newParams[1]);
				}
				else
				{
					write_lua_console(
						"Action param index out of range: " + std::to_string(paramIdx) +
						" (valid: 1-7)"
					);
					return {};
				}
			}
			else
			{
				write_lua_console(
					"Action index out of range: " + std::to_string(actionIdx) +
					" (valid: 1-" + std::to_string(size) + ")"
				);
				return {};
			}
		}

		void apply()
		{
			FString trigger;
			trigger.Format("%s,%s,%s,%s,%s,%s,%s,%s", House.c_str(), AttachedTrigger.c_str(), Name.c_str(),
				Disabled ? "1" : "0", EasyEnabled ? "1" : "0", MediumEnabled ? "1" : "0", HardEnabled ? "1" : "0", Obsolete.c_str());
			CINIExt::CurrentDocument->WriteString("Triggers", ID.c_str(), trigger);

			for (const auto& tag : Tags)
			{
				FString tagStr;
				tagStr.Format("%s,%s,%s", tag.RepeatType.c_str(), tag.Name.c_str(), ID.c_str());
				CINIExt::CurrentDocument->WriteString("Tags", tag.ID.c_str(), tagStr);
			}

			FString events;
			events.Format("%d", Events.size());
			for (const auto& e : Events)
			{
				events += ",";
				events += e.c_str();
			}
			CINIExt::CurrentDocument->WriteString("Events", ID.c_str(), events);

			FString actions;
			actions.Format("%d", Actions.size());
			for (const auto& a : Actions)
			{
				actions += ",";
				actions += a.c_str();
			}
			FString validate;
			validate.Format("%s=%s", ID.c_str(), actions);
			if (validate.GetLength() >= 512)
				write_lua_console(std::format("Warn: length of action {} exceeds 512.", ID));

			CINIExt::CurrentDocument->WriteString("Actions", ID.c_str(), actions);
			CMapDataExt::AddTrigger(ID.c_str());
			UsedINIIndices.insert(ID);
			CLuaConsole::updateTrigger = true;
		}
		void delete_trigger_self(bool keepTag)
		{
			CINIExt::CurrentDocument->DeleteKey("Triggers", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("Events", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("Actions", ID.c_str());
			if (!keepTag)
			{
				for (const auto& tag : Tags)
				{
					CINIExt::CurrentDocument->DeleteKey("Tags", tag.ID.c_str());
				}
			}

			CMapDataExt::DeleteTrigger(ID.c_str());
			UsedINIIndices.erase(ID);
			CLuaConsole::updateTrigger = true;
		}
		static void delete_trigger(std::string ID, bool keepTag)
		{
			CINIExt::CurrentDocument->DeleteKey("Triggers", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("Events", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("Actions", ID.c_str());
			if (!keepTag)
			{
				std::vector<FString> keys;
				if (auto pSection = CINIExt::CurrentDocument->GetSection("Tags"))
				{
					for (const auto& [key, value] : pSection->GetEntities())
					{
						auto&& atoms = STDHelpers::SplitString(value, 2);
						if (atoms[2] == ID.c_str())
							keys.push_back(key);
					}
				}
				for (auto& key : keys)
					CINIExt::CurrentDocument->DeleteKey("Tags", key);
			}
			CMapDataExt::DeleteTrigger(ID.c_str());
			UsedINIIndices.erase(ID);
			CLuaConsole::updateTrigger = true;
		}
		static void delete_tag_static(std::string ID, bool keepTrigger)
		{
			if (!keepTrigger)
			{
				auto&& atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetString("Tags", ID.c_str()), 2);
				CINIExt::CurrentDocument->DeleteKey("Triggers", atoms[2]);
				CINIExt::CurrentDocument->DeleteKey("Events", atoms[2]);
				CINIExt::CurrentDocument->DeleteKey("Actions", atoms[2]);
				CMapDataExt::DeleteTrigger(atoms[2]);
			}
			CINIExt::CurrentDocument->DeleteKey("Tags", ID.c_str());
			CLuaConsole::updateTrigger = true;
		}
		static sol::object get_trigger(std::string ID)
		{
			if (auto t = CMapDataExt::GetTrigger(ID.c_str()))
			{
				trigger ret{ t->ID };
				ret.Name = t->Name;
				ret.House = t->House;
				ret.AttachedTrigger = t->AttachedTrigger;
				ret.Obsolete = "0";
				ret.Disabled = t->Disabled;
				ret.EasyEnabled = t->EasyEnabled;
				ret.MediumEnabled = t->MediumEnabled;
				ret.HardEnabled = t->HardEnabled;
				if (auto pSection = CINIExt::CurrentDocument->GetSection("Tags"))
				{
					for (const auto& [key, value] : pSection->GetEntities())
					{
						auto&& atoms = STDHelpers::SplitString(value, 2);
						if (atoms[2] == ID.c_str())
						{
							auto& tag = ret.Tags.emplace_back();
							tag.ID = key.GetString();
							tag.Name = atoms[1].GetString();
							tag.RepeatType = atoms[0].GetString();
						}
					}
				}
				for (const auto& eve : t->Events)
				{
					auto& str = ret.Events.emplace_back();
					str += eve.EventNum;
					int loopCount = eve.P3Enabled ? 3 : 2;
					for (int i = 0; i < loopCount; ++i)
					{
						str += ",";
						str += eve.Params[i];
					}
				}
				for (const auto& act : t->Actions)
				{
					auto& str = ret.Actions.emplace_back();
					str += act.ActionNum;
					for (int i = 0; i < 7; ++i)
					{
						str += ",";
						str += act.Params[i];
					}
				}
				return sol::make_object(CLuaConsole::Lua, ret);
			}
			else
			{
				write_lua_console("Cannot find trigger " + ID);
			}
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		static std::vector<std::string> get_triggers()
		{
			std::vector<std::string> ret;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("Triggers"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(key.GetString());
				}
			}
			return ret;
		}
		void release_id() const {
			UsedINIIndices.erase(ID);
		}

		static float int_to_float(int value)
		{
			auto f = *(float*)&value;
			if (f > 0.0f)
				f = std::max(f, 0.000001f);
			else if (f < 0.0f)
				f = std::min(f, -0.000001f);
			return f;
		}

		static unsigned int float_to_int(float value)
		{
			return *(unsigned int*)&value;
		}
	};

	class team
	{
	public:
		std::string ID;
		std::string Name = "New Teamtype";
		std::string House = "Neutral";
		std::string Taskforce = "";
		std::string Script = "";
		std::string Tag = "";
		std::string VeteranLevel = "1";
		std::string Priority = "5";
		std::string Max = "5";
		std::string Techlevel = "0";
		std::string TransportWaypoint = "";
		std::string Group = "-1";
		std::string Waypoint = "0";
		std::string MindControlDecision = "0";
		bool Full = false;
		bool Whiner = false;
		bool Droppod = false;
		bool Suicide = false;
		bool Loadable = false;
		bool Prebuild = false;
		bool Annoyance = false;
		bool IonImmune = false;
		bool Recruiter = false;
		bool Reinforce = false;
		bool Aggressive = false;
		bool Autocreate = false;
		bool GuardSlower = false;
		bool OnTransOnly = false;
		bool AvoidThreats = false;
		bool LooseRecruit = false;
		bool IsBaseDefense = false;
		bool UseTransportOrigin = false;
		bool OnlyTargetHouseEnemy = false;
		bool TransportsReturnOnUnload = false;
		bool AreTeamMembersRecruitable = false;

		team()
		{
			CLuaConsole::Lua.collect_garbage();
			ID = GetAvailableIndex(EIndexType::Team);
			UsedINIIndices.insert(ID);
		}
		team(std::string id)
		{
			ID = id;
			UsedINIIndices.insert(ID);
		}
		~team() {
			release_id();
		}
		void change_id(std::string id)
		{
			UsedINIIndices.erase(ID);
			UsedINIIndices.insert(id);
			ID = id;
		}
		void release_id() const {
			UsedINIIndices.erase(ID);
		}
		static sol::object get_team(std::string id)
		{
			bool found = false;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str() && CINIExt::CurrentDocument->SectionExists(value))
					{
						found = true;
						break;
					}
				}
			}
			if (found)
			{
				team ret;
				ret.ID = id;
				ret.Name = CINIExt::CurrentDocument->GetString(id.c_str(), "Name", "New Teamtype").GetString();
				ret.House = CINIExt::CurrentDocument->GetString(id.c_str(), "House").GetString();
				ret.Taskforce = CINIExt::CurrentDocument->GetString(id.c_str(), "TaskForce").GetString();
				ret.Script = CINIExt::CurrentDocument->GetString(id.c_str(), "Script").GetString();
				ret.Tag = CINIExt::CurrentDocument->GetString(id.c_str(), "Tag").GetString();
				ret.VeteranLevel = CINIExt::CurrentDocument->GetString(id.c_str(), "VeteranLevel").GetString();
				ret.Priority = CINIExt::CurrentDocument->GetString(id.c_str(), "Priority").GetString();
				ret.Max = CINIExt::CurrentDocument->GetString(id.c_str(), "Max").GetString();
				ret.Techlevel = CINIExt::CurrentDocument->GetString(id.c_str(), "TechLevel").GetString();
				if (CINIExt::CurrentDocument->KeyExists(id.c_str(), "TransportWaypoint"))
					ret.TransportWaypoint = STDHelpers::StringToWaypointStr(CINIExt::CurrentDocument->GetString(id.c_str(), "TransportWaypoint")).GetString();
				ret.Group = CINIExt::CurrentDocument->GetString(id.c_str(), "Group").GetString();
				ret.Waypoint = STDHelpers::StringToWaypointStr(CINIExt::CurrentDocument->GetString(id.c_str(), "Waypoint")).GetString();
				ret.MindControlDecision = CINIExt::CurrentDocument->GetString(id.c_str(), "MindControlDecision").GetString();
				ret.Full = CINIExt::CurrentDocument->GetBool(id.c_str(), "Full");
				ret.Whiner = CINIExt::CurrentDocument->GetBool(id.c_str(), "Whiner");
				ret.Droppod = CINIExt::CurrentDocument->GetBool(id.c_str(), "Droppod");
				ret.Suicide = CINIExt::CurrentDocument->GetBool(id.c_str(), "Suicide");
				ret.Loadable = CINIExt::CurrentDocument->GetBool(id.c_str(), "Loadable");
				ret.Prebuild = CINIExt::CurrentDocument->GetBool(id.c_str(), "Prebuild");
				ret.Annoyance = CINIExt::CurrentDocument->GetBool(id.c_str(), "Annoyance");
				ret.IonImmune = CINIExt::CurrentDocument->GetBool(id.c_str(), "IonImmune");
				ret.Recruiter = CINIExt::CurrentDocument->GetBool(id.c_str(), "Recruiter");
				ret.Reinforce = CINIExt::CurrentDocument->GetBool(id.c_str(), "Reinforce");
				ret.Aggressive = CINIExt::CurrentDocument->GetBool(id.c_str(), "Aggressive");
				ret.Autocreate = CINIExt::CurrentDocument->GetBool(id.c_str(), "Autocreate");
				ret.GuardSlower = CINIExt::CurrentDocument->GetBool(id.c_str(), "GuardSlower");
				ret.OnTransOnly = CINIExt::CurrentDocument->GetBool(id.c_str(), "OnTransOnly");
				ret.AvoidThreats = CINIExt::CurrentDocument->GetBool(id.c_str(), "AvoidThreats");
				ret.LooseRecruit = CINIExt::CurrentDocument->GetBool(id.c_str(), "LooseRecruit");
				ret.IsBaseDefense = CINIExt::CurrentDocument->GetBool(id.c_str(), "IsBaseDefense");
				ret.UseTransportOrigin = CINIExt::CurrentDocument->GetBool(id.c_str(), "UseTransportOrigin");
				ret.OnlyTargetHouseEnemy = CINIExt::CurrentDocument->GetBool(id.c_str(), "OnlyTargetHouseEnemy");
				ret.TransportsReturnOnUnload = CINIExt::CurrentDocument->GetBool(id.c_str(), "TransportsReturnOnUnload");
				ret.AreTeamMembersRecruitable = CINIExt::CurrentDocument->GetBool(id.c_str(), "AreTeamMembersRecruitable");

				return sol::make_object(CLuaConsole::Lua, ret);
			}
			else
			{
				write_lua_console("Cannot find team " + id);
			}
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}
		void apply()
		{
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TeamTypes", key);
						break;
					}
				}
			}
			CINIExt::CurrentDocument->WriteString("TeamTypes", CINI::GetAvailableKey("TeamTypes"), ID.c_str());

			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Name", Name.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "House", House.c_str());
			if (Taskforce == "")
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), "TaskForce");
			else
				CINIExt::CurrentDocument->WriteString(ID.c_str(), "TaskForce", Taskforce.c_str());
			if (Script == "")
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), "Script");
			else
				CINIExt::CurrentDocument->WriteString(ID.c_str(), "Script", Script.c_str());
			if (Tag == "")
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), "Tag");
			else
				CINIExt::CurrentDocument->WriteString(ID.c_str(), "Tag", Tag.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "VeteranLevel", VeteranLevel.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Priority", Priority.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Max", Max.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "TechLevel", Techlevel.c_str());
			if (TransportWaypoint == "")
			{
				UseTransportOrigin = false;
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), "TransportWaypoint");
			}
			else
			{
				UseTransportOrigin = true;
				if (STDHelpers::IsNumber(TransportWaypoint.c_str()))
					CINIExt::CurrentDocument->WriteString(ID.c_str(), "TransportWaypoint", STDHelpers::WaypointToString(atoi(TransportWaypoint.c_str())));
				else
					CINIExt::CurrentDocument->WriteString(ID.c_str(), "TransportWaypoint", TransportWaypoint.c_str());
			}
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Group", Group.c_str());
			if (STDHelpers::IsNumber(Waypoint.c_str()))
				CINIExt::CurrentDocument->WriteString(ID.c_str(), "Waypoint", STDHelpers::WaypointToString(atoi(Waypoint.c_str())));
			else
				CINIExt::CurrentDocument->WriteString(ID.c_str(), "Waypoint", Waypoint.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "MindControlDecision", MindControlDecision.c_str());

			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Full", Full);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Whiner", Whiner);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Droppod", Droppod);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Suicide", Suicide);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Loadable", Loadable);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Prebuild", Prebuild);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Annoyance", Annoyance);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "IonImmune", IonImmune);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Recruiter", Recruiter);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Reinforce", Reinforce);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Aggressive", Aggressive);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "Autocreate", Autocreate);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "GuardSlower", GuardSlower);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "OnTransOnly", OnTransOnly);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "AvoidThreats", AvoidThreats);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "LooseRecruit", LooseRecruit);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "IsBaseDefense", IsBaseDefense);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "UseTransportOrigin", UseTransportOrigin);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "OnlyTargetHouseEnemy", OnlyTargetHouseEnemy);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "TransportsReturnOnUnload", TransportsReturnOnUnload);
			CINIExt::CurrentDocument->WriteBool(ID.c_str(), "AreTeamMembersRecruitable", AreTeamMembersRecruitable);

			UsedINIIndices.insert(ID);
			CLuaConsole::updateTeam = true;
		}
		void delete_team_self() const
		{
			CINIExt::CurrentDocument->DeleteSection(ID.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TeamTypes", key);
						break;
					}
				}
			}
			UsedINIIndices.erase(ID);
			CLuaConsole::updateTeam = true;
		}
		static void delete_team(std::string id)
		{
			CINIExt::CurrentDocument->DeleteSection(id.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TeamTypes", key);
						break;
					}
				}
			}
			UsedINIIndices.erase(id);
			CLuaConsole::updateTeam = true;
		}
		static std::vector<std::string> get_teams()
		{
			std::vector<std::string> ret;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(value.GetString());
				}
			}
			return ret;
		}
	};

	class task_force
	{
	public:
		std::string ID;
		std::string Name = "New task force";
		std::string Group = "-1";
		std::vector<int> Numbers;
		std::vector<std::string> Units;

		task_force()
		{
			CLuaConsole::Lua.collect_garbage();
			ID = GetAvailableIndex(EIndexType::TaskForce);
			UsedINIIndices.insert(ID);
		}
		task_force(std::string id)
		{
			ID = id;
			UsedINIIndices.insert(ID);
		}
		~task_force() {
			release_id();
		}
		void change_id(std::string id)
		{
			UsedINIIndices.erase(ID);
			UsedINIIndices.insert(id);
			ID = id;
		}
		void release_id() const {
			UsedINIIndices.erase(ID);
		}
		void add_number(int num, std::string obj)
		{
			if (Units.size() >= 6)
			{
				write_lua_console(std::format("Task force {} exceeds unit limit, abort.", ID));
				return;
			}
			for (const auto& unit : Units)
			{
				if (obj == unit)
				{
					write_lua_console(std::format("Duplicate unit {} for task force {}, abort.", obj, ID));
					return;
				}
			}
			Numbers.push_back(num);
			Units.push_back(obj);
		}
		void delete_number(int index)
		{
			index--;
			if (0 <= index && index < Numbers.size())
			{
				Numbers.erase(Numbers.begin() + index);
				Units.erase(Units.begin() + index);
			}
		}
		void replace_number(int index, int num, std::string obj)
		{
			index--;
			if (index >= Units.size())
			{
				return;
			}
			for (int i = 0; i < Units.size(); ++i)
			{
				const auto& unit = Units[i];
				if (obj == unit && i != index)
				{
					write_lua_console(std::format("Duplicate unit {} for task force {}, abort.", obj, ID));
					return;
				}
			}
			Numbers[index] = num;
			Units[index] = obj;
		}
		static sol::object get_task_force(std::string id)
		{
			bool found = false;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TaskForces"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str() && CINIExt::CurrentDocument->SectionExists(value))
					{
						found = true;
						break;
					}
				}
			}
			if (found)
			{
				task_force ret;
				ret.ID = id;
				ret.Name = CINIExt::CurrentDocument->GetString(id.c_str(), "Name", "New task force").GetString();
				ret.Group = CINIExt::CurrentDocument->GetString(id.c_str(), "Group", "-1").GetString();
				FString key;
				for (int i = 0; i < 6; ++i)
				{
					key.Format("%d", i);
					if (CINIExt::CurrentDocument->KeyExists(id.c_str(), key))
					{
						auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetString(id.c_str(), key, "1,E1"), 1);
						ret.Numbers.push_back(atoi(atoms[0]));
						ret.Units.push_back(atoms[1].GetString());
					}
				}
				return sol::make_object(CLuaConsole::Lua, ret);
			}
			else
			{
				write_lua_console("Cannot find task force " + id);
			}
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}
		void apply() const
		{
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TaskForces"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TaskForces", key);
						break;
					}
				}
			}
			CINIExt::CurrentDocument->WriteString("TaskForces", CINI::GetAvailableKey("TaskForces"), ID.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Name", Name.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Group", Group.c_str());
			FString key;
			FString value;
			for (int i = 0; i < 6; ++i)
			{
				key.Format("%d", i);
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), key);
			}
			for (int i = 0; i < Numbers.size(); ++i)
			{
				key.Format("%d", i);
				value.Format("%d,%s", Numbers[i], Units[i].c_str());
				CINIExt::CurrentDocument->WriteString(ID.c_str(), key, value);
			}
			UsedINIIndices.insert(ID);
			CLuaConsole::updateTaskforce = true;
		}
		void delete_task_force_self() const
		{
			CINIExt::CurrentDocument->DeleteSection(ID.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TaskForces"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TaskForces", key);
						break;
					}
				}
			}
			UsedINIIndices.erase(ID);
			CLuaConsole::updateTaskforce = true;
		}
		static void delete_task_force(std::string id)
		{
			CINIExt::CurrentDocument->DeleteSection(id.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TaskForces"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("TaskForces", key);
						break;
					}
				}
			}
			UsedINIIndices.erase(id);
			CLuaConsole::updateTaskforce = true;
		}
		static std::vector<std::string> get_task_forces()
		{
			std::vector<std::string> ret;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TaskForces"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(value.GetString());
				}
			}
			return ret;
		}
	};

	class script
	{
	public:
		std::string ID;
		std::string Name = "New script";
		std::vector<int> Actions;
		std::vector<int> Params;

		script()
		{
			CLuaConsole::Lua.collect_garbage();
			ID = GetAvailableIndex(EIndexType::Script);
			UsedINIIndices.insert(ID);
		}
		script(std::string id)
		{
			ID = id;
			UsedINIIndices.insert(ID);
		}
		~script() {
			release_id();
		}
		void change_id(std::string id)
		{
			UsedINIIndices.erase(ID);
			UsedINIIndices.insert(id);
			ID = id;
		}
		void release_id() const {
			UsedINIIndices.erase(ID);
		}
		void add_action(int act, int par)
		{
			if (Actions.size() >= 50)
			{
				write_lua_console(std::format("Script {} exceeds action limit, abort.", ID));
				return;
			}
			Actions.push_back(act);
			Params.push_back(par);
		}		
		void delete_action(int index)
		{
			index--;
			if (0 <= index && index < Actions.size())
			{
				Actions.erase(Actions.begin() + index);
				Params.erase(Params.begin() + index);
			}
		}
		void replace_action(int index, int action, int param)
		{
			index--;
			if (0 <= index && index < Actions.size())
			{
				Actions[index] = action;
				Params[index] = param;
			}
		}
		static sol::object get_script(std::string id)
		{
			bool found = false;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str() && CINIExt::CurrentDocument->SectionExists(value))
					{
						found = true;
						break;
					}
				}
			}
			if (found)
			{
				script ret;
				ret.ID = id;
				ret.Name = CINIExt::CurrentDocument->GetString(id.c_str(), "Name", "New script").GetString();
				FString key;
				for (int i = 0; i < 50; ++i)
				{
					key.Format("%d", i);
					if (CINIExt::CurrentDocument->KeyExists(id.c_str(), key))
					{
						auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument->GetString(id.c_str(), key, "0,0"), 1);
						ret.Actions.push_back(atoi(atoms[0]));
						ret.Params.push_back(atoi(atoms[1]));
					}
				}
				return sol::make_object(CLuaConsole::Lua, ret);
			}
			else
			{
				write_lua_console("Cannot find script " + id);
			}
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}
		static std::string get_script_type(int scriptIdx, bool extra = false)
		{
			auto& fadata = CINI::FAData();
			FString key = std::to_string(scriptIdx);
			auto value = fadata.GetString(ExtraWindow::GetTranslatedSectionName("ScriptsRA2"), key);
			auto atoms = FString::SplitString(value, 4);
			FString name = atoms[0];
			auto& paramIdx = atoms[1];
			auto& disable = atoms[2];
			auto& hasParam = atoms[3];
			auto& description = atoms[4];

			if (value == "" || hasParam == "0")
				return {};

			auto scriptParams = STDHelpers::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ScriptParams"), paramIdx));
			FString scriptParam;

			if (scriptParams.size() >= 2 && !extra)
				scriptParam = scriptParams[1];
			else if (scriptParams.size() >= 4 && extra)
				scriptParam = scriptParams[3];
			else
				return {};

			if (scriptParam == "1")
				return "WAYPOINT_NUM";
			if (scriptParam == "3" 
				||scriptParam == "4" 
				||scriptParam == "5" 
				||scriptParam == "6"
				||scriptParam == "7"
				||scriptParam == "13"
				||scriptParam == "14"
			)
				return "COUNTRY";
			if (scriptParam == "8")
				return "TECHNO";
			if (scriptParam == "9")
				return "TRIGGER";
			if (scriptParam == "10")
				return "CSF";
			if (scriptParam == "11")
				return "TAG";
			if (scriptParam == "12")
				return "FLOAT";
			if (scriptParam == "15")
				return "TEAM";
			if (scriptParam == "16")
				return "AIRCRAFT";
			if (scriptParam == "17")
				return "INFANTRY";
			if (scriptParam == "18")
				return "UNIT";
			if (scriptParam == "19")
				return "STRUCTURE";
			if (scriptParam == "20")
				return "SCENARIO";

			auto newParamInfos = FString::SplitString(fadata.GetString("NewParamTypes", scriptParam, "MISSING,0,0,0,0"), 4);
			
			if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "1")
				return "VARIABLE_GLOBAL";
			if (newParamInfos[0] == "VariableNames" && newParamInfos[1] == "3")
				return "VARIABLE_LOCAL";
			if (newParamInfos[0] == "Countries" && (newParamInfos[1] == "2" || newParamInfos[1] == "1") && newParamInfos[2] == "1")
				return "COUNTRY";
			
			return std::string(scriptParam);
		}

		static bool script_has_extra(int scriptIdx)
		{
			auto& fadata = CINI::FAData();
			FString key = std::to_string(scriptIdx);
			auto value = fadata.GetString(ExtraWindow::GetTranslatedSectionName("ScriptsRA2"), key);
			auto atoms = FString::SplitString(value, 4);
			auto& paramIdx = atoms[1];
			auto scriptParams = STDHelpers::SplitString(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ScriptParams"), paramIdx));

			if (scriptParams.size() >= 4)
				return true;
			return false;
		}

		static int get_script_extra(int param, bool get_extra = false)
		{
			if (get_extra)
				return HIWORD(param);
			return LOWORD(param);
		}

		static int combine_script_extra(int param, int extra_param)
		{
			return MAKELONG(param, extra_param);
		}
		
		void apply() const
		{
			if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("ScriptTypes", key);
						break;
					}
				}
			}
			CINIExt::CurrentDocument->WriteString("ScriptTypes", CINI::GetAvailableKey("ScriptTypes"), ID.c_str());
			CINIExt::CurrentDocument->WriteString(ID.c_str(), "Name", Name.c_str());
			FString key;
			FString value;
			for (int i = 0; i < 50; ++i)
			{
				key.Format("%d", i);
				CINIExt::CurrentDocument->DeleteKey(ID.c_str(), key);
			}
			for (int i = 0; i < Actions.size(); ++i)
			{
				key.Format("%d", i);
				value.Format("%d,%d", Actions[i], Params[i]);
				CINIExt::CurrentDocument->WriteString(ID.c_str(), key, value);
			}
			UsedINIIndices.insert(ID);
			CLuaConsole::updateScript = true;
		}
		void delete_script_self() const
		{
			CINIExt::CurrentDocument->DeleteSection(ID.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == ID.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("ScriptTypes", key);
						break;
					}
				}
			}	
			UsedINIIndices.erase(ID);
			CLuaConsole::updateScript = true;
		}
		static void delete_script(std::string id)
		{
			CINIExt::CurrentDocument->DeleteSection(id.c_str());
			if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					if (value == id.c_str())
					{
						CINIExt::CurrentDocument->DeleteKey("ScriptTypes", key);
						break;
					}
				}
			}	
			UsedINIIndices.erase(id);
			CLuaConsole::updateScript = true;
		}
		static std::vector<std::string> get_scripts()
		{
			std::vector<std::string> ret;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("ScriptTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(value.GetString());
				}
			}
			return ret;
		}
	};

	class ai_trigger
	{
	public:
		std::string ID;
		std::string Name = "New AI Trigger";
		std::string Team1 = "<none>";
		std::string House = "<all>";
		std::string TechLevel = "0";
		std::string ConditionType = "-1";
		std::string ComparisonObject = "<none>";
		int Comparators[8] = { 0 };
		double InitialWeight = 50.0;
		double MinWeight = 30.0;
		double MaxWeight = 50.0;
		bool IsForSkirmish = true;
		std::string unused = "0";
		std::string Side = "1";
		bool IsBaseDefense = false;
		std::string Team2 = "<none>";
		bool EnabledInE = true;
		bool EnabledInM = true;
		bool EnabledInH = true;
		std::string Comparator = "0";
		int Amount = 0;

		bool Enabled = true;

		ai_trigger()
		{
			CLuaConsole::Lua.collect_garbage();
			ID = GetAvailableIndex(EIndexType::AITrigger);
			UsedINIIndices.insert(ID);
		}
		ai_trigger(std::string id)
		{
			ID = id;
			UsedINIIndices.insert(ID);
		}
		~ai_trigger() {
			release_id();
		}
		static sol::object get_ai_trigger(std::string id)
		{	
			auto atoms = STDHelpers::SplitString(CINIExt::CurrentDocument().GetString("AITriggerTypes", id.c_str()));
			if (atoms.size() >= 18)
			{
				ai_trigger ret(id);
				ret.ID = id;
				ret.Name = atoms[0].GetString();
				ret.Team1 = atoms[1].GetString();
				ret.House = atoms[2].GetString();
				ret.TechLevel = atoms[3].GetString();
				ret.ConditionType = atoms[4].GetString();
				ret.ComparisonObject = atoms[5].GetString();
				for (int i = 0; i < 8; i++) {
					ret.Comparators[i] = ReadComparator(atoms[6], i);
				}
				ret.InitialWeight = std::atof(atoms[7]);
				ret.MinWeight = std::atof(atoms[8]);
				ret.MaxWeight = std::atof(atoms[9]);
				ret.IsForSkirmish = atoms[10] == "0" ? false : true;
				ret.unused = atoms[11].GetString();
				ret.Side = atoms[12].GetString();
				ret.IsBaseDefense = atoms[13] == "0" ? false : true;
				ret.Team2 = atoms[14].GetString();
				ret.EnabledInE = atoms[15] == "0" ? false : true;
				ret.EnabledInM = atoms[16] == "0" ? false : true;
				ret.EnabledInH = atoms[17] == "0" ? false : true;
				ret.Amount = ret.Comparators[0];
				ret.Comparator = std::to_string(ret.Comparators[1]);

				ret.Enabled = CINIExt::CurrentDocument().GetBool("AITriggerTypesEnable", id.c_str());
				return sol::make_object(CLuaConsole::Lua, ret);
			}
			else
			{
				write_lua_console("Cannot find AI trigger " + id);
			}
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}
		void apply()
		{
			Comparators[0] = Amount;
			if (Comparator == "<" || Comparator == "0")
				Comparators[1] = 0;
			else if (Comparator == "<=" || Comparator == "1")
				Comparators[1] = 1;
			else if (Comparator == "==" || Comparator == "=" || Comparator == "2")
				Comparators[1] = 2;
			else if (Comparator == ">=" || Comparator == "3")
				Comparators[1] = 3;
			else if (Comparator == ">" || Comparator == "4")
				Comparators[1] = 4;
			else if (Comparator == "!=" || Comparator == "~=" || Comparator == "5")
				Comparators[1] = 5;
			else
				Comparators[1] = 0;
			FString value;
			FString comparator = "";
			for (int i = 0; i < 8; i++) {
				comparator += SaveComparator(Comparators[i]);
			}
			std::ostringstream oss;
			oss.precision(6);
			oss << std::fixed << InitialWeight;
			std::string initial = oss.str();
			oss.str("");
			oss.precision(6);
			oss << std::fixed << MinWeight;
			std::string min = oss.str();
			oss.str("");
			oss.precision(6);
			oss << std::fixed << MaxWeight;
			std::string max = oss.str();
			oss.str("");

			value.Format("%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s",
				Name.c_str(),
				Team1.c_str(),
				House.c_str(),
				TechLevel.c_str(),
				ConditionType.c_str(),
				ComparisonObject.c_str(),
				comparator,
				initial.c_str(),
				min.c_str(),
				max.c_str(),
				IsForSkirmish ? "1" : "0",
				unused.c_str(),
				Side.c_str(),
				IsBaseDefense ? "1" : "0",
				Team2.c_str(),
				EnabledInE ? "1" : "0",
				EnabledInM ? "1" : "0",
				EnabledInH ? "1" : "0"
			);
			if (Enabled) {
				CINIExt::CurrentDocument->WriteBool("AITriggerTypesEnable", ID.c_str(), Enabled);
			}
			else {
				CINIExt::CurrentDocument->DeleteKey("AITriggerTypesEnable", ID.c_str());
			}
			CINIExt::CurrentDocument->WriteString("AITriggerTypes", ID.c_str(), value);
			UsedINIIndices.insert(ID);
			CLuaConsole::updateAITrigger = true;
		}
		void change_id(std::string id)
		{
			UsedINIIndices.erase(ID);
			UsedINIIndices.insert(id);
			ID = id;
		}
		void release_id() const {
			UsedINIIndices.erase(ID);
		}
		void delete_ai_trigger_self() const
		{
			CINIExt::CurrentDocument->DeleteKey("AITriggerTypes", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("AITriggerTypesEnable", ID.c_str());
			UsedINIIndices.erase(ID);
			CLuaConsole::updateAITrigger = true;
		}
		static void delete_ai_trigger(std::string ID)
		{
			CINIExt::CurrentDocument->DeleteKey("AITriggerTypes", ID.c_str());
			CINIExt::CurrentDocument->DeleteKey("AITriggerTypesEnable", ID.c_str());
			UsedINIIndices.erase(ID);
			CLuaConsole::updateAITrigger = true;
		}
		static std::vector<std::string> get_ai_triggers()
		{
			std::vector<std::string> ret;
			if (auto pSection = CINIExt::CurrentDocument->GetSection("AITriggerTypes"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(key.GetString());
				}
			}
			return ret;
		}

	private:
		static int ReadComparator(FString text, int index)
		{
			int num = 0;
			if (text.GetLength() != 64) return num;
			if (index < 0 || index > 7) return num;

			auto thisText = text.Mid(8 * index, 8);
			unsigned char bytes[4]{ 0 };
			for (int i = 0; i < 4; ++i) {
				bytes[i] = static_cast<unsigned char>(strtol(thisText.Mid(2 * i, 2), NULL, 16));

			}
			num |= (bytes[0] << 0);
			num |= (bytes[1] << 8);
			num |= (bytes[2] << 16);
			num |= (bytes[3] << 24);

			return num;
		}
		static FString SaveComparator(int comparator)
		{
			FString ret = "";

			std::stringstream ss;
			ss << std::hex << comparator;
			FString bigEndian = ss.str();
			while (bigEndian.GetLength() < 8) {
				bigEndian = "0" + bigEndian;
			}

			for (int i = 3; i >= 0; --i) {
				ret += bigEndian.Mid(2 * i, 2);
			}
			return ret;
		}

	};

	static int get_variable_value(int index, bool is_global = false)
	{
		auto str = std::to_string(index);
		if (auto pValue = (is_global ? CINI::Rules->TryGetString("VariableNames", str.c_str()) 
		: CINIExt::CurrentDocument->TryGetString("VariableNames", str.c_str())))
		{
			auto value = FString::GetParam(*pValue, 1);
			return atoi(value);
		}
		return -1;
	}

	static std::string get_variable_name(int index, bool is_global = false)
	{
		auto str = std::to_string(index);
		if (auto pValue = (is_global ? CINI::Rules->TryGetString("VariableNames", str.c_str()) 
		: CINIExt::CurrentDocument->TryGetString("VariableNames", str.c_str())))
		{
			auto value = FString::GetParam(*pValue, 0);
			return value;
		}
		return "MISSING";
	}

	static void set_variable_value(int index, int value)
	{
		auto str = std::to_string(index);
		if (auto pValue = CINIExt::CurrentDocument->TryGetString("VariableNames", str.c_str()))
		{
			FString newValue = *pValue;
			newValue.SetParam(1, std::to_string(value));
			CINIExt::CurrentDocument->WriteString("VariableNames", str.c_str(), newValue);
			CLuaConsole::updateVariable = true;
		}
		else
		{
			FString err;
			err.Format("Invalid variable index: %d", index);
			write_lua_console(err);
		}
	}

	static void set_variable_name(int index, std::string name)
	{
		auto str = std::to_string(index);
		if (auto pValue = CINIExt::CurrentDocument->TryGetString("VariableNames", str.c_str()))
		{
			FString newValue = *pValue;
			newValue.SetParam(0, name);
			CINIExt::CurrentDocument->WriteString("VariableNames", str.c_str(), newValue);
			CLuaConsole::updateVariable = true;
		}
		else
		{
			FString err;
			err.Format("Invalid variable index: %d", index);
			write_lua_console(err);
		}
	}

	static int add_variable(std::string name, int value)
	{
		auto key = CINI::GetAvailableKey("VariableNames");
		FString val;
		val.Format("%s,%d", name, value);
		CINIExt::CurrentDocument->WriteString("VariableNames", key, val);
		CLuaConsole::updateVariable = true;

		int index = atoi(key);
		if (!ExtConfigs::ExtVariables && index >= 100)
		{
			write_lua_console("The number of local variables exceeds 100, following variables cannot be used. If you are using Phobos, please enable ExtVariables.");
		}
		return index;
	}

	static void place_terrain(int y, int x, std::string id)
	{
		if (!MapFormat::CanPackCell(x, y))
			return;
		int pos = CMapData::Instance->GetCoordIndex(x, y);
		if (CMapData::Instance->IsCoordInMap(x, y))
		{
			auto cell = CMapData::Instance->GetCellAt(pos);
			if (cell->Terrain > -1) {
				CMapData::Instance->DeleteTerrainData(cell->Terrain);
			}
			CMapData::Instance->SetTerrainData(id.c_str(), pos);
			CLuaConsole::needRedraw = true;
		}
	}

	static void remove_terrain(int y, int x)
	{
		if (CMapData::Instance->IsCoordInMap(x, y))
		{
			auto cell = CMapData::Instance->GetCellAt(x, y);
			if (cell->Terrain > -1) {
				CMapData::Instance->DeleteTerrainData(cell->Terrain);
				CLuaConsole::needRedraw = true;
			}
		}
	}

	static void place_smudge(int y, int x, std::string id)
	{
		int pos = CMapData::Instance->GetCoordIndex(x, y);
		if (CMapData::Instance->IsCoordInMap(x, y))
		{
			auto cell = CMapData::Instance->GetCellAt(pos);
			if (cell->Smudge > -1) {
				CMapData::Instance->DeleteSmudgeData(cell->Smudge);
			}
			CSmudgeData obj;
			obj.X = y;
			obj.Y = x;
			obj.TypeID = id.c_str();
			CMapData::Instance->SetSmudgeData(&obj);
			CLuaConsole::needRedraw = true;
		}
	}

	static void remove_smudge(int y, int x)
	{
		if (CMapData::Instance->IsCoordInMap(x, y))
		{
			auto cell = CMapData::Instance->GetCellAt(x, y);
			if (cell->Smudge > -1) {
				CMapData::Instance->DeleteSmudgeData(cell->Smudge);
				CLuaConsole::needRedraw = true;
			}
		}
	}

	static sol::table csf_search(const char* text, sol::optional<std::string> mode)
	{
		sol::table ret = CLuaConsole::Lua.create_table();
		std::string target = mode ? *mode : "both";
		if (target != "label" && target != "text")
			target = "both";
		bool matchLabel = (target == "label" || target == "both");
		bool matchText = (target == "text" || target == "both");

		FString search = text ? text : "";
		int i = 1;
		LabelMatcher matcher(search.c_str());
		for (auto& csf : StringtableLoader::CSFFiles_Stringtable)
		{
			if (!search.IsEmpty())
			{
				bool hit = (matchLabel && matcher.Match(csf.first)) ||
						   (matchText && matcher.Match(csf.second));
				if (!hit)
					continue;
			}
			sol::table entry = CLuaConsole::Lua.create_table();
			entry["label"] = csf.first.ToStdString();
			entry["text"] = csf.second.ToStdString();
			ret[i++] = entry;
		}
		return ret;
	}

	// Return all tilesets of the current theater as an array of { index = ..., name = ... }.
	static sol::table get_tilesets()
	{
		sol::table ret = CLuaConsole::Lua.create_table();
		int count = (int)CMapDataExt::TileSet_starts.size() - 1;
		for (int i = 0; i < count; i++)
		{
			sol::table entry = CLuaConsole::Lua.create_table();
			entry["index"] = i;
			entry["name"] = std::string(Translations::TranslateTileSet(i).GetString());
			ret[i + 1] = entry;
		}
		return ret;
	}

	// Return the start tile index and tile count of a tileset as { start = ..., count = ... }.
	static sol::table get_tileset_info(int tileset)
	{
		sol::table ret = CLuaConsole::Lua.create_table();
		if (tileset < 0 || tileset >= (int)CMapDataExt::TileSet_starts.size() - 1)
		{
			ret["start"] = -1;
			ret["count"] = 0;
			return ret;
		}
		ret["start"] = CMapDataExt::TileSet_starts[tileset];
		ret["count"] = CMapDataExt::TileSet_starts[tileset + 1] - CMapDataExt::TileSet_starts[tileset];
		return ret;
	}

	static void place_overlay(int y, int x, int overlay, int overlayData = -1)
	{		
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int OverlayCount = Variables::RulesMap.ParseIndicies("OverlayTypes").size();
		int limit = (ExtConfigs::ExtOverlays || CMapDataExt::NewINIFormat >= 5) ? 0xFFFF : 0xFF;
		if (overlay >= limit || (overlay < 0 && overlayData < 0))
		{
			std::ostringstream oss;
			oss << "Invalid Overlay: " << overlay;
			write_lua_console(oss.str());
			return;
		}
		if (overlayData > 60)
		{
			std::ostringstream oss;
			oss << "Invalid OverlayData: " << overlayData;
			write_lua_console(oss.str());
			return;
		}
		CLuaConsole::needRedraw = true;
		const int ORE_COUNT = 12;
		auto pExt = CMapDataExt::GetExtension();
		int pos = pExt->GetCoordIndex(x, y);
		auto ovr = pExt->GetOverlayAt(pos);
		auto ovrd = pExt->GetOverlayDataAt(pos);
		if (overlay < 0)
			overlay = ovr;
		if (overlayData < 0)
			overlayData = ovr == limit ? 0 : ovrd;
		
		pExt->SetNewOverlayAt(pos, overlay);
		pExt->SetOverlayDataAt(pos, overlayData);
	}

	static void remove_overlay(int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int pos = CMapData::Instance->GetCoordIndex(x, y);
		CMapDataExt::GetExtension()->SetNewOverlayAt(pos, 0xFFFF);
		CMapData::Instance->SetOverlayDataAt(pos, 0);
		CLuaConsole::needRedraw = true;
	}

	static void smooth_ore(int Y1, int X1, int Y2, int X2)
	{
		int x1, x2, y1, y2;
		if (Y1 == 0 && Y1 == X1 && X1 == Y2 && Y2 == X2)
		{
			x1 = 0;
			y1 = 0;
			x2 = CMapData::Instance->MapWidthPlusHeight;
			y2 = CMapData::Instance->MapWidthPlusHeight;
		}
		else
		{
			if (X1 < X2) {
				x1 = X1;
				x2 = X2;
			}
			else {
				x2 = X1;
				x1 = X2;
			}
			if (Y1 < Y2) {
				y1 = Y1;
				y2 = Y2;
			}
			else {
				y2 = Y1;
				y1 = Y2;
			}
		}
		for (int x = x1; x < x2; ++x)
		{
			for (int y = y1; y < y2; ++y)
			{
				if (!CMapData::Instance->IsCoordInMap(x, y))
					continue;
				CMapData::Instance->SmoothTiberium(CMapData::Instance->GetCoordIndex(x, y));
			}
		}	
		CLuaConsole::needRedraw = true;
	}

	static void place_wall(int y, int x, int wall, int damageStage)
	{
		damageStage--; // to fit lua
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;
		auto& walls = CViewObjectsExt::WallDamageStages;
		if (walls.find(wall) != walls.end())
		{
			if (damageStage == -1)
				damageStage = STDHelpers::RandomSelectInt(0, walls[wall]);
			else if (damageStage >= walls[wall])
			{
				std::ostringstream oss;
				oss << "Wall: " << wall << ", Invalid Damage Stage:" << damageStage + 1;
				write_lua_console(oss.str());
				return;
			}	
		}
		else
		{
			std::ostringstream oss;
			oss << "Invalid Wall: " << wall;
			write_lua_console(oss.str());
			return;
		}
		CLuaConsole::needRedraw = true;
		int pos = CMapData::Instance->GetCoordIndex(x, y);
		CMapDataExt::PlaceWallAt(pos, wall, damageStage);
	}

	static int place_waypoint(int y, int x, int index = -1)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y) || !MapFormat::CanPackCell(x, y))
			return -1;
		int oldWp = CMapData::Instance->GetCellAt(x, y)->Waypoint;
		if (oldWp > -1)
		{
			write_lua_console(std::format("Waypoint {} already exists at ({},{}), abort.", 
				CINIExt::CurrentDocument->GetKeyAt("Waypoints", oldWp).GetString(), x, y));
			return atoi(CINIExt::CurrentDocument->GetKeyAt("Waypoints", oldWp));
		}

		CLuaConsole::needRedraw = true;
		if (index < 0)
		{
			index = atoi(CINIExt::CurrentDocument->GetAvailableKey("Waypoints"));
		}
		FString key;
		FString value;
		key.Format("%d", index);
		value.Format("%d", x * 1000 + y);
		CINIExt::CurrentDocument->WriteString("Waypoints", key, value);
		CMapData::Instance->UpdateFieldWaypointData(false);
		return index;
	}

	static void remove_waypoint(int index)
	{
		CLuaConsole::needRedraw = true;
		if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
		{
			FString key;
			key.Format("%d", index);
			if (CINIExt::CurrentDocument->KeyExists("Waypoints", key))
			{
				auto&& value = pSection->GetString(key);
				int x = atoi(value) / 1000;
				int y = atoi(value) % 1000;
				CINIExt::CurrentDocument->DeleteKey(pSection, key);
				CMapData::Instance->UpdateFieldWaypointData(false);

				if (CMapData::Instance->IsMultiOnly())
				{
					int k, l;
					for (k = -1; k < 2; k++)
						for (l = -1; l < 2; l++)
							CMapData::Instance->UpdateMapPreviewAt(x + k, y + l);
				}
			}
		}
	}

	static void remove_waypoint_at(int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;
		int index = CMapData::Instance->GetCellAt(x, y)->Waypoint;
		if (index > -1)
			remove_waypoint(atoi(CINIExt::CurrentDocument->GetKeyAt("Waypoints", index)));
	}

	static int get_waypoint(int index)
	{
		if (auto pSection = CINIExt::CurrentDocument->GetSection("Waypoints"))
		{
			if (auto pKey = pSection->GetKeyAt(index))
				return atoi(pKey->GetString());
		}
		return -1;
	}

	static std::string get_string(std::string section, std::string key, std::string def = "", std::string loadFrom = "map")
	{
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}
			return ini->GetString(section.c_str(), key.c_str(), def.c_str()).GetString();
		}
		
		MultimapHelper mmh;
		ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
		return std::string(mmh.GetString(section.c_str(), key.c_str(), def.c_str()));
	}

	static int get_integer(std::string section, std::string key, int def = 0, std::string loadFrom = "map")
	{
		auto result = get_string(section, key, "", loadFrom);
		int ret = 0;
		if (sscanf_s(result.c_str(), "%d", &ret) == 1)
			return ret;
		return def;
	}

	static float get_float(std::string section, std::string key, float def = 0.0f, std::string loadFrom = "map")
	{
		auto result = get_string(section, key, "", loadFrom);
		float ret = 0.0f;
		if (sscanf_s(result.c_str(), "%f", &ret) == 1)
		{
			if (strchr(result.c_str(), '%%'))
				ret *= 0.01f;
			return ret;
		}
		return def;
	}

	static bool get_bool(std::string section, std::string key, bool def = false, std::string loadFrom = "map")
	{
		auto result = get_string(section, key, "", loadFrom);
		switch (toupper(static_cast<unsigned char>(result[0])))
		{
		case '1':
		case '2':
		case '3':
		case '4':
		case '5':
		case '6':
		case '7':
		case '8':
		case '9':
		case 'T':
		case 'Y':
			return true;
		case '0':
		case 'F':
		case 'N':
			return false;
		default:
			return def;
		}
	}

	static std::set<std::string> get_sections(std::string loadFrom = "map")
	{
		std::set<std::string> ret;
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}

			auto itr = ini->Dict.begin();
			for (size_t i = 0, sz = ini->Dict.size(); i < sz; ++i, ++itr)
			{
				ret.insert(itr->first.GetString());
			}
			return ret;
		}

		MultimapHelper mmh;
		ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
		for (auto pINI : mmh.GetINIData())
		{
			if (pINI)
			{
				auto itr = pINI->Dict.begin();
				for (size_t i = 0, sz = pINI->Dict.size(); i < sz; ++i, ++itr)
				{
					ret.insert(itr->first.GetString());
				}
			}
		}
		return ret;
	}

	static std::vector<std::string> get_keys(std::string section, std::string loadFrom = "map")
	{
		std::vector<std::string> ret;
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}
			if (auto pSection = ini->GetSection(section.c_str()))
			{
				for (auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(key.GetString());
				}
			}
			return ret;
		}

		MultimapHelper mmh;
		ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
		for (auto& [key, value] : mmh.GetUnorderedUnionSection(section.c_str()))
		{
			ret.push_back(key.GetString());
		}
		return ret;
	}
	
	static std::vector<std::string> get_values(std::string section, std::string loadFrom = "map")
	{
		std::vector<std::string> ret;
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}
			if (auto pSection = ini->GetSection(section.c_str()))
			{
				for (auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(value.GetString());
				}
			}
			return ret;
		}

		MultimapHelper mmh;
		ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
		for (auto& [key, value] : mmh.GetUnorderedUnionSection(section.c_str()))
		{
			ret.push_back(value.GetString());
		}
		return ret;
	}

	static std::vector<std::pair<std::string, std::string>> get_key_value_pairs(std::string section, std::string loadFrom = "map")
	{
		std::vector<std::pair<std::string, std::string>>  ret;
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}
			if (auto pSection = ini->GetSection(section.c_str()))
			{
				for (auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(std::make_pair(key.GetString(), value.GetString()));
				}
			}
			return ret;
		}

		MultimapHelper mmh;
		ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
		for (auto& [key, value] : mmh.GetUnorderedUnionSection(section.c_str()))
		{
			ret.push_back(std::make_pair(key.GetString(), value.GetString()));
		}
		return ret;
	}

	static std::vector<std::pair<int, std::string>> get_ordered_values(std::string section, std::string loadFrom = "map")
	{
		std::vector<std::pair<int, std::string>>  ret;
		auto endsWithIni = [](const std::string& str) {
			size_t strLength = str.length();
			size_t iniLength = 4;
			if (strLength < iniLength) {
				return false;
			}

			return (str.compare(strLength - iniLength, iniLength, ".ini") == 0);
			};

		std::transform(loadFrom.begin(), loadFrom.end(), loadFrom.begin(),
			[](unsigned char c) { return std::tolower(c); });
		if (endsWithIni(loadFrom))
		{
			CINI* ini;
			if (LoadedINIs.find(loadFrom) != LoadedINIs.end())
			{
				ini = LoadedINIs[loadFrom];
			}
			else
			{
				ini = GameCreate<CINI>();
				LoadedINIs[loadFrom] = ini;
				CLoading::Instance->LoadTSINI(loadFrom.c_str(), ini, TRUE);
			}
			if (auto pSection = ini->GetSection(section.c_str()))
			{
				std::map<int, FString> collector;

				for (auto& pair : pSection->GetIndices())
					collector[pair.second] = pair.first;

				for (auto& pair : collector)
				{
					const auto& contains = pair.second;
					const auto& value = pSection->GetEntities().find(contains)->second;
					ret.push_back(std::make_pair(pair.first, value.GetString()));
				}
			}
		}
		else
		{
			MultimapHelper mmh;
			ExtraWindow::LoadFrom(mmh, loadFrom.c_str());
			auto&& entries = mmh.ParseIndicies(section.c_str(), true);
			for (size_t i = 0, sz = entries.size(); i < sz; i++)
			{
				ret.push_back(std::make_pair(i, entries[i].GetString()));
			}
		}
		return ret;
	}

	static void write_string(std::string section, std::string key, std::string value)
	{
		CINIExt::CurrentDocument->WriteString(section.c_str(), key.c_str(), value.c_str());
	}

	static void delete_key(std::string section, std::string key)
	{
		CINIExt::CurrentDocument->DeleteKey(section.c_str(), key.c_str());
	}

	static void delete_section(std::string section)
	{
		CINIExt::CurrentDocument->DeleteSection(section.c_str());
	}

	static std::string get_free_waypoint()
	{
		return CINIExt::CurrentDocument->GetAvailableKey("Waypoints").GetString();
	}

	static std::string get_free_key(std::string section)
	{
		return CINIExt::CurrentDocument->GetAvailableKey(section.c_str()).GetString();
	}

	static std::string get_param(std::string section, std::string key, int index, std::string delimiter = ",", std::string loadFrom = "map")
	{
		index--;// to fit lua 
		auto&& str = get_string(section, key, "", loadFrom);
		auto&& atoms = split_string(str, delimiter);
		if (atoms.size() > index) 
		{
			return atoms[index];
		}
		return "";
	}

	static std::string get_param(std::string str, int index, std::string delimiter = ",")
	{
		index--;// to fit lua 
		auto&& atoms = split_string(str, delimiter);
		if (atoms.size() > index) 
		{
			return atoms[index];
		}
		return "";
	}

	static void set_param(std::string section, std::string key, std::string value, int index, std::string delimiter = ",")
	{
		index--;// to fit lua 
		auto&& str = get_string(section, key, "");
		auto&& atoms = split_string(str, delimiter);
		if (atoms.size() > index)
		{
			std::string fullValue;
			for (int i = 0; i < atoms.size(); ++i)
			{
				auto& atom = atoms[i];
				if (i == index)
					atom = value;
				fullValue += atom;
				if (i != atoms.size() - 1)
					fullValue += delimiter[0];
			}
			write_string(section, key, fullValue);
		}
	}

	static std::string set_param(std::string str, std::string value, int index, std::string delimiter = ",")
	{
		index--;// to fit lua 
		auto&& atoms = split_string(str, delimiter);
		if (atoms.size() > index)
		{
			std::string fullValue;
			for (int i = 0; i < atoms.size(); ++i)
			{
				auto& atom = atoms[i];
				if (i == index)
					atom = value;
				fullValue += atom;
				if (i != atoms.size() - 1)
					fullValue += delimiter[0];
			}
			return fullValue;
		}
		return str;
	}
	
	static std::string trim_index(std::string value)
	{
		char ch = ' ';
		size_t pos = value.find(ch);

		if (pos != std::string::npos) {
			std::string result = value.substr(0, pos);
			return result;
		}
		return value;
	}

	static void place_infantry(std::string house, std::string type, int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int coord = CMapData::Instance->GetCoordIndex(x, y);
		CMapData::Instance->SetInfantryData(NULL, type.c_str(), house.c_str(), coord, -1);
		CLuaConsole::needRedraw = true;
	}

	static void remove_infantry(int indexY, int x = -1, int pos = -1)
	{
		if (x < 0)
		{
			CMapData::Instance->DeleteInfantryData(indexY);
			CMapData::Instance->UpdateFieldInfantryData(FALSE);
			CLuaConsole::needRedraw = true;
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return;

			int idx = CMapDataExt::GetInfantryAt(CMapData::Instance->GetCoordIndex(x, indexY), pos);
			if (idx > -1)
			{
				CMapData::Instance->DeleteInfantryData(idx);
				CMapData::Instance->UpdateFieldInfantryData(FALSE);
				CLuaConsole::needRedraw = true;
			}
		}
	}

	static infantry get_infantry(int indexY, int x = -1, int pos = -1)
	{
		infantry ret{ "","" ,-1 ,-1 };
		if (x < 0)
		{
			CInfantryData obj;
			CMapData::Instance->GetInfantryData(indexY, obj);
			if (!obj.Flag)
				return infantry::convert(obj);
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
			{
				return ret;
			}

			int idx = CMapDataExt::GetInfantryAt(CMapData::Instance->GetCoordIndex(x, indexY), pos);
			if (idx > -1)
			{
				CInfantryData obj;
				CMapData::Instance->GetInfantryData(idx, obj);
				if (!obj.Flag)
					return infantry::convert(obj);
			}
		}
		return ret;
	}

	static void place_unit(std::string house, std::string type, int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int coord = CMapData::Instance->GetCoordIndex(x, y);
		CMapData::Instance->SetUnitData(NULL, type.c_str(), house.c_str(), coord, "");
		CLuaConsole::needRedraw = true;
	}

	static void remove_unit(int indexY, int x = -1)
	{
		if (x < 0)
		{
			CMapData::Instance->DeleteUnitData(indexY);
			CLuaConsole::needRedraw = true;
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Unit;
			if (idx > -1)
			{
				CMapData::Instance->DeleteUnitData(idx);
				CLuaConsole::needRedraw = true;
			}
		}
	}
	
	static unit get_unit(int indexY, int x = -1)
	{
		unit ret = { "","",-1,-1 };
		if (x < 0)
		{
			CUnitData obj;
			CMapData::Instance->GetUnitData(indexY, obj);
			return unit::convert(obj);
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return ret;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Unit;
			if (idx > -1)
			{
				CUnitData obj;
				CMapData::Instance->GetUnitData(idx, obj);
				return unit::convert(obj);
			}
		}
		return ret;
	}

	static void place_aircraft(std::string house, std::string type, int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int coord = CMapData::Instance->GetCoordIndex(x, y);
		CMapData::Instance->SetAircraftData(NULL, type.c_str(), house.c_str(), coord, "");
		CLuaConsole::needRedraw = true;
	}

	static void remove_aircraft(int indexY, int x = -1)
	{
		if (x < 0)
		{
			CMapData::Instance->DeleteAircraftData(indexY);
			CLuaConsole::needRedraw = true;
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Aircraft;
			if (idx > -1)
			{
				CMapData::Instance->DeleteAircraftData(idx);
				CLuaConsole::needRedraw = true;
			}
		}
	}

	static aircraft get_aircraft(int indexY, int x = -1)
	{
		aircraft ret = { "","",-1,-1 };
		if (x < 0)
		{
			CAircraftData obj;
			CMapData::Instance->GetAircraftData(indexY, obj);
			return aircraft::convert(obj);
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return ret;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Aircraft;
			if (idx > -1)
			{
				CAircraftData obj;
				CMapData::Instance->GetAircraftData(idx, obj);
				return aircraft::convert(obj);
			}
		}
		return ret;
	}

	static void place_building(std::string house, std::string type, int y, int x, bool ignoreOverlap = false)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		int coord = CMapData::Instance->GetCoordIndex(x, y);
		auto oldCheck = ExtConfigs::PlaceStructureOverlappingCheck;
		if (ignoreOverlap)
		{
			ExtConfigs::PlaceStructureOverlappingCheck = false;
		}
		CMapData::Instance->SetBuildingData(NULL, type.c_str(), house.c_str(), coord, "");
		ExtConfigs::PlaceStructureOverlappingCheck = oldCheck;

		CLuaConsole::needRedraw = true; 
		CLuaConsole::updateBuilding = true;
	}

	static void remove_building(int indexY, int x = -1)
	{
		if (x < 0)
		{
			CMapDataExt::DeleteBuildingByIniID = true;
			CMapData::Instance->DeleteBuildingData(indexY);
			CLuaConsole::needRedraw = true;
			CMapDataExt::DeleteBuildingByIniID = false;
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Structure;
			if (idx > -1)
			{
				CMapData::Instance->DeleteBuildingData(idx);
				CLuaConsole::needRedraw = true;
			}
		}

	}

	static building get_building(int indexY, int x = -1)
	{
		building ret = { "","",-1,-1 };
		if (x < 0)
		{
			CBuildingData obj;
			CMapDataExt::GetBuildingDataByIniID(indexY, obj);
			return building::convert(obj);
		}
		else
		{
			if (!CMapData::Instance->IsCoordInMap(x, indexY))
				return ret;

			auto idx = CMapData::Instance->GetCellAt(x, indexY)->Structure;
			if (idx > -1)
			{
				CBuildingData obj;
				CMapData::Instance->GetBuildingData(idx, obj);
				return building::convert(obj);
			}
		}
		return ret;
	}

	static std::vector<building> get_buildings()
	{
		std::vector<building> ret;
		for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Structures"); ++i)
		{
			auto obj = get_building(i);
			if (!obj.TypeID.empty())
				ret.push_back(std::move(obj));
		}
		return ret;
	}

	static sol::table get_building_foundation(const std::string& id)
	{
		sol::table ret = CLuaConsole::Lua.create_table();
		int idx = CMapDataExt::GetBuildingTypeIndex(id.c_str());
		if (idx < 0)
		{
			ret[1] = 1;
			ret[2] = 1;
			ret[3] = 0;
			return ret;
		}
		auto itr = CMapDataExt::BuildingDataExts.find(idx);
		if (itr == CMapDataExt::BuildingDataExts.end())
		{
			ret[1] = 1;
			ret[2] = 1;
			ret[3] = 0;
			return ret;
		}
		const auto& DataExt = itr->second;
		ret[1] = DataExt.Width;
		ret[2] = DataExt.Height;
		ret[3] = DataExt.IsCustomFoundation() ? 1 : 0;
		return ret;
	}

	static sol::table get_building_cells(const std::string& id)
	{
		sol::table ret = CLuaConsole::Lua.create_table();
		int idx = CMapDataExt::GetBuildingTypeIndex(id.c_str());
		if (idx < 0)
		{
			sol::table cell = CLuaConsole::Lua.create_table();
			cell[1] = 0;
			cell[2] = 0;
			ret[1] = cell;
			return ret;
		}
		auto itr = CMapDataExt::BuildingDataExts.find(idx);
		if (itr == CMapDataExt::BuildingDataExts.end())
		{
			sol::table cell = CLuaConsole::Lua.create_table();
			cell[1] = 0;
			cell[2] = 0;
			ret[1] = cell;
			return ret;
		}
		const auto& DataExt = itr->second;
		if (!DataExt.IsCustomFoundation())
		{
			int i = 1;
			for (int y = 0; y < DataExt.Height; ++y)
			{
				for (int x = 0; x < DataExt.Width; ++x)
				{
					sol::table cell = CLuaConsole::Lua.create_table();
					cell[1] = x;
					cell[2] = y;
					ret[i++] = cell;
				}
			}
			return ret;
		}
		int i = 1;
		for (const auto& coord : *DataExt.Foundations)
		{
			sol::table cell = CLuaConsole::Lua.create_table();
			cell[1] = coord.X;
			cell[2] = coord.Y;
			ret[i++] = cell;
		}
		return ret;
	}

	static std::vector<aircraft> get_aircrafts()
	{
		std::vector<aircraft> ret;
		for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Aircraft"); ++i)
		{
			auto obj = get_aircraft(i);
			if (!obj.TypeID.empty())
				ret.push_back(std::move(obj));
		}
		return ret;
	}

	static std::vector<infantry> get_infantries()
	{
		std::vector<infantry> ret;
		for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Infantry"); ++i)
		{
			auto obj = get_infantry(i);
			if (!obj.TypeID.empty())
				ret.push_back(std::move(obj));
		}
		return ret;
	}

	static std::vector<unit> get_units()
	{
		std::vector<unit> ret;
		for (int i = 0; i < CINIExt::CurrentDocument->GetKeyCount("Units"); ++i)
		{
			auto obj = get_unit(i);
			if (!obj.TypeID.empty())
				ret.push_back(std::move(obj));
		}
		return ret;
	}

	static std::vector<std::string> get_available_houses()
	{
		std::vector<std::string> ret;
		if (CMapData::Instance->IsMultiOnly())
		{
			ret.push_back("Neutral");
			ret.push_back("Special");
			if (ExtConfigs::PlayerAtXForTechnos)
			{
				ret.push_back("<Player @ A>");
				ret.push_back("<Player @ B>");
				ret.push_back("<Player @ C>");
				ret.push_back("<Player @ D>");
				ret.push_back("<Player @ E>");
				ret.push_back("<Player @ F>");
				ret.push_back("<Player @ G>");
				ret.push_back("<Player @ H>");
			}
		}
		else
		{
			if (auto pSection = CINIExt::CurrentDocument->GetSection("Houses"))
			{
				for (const auto& [key, value] : pSection->GetEntities())
				{
					ret.push_back(value.GetString());
				}
			}
		}
		return ret;
	}

	static void place_celltag(int y, int x, std::string id)
	{
		if (!MapFormat::CanPackCell(x, y))
			return;
		FString key;
		key.Format("%d", x * 1000 + y);
		if (CINIExt::CurrentDocument->KeyExists("CellTags", key))
		{
			write_lua_console(std::format("CellTag {} already exists at ({},{}), abort.",
				CINIExt::CurrentDocument->GetString("CellTags", key).GetString(), x, y));
			return;
		}
		CINIExt::CurrentDocument->WriteString("CellTags", key, id.c_str());
		CLuaConsole::needRedraw = true;
		CLuaConsole::updateCellTag = true;
	}

	static void remove_celltags(std::string id)
	{
		std::vector<FString> keys;
		if (auto pSection = CINIExt::CurrentDocument->GetSection("CellTags"))
		{
			for (const auto& [key, value] : pSection->GetEntities())
			{
				if (value == id.c_str())
					keys.push_back(key);
			}
		}
		for (const auto& key : keys)
		{
			CINIExt::CurrentDocument->DeleteKey("CellTags", key);
		}
		CLuaConsole::needRedraw = true;
		CLuaConsole::updateCellTag = true;
	}

	static void remove_celltag(int y, int x)
	{
		FString key;
		key.Format("%d", x * 1000 + y);
		CINIExt::CurrentDocument->DeleteKey("CellTags", key);
		CLuaConsole::needRedraw = true;
		CLuaConsole::updateCellTag = true;
	}

	static void place_node(std::string house, std::string type, int y, int x, int index = -1)
	{
		if (CMapData::Instance->IsMultiOnly())
			return;
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		if (auto pHouse = CINIExt::CurrentDocument->GetSection(house.c_str()))
		{
			FString value;
			value.Format("%s,%d,%d", type.c_str(), y, x);
			if (index < 0)
			{
				for (int i = 0; i < 1000; ++i)
				{
					FString key;
					key.Format("%03d", i);
					if (!CINIExt::CurrentDocument->KeyExists(house.c_str(), key))
					{
						FString count;
						count.Format("%d", i + 1);
						CINIExt::CurrentDocument->WriteString(house.c_str(), "NodeCount", count);
						CINIExt::CurrentDocument->WriteString(house.c_str(), key, value);
						CLuaConsole::updateNode = true;
						CLuaConsole::needRedraw = true;
						break;
					}
				}
			}
			else
			{
				std::vector<FString> nodes;
				int nodeCount = CINIExt::CurrentDocument->GetInteger(house.c_str(), "NodeCount", 0);
				for (int i = 0; i < nodeCount; ++i)
				{
					FString key;
					key.Format("%03d", i);
					if (CINIExt::CurrentDocument->KeyExists(house.c_str(), key))
					{
						nodes.push_back(CINIExt::CurrentDocument->GetString(house.c_str(), key));
					}
				}
				if (index > nodes.size()) index = nodes.size();
				nodes.insert(nodes.begin() + index, value);
				int i = 0;
				for (const auto& node : nodes)
				{
					FString key;
					key.Format("%03d", i);
					CINIExt::CurrentDocument->WriteString(house.c_str(), key, node);
					i++;
				}
				FString count;
				count.Format("%d", nodes.size());
				CINIExt::CurrentDocument->WriteString(house.c_str(), "NodeCount", count);
				CLuaConsole::updateNode = true;
				CLuaConsole::needRedraw = true;
			}
		}
	}

	static void remove_node(int y, int x)
	{
		if (CMapData::Instance->IsMultiOnly())
			return;
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return;

		const auto& node = CMapData::Instance->GetCellAt(x, y)->BaseNode;
		CMapData::Instance->DeleteBaseNodeData(node.House, node.BasenodeID);
		CLuaConsole::needRedraw = true;
	}

	static cell get_cell(int y, int x)
	{
		cell c;

		if (!CMapData::Instance->IsCoordInMap(x, y))
		{
			c.X = -1;
			c.Y = -1;
			c.X = -1;
			c.Y = -1;
			c.Unit = -1;
			c.Infantry_1 = -1;
			c.Infantry_2 = -1;
			c.Infantry_3 = -1;
			c.Aircraft = -1;
			c.Structure = -1;
			c.TypeListIndex = -1;
			c.Terrain = -1;
			c.TerrainType = -1;
			c.Smudge = -1;
			c.SmudgeType = -1;
			c.Waypoint = -1;
			c.BuildingID = -1;
			c.BasenodeID = -1;
			c.House = "";
			c.Overlay = 0xFFFF;
			c.OverlayData = 0;
			c.TileIndex = -1;
			c.TileIndexHiPart = -1;
			c.TileSubIndex = -1;
			c.Height = -1;
			c.IceGrowth = -1;
			c.CellTag = -1;
			c.Tube = -1;
			c.TubeDataIndex = -1;
			c.StatusFlag = -1;
			c.NotAValidCell = false;
			c.IsHiddenCell = false;
			c.RedrawTerrain = false;
			c.CliffHack = false;
			c.AltIndex = false;
			return c;
		}

		int pos = CMapData::Instance->GetCoordIndex(x, y);
		auto pCell = CMapData::Instance->GetCellAt(pos);
		auto& pCellExt = CMapDataExt::CellDataExts[pos];
		c.X = x;
		c.Y = y;
		c.Unit = pCell->Unit;
		c.Infantry_1 = pCell->Infantry[0];
		c.Infantry_2 = pCell->Infantry[1];
		c.Infantry_3 = pCell->Infantry[2];
		c.Aircraft = pCell->Aircraft;
		c.Structure = pCell->Structure > -1 ? CMapDataExt::StructureIndexMap[pCell->Structure] : -1;
		c.TypeListIndex = pCell->TypeListIndex;
		c.Terrain = pCell->Terrain;
		c.TerrainType = pCell->TerrainType;
		c.Smudge = pCell->Smudge;
		c.SmudgeType = pCell->SmudgeType;
		c.Waypoint = pCell->Waypoint;
		c.BuildingID = pCell->BaseNode.BuildingID;
		c.BasenodeID = pCell->BaseNode.BasenodeID;
		c.House = pCell->BaseNode.House.GetString();
		c.Overlay = pCellExt.NewOverlay;
		c.OverlayData = pCell->OverlayData;
		c.TileIndex = pCell->TileIndex == 0xFFFF ? 0 : pCell->TileIndex;
		c.TileIndexHiPart = pCell->TileIndexHiPart;
		c.TileSubIndex = pCell->TileSubIndex;
		c.Height = pCell->Height;
		c.IceGrowth = pCell->IceGrowth;
		c.CellTag = pCell->CellTag;
		c.Tube = pCell->Tube;
		c.TubeDataIndex = pCell->TubeDataIndex;
		c.StatusFlag = pCell->StatusFlag;
		c.NotAValidCell = pCell->Flag.NotAValidCell > 0 ? true : false;
		c.IsHiddenCell = pCell->Flag.IsHiddenCell > 0 ? true : false;
		c.RedrawTerrain = pCell->Flag.RedrawTerrain > 0 ? true : false;
		c.CliffHack = pCell->Flag.CliffHack > 0 ? true : false;
		c.AltIndex = pCell->Flag.AltIndex;
		return c;
	}

	static std::vector<cell> get_cells()
	{
		std::vector<cell> ret;
		for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; ++x)
		{
			for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; ++y)
			{
				if (CMapData::Instance->IsCoordInMap(x, y))
				{
					ret.push_back(get_cell(y, x));
				}
			}
		}
		return ret;
	}

	static std::vector<cell> get_multi_selected_cells()
	{
		std::vector<cell> ret;
		for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; ++x)
		{
			for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; ++y)
			{
				if (CMapData::Instance->IsCoordInMap(x, y))
				{
					if (MultiSelection::IsSelected(x, y))
						ret.push_back(get_cell(y, x));
				}
			}
		}
		return ret;
	}

	static std::vector<cell> get_hidden_cells()
	{
		std::vector<cell> ret;
		for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; ++x)
		{
			for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; ++y)
			{
				if (CMapData::Instance->IsCoordInMap(x, y))
				{
					if (CMapDataExt::IsHiddenCell(CMapData::Instance->GetCellAt(x, y)))
						ret.push_back(get_cell(y, x));
				}
			}
		}
		return ret;
	}

	static void place_whole_tile(int y, int x, int tileIdx)
	{
		CMapDataExt::GetExtension()->PlaceTileAt(x, y, tileIdx);
		CLuaConsole::needRedraw = true;
	}

	static void place_tile(int y, int x, tile tile, int height = -1, int altType = -1)
	{
		if (!tile.Valid) return;
		if (!CMapData::Instance->IsCoordInMap(x, y)) return;
		auto pExt = CMapDataExt::GetExtension();
		auto cell = pExt->GetCellAt(x, y);
		cell->TileIndex = tile.TileIndex;
		cell->TileSubIndex = tile.TileSubIndex;
		if (altType < 0)
			altType = STDHelpers::RandomSelectInt(0, pExt->TileData[tile.TileIndex].AltTypeCount + 1);
		else if (altType > pExt->TileData[tile.TileIndex].AltTypeCount)
			altType = pExt->TileData[tile.TileIndex].AltTypeCount;
		cell->Flag.AltIndex = altType;
		if (height == -1)
			height = cell->Height + tile.Height;
		pExt->SetHeightAt(x, y, height);
		pExt->UpdateMapPreviewAt(x, y);
		CLuaConsole::needRedraw = true;
	}

	static void set_height(int y, int x, int height)
	{
		CMapDataExt::GetExtension()->SetHeightAt(x, y, height);
		CLuaConsole::needRedraw = true;
	}

	static void hide_tile(int y, int x, int type = 0)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y)) return;
		auto cell = CMapData::Instance->GetCellAt(x, y);
		if (type == 1)
			cell->Flag.IsHiddenCell = true;
		else if (type == 2)
			cell->Flag.IsHiddenCell = false;
		else if (type == 3)
			cell->Flag.IsHiddenCell ^= 1;
		CLuaConsole::needRedraw = true;
	}

	static void hide_tile_set(int index, int type = 0)
	{
		if (index >= 0 && index < CMapDataExt::TileSet_starts.size() - 1) {
			for (int i = CMapDataExt::TileSet_starts[index]; i < CMapDataExt::TileSet_starts[index + 1]; i++) {
				if (type == 1) {
					(*CTileTypeClass::Instance)[i].IsHidden = 1;
				}
				else if (type == 2) {
					(*CTileTypeClass::Instance)[i].IsHidden = 0;
				}
				else if (type == 3) {
					(*CTileTypeClass::Instance)[i].IsHidden ^= 1;
				}
			}
			CLuaConsole::needRedraw = true;
		}
	}
	
	static void multi_select_tile(int y, int x, int type = 0)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y)) return;
		if (type == 1) {
			MultiSelection::AddCoord(x, y);
		}
		else if (type == 2) {
			MultiSelection::RemoveCoord(x, y);
		}
		else if (type == 3) {
			MultiSelection::ReverseStatus(x, y);
		}
		CLuaConsole::needRedraw = true;
	}

	static void multi_select_tile_set(int index, int type = 0)
	{
		if (index >= 0 && index < CMapDataExt::TileSet_starts.size() - 1) {
			for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; x++) {
				for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; y++) {
					if (!CMapData::Instance->IsCoordInMap(x, y)) continue;
					auto cell = CMapData::Instance->GetCellAt(x, y);
					int tileIdx = CMapDataExt::GetSafeTileIndex(cell->TileIndex);
					if (tileIdx >= CMapDataExt::TileSet_starts[index] && tileIdx < CMapDataExt::TileSet_starts[index + 1]) {
						if (type == 1) {
							MultiSelection::AddCoord(x, y);
						}
						else if (type == 2) {
							MultiSelection::RemoveCoord(x, y);
						}
						else if (type == 3) {
							MultiSelection::ReverseStatus(x, y);
						}
					}
				}
			}
			CLuaConsole::needRedraw = true;
		}
	}

	static void create_shore(int Y1, int X1, int Y2, int X2)
	{
		int x1, x2, y1, y2;
		if (X1 < X2) {
			x1 = X1;
			x2 = X2;
		}
		else {
			x2 = X1;
			x1 = X2;
		}
		if (Y1 < Y2) {
			y1 = Y1;
			y2 = Y2;
		}
		else {
			y2 = Y1;
			y1 = Y2;
		}
		CMapData::Instance->CreateShore(x1, y1, x2, y2);
		CLuaConsole::needRedraw = true;
	}

	static void smooth_lat(int Y1, int X1, int Y2, int X2)
	{
		int x1, x2, y1, y2;
		if (X1 < X2) {
			x1 = X1;
			x2 = X2;
		}
		else {
			x2 = X1;
			x1 = X2;
		}
		if (Y1 < Y2) {
			y1 = Y1;
			y2 = Y2;
		}
		else {
			y2 = Y1;
			y1 = Y2;
		}
		for (int x = x1; x < x2; ++x)
		{
			for (int y = y1; y < y2; ++y)
			{
				CMapDataExt::SmoothTileAt(x, y);
			}
		}
		CLuaConsole::needRedraw = true;
	}

	static void create_slope(int Y1, int X1, int Y2, int X2)
	{
		int x1, x2, y1, y2;
		if (X1 < X2) {
			x1 = X1;
			x2 = X2;
		}
		else {
			x2 = X1;
			x1 = X2;
		}
		if (Y1 < Y2) {
			y1 = Y1;
			y2 = Y2;
		}
		else {
			y2 = Y1;
			y1 = Y2;
		}
		for (int x = x1; x < x2; ++x)
		{
			for (int y = y1; y < y2; ++y)
			{
				CMapDataExt::CreateSlopeAt(x, y);
			}
		}
		CLuaConsole::needRedraw = true;
	}

	static void update_minimap(int Y = -1, int X = -1)
	{
		if (X < 0 || Y < 0)
		{
			for (int x = 0; x < CMapData::Instance->MapWidthPlusHeight; ++x)
			{
				for (int y = 0; y < CMapData::Instance->MapWidthPlusHeight; ++y)
				{
					if (CMapData::Instance->IsCoordInMap(x, y))
					{
						CMapData::Instance->UpdateMapPreviewAt(x, y);
					}
				}
			}
		}
		else
		{
			CMapData::Instance->UpdateMapPreviewAt(X, Y);
		}
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.Minimap.m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
	}

	static bool save_map(sol::optional<std::string> filepath, sol::optional<int> previewOptionOpt)
	{
		FString target;
		if (filepath.has_value() && !filepath->empty())
			target = filepath->c_str();
		else
			target = CFinalSunApp::MapPath();

		if (target.IsEmpty())
		{
			write_lua_console("save_map: no save path available. The map has not been saved to a file yet, please specify a path.");
			return false;
		}

		int previewOption = previewOptionOpt.value_or(0);
		if (previewOption < 0)
			previewOption = 0;
		if (previewOption > 2)
			previewOption = 2;

		CMapData::Instance->UpdateINIFile(SaveMapFlag::UpdateMapFieldData);

		if (SaveMapExt::SaveMap(&CINIExt::CurrentDocument, CFinalSunDlg::Instance(), target, previewOption, false, false))
		{
			FString buffer = "Map saved as \"%1\"";
			Translations::GetTranslationItem("FileSaved", buffer);
			Translations::TranslateStringVariables(1, buffer, target);
			write_lua_console(buffer);
			return true;
		}
		write_lua_console("save_map: failed to save the map.");
		return false;
	}

	static bool load_map(std::string file)
	{
		if (file.empty())
		{
			write_lua_console("load_map: no map file specified.");
			return false;
		}
		if (CFinalSunDlgExt::MapValidatorAlive)
		{
			write_lua_console("load_map: cannot load a map while the map validator is running.");
			return false;
		}
		if (!CLoading::IsFileExists(file.c_str()))
		{
			write_lua_console("load_map: file not found: " + file);
			return false;
		}
		CFinalSunDlg::Instance->LoadMap(file.c_str());
		return true;
	}

	static int create_snapshot()
	{
		CMapData::Instance->UpdateINIFile(SaveMapFlag::UpdateMapFieldData);
		auto ini = &CMapData::Instance->INI;
		int version = 1;
		while (snapshots.find(version) != snapshots.end())
			version++;

		auto& snapshot = snapshots[version];
		auto itr = ini->Dict.begin();
		for (size_t i = 0, sz = ini->Dict.size(); i < sz; ++i, ++itr)
		{
			auto& section = snapshot.INI[itr->first];
			for (const auto& [key, value] : itr->second.GetEntities())
			{
				section[key] = value;
			}
		}
		snapshot.Overlay = CMapDataExt::NewOverlay;
		snapshot.OverlayData = CMapDataExt::NewOverlayData;

		for (int i = 0; i < CMapData::Instance->CellDataCount; ++i)
		{
			snapshot.CellDatas.push_back(CMapData::Instance->CellDatas[i]);
		}
		CMapData::Instance->UpdateINIFile(SaveMapFlag::LoadFromINI);
		snapshot.savedTime = getCurrentTime();
		snapshot.fileName = CFinalSunApp::MapPath();
		if (snapshot.fileName == "")
			snapshot.fileName = "New map";
		write_lua_console(std::format("Script has just created snapshot #{}.\n   To restore, type and run \"restore_snapshot({})\".", version, version));
		return version;
	}

	static void restore_snapshot(int version)
	{
		if (snapshots.find(version) == snapshots.end())
		{
			write_lua_console(std::format("Cannot find snapshot #{}", version));
			return;
		}
		auto& snapshot = snapshots[version];
		Logger::Debug("Restoring map snapshot #%d, time point: %s\n", version, formatTime(snapshot.savedTime).c_str());
		if (CINIExt::CurrentDocument->GetString("Map", "Theater") != snapshot.INI["Map"]["Theater"])
		{
			write_lua_console(std::format("Cannot restore snapshot #{}, theater dismatch.", version));
			return;
		}

		auto timeSpan = std::chrono::system_clock::now() - snapshot.savedTime.time;
		std::string title = Translations::TranslateOrDefault("LuaConsole.SnapshotConfirmTitle", "Are you sure to restore the snapshot?");
		FString text;
		text.Format(Translations::TranslateOrDefault("LuaConsole.SnapshotConfirmMessage"
				, "Snapshot timepoint: %s\nTime span: %s\nMap file name: %s")
			, formatTime(snapshot.savedTime).c_str()
			, formatTimeInterval(std::chrono::duration_cast<std::chrono::seconds>(timeSpan)).c_str()
				, snapshot.fileName.c_str());
	
		if (!CLuaConsole::yoloMode)
		{
			if (message_box(text, title, 1) == IDCANCEL)
				return;
		}

		auto ini = &CMapData::Instance->INI;

		RECT newSize = { 0,0,0,0 };
		auto&& ns = STDHelpers::SplitString(snapshot.INI["Map"]["Size"], 3);
		newSize.right = atoi(ns[2]);
		newSize.bottom = atoi(ns[3]);
		RECT oldSize = { 0,0,0,0 };
		auto&& os = STDHelpers::SplitString(ini->GetString("Map", "Size"), 3);
		oldSize.right = atoi(os[2]);
		oldSize.bottom = atoi(os[3]);
		if (newSize.right != oldSize.right || newSize.bottom != oldSize.bottom)
		{
			MapRect rect{ 0, 0, newSize.right, newSize.bottom };
			CMapDataExt::GetExtension()->ResizeMap_AllocCellData(&rect);
		}

		std::vector<FString> sections;
		auto itr = ini->Dict.begin();
		for (size_t i = 0, sz = ini->Dict.size(); i < sz; ++i, ++itr)
		{
			sections.push_back(itr->first);
		}
		
		for (auto& sec : sections)
			ini->DeleteSection(sec);
		for (const auto& section : snapshot.INI)
		{
			auto pSection = ini->AddSection(section.first);
			for (const auto& [key, value] : section.second)
			{
				ini->WriteString(pSection, key, value);
			}
		}
		CMapDataExt::NewOverlay = snapshot.Overlay;
		CMapDataExt::NewOverlayData = snapshot.OverlayData;

		for (int i = 0; i < CMapData::Instance->CellDataCount; ++i)
		{
			CMapData::Instance->CellDatas[i] = snapshot.CellDatas[i];
		}

		CMapDataExt::UpdateFieldStructureData_Optimized();
		CMapData::Instance->UpdateFieldOverlayData(false);
		CMapData::Instance->UpdateINIFile(SaveMapFlag::LoadFromINI);
		CFinalSunDlg::Instance->MyViewFrame.Minimap.Update();
		CMapDataExt::RefreshAllWindows();
		CLuaConsole::needRedraw = true;
		CLuaConsole::updateMinimap = true;
	}

	static void clear_snapshot()
	{
		snapshots.clear();
	}

	static void save_undo()
	{
		CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
	}

	static void save_undo_objects()
	{
		CMapDataExt::MakeObjectRecord(0x0FFFFFFF);
	}

	static void save_undo_all()
	{
		CMapDataExt::MakeMixedRecord(0, 0, 
			CMapData::Instance->MapWidthPlusHeight,CMapData::Instance->MapWidthPlusHeight,
			0x0FFFFFFF);
	}

	static void do_undo()
	{
		CMapData::Instance->DoUndo();
		CLuaConsole::needRedraw = true;
		CLuaConsole::updateMinimap = true;
	}

	static void save_redo()
	{
		// No longer needed since changed undo redo method
		//CMapData::Instance->SaveUndoRedoData(true, 0, 0, 0, 0);
		//CMapData::Instance->DoUndo();
	}

	static void move_to(int y, int x = -1)
	{
		if (x == -1)
		{
			FString wp;
			wp.Format("%d", y);
			auto pWP = CINIExt::CurrentDocument->GetString("Waypoints", wp, "-1");
			auto second = atoi(pWP);
			if (second >= 0)
			{
				int y = second % 1000;
				int x = second / 1000;
				if (CMapData::Instance->IsCoordInMap(x, y))
				{
					CMapDataExt::CellDataExt_FindCell.X = x;
					CMapDataExt::CellDataExt_FindCell.Y = y;
					CMapDataExt::CellDataExt_FindCell.drawCell = true;
					CIsoViewExt::MoveToMapCoord(x, y);
					CMapDataExt::CellDataExt_FindCell.drawCell = false;
				}
			}
		}
		else
		{
			if (CMapData::Instance->IsCoordInMap(x, y))
			{
				CMapDataExt::CellDataExt_FindCell.X = x;
				CMapDataExt::CellDataExt_FindCell.Y = y;
				CMapDataExt::CellDataExt_FindCell.drawCell = true;
				CIsoViewExt::MoveToMapCoord(x, y);
				CMapDataExt::CellDataExt_FindCell.drawCell = false;
			}
		}
	}

	static std::string ReadFileToString(const std::wstring& path)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file) return {};

		std::ostringstream ss;
		ss << file.rdbuf();
		return ss.str();
	}

	static std::string OpenFileToString()
	{
		HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		bool needUninit = SUCCEEDED(hr);

		IFileOpenDialog* pDialog = nullptr;
		std::string result;

		hr = CoCreateInstance(
			CLSID_FileOpenDialog,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&pDialog)
		);

		if (SUCCEEDED(hr))
		{
			hr = DarkTheme::ShowNativeFileDialog(pDialog, nullptr);
			if (SUCCEEDED(hr))
			{
				IShellItem* pItem = nullptr;
				if (SUCCEEDED(pDialog->GetResult(&pItem)))
				{
					PWSTR pszFilePath = nullptr;
					if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)))
					{
						result = ReadFileToString(pszFilePath);
						CoTaskMemFree(pszFilePath);
					}
					pItem->Release();
				}
			}
			pDialog->Release();
		}

		if (needUninit)
			CoUninitialize();

		return result;
	}

	static bool SaveStringToFile(const std::string& content)
	{
		HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		bool needUninit = SUCCEEDED(hr);

		IFileSaveDialog* pDialog = nullptr;
		bool success = false;

		hr = CoCreateInstance(
			CLSID_FileSaveDialog,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&pDialog)
		);

		if (SUCCEEDED(hr))
		{
			hr = DarkTheme::ShowNativeFileDialog(pDialog, nullptr);
			if (SUCCEEDED(hr))
			{
				IShellItem* pItem = nullptr;
				if (SUCCEEDED(pDialog->GetResult(&pItem)))
				{
					PWSTR pszFilePath = nullptr;
					if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)))
					{
						std::ofstream file(pszFilePath, std::ios::binary);
						if (file)
						{
							file.write(content.data(), content.size());
							success = true;
						}
						CoTaskMemFree(pszFilePath);
					}
					pItem->Release();
				}
			}
			pDialog->Release();
		}

		if (needUninit)
			CoUninitialize();

		return success;
	}

	static void redraw_window()
	{
		::RedrawWindow(CFinalSunDlg::Instance->MyViewFrame.pIsoView->m_hWnd, 0, 0, RDW_UPDATENOW | RDW_INVALIDATE);
	}

	static std::string get_file_encoding(std::string data)
	{
		auto encoding = STDHelpers::GetFileEncoding(
			reinterpret_cast<const uint8_t*>(data.data()),
			data.size()
		);
		switch (encoding)
		{
		case FileEncoding::ANSI:
			return "ANSI";
		case FileEncoding::UTF8:
			return "UTF-8";
		case FileEncoding::UTF8_BOM:
			return "UTF-8 BOM";
		case FileEncoding::UTF8_ASCII:
			return "UTF-8 (ASCII)";
		default:
			return "Unknown";
		}
	}

	static std::string to_ansi(std::string utf8_str)
	{
		auto encoding = STDHelpers::GetFileEncoding(
			reinterpret_cast<const uint8_t*>(utf8_str.data()),
			utf8_str.size()
		);
		if (encoding == FileEncoding::ANSI || encoding == FileEncoding::UTF8_ASCII)
			return utf8_str;

		FString fs(utf8_str);
		fs.toANSI();
		return std::string(fs);
	}

	static std::string to_utf8(std::string ansi_str)
	{
		auto encoding = STDHelpers::GetFileEncoding(
			reinterpret_cast<const uint8_t*>(ansi_str.data()),
			ansi_str.size()
		);
		if (encoding == FileEncoding::UTF8 || encoding == FileEncoding::UTF8_BOM || encoding == FileEncoding::UTF8_ASCII)
			return ansi_str;

		FString fs(ansi_str);
		fs.toUTF8();
		return std::string(fs);
	}

	static sol::object exec(std::string command, sol::optional<sol::table> options)
	{
		// Parse options
		bool async = false;
		bool url = false;
		bool file = false;
		bool capture = true;
		bool show = false;
		bool stream = false;
		std::string cwd = "";
		int timeout_ms = 0; // 0 = infinite

		if (options) {
			async = options->get_or("async", false);
			url = options->get_or("url", false);
			file = options->get_or("file", false);
			capture = options->get_or("capture", true);
			show = options->get_or("show", false);
			stream = options->get_or("stream", false);
			cwd = options->get_or("cwd", std::string(""));
			timeout_ms = options->get_or("timeout", 0);
		}

		// Validate
		if (command.empty()) {
			write_lua_console("exec: command cannot be empty");
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		// Verify only one mode is selected
		int modeCount = (url ? 1 : 0) + (file ? 1 : 0);
		if (modeCount > 1) {
			write_lua_console("exec: cannot use 'url' and 'file' at the same time");
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		// URL mode - use ShellExecute
		if (url) {
			HINSTANCE result = ShellExecuteA(nullptr, "open", command.c_str(), nullptr,
				cwd.empty() ? nullptr : cwd.c_str(), show ? SW_SHOW : SW_HIDE);
			if ((INT_PTR)result <= 32) {
				write_lua_console("exec: failed to open URL: " + command);
				return sol::make_object(CLuaConsole::Lua, sol::nil);
			}
			return sol::make_object(CLuaConsole::Lua, true);
		}

		// File mode - open with default associated program
		if (file) {
			HINSTANCE result = ShellExecuteA(nullptr, "open", command.c_str(), nullptr,
				cwd.empty() ? nullptr : cwd.c_str(), show ? SW_SHOW : SW_HIDE);
			if ((INT_PTR)result <= 32) {
				write_lua_console("exec: failed to open file: " + command);
				return sol::make_object(CLuaConsole::Lua, sol::nil);
			}
			return sol::make_object(CLuaConsole::Lua, true);
		}

		// Async mode - fire and forget
		if (async) {
			STARTUPINFOA si = { sizeof(si) };
			PROCESS_INFORMATION pi;
			si.dwFlags = STARTF_USESHOWWINDOW;
			si.wShowWindow = show ? SW_SHOW : SW_HIDE;

			if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE,
				CREATE_NO_WINDOW, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
				write_lua_console("exec: failed to start process: " + command);
				return sol::make_object(CLuaConsole::Lua, sol::nil);
			}
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			write_lua_console("Process started (async): " + command);
			return sol::make_object(CLuaConsole::Lua, true);
		}

		// Sync mode without capture - just run and wait
		if (!capture) {
			STARTUPINFOA si = { sizeof(si) };
			PROCESS_INFORMATION pi;
			si.dwFlags = STARTF_USESHOWWINDOW;
			si.wShowWindow = show ? SW_SHOW : SW_HIDE;

			if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE,
				0, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
				write_lua_console("exec: failed to start process: " + command);
				return sol::make_object(CLuaConsole::Lua, sol::nil);
			}

			DWORD waitResult = WaitForSingleObject(pi.hProcess, timeout_ms > 0 ? timeout_ms : INFINITE);
			if (waitResult == WAIT_TIMEOUT) {
				TerminateProcess(pi.hProcess, 1);
				write_lua_console("exec: process timed out: " + command);
				CloseHandle(pi.hThread);
				CloseHandle(pi.hProcess);
				return sol::make_object(CLuaConsole::Lua, sol::nil);
			}

			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			return sol::make_object(CLuaConsole::Lua, true);
		}

		// Sync mode with output capture (and optional streaming)
		HANDLE hReadPipe, hWritePipe;
		SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };

		if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
			write_lua_console("exec: failed to create pipe");
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		STARTUPINFOA si = { sizeof(si) };
		PROCESS_INFORMATION pi;
		si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
		si.hStdOutput = hWritePipe;
		si.hStdError = hWritePipe;
		si.wShowWindow = show ? SW_SHOW : SW_HIDE;

		if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, TRUE,
			CREATE_NO_WINDOW, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
			CloseHandle(hReadPipe);
			CloseHandle(hWritePipe);
			write_lua_console("exec: failed to start process: " + command);
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		CloseHandle(hWritePipe);

		std::string output;
		char buffer[4096];
		DWORD bytesRead;

		bool timedOut = false;
		ULONGLONG startTime = GetTickCount64();

		if (stream) {
			write_lua_console("Stream:");
		}

		while (true) {
			// Check timeout (poll every 10ms)
			if (timeout_ms > 0 && !timedOut) {
				ULONGLONG elapsed = GetTickCount64() - startTime;
				if (elapsed >= (ULONGLONG)timeout_ms) {
					TerminateProcess(pi.hProcess, 1);
					timedOut = true;
					write_lua_console("exec: process timed out: " + command);
					break;
				}
			}

			// Non-blocking check for available pipe data
			DWORD bytesAvailable = 0;
			if (PeekNamedPipe(hReadPipe, nullptr, 0, nullptr, &bytesAvailable, nullptr) && bytesAvailable > 0) {
				DWORD toRead = std::min(bytesAvailable, (DWORD)sizeof(buffer) - 1);
				if (ReadFile(hReadPipe, buffer, toRead, &bytesRead, nullptr) && bytesRead > 0) {
					buffer[bytesRead] = '\0';
					output.append(buffer, bytesRead);
					if (stream) {
						// Use raw write to avoid double newlines from command output
						write_lua_console_raw(std::string(buffer, bytesRead));
					}
				}
				continue; // Immediately check for more data
			}

			// Check if process has exited
			if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) {
				// Drain any remaining data from pipe
				while (PeekNamedPipe(hReadPipe, nullptr, 0, nullptr, &bytesAvailable, nullptr) && bytesAvailable > 0) {
					DWORD toRead = std::min(bytesAvailable, (DWORD)sizeof(buffer) - 1);
					if (ReadFile(hReadPipe, buffer, toRead, &bytesRead, nullptr) && bytesRead > 0) {
						buffer[bytesRead] = '\0';
						output.append(buffer, bytesRead);
						if (stream) {
							write_lua_console_raw(std::string(buffer, bytesRead));
						}
					}
				}
				break;
			}

			// Small sleep to avoid busy-waiting, also pumps messages for UI responsiveness
			Sleep(10);
			MSG msg;
			while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}

		CloseHandle(hReadPipe);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);

		if (timedOut) {
			return sol::make_object(CLuaConsole::Lua, sol::nil);
		}

		if (stream) {
			write_lua_console_raw("\r\n");
		}

		return sol::make_object(CLuaConsole::Lua, output);
	}

	static bool capture_ddraw_render_state(const std::string& path)
	{
		if (ExtConfigs::DirectXRendering || !CMapData::Instance->MapWidthPlusHeight ||
			CIsoViewExt::RenderingMap || path.empty())
			return false;

		auto* map = &CMapData::Instance();
		std::ofstream state{std::filesystem::path(STDHelpers::StringToWString(path))};
		if (!state)
			return false;
		state << "FA2SP_RENDER_STATE 2 " << map->Size.Width << ' ' << map->Size.Height << '\n';
		for (int x = 1; x < map->MapWidthPlusHeight; ++x)
		{
			for (int y = 1; y < map->MapWidthPlusHeight; ++y)
			{
				if (!map->IsCoordInMap(x, y))
					continue;
				const int index = map->GetCoordIndex(x, y);
				const auto* cell = map->GetCellAt(index);
				const auto tile = cell->TileIndex == 0xFFFF ? 0u :
					static_cast<unsigned int>(cell->TileIndex) | (static_cast<unsigned int>(cell->TileIndexHiPart) << 16);
				state << x << ',' << y << ',' << tile
					<< ',' << static_cast<int>(cell->TileSubIndex) << ',' << static_cast<int>(cell->Height)
					<< ',' << static_cast<int>(cell->Flag.AltIndex);
				for (const auto fire : CMapDataExt::CellDataExts[index].DamagedFires)
					state << ',' << static_cast<int>(fire);
				state << '\n';
			}
		}
		state.close();
		return static_cast<bool>(state);
	}

	static bool screenshot(const std::string& path)
	{
		auto pIsoView = CIsoViewExt::GetExtension();
		if (!pIsoView)
			return false;

		HWND hWnd = pIsoView->GetSafeHwnd();
		RECT clientRect;
		GetClientRect(hWnd, &clientRect);
		int clientW = clientRect.right - clientRect.left;
		int clientH = clientRect.bottom - clientRect.top;
		if ((clientW <= 0 || clientH <= 0) && ExtConfigs::DirectXRendering && CIsoViewExt::g_pDX)
		{
			clientW = CIsoViewExt::g_pDX->GetClientWidth();
			clientH = CIsoViewExt::g_pDX->GetClientHeight();
		}
		if (clientW <= 0 || clientH <= 0)
			return false;

		ppmfc::CPoint oldViewPos = pIsoView->ViewPosition;

		int bmpW = (int)(clientW * CIsoViewExt::ScaledFactor);
		int bmpH = (int)(clientH * CIsoViewExt::ScaledFactor);
		if (bmpW <= 0 || bmpH <= 0)
			return false;

		bool zoomedIn = CIsoViewExt::ScaledFactor <= 1.0f;

		// Save current render state
		bool oldRenderingMap = CIsoViewExt::RenderingMap;
		bool oldRenderFullMap = CIsoViewExt::RenderFullMap;
		bool oldRenderingScreenshot = CIsoViewExt::RenderingScreenshot;
		Bitmap* oldFullBitmap = CIsoViewExt::pFullBitmap;

		// Create bitmap
		CIsoViewExt::InitGdiplus();
		VEHGuard v(false);
		try {
			CIsoViewExt::pFullBitmap = new Gdiplus::Bitmap(bmpW, bmpH, PixelFormat24bppRGB);
		}
		catch (const std::bad_alloc&) {
			CIsoViewExt::pFullBitmap = nullptr;
		}

		if (!CIsoViewExt::pFullBitmap)
			return false;

		Graphics gInit(CIsoViewExt::pFullBitmap);
		gInit.Clear(Color(0, 0, 0, 0));

		CIsoViewExt::RenderingMap = true;
		CIsoViewExt::RenderFullMap = false;

		if (zoomedIn)
		{
			// Zoomed in or normal: single draw, content at (0,0)
			CIsoViewExt::RenderingScreenshot = true;
			CIsoViewExt::RenderingScreenshotBaseX = pIsoView->ViewPosition.x;
			CIsoViewExt::RenderingScreenshotBaseY = pIsoView->ViewPosition.y;

			if (ExtConfigs::DirectXRendering && CIsoViewExt::g_pDX)
			{
				// The window may be in the background (minimized/occluded), so
				// GPU drivers may have paused rendering to it. Re-activate the
				// context before drawing.
				CIsoViewExt::g_pDX->ReactivateContext();
				pIsoView->Draw();
			}
			else
			{
				pIsoView->Draw();
			}
		}
		else
		{
			// Zoomed out
			auto tempScaledFactor = CIsoViewExt::ScaledFactor;
			CIsoViewExt::ScaledFactor = 1.0;
			if (ExtConfigs::DirectXRendering)
			{
				CIsoViewExt::g_pDX->ReactivateContext();
				CIsoViewExt::g_pDX->SetZoomOut(CIsoViewExt::ScaledFactor);
			}

			CIsoViewExt::RenderingScreenshot = true;

			CRect cr;
			pIsoView->GetClientRect(&cr);
			int tileW = cr.Width();
			int tileH = cr.Height();
			if (tileW <= 0 || tileH <= 0)
			{
				CRect r;
				pIsoView->GetWindowRect(&r);
				tileW = r.Width();
				tileH = r.Height();
			}

			auto gridStep = [](int tile, int quantum)
			{
				int step = (quantum > 0) ? ((tile - 1) / quantum) * quantum : tile;
				return step > 0 ? step : tile;
			};
			int stepX = gridStep(tileW, 60);
			int stepY = gridStep(tileH, 30);

			CRect validRange;
			int& width = CMapData::Instance->Size.Width;
			int& height = CMapData::Instance->Size.Height;
			validRange.left = oldViewPos.x;
			validRange.top = oldViewPos.y;
			validRange.right = oldViewPos.x + bmpW;
			validRange.bottom = oldViewPos.y + bmpH;

			CIsoViewExt::RenderingScreenshotBaseX = validRange.left;
			CIsoViewExt::RenderingScreenshotBaseY = validRange.top;

			pIsoView->ViewPosition.y = validRange.top;

			EnableScrollBar(hWnd, SB_BOTH, ESB_DISABLE_BOTH);

			int renderFailedCount = 0;
			while (pIsoView->ViewPosition.y < validRange.bottom + tileH)
			{
				pIsoView->ViewPosition.x = validRange.left;
				while (pIsoView->ViewPosition.x < validRange.right + tileW)
				{
					::SetScrollPos(hWnd, SB_VERT, pIsoView->ViewPosition.y / 30 - width / 2 + 4, TRUE);
					::SetScrollPos(hWnd, SB_HORZ, pIsoView->ViewPosition.x / 60 - height / 2 + 1, TRUE);
					CIsoViewExt::RenderTileSuccess = false;
					pIsoView->Draw();

					MSG msg;
					if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
					{
						TranslateMessage(&msg);
						DispatchMessage(&msg);
					}
					Sleep(1);

					if (CIsoViewExt::RenderTileSuccess || renderFailedCount >= 500)
					{
						pIsoView->ViewPosition.x += stepX;
						renderFailedCount = 0;
					}
					else
					{
						renderFailedCount++;
					}
				}
				pIsoView->ViewPosition.y += stepY;
			}

			EnableScrollBar(hWnd, SB_BOTH, ESB_ENABLE_BOTH);

			CIsoViewExt::ScaledFactor = tempScaledFactor;
			if (ExtConfigs::DirectXRendering)
			{
				CIsoViewExt::g_pDX->SetZoomOut(CIsoViewExt::ScaledFactor);
			}
		}

		// Save as PNG
		CLSID clsidEncoder;
		UINT num = 0, size = 0;
		GetImageEncodersSize(&num, &size);
		ImageCodecInfo* pImageCodecInfo = (ImageCodecInfo*)malloc(size);
		if (pImageCodecInfo)
		{
			GetImageEncoders(num, size, pImageCodecInfo);
			for (UINT i = 0; i < num; ++i)
			{
				if (wcscmp(pImageCodecInfo[i].MimeType, L"image/png") == 0)
				{
					clsidEncoder = pImageCodecInfo[i].Clsid;
					break;
				}
			}
			free(pImageCodecInfo);
		}

		auto wpath = STDHelpers::StringToWString(path);
		Gdiplus::Status result = CIsoViewExt::pFullBitmap->Save(wpath.c_str(), &clsidEncoder, nullptr);

		// Cleanup
		delete CIsoViewExt::pFullBitmap;
		CIsoViewExt::pFullBitmap = oldFullBitmap;
		CIsoViewExt::RenderingMap = oldRenderingMap;
		CIsoViewExt::RenderFullMap = oldRenderFullMap;
		CIsoViewExt::RenderingScreenshot = oldRenderingScreenshot;
		pIsoView->ViewPosition = oldViewPos;

		pIsoView->Draw();

		return result == Gdiplus::Ok;
	}

	static std::string screenshot_temp_path()
	{
		// Get %TEMP%\FinalAlert2 directory
		wchar_t tempPath[MAX_PATH];
		if (GetTempPathW(MAX_PATH, tempPath) == 0)
			return "";

		std::wstring dir = std::wstring(tempPath) + L"FinalAlert2";
		CreateDirectoryW(dir.c_str(), nullptr);

		// Generate timestamped filename
		SYSTEMTIME st;
		GetLocalTime(&st);
		wchar_t filename[64];
		swprintf_s(filename, L"\\screenshot_%04d%02d%02d_%02d%02d%02d.png",
			st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

		std::wstring fullPath = dir + filename;
		std::string path = STDHelpers::WStringToString(fullPath);

		if (screenshot(path))
			return path;
		return "";
	}

	static sol::object screenshot_temp()
	{
		std::string path = screenshot_temp_path();
		if (!path.empty())
			return sol::make_object(CLuaConsole::Lua, path);
		return sol::nil;
	}

	static bool SaveSurfaceToPng(LPDIRECTDRAWSURFACE7 lpdds, const std::wstring& path)
	{
		DDSURFACEDESC2 ddsd;
		memset(&ddsd, 0, sizeof(DDSURFACEDESC2));
		ddsd.dwSize = sizeof(DDSURFACEDESC2);
		if (lpdds->GetSurfaceDesc(&ddsd) != DD_OK)
			return false;

		const int width = (int)ddsd.dwWidth;
		const int height = (int)ddsd.dwHeight;
		if (width <= 0 || height <= 0)
			return false;

		HDC hSurfaceDC = NULL;
		if (lpdds->GetDC(&hSurfaceDC) != DD_OK)
			return false;

		HDC hMemDC = CreateCompatibleDC(hSurfaceDC);
		HBITMAP hBitmap = CreateCompatibleBitmap(hSurfaceDC, width, height);
		HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hBitmap);
		BitBlt(hMemDC, 0, 0, width, height, hSurfaceDC, 0, 0, SRCCOPY);
		SelectObject(hMemDC, hOldBmp);
		lpdds->ReleaseDC(hSurfaceDC);
		DeleteDC(hMemDC);

		CIsoViewExt::InitGdiplus();

		Gdiplus::Bitmap bitmap(hBitmap, NULL);
		CLSID clsidEncoder;
		UINT num = 0, size = 0;
		GetImageEncodersSize(&num, &size);
		ImageCodecInfo* pImageCodecInfo = (ImageCodecInfo*)malloc(size);
		if (pImageCodecInfo)
		{
			GetImageEncoders(num, size, pImageCodecInfo);
			for (UINT i = 0; i < num; ++i)
			{
				if (wcscmp(pImageCodecInfo[i].MimeType, L"image/png") == 0)
				{
					clsidEncoder = pImageCodecInfo[i].Clsid;
					break;
				}
			}
			free(pImageCodecInfo);
		}

		Gdiplus::Status result = bitmap.Save(path.c_str(), &clsidEncoder, nullptr);
		DeleteObject(hBitmap);
		return result == Gdiplus::Ok;
	}

	static sol::object get_tile_image(int index)
	{
		if (index < 0)
			return sol::nil;

		if (index < CUSTOM_TILE_START)
		{
			if (!CMapDataExt::TileData || index >= CMapDataExt::TileDataCount)
				return sol::nil;
		}
		else if (!CMapDataExt::GetCustomTile(index))
		{
			return sol::nil;
		}

		auto pIsoView = CIsoView::GetInstance();
		if (!pIsoView || !pIsoView->lpDD7)
			return sol::nil;

		LPDIRECTDRAWSURFACE7 lpdds = CTileSetBrowserViewExt::RenderTile(index);
		if (!lpdds)
			return sol::nil;

		// Get %TEMP%\FinalAlert2 directory
		wchar_t tempPath[MAX_PATH];
		if (GetTempPathW(MAX_PATH, tempPath) == 0)
		{
			lpdds->Release();
			return sol::nil;
		}

		std::wstring dir = std::wstring(tempPath) + L"FinalAlert2";
		CreateDirectoryW(dir.c_str(), nullptr);

		// Generate timestamped filename
		SYSTEMTIME st;
		GetLocalTime(&st);
		wchar_t filename[64];
		swprintf_s(filename, L"\\tile_%d_%04d%02d%02d_%02d%02d%02d.png",
			index, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

		std::wstring fullPath = dir + filename;

		bool ok = SaveSurfaceToPng(lpdds, fullPath);
		lpdds->Release();
		if (!ok)
			return sol::nil;

		return sol::make_object(CLuaConsole::Lua, STDHelpers::WStringToString(fullPath));
	}

	static bool is_coord_in_view(int y, int x)
	{
		if (!CMapData::Instance->IsCoordInMap(x, y))
			return false;
		auto pIsoView = CIsoViewExt::GetExtension();
		if (!pIsoView)
			return false;

		CRect window;
		CIsoViewExt::GetValidWindowRect(pIsoView->GetSafeHwnd(), &window);
		CIsoViewExt::AdaptRectForSecondScreen(&window);

		int x1, y1, x2, y2;

		x1 = window.left + pIsoView->ViewPosition.x;
		y1 = window.top + pIsoView->ViewPosition.y;
		x2 = window.right + pIsoView->ViewPosition.x;
		y2 = window.bottom + pIsoView->ViewPosition.y;
		pIsoView->ScreenCoord2MapCoord_Flat(x1, y1);
		pIsoView->ScreenCoord2MapCoord_Flat(x2, y2);
		if (x2 < 0 || y2 < 0)
		{
			x2 = CMapData::Instance->Size.Width;
			y2 = CMapData::Instance->MapWidthPlusHeight + 1;
		}
		if (x1 < 0 || y1 < 0)
		{
			x1 = CMapData::Instance->Size.Width;
			y1 = 0;
		}

		int top, bottom, left, right;
        top = x1 + y1;
        bottom = x2 + y2;
        left = y1 - x1;
        right = y2 - x2;
        if (top > bottom)
        {
            int tmp = top;
            top = bottom;
            bottom = tmp;
        }
        if (left > right)
        {
            int tmp = left;
            left = right;
            right = tmp;
        }

		return
			x + y >= top &&
			x + y <= bottom &&
			y - x >= left &&
			y - x <= right;
	}
}
