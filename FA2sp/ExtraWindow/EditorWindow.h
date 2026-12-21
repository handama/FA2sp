#pragma once

#include "Common.h"

// Both a standalone editor and a child dialog dispatch to the instance passed
// to CreateDialogParam. Subclassed controls have their own user data slot.
struct EditorWindow
{
    // The theme hook finishes after WM_INITDIALOG. Only show top-level
    // editors once CreateDialogParam has returned. The parent places its
    // child panels itself.
    static void ShowPopup(HWND hwnd)
    {
        if (hwnd && !(GetWindowLongPtr(hwnd, GWL_STYLE) & WS_CHILD))
            SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    }

    template<class T>
    static INT_PTR CALLBACK Dialog(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
    {
        // Owner-drawn combo boxes are measured while controls are created,
        // before Windows sends WM_INITDIALOG with the instance pointer.
        if (msg == WM_MEASUREITEM)
        {
            VirtualComboBoxEx::SetWindowHeight(hwnd, l);
            return TRUE;
        }
        auto* editor = reinterpret_cast<T*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        if (msg == WM_INITDIALOG)
        {
            editor = reinterpret_cast<T*>(l);
            if (!editor) return FALSE;
            editor->m_hwnd = hwnd;
            SetWindowLongPtr(hwnd, GWLP_USERDATA, l);
        }
        if (!editor) return FALSE;
        auto result = editor->HandleMessage(hwnd, msg, w, l);
        if (msg == WM_NCDESTROY)
        {
            SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
            editor->m_hwnd = nullptr;
            editor->m_parent = nullptr;
        }
        return result;
    }

    template<auto Handler, class T>
    static LRESULT CALLBACK Control(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
    {
        auto* editor = reinterpret_cast<T*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        if (!editor) return DefWindowProc(hwnd, msg, w, l);
        return (editor->*Handler)(hwnd, msg, w, l);
    }

    template<auto Handler, class T>
    static WNDPROC Subclass(HWND hwnd, T* editor)
    {
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(editor));
        return reinterpret_cast<WNDPROC>(SetWindowLongPtr(hwnd, GWLP_WNDPROC,
            reinterpret_cast<LONG_PTR>(&Control<Handler, T>)));
    }
};
