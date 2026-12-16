#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/datetime.h>
#include <wx/spinctrl.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/popupwin.h>
#include <cstdint>
#include <map>
#include <vector>

// Forward declarations
class ActivitiesPanel;
struct ActivityDisplayData;

// Forward declare CalendarPanel for CalendarCellPopup
class CalendarPanel;

// Popup window for expanded cell content
class CalendarCellPopup : public wxPopupTransientWindow {
public:
    CalendarCellPopup(wxWindow* parent, CalendarPanel* calendarPanel);
    void SetContent(const wxString& content);

private:
    wxStaticText* m_contentText;
    CalendarPanel* m_calendarPanel;

    void OnDismiss() override;
    void OnMotion(wxMouseEvent& event);
    void OnLeaveWindow(wxMouseEvent& event);

    wxDECLARE_EVENT_TABLE();
};

class CalendarPanel : public wxPanel {
public:
    CalendarPanel(wxWindow* parent);
    virtual ~CalendarPanel() = default;

    // Public interface
    void SetDirectory(const wxString& directory);
    void SetActivitiesPanel(ActivitiesPanel* panel);
    void NavigateToDate(const wxDateTime& date);
    void ReloadActivities();  // re-read the activities (e.g. after files were renamed)  // Navigate calendar to show specific date's month
    void HideTooltip(bool resetTracking = true);  // Public so CalendarCellPopup can call it

private:
    void CreateLayout();
    void UpdateCalendar();
    void DrawCalendar(wxDC& dc);

    // Event handlers
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void OnPrevMonth(wxCommandEvent& event);
    void OnNextMonth(wxCommandEvent& event);
    void OnMonthChoice(wxCommandEvent& event);
    void OnYearSpin(wxSpinEvent& event);
    void OnSummaryToggle(wxCommandEvent& event);
    void OnCalendarClick(wxMouseEvent& event);
    void OnCalendarRightClick(wxMouseEvent& event);
    void OnMotion(wxMouseEvent& event);
    void OnLeaveWindow(wxMouseEvent& event);

    // Member variables
    wxChoice* m_monthChoice;
    wxSpinCtrl* m_yearSpin;
    wxButton* m_prevButton;
    wxButton* m_nextButton;
    wxCheckBox* m_summaryToggle;
    wxScrolledWindow* m_calendarPanel;

    wxDateTime m_currentDate;
    wxString m_currentDirectory;
    ActivitiesPanel* m_activitiesPanel;
    bool m_showWeeklySummaries;
    bool m_updatingControls;  // Flag to ignore events during programmatic updates
    wxFont m_iconFont;  // Font for sport icons (connect-icons.ttf)

    // Activities grouped by date (YYYYMMDD format) - stores copies for safety
    std::map<int, std::vector<ActivityDisplayData>> m_activitiesByDate;

    // Weekly summary data
    struct WeeklySummary {
        uint32_t totalSeconds = 0;
        double totalDistance = 0.0;  // cumulative meters (ALL sports)
        std::map<uint8_t, uint32_t> timeBySport;      // sport ID -> time in seconds (all activities)
        std::map<uint8_t, double> distanceBySport;    // sport ID -> distance (only non-zero)
        std::map<uint8_t, double> impactLoadBySport;  // sport ID -> impact load in km (running only)
        std::map<uint8_t, double> metBySport;  // sport ID -> MET-minutes (MET × duration) for weighted average
    };
    std::map<int, WeeklySummary> m_weeklySummaries;  // week row (0-5) -> summary

    // Helper methods
    void LoadActivitiesForMonth();
    void CalculateWeeklySummaries();
    int GetWeekRow(const wxDateTime& date) const;
    std::vector<int> CalculateRowHeights(int cellWidth, int baseRowHeight) const;

    // Hit-testing (shared by OnCalendarClick and OnCalendarRightClick)
    struct ActivityHit {
        bool found = false;
        int dateKey = 0;
        size_t activityIndex = 0;
    };
    ActivityHit HitTestActivity(const wxPoint& unscrolledPos);

    // Cached layout data (calculated in DrawCalendar, used in OnCalendarClick for consistency)
    std::vector<int> m_cachedRowHeights;
    std::vector<int> m_cachedRowYPositions;
    int m_cachedHeaderHeight;
    int m_cachedCellWidth;
    wxSize m_lastLayoutSize;  // Last size used for layout calculation

    // Tooltip/hover state
    CalendarCellPopup* m_cellPopup;
    int m_tooltipRow;        // Row of cell currently showing tooltip (-1 if none)
    int m_tooltipCol;        // Column of cell currently showing tooltip (-1 if none)
    bool m_tooltipIsSummary; // Whether tooltip is for summary column
    wxTimer* m_hoverTimer;

    // Helper methods for tooltip
    bool ShowCellTooltip(int row, int col, bool isSummary);  // Returns true if tooltip was shown
    wxString FormatDailyCellTooltip(int dateKey);
    wxString FormatWeeklySummaryTooltip(int weekRow);

    // Helper methods for formatting weekly summary text
    wxString FormatTimeString(uint32_t seconds);
    wxString GetSportName(uint8_t sportId);
    wxString FormatSportSummaryLine(uint8_t sportId, uint32_t sportSeconds, const WeeklySummary& summary);

    // Constants
    static constexpr int DAYS_IN_WEEK = 7;
    static constexpr int MAX_WEEKS = 6;

    enum {
        ID_PREV_MONTH = 10001,
        ID_NEXT_MONTH,
        ID_MONTH_CHOICE,
        ID_YEAR_SPIN,
        ID_SUMMARY_TOGGLE
    };

    wxDECLARE_EVENT_TABLE();
};
