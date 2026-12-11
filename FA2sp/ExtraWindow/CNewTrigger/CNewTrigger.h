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

struct EventParams
{
    FString EventNum;
    bool P3Enabled;
    FString Params[3];
};

struct ActionParams
{
    FString ActionNum;
    FString Params[7];
    bool Param7isWP;
};

class Trigger
{
public:
    FString ID;
    FString Name;
    FString House;
    FString Tag;
    FString TagName;
    FString RepeatType;
    FString AttachedTrigger;
    FString Obsolete;
    bool Disabled;
    bool EasyEnabled;
    bool MediumEnabled;
    bool HardEnabled;
    int EventCount;
    std::vector<EventParams> Events;
    int ActionCount;
    std::vector<ActionParams> Actions;

    static Trigger* create(const char* id, FMap<FString>* pTagMap = nullptr)
    {
        auto atoms = FString::SplitString(CINIExt::CurrentDocument().GetString("Triggers", id));
        if (atoms.size() < 8)
            return nullptr;
        return new Trigger(id, atoms, pTagMap);
    }

    // Param7 is a waypoint unless the action number is listed in [DontSaveAsWP].
    static bool IsParam7Waypoint(const FString& param0);

    void Save() {
        FString trigger;
        trigger.Format("%s,%s,%s,%s,%s,%s,%s,%s", House, AttachedTrigger, Name,
            Disabled ? "1" : "0", EasyEnabled ? "1" : "0", MediumEnabled ? "1" : "0", HardEnabled ? "1" : "0", Obsolete);
        CINIExt::CurrentDocument().WriteString("Triggers", ID, trigger);
        auto tag = CINIExt::CurrentDocument().GetString("Tags", Tag, "");
        if (tag != "")
        {
            auto triggerId = FString::GetParam(tag, 2);
            if (triggerId == ID)
            {
                tag.Format("%s,%s,%s", RepeatType, TagName, triggerId);
                CINIExt::CurrentDocument().WriteString("Tags", Tag, tag);
            }
        }
        FString cEvent;
        cEvent.Format("%d", EventCount);
        for (auto& thisEvent : Events)
        {
            FString tmp;
            if (thisEvent.P3Enabled)
                tmp.Format(",%s,%s,%s,%s", thisEvent.EventNum, thisEvent.Params[0], thisEvent.Params[1], thisEvent.Params[2]);
            else
                tmp.Format(",%s,%s,%s", thisEvent.EventNum, thisEvent.Params[0], thisEvent.Params[1]);
            cEvent += tmp;
        }
        CINIExt::CurrentDocument().WriteString("Events", ID, cEvent);

        FString cAction;
        cAction.Format("%d", ActionCount);
        for (auto& thisAction : Actions)
        {
            FString tmp;
            tmp.Format(",%s,%s,%s,%s,%s,%s,%s,%s", thisAction.ActionNum,
                thisAction.Params[0], thisAction.Params[1], thisAction.Params[2], thisAction.Params[3]
                , thisAction.Params[4], thisAction.Params[5], thisAction.Params[6]);
            cAction += tmp;
        }
        CINIExt::CurrentDocument().WriteString("Actions", ID, cAction);
    }

    void LoadFromMap(const char* id, std::vector<FString>& atoms, FMap<FString>* pTagMap = nullptr)
    {
        if (atoms.size() < 8)
            return;
            
        auto& doc = CINIExt::CurrentDocument();

        ID = id;
        House = atoms[0];
        AttachedTrigger = atoms[1];
        Name = atoms[2];
        Disabled = atoms[3] == "1";
        EasyEnabled = atoms[4] == "1";
        MediumEnabled = atoms[5] == "1";
        HardEnabled = atoms[6] == "1";
        Obsolete = atoms[7];

        Tag = "<none>";
        TagName = "";
        RepeatType = "-1";

        Events.clear();
        Actions.clear();
        EventCount = 0;
        ActionCount = 0;

        if (pTagMap)
        {
            auto& tagMap = *pTagMap;
            auto itr = tagMap.find(ID);
            if (itr != tagMap.end())
            {
                Tag = itr->second;

                FString tagStr = doc.GetString("Tags", Tag);
                auto tagAtoms = FString::SplitString(tagStr, 2);

                RepeatType = tagAtoms[0];
                TagName = tagAtoms[1];
            }
        }
        else
        {
            int assumeIdx = atoi(ID) + 1;
            FString assumeIdxTag;
            assumeIdxTag.Format("%08d", assumeIdx);

            FString assumeTagValue = doc.GetString("Tags", assumeIdxTag);
            bool scanTag = true;

            if (!assumeTagValue.empty())
            {
                auto assumeTagAtoms = FString::SplitString(assumeTagValue, 2);
                if (assumeTagAtoms[2] == ID)
                {
                    Tag = assumeIdxTag;
                    RepeatType = assumeTagAtoms[0];
                    TagName = assumeTagAtoms[1];
                    scanTag = false;
                }
            }

            if (scanTag)
            {
                if (auto pSection = doc.GetSection("Tags"))
                {
                    for (auto& kvp : pSection->GetEntities())
                    {
                        if (kvp.second.Find(ID) == -1)
                            continue;

                        auto tagAtoms = FString::SplitString(kvp.second);
                        if (tagAtoms.size() < 3) continue;

                        if (tagAtoms[2] == ID)
                        {
                            Tag = kvp.first;
                            RepeatType = tagAtoms[0];
                            TagName = tagAtoms[1];
                            break;
                        }
                    }
                }
            }
        }

        FString eventsStr = doc.GetString("Events", ID);
        auto eventAtoms = FString::SplitString(eventsStr);

        if (!eventAtoms.empty())
        {
            EventCount = atoi(eventAtoms[0]);
            if (EventCount != 0)
            {
                Events.reserve(EventCount);

                int readIdx = 1;

                bool p0 = true;
                bool p1 = false;
                bool p2 = false;
                bool p3 = false;

                EventParams thisEvent;

                static const FString zero = "0";

                while (true)
                {
                    const FString& atom =
                        (readIdx < (int)eventAtoms.size())
                        ? eventAtoms[readIdx]
                        : zero;

                    if (p0)
                    {
                        p0 = false; p1 = true;
                        thisEvent.EventNum = atom;
                    }
                    else if (p1)
                    {
                        p1 = false; p2 = true;
                        thisEvent.Params[0] = atom;
                        thisEvent.P3Enabled = (atoi(atom) == 2);
                    }
                    else if (p2)
                    {
                        p2 = false;
                        thisEvent.Params[1] = atom;

                        if (thisEvent.P3Enabled)
                        {
                            p3 = true;
                        }
                        else
                        {
                            p0 = true;
                            Events.push_back(thisEvent);
                        }
                    }
                    else if (p3)
                    {
                        p3 = false;
                        p0 = true;
                        thisEvent.Params[2] = atom;
                        Events.push_back(thisEvent);
                    }

                    if ((int)Events.size() == EventCount)
                        break;

                    ++readIdx;
                }
            }
        }
        else
        {
            EventCount = 0;
        }

        FString actionsStr = doc.GetString("Actions", ID);
        auto actionAtoms = FString::SplitString(actionsStr);

        if (!actionAtoms.empty())
        {
            ActionCount = atoi(actionAtoms[0]);

            if (ActionCount != 0)
            {
                Actions.reserve(ActionCount);

                actionAtoms = FString::SplitStringAction(actionsStr, ActionCount * 8);

                for (int i = 0; i < ActionCount; i++)
                {
                    ActionParams thisAction;

                    int base = 1 + i * 8;

                    thisAction.ActionNum = actionAtoms[base + 0];
                    thisAction.Params[0] = actionAtoms[base + 1];
                    thisAction.Params[1] = actionAtoms[base + 2];
                    thisAction.Params[2] = actionAtoms[base + 3];
                    thisAction.Params[3] = actionAtoms[base + 4];
                    thisAction.Params[4] = actionAtoms[base + 5];
                    thisAction.Params[5] = actionAtoms[base + 6];
                    thisAction.Params[6] = actionAtoms[base + 7];

                    thisAction.Param7isWP = IsParam7Waypoint(thisAction.Params[0]);

                    Actions.push_back(std::move(thisAction));
                }
            }
        }
        else
        {
            ActionCount = 0;
        }
    }

private:
    Trigger(const char* id, std::vector<FString>& value, FMap<FString>* pTagMap = nullptr)
    {
        LoadFromMap(id, value, pTagMap);
    }

};

// A window class
class CNewTrigger
{
public:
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
    static void UpdateTriggerChoiceName(const Trigger& trigger, CNewTrigger* source = nullptr);
    // Handles Alt+X / Alt+C / Alt+V when one of the trigger editors is the active
    // window, no matter which of its controls currently owns the keyboard focus.
    static bool HandleClipboardShortcut(WPARAM vk);

    bool OnEnterKeyDown(HWND& hWnd);
    void OnSelchangeTrigger(bool edited = false, int eventListCur = 0, int actionListCur = 0, bool reloadTrigger = true);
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

    void SortTriggers(FString id = "", bool onlySelf = false);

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
    void RefreshOtherInstances();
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
    bool TeamListChanged;
    bool m_suppressEditChange = false;

    static CNewTrigger Instance[TRIGGER_EDITOR_MAX_COUNT];

    FString CurrentTriggerID;
    std::shared_ptr<Trigger> CurrentTrigger;
    int SelectedTriggerIndex;
    int SelectedEventIndex;
    int SelectedActionIndex;
    static bool IsMultiPlay;

private:
    void LoadEditorParameter(int index, bool isEvent, const FString& type);
    void ForEachTriggerParameter(const std::function<void(VirtualComboBoxEx&)>& apply);
    void RefreshTriggerSubtext();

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

    static bool AvoidInfiLoop;
    static bool SortTriggersExecuted;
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

