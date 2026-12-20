#pragma once

#include <FA2PP.h>
#include <map>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/FString.h"
#include "../Common.h"

namespace sol { class state; }

#define EVENT_PARAM_COUNT 2
#define ACTION_PARAM_COUNT 6
#define TRIGGER_EDITOR_MAX_COUNT 10

struct ParamAffectedParams
{
    int Index;
    int SourceParam;
    int AffectedParam;
    FMap<FString> ParamMap;
};

#include "../../LogicObjects/Store.h"

// A window class
class CNewTrigger
{
public:
    static std::vector<SubtextSegment> GetTriggerEnableText(const Trigger* trigger);
    enum Controls {
        SelectedTrigger = 50903,
        NewTrigger = 50904,
        CloneTrigger = 50905,
        DeleteTrigger = 50906,
        PlaceOnMap = 50907,
        Type = 50909,
        Name = 50911,
        House = 50913,
        Attachedtrigger = 50916,
        Disabled = 50917,
        Easy = 50918,
        Medium = 50919,
        Hard = 50920,
        Eventtype = 50923,
        NewEvent = 50924,
        CloneEvent = 50925,
        DeleteEvent = 50926,
        EventDescription = 50927,
        EventList = 50929,
        EventParameter1Desc = 50930,
        EventParameter1 = 50931,
        EventParameter2Desc = 50932,
        EventParameter2 = 50933,
        Actionoptions = 50934,
        Actiontype = 50940,
        Actionframe = 50934,
        NewAction = 50937,
        DeleteAction = 50938,
        CloneAction = 50939,
        ActionDescription = 50936,
        ActionList = 50942,
        ActionParameter1Desc = 50943,
        ActionParameter1 = 50944,
        ActionParameter2Desc = 50945,
        ActionParameter2 = 50946,
        ActionParameter3Desc = 50947,
        ActionParameter3 = 50948,
        ActionParameter4Desc = 50949,
        ActionParameter4 = 50950,
        ActionParameter5Desc = 50951,
        ActionParameter5 = 50952,
        ActionParameter6Desc = 50953,
        ActionParameter6 = 50954,
        SearchReference = 1999,
        OpenNewEditor = 2000,
        DragPoint = 2001,
        Compact = 2002,
        ActionMoveUp = 2003,
        ActionMoveDown = 2004,
        ActionSplit = 2005,
        ActionJump1 = 2006,
        ActionJump2 = 2007,
        ActionJump3 = 2008,
        ActionJump4 = 2009,
        ActionJump5 = 2010,
        ActionJump6 = 2011,
        EventJump1 = 2012,
        EventJump2 = 2013,
    };

    void Create(CFinalSunDlg* pWnd);

    HWND GetHandle()
    {
        return m_hwnd;
    }
    static CNewTrigger& GetFirstValidInstance();
    // Handles Alt+X / Alt+C / Alt+V when one of the trigger editors is the active
    // window, no matter which of its controls currently owns the keyboard focus.
    static bool HandleClipboardShortcut(WPARAM vk);

    bool OnEnterKeyDown(HWND& hWnd);
    void OnSelchangeTrigger(bool edited = false, int eventListCur = -1, int actionListCur = -1, bool reloadTrigger = true);
    void OnSelchangeAttachedTrigger(bool edited = false);
    void OnSelchangeEventType(bool edited = false);
    void OnSelchangeActionType(bool edited = false);
    void OnSelchangeEventParam(int index, bool edited = false);
    void OnSelchangeActionParam(int index, bool edited = false);
    void OnClickNewTrigger();
    void OnSelchangeEventListbox(bool changeCursel = true);
    void OnSelchangeActionListbox(bool changeCursel = true, int index = -1);

    bool HeadlessMode = false;
    bool HeadlessDeleteTags = true;

    static CNewTrigger Headless;

    struct TeTypeInfo
    {
        std::string num;
        std::string name;
        std::string desc;
    };
    struct TeOption
    {
        std::string value;
        std::string text;
    };
    struct TeParamSlot
    {
        int slot = 0;   
        bool used = false;
        std::string desc;
        std::string type;  
        std::string value;
        std::string display;
    };
    struct TeEntryInfo
    {
        bool ok = false;
        std::string num;
        std::string name;
        std::string desc;
        std::vector<TeParamSlot> params;
    };
    struct TeSetResult
    {
        bool ok = false;
        std::string value;
        std::string display;
        std::string error;
    };
    struct TeTriggerInfo
    {
        bool ok = false;
        std::string id;
        std::string name;
        std::string house;
        std::string attached_trigger;
        bool disabled = false;
        bool easy = false;
        bool medium = false;
        bool hard = false;
        std::string repeat_type;
        std::vector<TeEntryInfo> events;
        std::vector<TeEntryInfo> actions;
    };
    struct TeTriggerListItem
    {
        std::string id;
        std::string name;
    };
    struct TeOptionList
    {
        bool ok = true;
        std::string reason;
        std::vector<TeOption> items;
    };

    bool TeEnsureOpen();
    void TeClose();
    bool TeIsOpen() const;

    std::string TeNewTrigger(const char* name, const char* house);
    bool TeSelectTrigger(const char* id);
    std::string TeGetSelectedTrigger() const;
    TeTriggerInfo TeGetTriggerInfo();
    bool TeSetTriggerProp(const std::string& key, const std::string& value);
    bool TeDeleteTrigger(bool keepTags);
    bool TeDeleteTriggerById(const std::string& id, bool keepTags);
    std::vector<TeTriggerListItem> TeListTriggers();

    std::vector<TeTypeInfo> TeGetEventTypes(const std::string& filter, int max);
    std::vector<TeTypeInfo> TeGetActionTypes(const std::string& filter, int max);
    TeTypeInfo TeGetEventTypeInfo(int num);
    TeTypeInfo TeGetActionTypeInfo(int num);

    TeEntryInfo TeSelectEvent(int idx);
    TeEntryInfo TeSelectAction(int idx);
    TeOptionList TeGetEventOptions(int slot, const std::string& filter, int max);
    TeOptionList TeGetActionOptions(int slot, const std::string& filter, int max);
    TeEntryInfo TeSetEventType(int num);
    TeEntryInfo TeSetActionType(int num);
    TeSetResult TeSetEventParamDirect(int slot, const std::string& value);
    TeSetResult TeSetEventParamFuzzy(int slot, const std::string& text);
    TeSetResult TeSetActionParamDirect(int slot, const std::string& value);
    TeSetResult TeSetActionParamFuzzy(int slot, const std::string& text);
    bool TeAddEvent();
    bool TeCloneEvent(int index);
    bool TeDeleteEventSel(int index);
    bool TeAddAction();
    bool TeCloneAction(int index);
    bool TeDeleteActionSel(int index);

    static void RegisterHeadlessTriggerLua(sol::state& Lua);

protected:
    void Initialize(HWND& hWnd);
    void Update(HWND& hWnd, bool UpdateTrigger = true);

    void OnClickDelTrigger(HWND& hWnd);
    void OnClickCloTrigger(HWND& hWnd);
    void OnClickPlaceOnMap(HWND& hWnd);
    void OnClickNewEvent(HWND& hWnd);
    void OnClickDelEvent(HWND& hWnd);
    void OnClickCloEvent(HWND& hWnd);
    void OnClickNewAction(HWND& hWnd);
    void OnClickDelAction(HWND& hWnd);
    void OnClickCloAction(HWND& hWnd);
    void OnClickSearchReference(HWND& hWnd);
    void OnClickActionMove(HWND& hWnd, bool isUp);
    void OnClickActionSplit(HWND& hWnd);
    void OnClickParamJump(bool isEvent, int index);

    void OnSelchangeHouse(bool edited = false);
    void OnSelchangeType(bool edited = false);
    void UpdateEventAndParam(int changedEvent = -1, bool changeCursel = true);
    void UpdateActionAndParam(int changedAction = -1, bool changeCursel = true);
    void AdjustActionHeight();
    void UpdateParamAffectedParam_Action(int index);
    void UpdateParamAffectedParam_Event(int index);

    void OnDropdownCComboBox(int index, bool isEvent);
    void SetActionListBoxSel(int index);
    void SetActionListBoxSels(std::vector<int>& indices);
    void GetActionListBoxSels(std::vector<int>& indices);
    
    void SetEventListBoxSel(int index);
    void SetEventListBoxSels(std::vector<int>& indices);
    void GetEventListBoxSels(std::vector<int>& indices);

    // Alt+X / Alt+C / Alt+V on the event / action listbox.
    void CopyEntries(bool isEvent, bool cut);
    void PasteEntries(bool isEvent);
    void ExecuteClipboardCommand(bool isEvent, WPARAM command);
    bool ResolveClipboardTargetList(WPARAM vk);
    void RebuildEventListBox();
    void RebuildActionListBox();

    void SortTriggers(FString id = "");

    void Close(HWND& hWnd);

    static BOOL CALLBACK DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    BOOL CALLBACK HandleMsg(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

    static LRESULT CALLBACK ListBoxSubclassProcEvent(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ListBoxSubclassProcAction(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT CALLBACK HandleListBoxEvent(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT CALLBACK HandleListBoxAction(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    static LRESULT CALLBACK DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT CALLBACK HandleDragDot(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    static LRESULT CALLBACK DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT CALLBACK HandleDragingDot(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    static LRESULT CALLBACK DragingListBoxProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT CALLBACK HandleDragingListBox(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void EventListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam);
    void ActionListBoxProc(HWND hWnd, WORD nCode, LPARAM lParam);

	std::map<int, CNewTrigger*> GetOtherInstances();
    bool HasOtherInstances();
    int GetCurrentInstanceIndex();
    bool IsMainInstance();

private:
    TeEntryInfo BuildEventInfo(int idx);  
    TeEntryInfo BuildActionInfo(int idx);

    HWND m_hwnd;
    CFinalSunDlg* m_parent;
    static CINIExt& map;
    static CINI& fadata;
    static MultimapHelper& rules;
public:
    HWND hSelectedTrigger;
    HWND hNewTrigger;
    HWND hCloneTrigger;
    HWND hDeleteTrigger;
    HWND hPlaceOnMap;
    HWND hType;
    HWND hName;
    HWND hHouse;
    HWND hAttachedtrigger;
    HWND hDisabled;
    HWND hEasy;
    HWND hMedium;
    HWND hHard;
    HWND hEventtype;
    HWND hNewEvent;
    HWND hCloneEvent;
    HWND hDeleteEvent;
    HWND hEventDescription;
    HWND hEventList;
    HWND hEventParameter[EVENT_PARAM_COUNT];
    HWND hEventParameterDesc[EVENT_PARAM_COUNT];
    HWND hActionoptions;
    HWND hActiontype;
    HWND hNewAction;
    HWND hDeleteAction;
    HWND hCloneAction;
    HWND hActionDescription;
    HWND hActionList;
    HWND hActionframe;
    HWND hSearchReference;
    HWND hOpenNewEditor;
    HWND hDragPoint;
    HWND hCompact;
    HWND hActionMoveUp;
    HWND hActionMoveDown;
    HWND hActionSplit;
    HWND hActionParameter[ACTION_PARAM_COUNT];
    HWND hActionParameterDesc[ACTION_PARAM_COUNT];
    HWND hActionJump[ACTION_PARAM_COUNT];
    HWND hEventJump[EVENT_PARAM_COUNT];

    VirtualComboBoxEx vcbSelectedTrigger;
    VirtualComboBoxEx vcbAttachedTrigger;
    VirtualComboBoxEx vcbHouse;
    VirtualComboBoxEx vcbActionType;
    VirtualComboBoxEx vcbEventType;
    VirtualComboBoxEx vcbEventParameter[EVENT_PARAM_COUNT];
    VirtualComboBoxEx vcbActionParameter[ACTION_PARAM_COUNT];

    ParamType ActionParamType[ACTION_PARAM_COUNT];
    ParamType EventParamType[EVENT_PARAM_COUNT];
    static std::vector<ParamAffectedParams> ActionParamAffectedParams;
    static std::vector<ParamAffectedParams> EventParamAffectedParams;
    bool ActionParamUsesFloat;
    bool m_suppressEditChange = false;

    static CNewTrigger Instance[TRIGGER_EDITOR_MAX_COUNT];

    FString CurrentTriggerID;
    std::shared_ptr<Trigger> CurrentTrigger;
    int SelectedTriggerIndex;
    int SelectedEventIndex = -1;
    int SelectedActionIndex = -1;
    uint64_t SelectedEventSerial = 0, SelectedActionSerial = 0;
    static bool IsMultiPlay;

private:
    void LoadEditorParameter(int index, bool isEvent, const FString& type);

    bool m_eventUsesTriggerList[EVENT_PARAM_COUNT]{};
    bool m_actionUsesTriggerList[ACTION_PARAM_COUNT]{};
    int ActionParamsCount;
    int LastActionParamsCount;
    bool WindowShown;
    std::pair<bool, int> EventParamsUsage[EVENT_PARAM_COUNT];
    std::pair<bool, int> ActionParamsUsage[ACTION_PARAM_COUNT];
    bool EventParameterAutoDrop[EVENT_PARAM_COUNT];
    bool ActionParameterAutoDrop[ACTION_PARAM_COUNT];

    bool CompactMode = false;
    WNDPROC OriginalListBoxProcEvent;
    WNDPROC OriginalListBoxProcAction;
    WNDPROC OrigDragDotProc;
    WNDPROC OrigDragingListboxProc;
    WNDPROC OrigDragingDotProc;
    RECT rectComboLBox;
    HWND hComboLBox;
    POINT windowPos{};

    static bool AutoChangeName;

    bool m_pressed = false;
    bool m_actionPressed = false;
    bool m_eventPressed = false;
    bool m_dragging = false;
    POINT m_pressPtScreen{};
    POINT m_lastPtScreen{};
    POINT m_dragOffset{};
    HWND m_hDragGhost = nullptr;
    std::vector<int> SelectedActions;
    std::vector<int> SelectedEvents;

    TargetHighlighter hl;

    TransparencyHelper m_transparency;
};

