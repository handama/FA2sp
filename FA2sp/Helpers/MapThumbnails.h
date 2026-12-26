#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace MapThumbnails
{
    // Only identifies the checkbox in the options list. Never persist this value.
    inline bool Checked = false;
    inline constexpr wchar_t ClassId[] = L"{BA96F2A3-B3D8-4713-9877-6DA184EB3862}";
    inline constexpr wchar_t Handler[] = L"\\ShellEx\\{E357FCCD-A995-4576-B01F-234630154E96}";

    inline bool Matches(const std::wstring& key, const wchar_t* value, REGSAM view = 0)
    {
        HKEY handle;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_QUERY_VALUE | view, &handle))
            return false;
        wchar_t data[MAX_PATH + 1]{};
        DWORD size = sizeof(data) - sizeof(wchar_t), type;
        auto status = RegQueryValueExW(handle, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(data), &size);
        RegCloseKey(handle);
        return !status && type == REG_SZ && !_wcsicmp(data, value);
    }

    inline bool Set(const std::wstring& key, const wchar_t* value, REGSAM view = 0)
    {
        HKEY handle;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0,
            KEY_SET_VALUE | view, nullptr, &handle, nullptr))
            return false;
        auto write = [handle](const wchar_t* name, const wchar_t* text) {
            return RegSetValueExW(handle, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(text),
                static_cast<DWORD>((wcslen(text) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        };
        bool ok = (!view || write(L"ThreadingModel", L"Apartment")) && write(nullptr, value);
        RegCloseKey(handle);
        return ok;
    }

    inline const std::wstring Classes = L"Software\\Classes\\";
    inline const std::wstring ClassKey = Classes + L"CLSID\\" + ClassId;
    inline const std::wstring Server = ClassKey + L"\\InprocServer32";

    // Syringe scans *.dll as PE32. Keep the x64 COM server outside that wildcard.
    inline std::wstring DllPath(const std::wstring& directory, REGSAM view)
    {
        return directory + (view == KEY_WOW64_64KEY ? L"FA2Thumbnail64.x64" : L"FA2Thumbnail.dll");
    }

    inline bool HasDlls(const std::wstring& directory, BOOL wow)
    {
        auto exists = [&](REGSAM view) {
            const auto attributes = GetFileAttributesW(DllPath(directory, view).c_str());
            return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
        };
        return !directory.empty() && exists(KEY_WOW64_32KEY) && (!wow || exists(KEY_WOW64_64KEY));
    }

    inline bool IsRegistered(const std::wstring& directory, const std::vector<std::wstring>& progIds)
    {
        BOOL wow = FALSE;
        if (progIds.empty() || !IsWow64Process(GetCurrentProcess(), &wow) || !HasDlls(directory, wow))
            return false;
        for (REGSAM view : {KEY_WOW64_32KEY, KEY_WOW64_64KEY})
        {
            if (!wow && view == KEY_WOW64_64KEY) continue;
            if (!Matches(Server, DllPath(directory, view).c_str(), view)) return false;
        }
        for (const auto& id : progIds)
            if (!Matches(Classes + id + Handler, ClassId)) return false;
        return true;
    }

    // ProgIDs are shared between registry views. InprocServer32 is architecture-specific.
    inline bool Apply(const std::wstring& directory, const std::vector<std::wstring>& progIds, bool enable)
    {
        BOOL wow = FALSE;
        if (directory.empty() || !IsWow64Process(GetCurrentProcess(), &wow)) return false;
        if (enable && (progIds.empty() || !HasDlls(directory, wow))) return false;

        bool ok = true;
        for (REGSAM view : {KEY_WOW64_32KEY, KEY_WOW64_64KEY})
        {
            if (!wow && view == KEY_WOW64_64KEY) continue;
            const auto path = DllPath(directory, view);
            if (enable)
            {
                if (!Set(Server, path.c_str(), view)) return false;
            }
            else if (Matches(Server, path.c_str(), view))
            {
                if (RegDeleteKeyExW(HKEY_CURRENT_USER, Server.c_str(), view, 0)) ok = false;
                else RegDeleteKeyExW(HKEY_CURRENT_USER, ClassKey.c_str(), view, 0);
            }
        }
        for (const auto& id : progIds)
        {
            const auto key = Classes + id + Handler;
            if (enable)
            {
                if (!Set(key, ClassId)) ok = false;
            }
            else if (Matches(key, ClassId) && RegDeleteKeyW(HKEY_CURRENT_USER, key.c_str()))
                ok = false;
        }
        return ok;
    }
}
