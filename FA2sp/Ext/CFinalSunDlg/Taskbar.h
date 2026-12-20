#pragma once

#include <windows.h>

namespace EditorTaskbar
{
    // Call on the UI thread before the main dialog becomes visible.
    HRESULT Initialize(HWND window, const char* launcherName);
    void SetWindowIcons(HWND window);
}
