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

class VirtualComboBoxEx;
class CNewTeamTypes
{
public:
    enum Controls {
        SelectedTeam = 1109,
        NewTeam = 1110,
        DelTeam = 1111,
        CloTeam = 6001,
        Name = 1010,
        House = 1079,
        Taskforce = 1125,
        Script = 1124,
        Tag = 1083,
        VeteranLevel = 1143,
        Priority = 1011,
        Max = 1012,
        Techlevel = 1103,
        ParaDropPlane = 1503,
        TransportWaypoint = 1126,
        Group = 1122,
        Waypoint = 1123,
        MindControlDecision = 1140,
        SetRecruitOnLiber = 1142,
        TooltipSetRecruitOnLiber = 1144,
        TooltipParaDropPlane = 1145,
        CheckBoxLoadable = 1113,
        CheckBoxFull = 1114,
        CheckBoxAnnoyance = 1115,
        CheckBoxGuardSlower = 1116,
        CheckBoxRecruiter = 1117,
        CheckBoxAutoCreate = 1119,
        CheckBoxPrebuild = 1120,
        CheckBoxReinforce = 1127,
        CheckBoxCargoPlane = 1128,
        CheckBoxWhiner = 1129,
        CheckBoxLooseRecruit = 1130,
        CheckBoxAggressive = 1131,
        CheckBoxSuicide = 1132,
        CheckBoxOnTransOnly = 1133,
        CheckBoxAvoidThreats = 1134,
        CheckBoxIonImmune = 1135,
        CheckBoxTransportsReturnOnUnload = 1136,
        CheckBoxAreTeamMembersRecruitable = 1137,
        CheckBoxIsBaseDefense = 1138,
        CheckBoxOnlyTargetHouseEnemy = 1139,
        TurnToTaskforce = 1500,
        TurnToScript = 1501,
        TurnToTag = 1502,
        TurnToTransportWaypoint = 1504,
        TurnToWaypoint = 1505,
        SearchReference = 1999,
        DragPoint = 2001,
    };

    static CNewTeamTypes* FromControl(HWND control)
    {
        const auto parent = GetParent(control);
        if (parent && parent == Combined.m_hwnd) return &Combined;
        if (parent && parent == Instance.m_hwnd) return &Instance;
        return nullptr;
    }

    static void RefreshPanels(const Logic::Changes* changes = nullptr);
    static CNewTeamTypes& Preferred();
    static bool JumpToTeam(CFinalSunDlg* parent, const FString& id);
    bool SelectTeam(const FString& id);

    static CNewTeamTypes Instance;
    static CNewTeamTypes Combined;

    void Create(CFinalSunDlg* pWnd);

    HWND GetHandle()
    {
        return m_hwnd;
    }
    bool OnEnterKeyDown(HWND& hWnd);
    void OnSelchangeTeamtypes(bool edited = false);
    void OnSelchangeTaskForce(bool edited = false);
    void OnSelchangeScript(bool edited = false);
    void OnSelchangeTag(bool edited = false);
    void OnClickNewTeam();

protected:
    void Initialize(HWND& hWnd);
    void Update();
    void OnSelchangeParaDropPlane(bool edited = false);
    void OnSelchangeTransportWaypoint(HWND& hWnd, bool edited = false);
    void OnSelchangeWaypoint(HWND& hWnd, bool edited = false);
    void OnSelchangeHouse(bool edited = false);
    void OnSelchangeVeteranLevel(HWND& hWnd, bool edited = false);
    void OnSelchangeTechlevel(HWND& hWnd, bool edited = false);
    void OnSelchangeMindControlDecision(HWND& hWnd, bool edited = false);
    void OnSelchangeSetRecruitOnLiber(HWND& hWnd, bool edited = false);
    void OnSelchangeGroup(HWND& hWnd, bool edited = false);
    void OnClickDelTeam(HWND& hWnd);
    void OnClickCloTeam(HWND& hWnd);
    void OnClickSearchReference(HWND& hWnd);

    void OnClickTurnToTaskforce();
    void OnClickTurnToScript();
    void OnClickTurnToTag();
    void OnClickTurnToTransportWaypoint();
    void OnClickTurnToWaypoint();

    void Close(HWND& hWnd);

    friend struct EditorWindow;
    BOOL HandleMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

    LRESULT DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

private:
    inline static CNewTeamTypes* lastActive = nullptr;
    HWND m_hwnd{};
    bool IsCombined() const { return this == &Combined; }
    CFinalSunDlg* m_parent{};
    static CINIExt& map;
    static MultimapHelper& rules;
public:
    HWND hSelectedTeam{};
    HWND hNewTeam{};
    HWND hDelTeam{};
    HWND hCloTeam{};
    HWND hName{};
    HWND hHouse{};
    HWND hTaskforce{};
    HWND hScript{};
    HWND hTag{};
    HWND hVeteranLevel{};
    HWND hPriority{};
    HWND hMax{};
    HWND hTechlevel{};
    HWND hParaDropPlane{};
    HWND hTransportWaypoint{};
    HWND hGroup{};
    HWND hWaypoint{};
    HWND hMindControlDecision{};
    HWND hSetRecruitOnLiber{};
    HWND hTooltipSetRecruitOnLiber{};
    HWND hTooltipParaDropPlane{};
    HWND hCheckBoxLoadable{};
    HWND hCheckBoxFull{};
    HWND hCheckBoxAnnoyance{};
    HWND hCheckBoxGuardSlower{};
    HWND hCheckBoxRecruiter{};
    HWND hCheckBoxAutoCreate{};
    HWND hCheckBoxPrebuild{};
    HWND hCheckBoxReinforce{};
    HWND hCheckBoxCargoPlane{};
    HWND hCheckBoxWhiner{};
    HWND hCheckBoxLooseRecruit{};
    HWND hCheckBoxAggressive{};
    HWND hCheckBoxSuicide{};
    HWND hCheckBoxOnTransOnly{};
    HWND hCheckBoxAvoidThreats{};
    HWND hCheckBoxIonImmune{};
    HWND hCheckBoxTransportsReturnOnUnload{};
    HWND hCheckBoxAreTeamMembersRecruitable{};
    HWND hCheckBoxIsBaseDefense{};
    HWND hCheckBoxOnlyTargetHouseEnemy{};
    HWND hSearchReference{};
    HWND hTurnToTaskforce{};
    HWND hTurnToScript{};
    HWND hTurnToTag{};
    HWND hTurnToTransportWaypoint{};
    HWND hTurnToWaypoint{};
    HWND hDragPoint{};

    FString CurrentTeamID;
private:
    bool updatingTeam{};
    int SelectedTeamIndex = -1;

    VirtualComboBoxEx vcbSelectedTeam;
    VirtualComboBoxEx vcbTaskForce;
    VirtualComboBoxEx vcbScript;
    VirtualComboBoxEx vcbTag;
    VirtualComboBoxEx vcbHouse;
    VirtualComboBoxEx vcbWaypoint;
    VirtualComboBoxEx vcbParaDropPlane;
    VirtualComboBoxEx vcbTransportWaypoint;

    std::vector<FString> mindControlDecisions;
    std::vector<FString> setRecruitOnLiberOptions;
    TooltipHelper tooltipSetRecruitOnLiber;
    TooltipHelper tooltipParaDropPlane;

    WNDPROC OrigDragDotProc{};
    WNDPROC OrigDragingDotProc{};
    bool m_dragging{};
    POINT m_dragOffset{};
    HWND m_hDragGhost{};
    TargetHighlighter hl;
    TransparencyHelper m_transparency;
};

