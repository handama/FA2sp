#pragma once

#include <FA2PP.h>
#include <map>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"

// A static window class
class CCsfEditor
{
public:
    enum Controls {
        SelectedCSF = 1001, 
        NewFile = 1002,
        Search = 1004, 
        Add = 1005, 
        Clone = 1006,
        Delete = 1007, 
        CSFViewer = 1008, 
        CSFEditor = 1009, 
        Save = 1011, 
        SetLabel = 1013, 
        Reload = 1015,
        Apply = 1016,
        MapOnly = 1017, Objects, Rename, References, Source, Status, SaveAs, SaveAll
    };
    struct Reference
    {
        enum class Kind { Section, Event, Action };
        std::string target;
        std::string location;
        bool indirect = false;
        Kind kind = Kind::Section;
        int line = 0;
    };
    static std::vector<Reference> FindReferences(const std::string& key);
    static void Create(CFinalSunDlg* pWnd);

    static HWND GetHandle()
    {
        return CCsfEditor::m_hwnd;
    }
    static bool OnEnterKeyDown(HWND& hWnd);

protected:
    static void Initialize(HWND& hWnd);
    static void Close(HWND& hWnd);
    static void Update(HWND& hWnd);
    static void BuildDisplayData();  
    static void RefreshListView();
    static void OnEditchangeSearch();
    static void OnViewerSelectedChange(NMHDR* pNMHDR);
    static void OnClickApply();

    static BOOL CALLBACK DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;

    static HWND hSelectedCSF;
    static HWND hNewFile;
    static HWND hSearch;
    static HWND hAdd;
    static HWND hClone;
    static HWND hDelete;
    static HWND hCSFViewer;
    static HWND hCSFEditor;
    static HWND hSave;
    static HWND hSetLabel;
    static HWND hReload;
    static HWND hApply;

public:
    static FMap<FString>& CurrentCSFMap;
    static FString CurrentSelectedCSF;
    static FString CurrentSelectedCSFApply;
    static bool NeedUpdate;
    static int TriggerCaller;
    static HWND TriggerParameter;
    static WNDPROC g_pOriginalListViewProc;


    static FString m_SearchText; 

    static TransparencyHelper m_transparency;
};