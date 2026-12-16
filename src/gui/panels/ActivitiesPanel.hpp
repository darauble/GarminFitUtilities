#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/listctrl.h>
#include <wx/dnd.h>
#include <wx/datectrl.h>
#include <wx/dateevt.h>
#include <wx/wrapsizer.h>
#include <vector>
#include <set>
#include "../models/ActivityData.hpp"

// Forward declarations
class ActivitiesPanel;
class SportCategoryButton;

namespace darauble {
    struct ActivityData;
}

// Custom list control with drag & drop and editing support
class DragDropListCtrl : public wxListCtrl {
public:
    DragDropListCtrl(ActivitiesPanel* parent, wxWindowID id = wxID_ANY);

    void StartEditing(long item, int column);
    void SetIconFont(const wxFont& font) { m_iconFont = font; m_hasIconFont = true; Refresh(); }
    void SetItemIconFont(long item);

private:
    void OnBeginDrag(wxListEvent& event);
    void OnRightClick(wxListEvent& event);
    void OnKeyDown(wxKeyEvent& event);
    void OnChar(wxKeyEvent& event);
    void OnPaint(wxPaintEvent& event);

    ActivitiesPanel* m_activitiesPanel;
    wxFont m_iconFont;
    bool m_hasIconFont;

    wxDECLARE_EVENT_TABLE();
};

class ActivitiesPanel : public wxPanel {
public:
    ActivitiesPanel(wxWindow* parent);
    virtual ~ActivitiesPanel() = default;
    
    void SetDirectory(const wxString& path);
    void SetFilterPath(const wxString& filterPath); // Filter to specific subdirectory
    void SetTimeFilter(int year, int month = -1, int week = -1, int day = -1, int hour = -1); // Filter by time range
    void ClearTimeFilter(); // Clear time-based filtering
    void Refresh(); // Reload activities from current directory with current filters

    // Navigation support methods
    int GetActivityCount() const;
    bool GetActivityData(int index, ActivityDisplayData& data) const;
    bool GetActivityDataByPath(const wxString& filePath, ActivityDisplayData& data) const;
    void SetSelection(int index);

    // List control navigation (visual order)
    int GetListItemCount() const;  // Number of items in list control (filtered count)
    int GetSelectedListIndex() const;  // Currently selected index in list control (-1 if none)
    wxString GetListItemPath(int listIndex) const;  // Get file path from list control index
    void SetListSelection(int listIndex);  // Select item in list control by visual index
    
    // Drag & drop support
    void StartDragDrop(long itemIndex, bool moveOperation = false);
    
    // Context menu support
    void ShowContextMenu(long itemIndex);
    void UpdateActivityFlags(const wxString& fullPath, const std::vector<std::string>& flags);

    // Editing support
    void StartEditingName(long itemIndex);

    // Helper: Populate ActivityDisplayData from scanned ActivityData
    // Static so it can be used by MainFrame's RebuildMetadata function
    static void PopulateDisplayDataFromScan(ActivityDisplayData& displayData,
                                             const darauble::ActivityData& activityData);

private:
    enum {
        ID_DETAILS_BUTTON = 1102,
        ID_REFRESH_BUTTON = 1103,
        ID_SEARCH_TOGGLE_BUTTON = 1104,
        ID_APPLY_SEARCH_BUTTON = 1105,
        ID_CLEAR_FILTERS_BUTTON = 1106,

        // Sport category buttons (1110-1121)
        ID_SPORT_RUNNING = 1110,
        ID_SPORT_CYCLING = 1111,
        ID_SPORT_WALKING = 1112,
        ID_SPORT_HIKING = 1113,
        ID_SPORT_TRAINING = 1114,
        ID_SPORT_SWIMMING = 1115,
        ID_SPORT_MULTISPORT = 1116,
        ID_SPORT_DIVING = 1117,
        ID_SPORT_WINTER = 1118,
        ID_SPORT_WATER = 1119,
        ID_SPORT_OTHER = 1120,
        ID_SPORT_INCIDENTS = 1121,

        // Subsport buttons (1200-1299)
        ID_SUBSPORT_BUTTON_START = 1200,
        ID_SUBSPORT_BUTTON_END = 1299
    };

    void CreateLayout();
    void OnItemSelected(wxListEvent& event);
    void OnItemDoubleClicked(wxListEvent& event);
    void OnRefreshClicked(wxCommandEvent& event);
    void OnDetailsClicked(wxCommandEvent& event);
    void OnEndLabelEdit(wxListEvent& event);

    // Search/filter event handlers
    void OnSearchToggle(wxCommandEvent& event);
    void OnApplySearch(wxCommandEvent& event);
    void OnClearFilters(wxCommandEvent& event);
    void OnSportCategoryClicked(wxCommandEvent& event);
    void OnSubsportClicked(wxCommandEvent& event);

    DragDropListCtrl* m_listCtrl;
    wxButton* m_refreshButton;
    wxButton* m_detailsButton;

    // Search/filter UI components
    wxPanel* m_searchPanel;
    wxButton* m_searchToggleButton;
    wxTextCtrl* m_nameSearchCtrl;
    wxDatePickerCtrl* m_fromDatePicker;
    wxDatePickerCtrl* m_toDatePicker;
    wxTextCtrl* m_distanceFromCtrl;
    wxTextCtrl* m_distanceToCtrl;
    wxButton* m_applySearchButton;
    wxButton* m_clearFiltersButton;
    std::vector<SportCategoryButton*> m_sportCategoryButtons;
    int m_selectedSportCategoryIndex;
    wxPanel* m_subsportPanel;
    wxWrapSizer* m_subsportSizer;
    std::vector<SportCategoryButton*> m_subsportButtons;

    wxString m_currentDirectory;
    wxString m_filterPath; // Current filter path for tree selection
    std::vector<ActivityDisplayData> m_activityData; // Collected activity data for sorting
    std::vector<ActivityDisplayData> m_filteredActivityData; // Filtered subset
    bool m_filtersActive;
    
    // Time filtering
    bool m_useTimeFilter;
    int m_filterYear;
    int m_filterMonth; // -1 means no month filter
    int m_filterWeek;  // -1 means no week filter (ISO week number)
    int m_filterDay;   // -1 means no day filter
    int m_filterHour;  // -1 means no hour filter

    // Icon font
    wxFont m_iconFont;
    bool m_hasIconFont;

    void LoadActivitiesFromDirectory();
    void ScanDirectoryRecursive(const wxString& path, const wxString& relativePath = "");
    void PopulateListFromData();
    void PopulateListFromDataInternal(const std::vector<ActivityDisplayData>& data);

    // Search/filter helper methods
    void CreateSearchPanel();
    void CreateSportCategoryButtons(wxSizer* sizer);
    void UpdateSubsportButtons();
    void LoadIconFont();
    void ApplyFilters();
    bool MatchesTextFilters(const ActivityDisplayData& data) const;
    bool MatchesSportFilters(const ActivityDisplayData& data) const;
    void ClearAllFilters();
    std::vector<uint8_t> GetSportIdsForCategory(int categoryIndex) const;
    std::vector<uint8_t> GetSubsportsForCategory(int categoryIndex) const;
    double ParseDistanceString(const wxString& distStr) const;

    // Helper function to get ISO week-year (can differ from calendar year)
    int GetISOWeekYear(const wxDateTime& date);

    wxDECLARE_EVENT_TABLE();
};