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

class CNewScript
{
public:
    enum Controls {
        SelectedScript = 1193,
        NewScript = 1154,
        DelScript = 1066,
        CloScript = 6300,
        AddAction = 1173,
        DeleteAction = 1174,
        CloneAction = 6301,
        Name = 1010,
        ActionsListBox = 1170,
        ActionType = 1064,
        ActionParam = 1196,
        ActionExtraParam = 6304,
        Description = 1407,
        MoveUp = 6305,
        MoveDown = 6306,
        ActionParamDes = 1198,
        ActionExtraParamDes = 6303,
        Insert = 6302,
        RenderPath = 6307,
        SearchReference = 1999,
        DragPoint = 2001,
        JumpWaypointParam = 2002,
        JumpWaypointExtraParam = 2003,
    };

    static CNewScript Instance;
    static CNewScript Combined;

    bool OwnsParameter(const VirtualComboBoxEx& combo) const
    {
        return &combo == &vcbActionParam || &combo == &vcbActionExtraParam;
    }
    void BindTeam(const Logic::Team* team, const Logic::Changes* changes);
    void ActivateScriptPath();
    void Create(CFinalSunDlg* pWnd, HWND container = nullptr);


    HWND GetHandle()
    {
        return m_hwnd;
    }
    bool OnEnterKeyDown(HWND& hWnd);
    void OnSelchangeScript(bool edited = false, int specificIdx = -1);
    void OnSelchangeActionType(bool edited = false);
    void OnSelchangeActionParam(bool edited = false);
    void OnSelchangeActionExtraParam(bool edited = false);
    void OnSelchangeActionListbox();
    void OnClickNewScript();
    void SetListBoxSel(int index);
    void SetListBoxSels(std::vector<int>& indices);
    void GetListBoxSels(std::vector<int>& indices);
    void CopySelectedActionsToClipboard(bool cut);
    void PasteActionsFromClipboard();
    void ExecuteClipboardCommand(WPARAM command);
    // Handles Alt+X / Alt+C / Alt+V when this editor window is active, no matter
    // which of its controls currently owns the keyboard focus.
    bool HandleClipboardShortcut(WPARAM vk);


protected:
    void Initialize(HWND& hWnd);
    void Update();

    void OnClickDelScript(HWND& hWnd);
    void OnClickCloScript(HWND& hWnd);
    void OnClickAddAction(HWND& hWnd);
    void OnClickCloneAction(HWND& hWnd);
    void OnClickDeleteAction(HWND& hWnd);
    void OnClickSearchReference(HWND& hWnd);
    void OnClickMoveupAction(HWND& hWnd, bool reverse);
    void OnClickJumpButton(bool extra);
    void UpdateJumpButtons();
    void UpdateActionAndParam(int actionChanged = -1, int listBoxCurChanged = -1, bool changeActionIdx = true);
    void UpdateScriptPath();

    friend struct EditorWindow;
    BOOL HandleMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    LRESULT ListBoxSubclassProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    void ListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam);
    LRESULT DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

    FString ScriptLabel(const Logic::ScriptLine& line, int index);
    void EditAction(int field, bool edited);
    FString GetOneBasedIndex(const FString& key);
private:
    // Both editors share one map overlay. A null source means it is off.
    inline static CNewScript* pathSource = nullptr;
    static void SetPathSource(CNewScript* source);

    LogicRowList rowList;
    HWND m_hwnd{};
    bool IsCombined() const { return this == &Combined; }
    CFinalSunDlg* m_parent{};
    static CINIExt& map;
    static CINI& fadata;
    static MultimapHelper& rules;
public:
    HWND hSelectedScript{};
    HWND hNewScript{};
    HWND hDelScript{};
    HWND hCloScript{};
    HWND hAddAction{};
    HWND hDeleteAction{};
    HWND hCloneAction{};
    HWND hName{};
    HWND hActionsListBox{};
    HWND hActionType{};
    HWND hActionParam{};
    HWND hActionExtraParam{};
    HWND hDescription{};
    HWND hMoveUp{};
    HWND hMoveDown{};
    HWND hActionParamDes{};
    HWND hActionExtraParamDes{};
    HWND hInsert{};
    HWND hSearchReference{};
    HWND hDragPoint{};
    HWND hJumpWaypointParam{};
    HWND hJumpWaypointExtraParam{};
    FString CurrentScriptID;
    FMap<bool> ActionHasExtraParam;
    FMap<bool> ActionIsStringParam;
private:
    int SelectedScriptIndex = -1;

    VirtualComboBoxEx vcbSelectedScript;
    VirtualComboBoxEx vcbActionType;
    VirtualComboBoxEx vcbActionParam;
    VirtualComboBoxEx vcbActionExtraParam;

    bool ParamAutodrop[2]{};
    ParamType ActionParamType[2]{};
    RECT ParamComboRect[2]{};
    bool bInsert{};
    bool AutoChangeName{};
    WNDPROC OriginalListBoxProc{};
    WNDPROC OrigDragDotProc{};
    WNDPROC OrigDragingDotProc{};
    bool m_dragging{};
    POINT m_dragOffset{};
    HWND m_hDragGhost{};
    TargetHighlighter hl;
    TransparencyHelper m_transparency;
};

