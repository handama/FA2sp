#pragma once

#include <FA2PP.h>
#include "../../Miscs/Hooks.INI.h"
#include <map>
#include <vector>
#include <string>
#include <regex>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/FString.h"

class VirtualComboBoxEx;
class CINIExt;

#include "../../LogicObjects/Store.h"

class CNewAITrigger
{
public:
    enum Controls {
        SelectedAITrigger = 1002,
        Enabled = 1003,
        Add = 1004,
        Clone = 1005,
        Delete = 1006,
        Name = 1008,
        Side = 1010,
        Country = 1012,
        ConditionType = 1015,
        Comparator = 1017,
        Amount = 1019,
        ComparisonObject = 1021,
        Team1 = 1024,
        Team2 = 1026,
        InitialWeight = 1029,
        MinWeight = 1031,
        MaxWeight = 1033,
        Easy = 1035,
        Medium = 1036,
        Hard = 1037,
        BaseDefense = 1038,
        Skrimish = 1039,
        TurnToTeam1 = 2002,
        TurnToTeam2 = 2003
    };

    static void Create(CFinalSunDlg* pWnd);
    

    static HWND GetHandle()
    {
        return CNewAITrigger::m_hwnd;
    }
    static bool OnEnterKeyDown(HWND& hWnd);
    static void OnSelchangeAITrigger(bool edited = false, int specificIdx = -1);
    static void OnSelchangeTeam(int index, bool edited = false);

protected:
    static void Initialize(HWND& hWnd);
    static void Update(HWND& hWnd);

    static void OnClickNewAITrigger();
    static void OnClickDelAITrigger();
    static void OnClickCloAITrigger();
    static void OnClickTurnToTeam(int index);

    static void OnSelchangeConditionType();
    static void OnSelchangeComparator();
    static void OnSelchangeComparisonObject(bool edited = false);
    static void OnSelchangeCountry(bool edited = false);
    static void OnSelchangeSide(bool edited = false);

    static void SortAITriggers(FString id);
    static void Close(HWND& hWnd);

    static BOOL CALLBACK DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    static double safe_stod(const char* s);

private:
    static HWND m_hwnd;
    static CFinalSunDlg* m_parent;
    static CINIExt& map;
    static CINI& fadata;
    static MultimapHelper& rules;
	static bool AutoChangeName;

	static HWND hSelectedAITrigger;
    static HWND hEnabled;
    static HWND hAdd;
    static HWND hClone;
    static HWND hDelete;
    static HWND hName;
    static HWND hSide;
    static HWND hCountry;
    static HWND hConditionType;
    static HWND hComparator;
    static HWND hAmount;
    static HWND hComparisonObject;
    static HWND hTeam1;
    static HWND hTeam2;
    static HWND hInitialWeight;
    static HWND hMinWeight;
    static HWND hMaxWeight;
    static HWND hEasy;
    static HWND hMedium;
    static HWND hHard;
    static HWND hBaseDefense;
    static HWND hSkrimish;
    static HWND hDragPoint;
    static HWND hTurnToTeam1;
    static HWND hTurnToTeam2;
    static WNDPROC OrigDragDotProc;

    static VirtualComboBoxEx vcbSelectedAITrigger;
    static VirtualComboBoxEx vcbTeam[2];
    static VirtualComboBoxEx vcbComparisonObject;
    static VirtualComboBoxEx vcbCountry;

    static int SelectedAITriggerIndex;
    static std::shared_ptr<AITrigger> CurrentAITrigger;
    static TransparencyHelper m_transparency;
};