#pragma once
#include "FA2PP.h"
#include "../Helpers/MultimapHelper.h"
#include "../Miscs/Hooks.INI.h"
#include "../LogicObjects/Store.h"
#include <functional>
#include <optional>
#include <memory>
#include <span>

class FString;
class CNewTrigger;
class Trigger;
class VirtualComboBoxEx;

enum class DropType : int
{
    AttachedTrigger = 0,
    ActionParam0,
    ActionParam1,
    ActionParam2,
    ActionParam3,
    ActionParam4,
    ActionParam5,
    EventParam0,
    EventParam1,
    TeamEditorTag,
    TeamEditorTaskForce,
    TeamEditorScript,
    AIEditorTeam0,
    AIEditorTeam1,
    BatchTriggerListView,
    ActionListBox,
    EventListBox,

    Unknown,
};

struct DropTarget
{
    HWND hWnd;
    RECT screenRect;
    DropType type;
    CNewTrigger* triggerInstance;
    HWND hRoot;
};

struct ListViewHitResult
{
    int item = -1;
    int subItem = -1;
    UINT flags = 0;
};

struct SortPart
{
    std::string text;
    std::string number;
    bool isNumber;
};

struct SortLabelKey
{
    FString original;
    std::vector<SortPart> parts;
};

struct SortKeyIndex
{
    SortLabelKey key;
    size_t index;
};

enum class SubtextGlyph : uint8_t 
{ 
    FilledCircle, 
    HollowCircle, 
    FilledRect, 
    HollowRect, 
    BandedCircle, 
    AllowCircle, 
    Space,
    Character
 };

struct SubtextSegment
{
    SubtextGlyph type;
    char character = '\0';
};

struct LabelSortOrder
{
    bool byName = true;
    bool descending = false;
};

struct VCBItemEntry
{
    VCBItemEntry() = default;
    explicit VCBItemEntry(FString text) : localText_(std::move(text)) {}

    void Bind(const Logic::Ptr& source, bool dash)
    {
        object = source;
        localText_ = dash ? source->ID + " - " + source->Name : FString{};
    }
    const FString& Text() const { return object && localText_.empty() ? object->DisplayName : localText_; }

    std::shared_ptr<const Logic::Object> object;
    std::vector<SubtextSegment> subtextSegments;
    SortLabelKey key;
    COLORREF textColor = CLR_INVALID;
    COLORREF backgroundColor = CLR_INVALID;
    bool leftSideBackground = false;

private:
    // Standard object rows deliberately have no local copy of their label.
    FString localText_;
};

enum class ParamType : int
{
    None = 0,
    CSF,
    Team,
    Trigger,
    Tag,
    Taskforce,
    Script,
    AITrigger,
    Waypoint,
    LocalVariable,
    Eva,
    Sound,
    Theme,
    Animation
};

// Entry lists (trigger events / trigger actions / script actions) that can be
// transferred through the plain-text clipboard.
enum class EntryClipKind : int
{
    None = -1,
    Event = 0,
    Action,
    ScriptAction,
};

namespace VCBColorHelpers
{
    double GetLuminance(COLORREF color);
    double GetContrastRatio(COLORREF foreground, COLORREF background);
    void RGBToHSL(COLORREF rgb, double& h, double& s, double& l);
    COLORREF HSLToRGB(double h, double s, double l);
    COLORREF EnsureContrast(COLORREF textColor, COLORREF backgroundColor, double minContrast = 3.0);
}

class ExtraWindow
{
public:
    static FString GetTeamDisplayName(const char* id);
    static FString GetAITriggerDisplayName(const char* id);
    static FString FormatTriggerDisplayName(const char* id, const char* name);
    static FString GetEventDisplayName(const char* id, int index = -1, bool addIndex = true);
    static FString GetActionDisplayName(const char* id, int index = -1, bool addIndex = true);
    static void SetEditControlFontSize(HWND hWnd, float nFontSizeMultiplier, bool richEdit = false, const char* newFont = "");
    static int FindCBStringExactStart(HWND hComboBox, const char* searchText);
    static void SyncComboBoxContent(HWND hSource, HWND hTarget, bool addNone = false);
    static void AdjustDropdownWidth(HWND hWnd);
    static FString GetTriggerDisplayName(const char* id);
    static FString GetTriggerName(const char* id);
    static FString GetAITriggerName(const char* id);
    static FString GetTagName(const char* id);
    static FString GetTagDisplayName(const char* id);
    static FString GetTranslatedSectionName(const char* section);

    static void LoadParams(VirtualComboBoxEx& vcb, FString idx, CNewTrigger* instance = nullptr);
    static void LoadParam_Waypoints(VirtualComboBoxEx& vcb);
    static void LoadParam_ActionList(VirtualComboBoxEx& vcb);
    static void LoadParam_CountryList(VirtualComboBoxEx& vcb);
    static void LoadParam_HouseAddon_Multi(VirtualComboBoxEx& vcb);
    static void LoadParam_HouseAddon_MultiAres(VirtualComboBoxEx& vcb);
    static void LoadParam_TechnoTypes(VirtualComboBoxEx& vcb, int specificType = -1, int style = 0, bool sort = true);
    static void LoadParam_Triggers(VirtualComboBoxEx& vcbd, CNewTrigger* instance);
    static void LoadParam_Tags(VirtualComboBoxEx& vcb);
    static void LoadParam_Teamtypes(VirtualComboBoxEx& vcb);
    static void LoadParam_Infantries(VirtualComboBoxEx& vcb);
    static void LoadParam_Units(VirtualComboBoxEx& vcb);
    static void LoadParam_Aircrafts(VirtualComboBoxEx& vcb);
    static void LoadParam_Structures(VirtualComboBoxEx& vcb);
    static void LoadParam_Scenarios(VirtualComboBoxEx& vcb);
    static void LoadParam_Stringtables(VirtualComboBoxEx& vcb);

    // House and Tag loading for property dialogs (to be implemented by user)
    static void LoadParams_Houses(VirtualComboBoxEx& vcb, bool multiOnly, bool countries, bool players,
        const char* current = nullptr);
    static void LoadParams_Tags(VirtualComboBoxEx& vcb, bool addNone);

    static std::optional<LabelSortOrder> ReadLabelSort(const char* key, const char* legacyKey);
    static void WriteLabelSort(const char* key, LabelSortOrder order);
    static std::optional<LabelSortOrder> ShowLabelSortMenu(HWND owner, POINT point, LabelSortOrder current);
    static void SortRawStrings(std::vector<FString>& labels);
    static void SortRawStrings(std::vector<std::pair<FString, FString>>& labels, bool first = true, bool descending = false);
    static void SortRawStrings(std::vector<std::pair<std::string, std::string>>& labels, bool first = true);
    static void LoadMapLabelChoices(VirtualComboBoxEx& vcb, const char* section, bool includeNone = false, bool dash = false);
    static void SortTeams(VirtualComboBoxEx& vcb, FString section, int& selectedIndex, FString id = "");
    static bool IsLabelMatch(const char* target, const char* source, bool exactMatch = false);
    static FString GetCloneName(FString oriName);
    static void LoadFrom(MultimapHelper& mmh, FString loadfrom);
    static void TrimStringIndex(FString& str);
    static void ClearComboKeepText(HWND hWnd);

    // Plain-text clipboard transfer for entry lists. The payload starts with a
    // magic line so that only our own data is accepted back.
    static bool SetEntryClipboard(EntryClipKind kind, const std::vector<FString>& entries);
    static bool GetEntryClipboard(EntryClipKind expectedKind, std::vector<FString>& entries);
    static std::vector<FString> SplitKeepEmpty(const char* source, char separator = ',');

    // Alt+X / Alt+C / Alt+V entry-list clipboard shortcuts.
    static bool IsEntryClipboardShortcut(WPARAM vk);      // WM_SYSKEYDOWN wParam
    static bool IsEntryClipboardShortcutChar(WPARAM ch);  // WM_SYSCHAR wParam
    static WPARAM ShowEntryClipboardMenu(HWND hList, LPARAM clickPosition);

    static void RegisterDropTarget(HWND hWnd, DropType type, CNewTrigger* trigger = nullptr);
    static void UpdateDropTargetRect(HWND hWnd);
    static DropTarget FindDropTarget(POINT screenPt);
    static void UpdateHoverTarget(POINT pt);
    static void UnregisterDropTarget(HWND hWnd);
    static void UnregisterDropTargetsOfWindow(HWND hMainWnd);
    static bool IsPointOnIsoViewAndNotCovered(POINT ptScreen);
    static FString GetScintillaText(HWND hScintilla);
    static void SetScintillaText(HWND hScintilla, FString& text);
    static bool HitTestListView(HWND hListView, POINT ptScreen, ListViewHitResult& out);
    static void UpdateListBoxHScroll(HWND hListBox);
	static COLORREF GetTriggerColor(const FString& trigger);
	static void SetTriggerColor(const FString& trigger, COLORREF color);
    static ParamType GetParamType(const FString& paramIdx);

    static void DisableOtherWindows(HWND hDlg);
    static void RestoreDisabledWindows();

	static std::vector<DropTarget> g_DropTargets;

private:
    struct DisableOtherCtx {
        HWND hDlg;
        std::vector<HWND>* pDisabled;
    };
    static BOOL CALLBACK DisableOtherWindowsProc(HWND hEnum, LPARAM lParam);
    static std::vector<HWND> s_disabledWindows;
    static CINIExt& map;
    static CINI& fadata;
    static MultimapHelper& rules;
};

class SoundPlayer
{
public:
    enum JumpSource : int
    {
        TriggerEvent = 0,
        TriggerAction = 1,
        ScriptParam = 2,
    };

    static void PlayThemeSoundFile(const char* pFileName);
    static void PlayBagSound(const char* pSoundName, int volume = 100);
    static void Stop();
    static bool IsPlaying();
    static bool IsSameJumpTarget(int source, int index, const FString& soundName);
    static void SetJumpTarget(int source, int index, const FString& soundName);
};

// Reusable transparency helper for ExtraWindow modeless dialogs.
// Usage: add a static TransparencyHelper member to your window class,
// call Init() in WM_INITDIALOG, and call HandleMessage() in DlgProc default.
class TransparencyHelper
{
public:
	static constexpr UINT IDM_OPAQUE = 0x8101;
	static constexpr UINT IDM_NEAR_FULL = 0x8102;
	static constexpr UINT IDM_HALF = 0x8103;
	static constexpr UINT IDM_TRANSPARENT = 0x8104;
	static constexpr UINT IDM_FULL_TRANSPARENT = 0x8105;
	static constexpr UINT_PTR HOVER_TIMER_ID = 0x8100;
	static constexpr UINT HOVER_INTERVAL = 30;

	void Init(HWND hWnd, const char* iniKey);

	// Returns true if the message was fully consumed (caller should return TRUE).
	bool HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, const char* iniKey);

	int GetRestingAlpha() const { return m_restingAlpha; }

	// Apply transparency to a window directly (used for multi-instance sync).
	void ApplyTransparency(HWND hWnd, int alpha, const char* iniKey);

private:
	void SetTransparency(HWND hWnd, int alpha);
	bool IsCursorOverWindow(HWND hWnd);
	void ShowTransparencyMenu(HWND hWnd);
	void ArmMouseLeave(HWND hWnd);
	static bool HasAnyDropdownOpen(HWND hWnd);

	int m_restingAlpha = 255;
	bool m_initialized = false;
};

class DisableOtherWindowsScope
{
public:
    DisableOtherWindowsScope(HWND hDlg)
    {
        ExtraWindow::DisableOtherWindows(hDlg);
    }
    ~DisableOtherWindowsScope()
    {
        ExtraWindow::RestoreDisabledWindows();
    }
    DisableOtherWindowsScope(const DisableOtherWindowsScope&) = delete;
    DisableOtherWindowsScope& operator=(const DisableOtherWindowsScope&) = delete;
};

class HelpDlg
{
public:
    void CreateHelpDlg(HWND& hParent, const FString& Title, const FString& Text);
    void CloseHelpDlg();
protected:
    static BOOL CALLBACK HelpDlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    BOOL CALLBACK HandleMsg(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
    HWND hDlg;
    HWND hText;
    int origWndWidth;
    int origWndHeight;
    int minWndWidth;
    int minWndHeight;
    bool minSizeSet;
    TransparencyHelper m_transparency;
};

class TargetHighlighter {
public:
    TargetHighlighter();
    ~TargetHighlighter();

    void Attach(DropTarget target);
    void Detach();
    void UpdatePosition();

    bool IsActive() const { return highlight_hwnd_ != nullptr && target_hwnd_ != nullptr; }
    bool IsSameTarget(DropTarget target);

    void SetBorderColor(COLORREF color) { border_color_ = color; }
    void SetBorderThickness(int thickness) { border_thickness_ = thickness; }
    void SetBorderRadius(int radius) { border_radius_ = radius; }

private:
    HWND target_hwnd_ = nullptr;
    HWND highlight_hwnd_ = nullptr;
    int col_ = -1;
    int row_ = -1;

    COLORREF border_color_ = RGB(0, 180, 0);
    int      border_thickness_ = 3;
    int      border_radius_ = 0; 

    static ATOM window_class_atom_;
    static bool class_registered_;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool RegisterWindowClassIfNeeded();
    HWND CreateHighlightWindow(const RECT& rect);
    void DestroyHighlightWindow();
    void UpdateRegion(HWND hwnd, int width, int height);
};

class LabelMatcher
{
public:
    struct Pattern
    {
        std::vector<FString> atoms;
    };

    LabelMatcher(const char* source, bool exactMatch = false)
        : m_exactMatch(exactMatch)
    {
        Build(source);
    }

    bool Match(const char* target) const;

private:
    std::vector<Pattern> m_patterns;
    bool m_exactMatch;

    void Build(const char* source);
    bool MatchPattern(const FString& target, const Pattern& pattern) const;
};

class ComboBoxBatchUpdater
{
public:
    ComboBoxBatchUpdater(HWND hTarget,
        int reserveCount = 0,
        bool preserveSelection = false,
        int avgTextLen = 512,
        bool reset = true)
        : hWnd(hTarget), preserve(preserveSelection)
    {
        if (!hWnd)
            return;

        if (preserve)
        {
            char buffer[512]{ 0 };
            GetWindowText(hWnd, buffer, 511);
            oldText = buffer;
        }

        SendMessage(hWnd, WM_SETREDRAW, FALSE, 0);

        if (reset)
        {
            SendMessage(hWnd, CB_RESETCONTENT, 0, 0);
        }

        if (reserveCount > 0)
        {
            SendMessage(hWnd, CB_INITSTORAGE, reserveCount, avgTextLen);
        }
    }

    ~ComboBoxBatchUpdater()
    {
        if (!hWnd)
            return;

        if (preserve && !oldText.empty())
        {
            int index = (int)SendMessage(hWnd, CB_FINDSTRINGEXACT, 0, oldText);
            if (index != CB_ERR)
            {
                SendMessage(hWnd, CB_SETCURSEL, index, 0);
            }
            else
            {
                FString::TrimIndex(oldText);
                SetWindowText(hWnd, oldText);
            }
        }

        SendMessage(hWnd, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(hWnd, NULL, TRUE);
    }

    ComboBoxBatchUpdater(const ComboBoxBatchUpdater&) = delete;
    ComboBoxBatchUpdater& operator=(const ComboBoxBatchUpdater&) = delete;

    ComboBoxBatchUpdater(ComboBoxBatchUpdater&& other) noexcept
    {
        hWnd = other.hWnd;
        preserve = other.preserve;
        oldText = std::move(other.oldText);
        other.hWnd = nullptr;
    }

private:
    HWND hWnd = nullptr;
    bool preserve = false;
    FString oldText;
};

class VirtualComboBoxEx
{
public:
    VirtualComboBoxEx();
    ~VirtualComboBoxEx();

    enum DropWidthMode
    {
        DropWidth_FollowCombo,
        DropWidth_AutoMax
    };

    void Attach(HWND hCombo, bool allowFreeText = true);
    void EnableSortMenu(const char* key, const char* legacyKey = nullptr);
    void SetAutoSearchRestriction(bool* restrict);
    void Detach();
    void CopyFrom(const VirtualComboBoxEx& other, std::optional<bool> includeSharedNone = std::nullopt);
    void ShareItemsWithNone();
    Logic::Handle ObjectAt(int index) const;
    int FindObject(const FString& id) const;
    void SelectReference(Logic::Handle source, Logic::Field field, const FString& fallback);
    static void LogicChanged(const Logic::Changes& changes);
    // Only primary selectors have an editor. Parameter controls just follow
    // the shared model. Never re-enter the dialog originating an edit.
    inline static HWND EditingWindow = nullptr;
    void BindEditor(int& selected, std::function<void()> refresh)
    {
        m_editorIndex = &selected;
        m_refreshEditor = std::move(refresh);
    }
    void SetShowSubtext(bool show) { m_showSubtext = show; }

    void AddString(const char* str, COLORREF textColor = CLR_INVALID, COLORREF backgroundColor = CLR_INVALID, bool leftSideBackground = false);
    void AddSubtextString(const char* text, const std::vector<SubtextSegment>& segments, COLORREF textColor = CLR_INVALID, COLORREF backgroundColor = CLR_INVALID);
    void AddStrings(const std::vector<FString>& ret, const char* oriText = nullptr);
    void AddBatch(size_t count, const std::function<void()>& addItems);
    int InsertString(int index, const char* str, COLORREF textColor = CLR_INVALID, COLORREF backgroundColor = CLR_INVALID, bool leftSideBackground = false);
    int ReplaceString(int index, const char* str, COLORREF textColor = CLR_INVALID, COLORREF backgroundColor = CLR_INVALID, bool leftSideBackground = false);
    int ReplaceSubtext(int index, const std::vector<SubtextSegment>& segments);
    int DeleteString(int index);
    void Clear();

    void SetItemColors(int index, COLORREF textColor = CLR_INVALID, COLORREF backgroundColor = CLR_INVALID, bool leftSideBackground = false);
    void GetItemColors(int index, COLORREF& textColor, COLORREF& backgroundColor) const;

    int GetCurSel() const;
    void SetCurSel(int idx);
    int GetCount() const;
    int GetFilteredCount() const;
    void AdjustCurSel(int& selectedIndex);

    void SetEditText(const char* text) const;
    const char* GetEditText() const;
    const char* GetItemText(int index) const;
    const char* GetFilteredText(int index) const;
    const char* GetSelectedText(bool allowEdit) const;

    int FindStringExact(const char* str) const;
    int FindStringExactStart(const char* str) const;
    int FindString(const char* str) const;

    static void SetWindowHeight(HWND hwnd, LPARAM lParam);
    void SetDropWidthMode(DropWidthMode mode);

    bool IsProgrammaticDropdown() const { return m_programmaticDropdown; }

    void SetPreFilterCallback(std::function<void()> cb) { m_preFilterCallback = std::move(cb); }

    int GetAdjacentItemIndex(int index);

    static int m_itemHeight;
	static std::map<HWND, VirtualComboBoxEx*> VirtualComboBoxExMap;

    // Returns the textColor of the currently selected item for the combo's edit box,
    // or CLR_INVALID when no custom color should be applied.
    static COLORREF GetCurEditTextColor(HWND hCombo);

private:
	HWND hCombo = nullptr;
	HWND hEdit = nullptr;
    HWND hList = nullptr;

    WNDPROC oldComboProc = nullptr;
    WNDPROC oldEditProc = nullptr;
    WNDPROC oldListProc = nullptr;

    int* m_editorIndex = nullptr;
    std::function<void()> m_refreshEditor;
    struct SharedItems;
    enum class DashIdSort : uint8_t { Unchecked, NoDashLabels, NumericIds, Unsortable };
    friend class ExtraWindow;

    std::vector<VCBItemEntry> items;
    std::shared_ptr<SharedItems> m_sharedItems;
    int m_sharedOffset = 0;
    std::vector<int> filtered;

    int curSel = -1;
    int pendingSelect = -1;
    
    bool m_filterActive = false;
    bool m_programmaticDropdown = false;
    bool m_programmaticPostDropdown = false;
    std::string m_sortKey;
    std::optional<LabelSortOrder> m_sortOrder;
    DashIdSort m_dashIdSort = DashIdSort::Unchecked;
    FString m_filterText;
    bool m_listDirty = true;
    bool m_nativeListDirty = true;
    bool m_sortMenuOpen = false;
    bool m_showSubtext = true;
    bool m_allowFreeText = false;
    bool* m_allowFilter = nullptr;
    bool m_needFixSelection = false;
    bool m_inFixSelection = false;
    int m_fixTopIndex = -1;
    bool m_EnterKeyPressed = false;

    std::function<void()> m_preFilterCallback;

    DropWidthMode m_dropWidthMode = DropWidth_AutoMax;
    int m_cachedMaxWidth = 0;
    bool m_deferringDropWidth = false;
    HBRUSH m_hCurBrush = nullptr;
    HFONT m_hGlyphFont = nullptr;

private:
    void Filter(const char* text);
    bool CanDeferList() const;
    void RebuildRows();
    void RefreshList(bool requireNative = true);
    std::span<const VCBItemEntry> Items() const;
    std::span<VCBItemEntry> MutableItems();
    void UseSharedItems(std::shared_ptr<SharedItems> shared, int offset, int maxWidth = 0);
    void EnsureOwnedItems();
    DashIdSort GetDashIdSort();
    LabelSortOrder EffectiveSortOrder(DashIdSort mode) const;
    void InvalidateSharedOrder();
    void UpdateItemAppearance(int index, const FString* previousText);
    void UpdateSelectionAfterDeletion(int index);
    int FindVisibleRow(int itemIndex) const;
    void SyncListCount();
    void ShowSortMenu(POINT point);
    int CalcMaxItemWidth();
    int CalcItemWidth(int index);
    void UpdateDropWidth();

    static LRESULT CALLBACK ComboProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK EditProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK ListProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT OnComboMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

class TooltipHelper
{
public:
    TooltipHelper() = default;
    ~TooltipHelper() { Detach(); }

    void Attach(HWND hStatic, const char* text);
    void SetText(const char* text);
    void Detach();

private:
    enum
    {
        HoverTimerId = 0x71,    // auto-show delay while hovering
        CheckTimerId = 0x72,    // cursor polling while the tip is shown
        HoverDelayMs = 800,
        CheckIntervalMs = 1000,
    };

    HWND hStatic = nullptr;
    HWND hTooltip = nullptr;
    std::string m_text;
    WNDPROC oldStaticProc = nullptr;
    bool m_hovered = false;
    bool m_shown = false;

    static std::map<HWND, TooltipHelper*> TooltipHelperMap;

    static LRESULT CALLBACK StaticProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT OnStaticMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void ShowTip();
    void HideTip();
    bool IsCursorInside() const;
    void DrawCircle(HWND hWnd, HDC hdc);
};

class CINIDialog : public ppmfc::CDialog
{
public:
    enum ControlType
    {
        CheckBox = 0,
        Edit,
        Combobox,
        Button,
    };
    struct ControlInfo
    {
		ControlType Type;
		FString IniSection;
        FString IniKey;
        std::function<void()> CallBack;
		std::vector<FString> Labels;
	};
    struct ControlHandleInfo
    {
        HWND hWnd = nullptr;
        ControlType Type;
    };
    CINIDialog(int resource);
	void ShowDialog();
	void SetControlInfo(int id, const ControlInfo& info);
    ControlHandleInfo GetControlInfo(int id);
	void DisableControl(int id);
	void Translate(int id, const FString& text);
	void TranslateTitle(const FString& text);
	void SetTransparencyKey(const char* key);

  protected:
	virtual BOOL OnInitDialog();
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void DoDataExchange(ppmfc::CDataExchange* pDX);
	virtual void OnCancel();
	virtual void OnClose();
	int m_dialogResource;
	std::map<int, ControlInfo> m_controlInfos;
	std::map<int, FString> m_controlTranslations;
	std::vector<int> m_disabledControls;
	FString m_title;
	TransparencyHelper m_transparency;
	FString m_transparencyKey;
};

constexpr UINT WM_LAUNCH_RANDOM_TREE = WM_APP + 0x4D3;
void LaunchRandomTreeDeferred();
