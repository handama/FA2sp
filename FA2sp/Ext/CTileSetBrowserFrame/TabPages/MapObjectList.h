#pragma once

#include "../Body.h"

#include <vector>
#include "../../../MapObjects/ObjectStore.h"

class MapObjectList
{
public:
    static MapObjectList Instance;

    MapObjectList() = default;

    void Create(HWND hParent);
    void OnSize() const;
    void ShowWindow(bool bShow) const;
    void ShowWindow() const;
    void HideWindow() const;
    bool IsValid() const;
    bool IsVisible() const;
    void Refresh();
    void BeginPlacement();
    void EndPlacement();
    void ObjectChanged(MapObjects::Kind kind, int slot);
    void InvalidateRows();
    HWND GetHwnd() const;
    operator HWND() const;

private:
    enum class ObjectType : int
    {
        Infantry = 0,
        Building = 1,
        Aircraft = 2,
        Unit = 3
    };

    struct Row
    {
        MapObjects::Handle Id;
        int Index = -1;
        ObjectType Type = ObjectType::Infantry;
        int X = -1;
        int Y = -1;
        int SubCell = -1;
        int Facing = 0;
        FString Status;
        FString Tag;
        FString DisplayName;
        FString TypeID;
        FString House;
        int Health = 0;
    };

    enum Column : int
    {
        Index = 0,
        Type,
        DisplayName,
        Coordinate,
        House,
        Health,
        Facing,
        Status,
        Tag,
        Count
    };

    static LRESULT CALLBACK WindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ListViewSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    void CreateControls();
    void LoadRows();
    void ApplyFilterAndSort();
    void RebuildList();
    void HandleSelection(bool doubleClick);
    void SortByColumn(int column);
    using RowKey = std::pair<ObjectType, int>;
    void UpdateRow(RowKey key);
    static MapObjects::Kind KindOf(ObjectType type);
    void PostRefresh();
    void ApplyChanges();
    std::map<RowKey, int> m_positions;
    std::set<RowKey> m_pending;
    std::optional<std::pair<ObjectType, MapObjects::Handle>> m_selection;
    bool m_updating = false;
    void UpdateCount();
    FString GetCellText(const Row& row, Column column) const;
    void OpenProperties(int rowIndex);

    HWND m_hWnd = nullptr;
    HWND m_hSearchLabel = nullptr;
    HWND m_hSearch = nullptr;
    HWND m_hRefresh = nullptr;
    HWND m_hCount = nullptr;
    HWND m_hList = nullptr;
    std::vector<Row> m_rows;
    std::vector<int> m_visibleRows;
    int m_sortColumn = Column::Type;
    bool m_sortAscending = true;
    bool m_dataDirty = true;
    bool m_refreshPosted = false;
    bool m_placing = false;
    UINT_PTR m_releaseTimer = 0;
    WNDPROC m_pOriginalListViewProc = nullptr;
};
