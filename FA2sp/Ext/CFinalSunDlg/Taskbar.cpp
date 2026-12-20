#include "Taskbar.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <propsys.h>
#include <propkey.h>
#include <propvarutil.h>
#include <shlwapi.h>
#include <string>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace
{
    constexpr int HostIcon = 128;
    constexpr int LauncherIcon = 100;

    bool IsFile(const std::wstring& path)
    {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }

    std::wstring ResolveLauncher(const std::wstring& directory, const char* name)
    {
        // -x is the launcher's local file name. Never interpret it as a command.
        wchar_t file[MAX_PATH]{};
        if (name && MultiByteToWideChar(CP_ACP, 0, name, -1, file, MAX_PATH)
            && !wcspbrk(file, L"\\/:\"") && !_wcsicmp(PathFindExtensionW(file), L".exe")
            && IsFile(directory + file))
            return directory + file;

        const auto standard = directory + L"FA2SPLaunch.exe";
        return IsFile(standard) ? standard : std::wstring{};
    }

    std::wstring AppId(std::wstring directory)
    {
        // Give separate portable installations distinct pins, stable across upgrades.
        CharUpperBuffW(directory.data(), static_cast<DWORD>(directory.size()));
        DWORD id = 0;
        HashData(reinterpret_cast<BYTE*>(directory.data()), static_cast<DWORD>(directory.size() * sizeof(wchar_t)),
            reinterpret_cast<BYTE*>(&id), sizeof(id));
        return L"FinalAlert2.HDMEdition.Install" + std::to_wstring(id);
    }

    HRESULT SetText(IPropertyStore& store, REFPROPERTYKEY key, const wchar_t* text)
    {
        PROPVARIANT value{};
        HRESULT hr = InitPropVariantFromString(text, &value);
        if (SUCCEEDED(hr))
        {
            hr = store.SetValue(key, value);
            PropVariantClear(&value);
        }
        return hr;
    }

    HRESULT SetProperties(IPropertyStore& store, const char* launcherName)
    {
        wchar_t host[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, host, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME);

        const std::wstring directory(host, PathFindFileNameW(host));
        const auto launcher = ResolveLauncher(directory, launcherName);
        // Explorer's default file icon for a .dat is unrelated to its PE icon.
        // Reference an actual resource even when only the batch launcher is installed.
        HICON icon = nullptr;
        if (!launcher.empty())
            ExtractIconExW(launcher.c_str(), -LauncherIcon, &icon, nullptr, 1);
        const auto resource = icon ? launcher + L",-" + std::to_wstring(LauncherIcon)
            : std::wstring(host) + L",-" + std::to_wstring(HostIcon);
        if (icon)
            DestroyIcon(icon);

        const auto command = launcher.empty()
            ? L"\"" + directory + L"Syringe.exe\" \"" + host + L"\""
            : L"\"" + launcher + L"\"";

        // Setting the ID publishes the group to Explorer, so write it last.
        HRESULT hr = SetText(store, PKEY_AppUserModel_RelaunchIconResource, resource.c_str());
        if (SUCCEEDED(hr))
            hr = SetText(store, PKEY_AppUserModel_RelaunchCommand, command.c_str());
        if (SUCCEEDED(hr))
            hr = SetText(store, PKEY_AppUserModel_RelaunchDisplayNameResource, L"FinalAlert 2 SP: HDM Edition");
        if (SUCCEEDED(hr))
            hr = SetText(store, PKEY_AppUserModel_ID, AppId(directory).c_str());
        return hr;
    }

    HRESULT UpdateProperties(HWND window, const char* launcherName)
    {
        static const auto getStore = reinterpret_cast<decltype(&SHGetPropertyStoreForWindow)>(
            GetProcAddress(GetModuleHandleW(L"shell32.dll"), "SHGetPropertyStoreForWindow"));
        if (!getStore)
            return E_NOTIMPL;

        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(com) && com != RPC_E_CHANGED_MODE)
            return com;

        IPropertyStore* store = nullptr;
        HRESULT hr = getStore(window, IID_PPV_ARGS(&store));
        if (SUCCEEDED(hr))
        {
            if (launcherName)
                hr = SetProperties(*store, launcherName);

            // Window property stores require explicit cleanup before destruction.
            if (!launcherName || FAILED(hr))
            {
                const PROPVARIANT empty{};
                store->SetValue(PKEY_AppUserModel_ID, empty);
                store->SetValue(PKEY_AppUserModel_RelaunchDisplayNameResource, empty);
                store->SetValue(PKEY_AppUserModel_RelaunchCommand, empty);
                store->SetValue(PKEY_AppUserModel_RelaunchIconResource, empty);
            }
            store->Release();
        }
        if (SUCCEEDED(com))
            CoUninitialize();
        return hr;
    }

    LRESULT CALLBACK TaskbarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR id, DWORD_PTR buttonCreated)
    {
        if (message == WM_DESTROY)
            UpdateProperties(window, nullptr);
        else if (message == WM_NCDESTROY)
            RemoveWindowSubclass(window, TaskbarProc, id);
        else if (buttonCreated && message == buttonCreated)
            EditorTaskbar::SetWindowIcons(window);
        return DefSubclassProc(window, message, wParam, lParam);
    }
}

void EditorTaskbar::SetWindowIcons(HWND window)
{
    const auto set = [window](WPARAM type, int cx, int cy)
    {
        const auto icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(HostIcon), IMAGE_ICON,
            GetSystemMetrics(cx), GetSystemMetrics(cy), LR_SHARED);
        if (icon)
            SendMessageW(window, WM_SETICON, type, reinterpret_cast<LPARAM>(icon));
    };
    set(ICON_BIG, SM_CXICON, SM_CYICON);
    set(ICON_SMALL, SM_CXSMICON, SM_CYSMICON);
}

HRESULT EditorTaskbar::Initialize(HWND window, const char* launcherName)
{
    if (!window)
        return E_INVALIDARG;
    SetWindowIcons(window);
    if (!SetWindowSubclass(window, TaskbarProc, 0, RegisterWindowMessageW(L"TaskbarButtonCreated")))
        return E_FAIL;
    return UpdateProperties(window, launcherName ? launcherName : "");
}
