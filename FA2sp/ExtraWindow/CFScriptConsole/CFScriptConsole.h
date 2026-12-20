#pragma once

#include <FA2PP.h>

class CFScriptConsole
{
public:
    static void Show(HWND owner);
    static HWND GetHandle() { return window_; }

private:
    static inline HWND window_ = nullptr;
    static INT_PTR CALLBACK DialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
};
