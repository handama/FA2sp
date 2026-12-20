#include "CFScriptConsole.h"
#include "../Common.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../../Ext/CMapData/Body.h"
#include "../../FScript/EditorHost.h"
#include "../../Helpers/Translations.h"
#include <chrono>
#include <fstream>

namespace
{
    enum Control
    {
        Available = 1000, ReportLabel, Warning, SearchLabel, Search,
        Scripts = 1457, Report
    };

    FString ReadText(HWND edit)
    {
        FString result(GetWindowTextLength(edit) + 1, '\0');
        result.resize(GetWindowText(edit, result.data(), static_cast<int>(result.size())));
        return result;
    }

    FString Directory()
    {
        return CFinalSunAppExt::ExePathExt + "\\Scripts\\";
    }

    FString Text(const char* key, const char* fallback)
    {
        return Translations::TranslateOrDefault(key, fallback);
    }

    struct Console
    {
        HWND Window;
        HWND List, Output;
        SIZE Initial{}, Minimum{};
        std::map<int, RECT> Layout;
        TransparencyHelper Transparency;
        std::vector<FString> Files;
        bool Running = false;

        explicit Console(HWND dialog) : Window(dialog), List(Item(Scripts)), Output(Item(Report)) {}

        HWND Item(int id) const { return GetDlgItem(Window, id); }

        void Initialize()
        {
            SetWindowText(Window, Text("Menu.MapTools.ToolScripts", "Tool Scripts"));
            SetDlgItemText(Window, SearchLabel, Text("FScript.Search", "Search scripts"));
            SetDlgItemText(Window, Available, Text("FScript.Available", "Scripts available:"));
            SetDlgItemText(Window, Warning, Text("FScript.Warning", "Save your map before running a script. Script changes cannot be undone."));
            SetStatus();
            SetDlgItemText(Window, IDOK, Text("FScript.Run", "Run"));
            SetDlgItemText(Window, IDCANCEL, Text("FScript.Close", "Close"));
            SendMessage(Output, EM_SETLIMITTEXT, 0, 0);
            SendMessage(Item(Search), EM_SETLIMITTEXT, MAX_PATH - 1, 0);

            RECT rect{};
            GetWindowRect(Window, &rect);
            Minimum = { rect.right - rect.left, rect.bottom - rect.top };
            GetClientRect(Window, &rect);
            Initial = { rect.right, rect.bottom };
            for (HWND child = GetWindow(Window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            {
                GetWindowRect(child, &rect);
                MapWindowPoints(nullptr, Window, reinterpret_cast<POINT*>(&rect), 2);
                Layout[GetDlgCtrlID(child)] = rect;
            }

            Transparency.Init(Window, "FScriptConsoleOpacity");
            Reload();
        }

        void Resize(int width, int height)
        {
            const int dx = width - Initial.cx, dy = height - Initial.cy;
            for (auto [id, rect] : Layout)
            {
                switch (id)
                {
                case Search: case Warning: case Available: rect.right += dx; break;
                case Scripts: rect.right += dx; rect.bottom += dy / 2; break;
                case IDOK: case IDCANCEL: OffsetRect(&rect, dx, 0); break;
                case ReportLabel: OffsetRect(&rect, 0, dy / 2); rect.right += dx; break;
                case Report: rect.right += dx; rect.top += dy / 2; rect.bottom += dy; break;
                default: continue;
                }
                MoveWindow(Item(id), rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, TRUE);
            }
        }

        void Reload()
        {
            Files.clear();
            WIN32_FIND_DATA entry{};
            const FString pattern = Directory() + "*.fscript";
            HANDLE search = FindFirstFile(pattern, &entry);
            if (search != INVALID_HANDLE_VALUE)
            {
                do
                {
                    if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) Files.emplace_back(entry.cFileName);
                } while (FindNextFile(search, &entry));
                FindClose(search);
            }
            Filter();
        }

        FString Selected() const
        {
            const int index = SendMessage(List, LB_GETCURSEL, 0, 0);
            if (index == LB_ERR) return {};
            FString name(MAX_PATH, '\0');
            const int n = SendMessage(List, LB_GETTEXT, index, reinterpret_cast<LPARAM>(name.data()));
            if (n == LB_ERR) return {};
            name.resize(n);
            return name;
        }

        void Filter()
        {
            const auto old = Selected();
            const auto query = ReadText(Item(Search));
            LabelMatcher matcher(query);
            SendMessage(List, WM_SETREDRAW, FALSE, 0);
            SendMessage(List, LB_RESETCONTENT, 0, 0);
            HDC dc = GetDC(List);
            auto font = SelectObject(dc, reinterpret_cast<HFONT>(SendMessage(List, WM_GETFONT, 0, 0)));
            long widest = 0;
            for (const auto& name : Files)
            {
                if (!query.empty() && !matcher.Match(name)) continue;
                SendMessage(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
                SIZE size{};
                GetTextExtentPoint32(dc, name, static_cast<int>(name.size()), &size);
                widest = std::max(widest, size.cx);
            }
            SelectObject(dc, font);
            ReleaseDC(List, dc);
            SendMessage(List, LB_SETHORIZONTALEXTENT, widest + 8, 0);
            const int index = old.empty() ? LB_ERR :
                SendMessage(List, LB_FINDSTRINGEXACT, -1, reinterpret_cast<LPARAM>(old.c_str()));
            SendMessage(List, LB_SETCURSEL, index == LB_ERR ? 0 : index, 0);
            SendMessage(List, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(List, nullptr, TRUE);
            EnableWindow(Item(IDOK), SendMessage(List, LB_GETCURSEL, 0, 0) != LB_ERR);
        }

        bool Load(const FString& name, FString& content)
        {
            if (name.empty()) return false;
            std::ifstream file(Directory() + name, std::ios::binary);
            if (!file) return false;
            content.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            if (file.bad()) return false;
            const auto encoding = STDHelpers::GetFileEncoding(reinterpret_cast<const uint8_t*>(content.data()), content.size());
            if (encoding == UTF8_BOM) content.erase(0, 3);
            if (encoding == UTF8_BOM || (ExtConfigs::UTF8Support_InferEncoding && encoding == UTF8))
                content.toANSI();
            return true;
        }

        void SetStatus(const FString& state = {})
        {
            FString label = Text("FScript.Output", "Report:");
            if (!state.empty()) label.append("    ").append(state);
            SetDlgItemText(Window, ReportLabel, label);
        }

        void Run()
        {
            if (Running) return;
            SetStatus();
            if (CMapDataExt::IsLoadingMapFile || !CMapData::Instance->CellDatas || CMapData::Instance->MapWidthPlusHeight <= 0)
            {
                SetWindowText(Output, Text("FScript.NoMap", "Open a map before running a script."));
                return;
            }
            const FString name = Selected();
            FString script;
            if (!Load(name, script))
            {
                SetWindowText(Output, Text("FScript.NoFile", "Select a readable script file."));
                return;
            }

            Running = true;
            EnableWindow(Item(IDOK), FALSE);
            SetWindowText(Output, "");
            SetStatus(Text("FScript.Running", "Running..."));
            UpdateWindow(Window);

            const auto start = std::chrono::steady_clock::now();
            try
            {
                FScript::EditorHost host(Window, Output);
                const auto result = host.Execute(FScript::Compile(script), name);
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start).count();
                FString state;
                if (result.State == FScript::Status::Error)
                {
                    state = Text("FScript.ErrorLine", "Error on line") + " " + std::to_string(result.Line).c_str();
                    SetWindowText(Output, FString(result.Report + "\r\n" + state.c_str() + " - " + result.Error));
                    SendMessage(Output, EM_SETSEL, GetWindowTextLength(Output), GetWindowTextLength(Output));
                    SendMessage(Output, EM_SCROLLCARET, 0, 0);
                }
                else state = result.State == FScript::Status::Cancelled ?
                    Text("FScript.Cancelled", "Cancelled") : Text("FScript.Completed", "Completed");
                state.append("  (").append(std::to_string(elapsed)).append(" ms)");
                SetStatus(state);
            }
            catch (const std::exception& e)
            {
                SetWindowText(Output, e.what());
                SetStatus(Text("Error", "Error"));
            }
            EnableWindow(Item(IDOK), TRUE);
            Running = false;
        }
    };
}

void CFScriptConsole::Show(HWND owner)
{
    if (!window_)
        window_ = CreateDialog(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(351), owner, DialogProc);
    else
        SendMessage(window_, 114514, 0, 0);
    if (window_)
    {
        ShowWindow(window_, IsIconic(window_) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(window_);
    }
}

INT_PTR CALLBACK CFScriptConsole::DialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        auto* console = new Console(window);
        SetWindowLongPtr(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(console));
        console->Initialize();
        return TRUE;
    }
    auto* console = reinterpret_cast<Console*>(GetWindowLongPtr(window, GWLP_USERDATA));
    if (!console) return FALSE;
    switch (message)
    {
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = { console->Minimum.cx, console->Minimum.cy };
        return TRUE;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) console->Resize(LOWORD(lParam), HIWORD(lParam));
        return TRUE;
    case WM_COMMAND:
        if (console->Running) return TRUE;
        if (console->Transparency.HandleMessage(window, message, wParam, lParam, "FScriptConsoleOpacity")) return TRUE;
        switch (LOWORD(wParam))
        {
        case IDOK: console->Run(); return TRUE;
        case IDCANCEL: DestroyWindow(window); return TRUE;
        case Search:
            if (HIWORD(wParam) == EN_CHANGE) console->Filter();
            return TRUE;
        }
        break;
    case 114514:
        if (!console->Running) console->Reload();
        return TRUE;
    case WM_CLOSE:
        if (!console->Running) DestroyWindow(window);
        return TRUE;
    case WM_NCDESTROY:
        SetWindowLongPtr(window, GWLP_USERDATA, 0);
        window_ = nullptr;
        delete console;
        break;
    default:
        if (console->Transparency.HandleMessage(window, message, wParam, lParam, "FScriptConsoleOpacity")) return TRUE;
        break;
    }
    return FALSE;
}
