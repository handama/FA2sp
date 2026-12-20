#include "TestCommon.h"
#include <Ext/CFinalSunDlg/Taskbar.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <propkey.h>
#include <filesystem>

namespace
{
    class TaskbarTest : public testing::Test
    {
    protected:
        HWND window = nullptr;
        HRESULT com = E_FAIL;
        std::filesystem::path directory;

        void SetUp() override
        {
            com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            ASSERT_TRUE(SUCCEEDED(com) || com == RPC_E_CHANGED_MODE);
            wchar_t host[MAX_PATH]{};
            ASSERT_NE(GetModuleFileNameW(nullptr, host, MAX_PATH), 0u);
            directory = std::filesystem::path(host).parent_path();
            // Local hidden window, no taskbar button or interactive desktop required.
            window = CreateWindowExW(0, L"#32770", L"", WS_OVERLAPPEDWINDOW,
                0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            ASSERT_NE(window, nullptr);
        }

        void TearDown() override
        {
            if (window)
                DestroyWindow(window);
            if (SUCCEEDED(com))
                CoUninitialize();
        }

        std::wstring Read(REFPROPERTYKEY key)
        {
            IPropertyStore* store = nullptr;
            if (FAILED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store))))
            {
                ADD_FAILURE() << "Window property store unavailable";
                return {};
            }
            PROPVARIANT prop{};
            EXPECT_TRUE(SUCCEEDED(store->GetValue(key, &prop)));
            store->Release();
            EXPECT_EQ(prop.vt, VT_LPWSTR);
            const std::wstring result = prop.vt == VT_LPWSTR ? prop.pwszVal : L"";
            PropVariantClear(&prop);
            return result;
        }
    };

    TEST_F(TaskbarTest, PublishesLauncherResourceAndCommandBeforeFirstShow)
    {
        ASSERT_EQ(EditorTaskbar::Initialize(window, "FA2SPLaunch.exe"), S_OK);
        EXPECT_FALSE(IsWindowVisible(window));
        const auto launcher = (directory / L"FA2SPLaunch.exe").wstring();
        const auto icon = Read(PKEY_AppUserModel_RelaunchIconResource);
        EXPECT_EQ(icon, launcher + L",-100");
        EXPECT_EQ(Read(PKEY_AppUserModel_RelaunchCommand), L"\"" + launcher + L"\"");
        EXPECT_FALSE(Read(PKEY_AppUserModel_RelaunchDisplayNameResource).empty());
        const auto id = Read(PKEY_AppUserModel_ID);
        EXPECT_FALSE(id.empty());
        EXPECT_LE(id.size(), 128u);
        EXPECT_EQ(id.find(L' '), std::wstring::npos);

        HICON largeIcon = nullptr, smallIcon = nullptr;
        const auto comma = icon.rfind(L',');
        ASSERT_NE(comma, std::wstring::npos);
        const auto count = ExtractIconExW(icon.substr(0, comma).c_str(),
            _wtoi(icon.c_str() + comma + 1), &largeIcon, &smallIcon, 1);
        EXPECT_GT(count, 0u);
        EXPECT_NE(largeIcon, nullptr);
        EXPECT_NE(smallIcon, nullptr);
        if (largeIcon) DestroyIcon(largeIcon);
        if (smallIcon) DestroyIcon(smallIcon);
    }

    TEST_F(TaskbarTest, RefreshesWindowIconsWithoutChangingShellIdentity)
    {
        ASSERT_EQ(EditorTaskbar::Initialize(window, ""), S_OK);
        const auto id = Read(PKEY_AppUserModel_ID);
        const auto buttonCreated = RegisterWindowMessageW(L"TaskbarButtonCreated");
        ASSERT_NE(buttonCreated, 0u);
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            SendMessageW(window, WM_SETICON, ICON_SMALL, 0);
            SendMessageW(window, WM_SETICON, ICON_BIG, 0);
            SendMessageW(window, buttonCreated, 0, 0);
            EXPECT_NE(SendMessageW(window, WM_GETICON, ICON_SMALL, 0), 0);
            EXPECT_NE(SendMessageW(window, WM_GETICON, ICON_BIG, 0), 0);
            EXPECT_EQ(Read(PKEY_AppUserModel_ID), id);
        }
    }

    // Installed first so this observer runs after the editor's subclass on WM_DESTROY.
    LRESULT CALLBACK ObserveCleanup(HWND window, UINT message, WPARAM wp, LPARAM lp,
        UINT_PTR id, DWORD_PTR data)
    {
        if (message == WM_DESTROY)
        {
            IPropertyStore* store = nullptr;
            if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store))))
            {
                for (const auto* key : { &PKEY_AppUserModel_ID, &PKEY_AppUserModel_RelaunchIconResource,
                    &PKEY_AppUserModel_RelaunchCommand, &PKEY_AppUserModel_RelaunchDisplayNameResource })
                {
                    PROPVARIANT value{};
                    EXPECT_TRUE(SUCCEEDED(store->GetValue(*key, &value)));
                    EXPECT_EQ(value.vt, VT_EMPTY);
                    PropVariantClear(&value);
                }
                store->Release();
                *reinterpret_cast<bool*>(data) = true;
            }
            RemoveWindowSubclass(window, ObserveCleanup, id);
        }
        return DefSubclassProc(window, message, wp, lp);
    }

    TEST_F(TaskbarTest, ReleasesPropertiesBeforeWindowDestruction)
    {
        bool checked = false;
        ASSERT_TRUE(SetWindowSubclass(window, ObserveCleanup, 0, reinterpret_cast<DWORD_PTR>(&checked)));
        EXPECT_EQ(EditorTaskbar::Initialize(window, nullptr), S_OK);
        EXPECT_FALSE(Read(PKEY_AppUserModel_ID).empty());
        EXPECT_TRUE(DestroyWindow(window));
        window = nullptr;
        EXPECT_TRUE(checked);
    }

    TEST_F(TaskbarTest, UsesLocalLauncherForMissingOrNonLocalNames)
    {
        const auto expected = L"\"" + (directory / L"FA2SPLaunch.exe").wstring() + L"\"";
        for (const char* name : { "", "no-such-launcher.exe", "..\\external.exe", "tool.exe /flag" })
        {
            ASSERT_EQ(EditorTaskbar::Initialize(window, name), S_OK);
            EXPECT_EQ(Read(PKEY_AppUserModel_RelaunchCommand), expected);
        }
    }
}
