#pragma once

#include <FA2PP.h>
#include <map>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/FString.h"
#include "../Common.h"
#include "../LogicRowList.h"

class VirtualComboBoxEx;

class CNewTaskforce
{
public:
    enum Controls {
        SelectedTaskforce = 1144,
        NewTaskforce = 1151,
        DelTaskforce = 1150,
        CloTaskforce = 50807,
        AddUnit = 1146,
        DeleteUnit = 1147,
        Name = 1010,
        Group = 1122,
        UnitsListBox = 1145,
        Number = 1148,
        UnitType = 1149,
        SearchReference = 1999,
        DragPoint = 2001,
    };

    static CNewTaskforce Instance;
    static CNewTaskforce Combined;

    void BindTeam(const Logic::Team* team, const Logic::Changes* changes);
    void Create(CFinalSunDlg* pWnd, HWND container = nullptr);
    

    HWND GetHandle()
    {
        return m_hwnd;
    }
    bool OnEnterKeyDown(HWND& hWnd);
    void OnSelchangeTaskforce(bool edited = false, int specificIdx = -1);
    void OnSelchangeUnitType(bool edited = false);
    void OnClickNewTaskforce();

protected:
    void Initialize(HWND& hWnd);
    void Update();

    void OnClickDelTaskforce(HWND& hWnd);
    void OnClickCloTaskforce(HWND& hWnd);
    void OnClickAddUnit(HWND& hWnd);
    void OnClickDeleteUnit(HWND& hWnd);
    void OnClickSearchReference(HWND& hWnd);
    void OnEditchangeNumber();
    void OnSelchangeUnitListbox();

    void Close(HWND& hWnd);

    friend struct EditorWindow;
    BOOL HandleMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    LRESULT ListBoxSubclassProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    void ListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam);
    LRESULT DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

private:
    LogicRowList rowList;
    HWND m_hwnd{};
    bool IsCombined() const { return this == &Combined; }
    CFinalSunDlg* m_parent{};
    static CINIExt& map;
    static MultimapHelper& rules;
public:
    HWND hSelectedTaskforce{};
    HWND hNewTaskforce{};
    HWND hDelTaskforce{};
    HWND hCloTaskforce{};
    HWND hAddUnit{};
    HWND hDeleteUnit{};
    HWND hName{};
    HWND hGroup{};
    HWND hUnitsListBox{};
    HWND hNumber{};
    HWND hUnitType{};
    HWND hSearchReference{};
    HWND hDragPoint{};
private:
    int SelectedTaskForceIndex = -1;
    FString CurrentTaskForceID;

    VirtualComboBoxEx vcbSelectedTaskforce;
    VirtualComboBoxEx vcbUnitType;

    WNDPROC OriginalListBoxProc{};
    WNDPROC OrigDragDotProc{};
    WNDPROC OrigDragingDotProc{};
    bool m_dragging{};
    POINT m_dragOffset{};
    HWND m_hDragGhost{};
    TargetHighlighter hl;
    bool m_programmaticEdit{};

    void SetListBoxSel(int index);
    void SetListBoxSels(std::vector<int>& indices);
    void GetListBoxSels(std::vector<int>& indices);
    TransparencyHelper m_transparency;
};