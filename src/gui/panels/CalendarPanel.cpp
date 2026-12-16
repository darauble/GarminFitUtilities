#include "CalendarPanel.hpp"
#include "utils/SettingsManager.hpp"
#include "utils/GuiUtils.hpp"
#include "utils/DataDirectoryResolver.hpp"
#include "utils/ActivityContextMenu.hpp"
#include "ActivitiesPanel.hpp"
#include "models/ActivityData.hpp"
#include "metadata/sports.hpp"
#include "metadata/flags.hpp"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/dcclient.h>

// CalendarCellPopup implementation
wxBEGIN_EVENT_TABLE(CalendarCellPopup, wxPopupTransientWindow)
    EVT_MOTION(CalendarCellPopup::OnMotion)
    EVT_LEAVE_WINDOW(CalendarCellPopup::OnLeaveWindow)
wxEND_EVENT_TABLE()

CalendarCellPopup::CalendarCellPopup(wxWindow* parent, CalendarPanel* calendarPanel)
    : wxPopupTransientWindow(parent, wxBORDER_SIMPLE),
      m_calendarPanel(calendarPanel) {
    SetBackgroundColour(wxColour(255, 255, 220));  // Light yellow background

    wxPanel* panel = new wxPanel(this);
    panel->SetBackgroundColour(wxColour(255, 255, 220));

    m_contentText = new wxStaticText(panel, wxID_ANY, wxEmptyString);
    wxFont font = m_contentText->GetFont();
    font.SetPointSize(9);
    m_contentText->SetFont(font);

    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_contentText, 1, wxALL | wxEXPAND, 5);
    panel->SetSizer(sizer);

    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(panel, 1, wxEXPAND);
    SetSizer(topSizer);
}

void CalendarCellPopup::SetContent(const wxString& content) {
    m_contentText->SetLabel(content);
    m_contentText->Wrap(300);  // Max width 300px

    // Resize popup to fit content
    GetSizer()->Fit(this);
    GetSizer()->SetSizeHints(this);
}

void CalendarCellPopup::OnDismiss() {
    // Called when popup is dismissed
    wxPopupTransientWindow::OnDismiss();
}

void CalendarCellPopup::OnMotion(wxMouseEvent& event) {
    // Check if mouse is outside popup bounds
    wxPoint mousePos = event.GetPosition();
    wxSize popupSize = GetClientSize();

    if (mousePos.x < 0 || mousePos.y < 0 ||
        mousePos.x >= popupSize.GetWidth() || mousePos.y >= popupSize.GetHeight()) {
        // Mouse is outside popup, hide it (but keep tracking the cell)
        if (m_calendarPanel) {
            m_calendarPanel->HideTooltip(false);
        }
    }

    event.Skip();
}

void CalendarCellPopup::OnLeaveWindow(wxMouseEvent& event) {
    // Mouse left the popup window, hide it (but keep tracking the cell)
    if (m_calendarPanel) {
        m_calendarPanel->HideTooltip(false);
    }
    event.Skip();
}

wxBEGIN_EVENT_TABLE(CalendarPanel, wxPanel)
    EVT_BUTTON(ID_PREV_MONTH, CalendarPanel::OnPrevMonth)
    EVT_BUTTON(ID_NEXT_MONTH, CalendarPanel::OnNextMonth)
    EVT_CHOICE(ID_MONTH_CHOICE, CalendarPanel::OnMonthChoice)
    EVT_SPINCTRL(ID_YEAR_SPIN, CalendarPanel::OnYearSpin)
    EVT_CHECKBOX(ID_SUMMARY_TOGGLE, CalendarPanel::OnSummaryToggle)
wxEND_EVENT_TABLE()

CalendarPanel::CalendarPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY),
      m_monthChoice(nullptr),
      m_yearSpin(nullptr),
      m_prevButton(nullptr),
      m_nextButton(nullptr),
      m_summaryToggle(nullptr),
      m_calendarPanel(nullptr),
      m_currentDate(wxDateTime::Now()),
      m_activitiesPanel(nullptr),
      m_updatingControls(false),
      m_cachedHeaderHeight(0),
      m_cachedCellWidth(0),
      m_lastLayoutSize(0, 0),
      m_cellPopup(nullptr),
      m_tooltipRow(-1),
      m_tooltipCol(-1),
      m_tooltipIsSummary(false),
      m_hoverTimer(nullptr) {
    // Load settings
    SettingsManager& settings = SettingsManager::Instance();
    m_showWeeklySummaries = settings.GetShowWeeklySummaries();

    // Load icon font for sport icons
    wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
        if (wxFont::AddPrivateFont(fontPath)) {
            m_iconFont = wxFont(wxFontInfo(11).FaceName("connect-icons"));
        }
    }

    CreateLayout();
}

void CalendarPanel::CreateLayout() {
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);

    // Navigation bar
    wxBoxSizer* navSizer = new wxBoxSizer(wxHORIZONTAL);

    m_prevButton = new wxButton(this, ID_PREV_MONTH, "<", wxDefaultPosition, FromDIP(wxSize(30, -1)));
    m_nextButton = new wxButton(this, ID_NEXT_MONTH, ">", wxDefaultPosition, FromDIP(wxSize(30, -1)));

    // Month choice
    wxArrayString months;
    months.Add("January"); months.Add("February"); months.Add("March");
    months.Add("April"); months.Add("May"); months.Add("June");
    months.Add("July"); months.Add("August"); months.Add("September");
    months.Add("October"); months.Add("November"); months.Add("December");
    m_monthChoice = new wxChoice(this, ID_MONTH_CHOICE, wxDefaultPosition, wxDefaultSize, months);
    m_monthChoice->SetSelection(m_currentDate.GetMonth());

    // Year spin
    m_yearSpin = new wxSpinCtrl(this, ID_YEAR_SPIN, wxEmptyString, wxDefaultPosition,
                                FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS | wxBORDER_SIMPLE,
                                2000, 2100, m_currentDate.GetYear());
    m_yearSpin->SetMinSize(FromDIP(wxSize(80, -1)));
    m_yearSpin->SetMaxSize(FromDIP(wxSize(80, -1)));

    // Weekly summary toggle
    m_summaryToggle = new wxCheckBox(this, ID_SUMMARY_TOGGLE, "Show Weekly Summaries");
    m_summaryToggle->SetValue(m_showWeeklySummaries);

    navSizer->Add(m_prevButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    navSizer->Add(m_monthChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    navSizer->Add(m_yearSpin, 0, wxFIXED_MINSIZE | wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(50));
    navSizer->Add(m_nextButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(20));
    navSizer->Add(m_summaryToggle, 0, wxALIGN_CENTER_VERTICAL);
    navSizer->AddStretchSpacer();

    // Calendar panel (scrolled window for overflow support)
    m_calendarPanel = new wxScrolledWindow(this, wxID_ANY);
    m_calendarPanel->SetBackgroundColour(*wxWHITE);
    m_calendarPanel->SetScrollRate(0, 10);  // Vertical scrolling only, 10px per unit (raw pixels, not DIP!)
    m_calendarPanel->Bind(wxEVT_PAINT, &CalendarPanel::OnPaint, this);
    m_calendarPanel->Bind(wxEVT_SIZE, &CalendarPanel::OnSize, this);
    m_calendarPanel->Bind(wxEVT_LEFT_DOWN, &CalendarPanel::OnCalendarClick, this);
    m_calendarPanel->Bind(wxEVT_RIGHT_DOWN, &CalendarPanel::OnCalendarRightClick, this);
    m_calendarPanel->Bind(wxEVT_MOTION, &CalendarPanel::OnMotion, this);
    m_calendarPanel->Bind(wxEVT_LEAVE_WINDOW, &CalendarPanel::OnLeaveWindow, this);

    // Layout
    mainSizer->Add(navSizer, 0, wxEXPAND | wxALL, FromDIP(10));
    mainSizer->Add(m_calendarPanel, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    SetSizer(mainSizer);
    UpdateCalendar();
}

void CalendarPanel::SetDirectory(const wxString& directory) {
    m_currentDirectory = directory;

    // Set calendar to most recent activity's month if we have activities
    if (m_activitiesPanel && m_activitiesPanel->GetListItemCount() > 0) {
        // Get the topmost activity from the visible list (sorted newest first)
        wxString filePath = m_activitiesPanel->GetListItemPath(0);
        if (!filePath.IsEmpty()) {
            ActivityDisplayData data;
            if (m_activitiesPanel->GetActivityDataByPath(filePath, data)) {
                wxDateTime activityDate;
                activityDate.Set(data.timestamp);

                m_currentDate = activityDate;
                m_monthChoice->SetSelection(m_currentDate.GetMonth());
                m_yearSpin->SetValue(m_currentDate.GetYear());
            }
        }
    }

    UpdateCalendar();
}

void CalendarPanel::ReloadActivities() {
    UpdateCalendar();
}

void CalendarPanel::SetActivitiesPanel(ActivitiesPanel* panel) {
    m_activitiesPanel = panel;
    LoadActivitiesForMonth();
}

void CalendarPanel::NavigateToDate(const wxDateTime& date) {
    m_currentDate = date;
    m_updatingControls = true;
    m_monthChoice->SetSelection(m_currentDate.GetMonth());
    m_yearSpin->SetValue(m_currentDate.GetYear());
    m_updatingControls = false;
    UpdateCalendar();
}

void CalendarPanel::LoadActivitiesForMonth() {
    m_activitiesByDate.clear();

    if (!m_activitiesPanel) {
        return;
    }

    // Get all activities from ActivitiesPanel
    int activityCount = m_activitiesPanel->GetActivityCount();

    // Get current month's date range
    int currentYear = m_currentDate.GetYear();
    int currentMonth = m_currentDate.GetMonth();

    // Calculate which days from previous/next month are visible
    SettingsManager& settings = SettingsManager::Instance();
    int weekStartDay = settings.GetWeekStartDay();  // 0=Sunday, 1=Monday

    wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
    int firstWeekday = firstDay.GetWeekDay();
    int offset;
    if (weekStartDay == 1) {  // Monday
        offset = (firstWeekday == 0) ? 6 : (firstWeekday - 1);
    } else {  // Sunday
        offset = firstWeekday;
    }

    // Calculate date range for visible days (including adjacent months)
    wxDateTime startDate = firstDay;
    if (offset > 0) {
        startDate -= wxDateSpan::Days(offset);
    }

    int daysInMonth = wxDateTime::GetNumberOfDays(m_currentDate.GetMonth(), m_currentDate.GetYear());
    int totalCells = offset + daysInMonth;
    int rowsNeeded = ((totalCells - 1) / DAYS_IN_WEEK) + 1;
    int totalVisibleDays = rowsNeeded * DAYS_IN_WEEK;

    wxDateTime endDate = startDate + wxDateSpan::Days(totalVisibleDays);

    for (int i = 0; i < activityCount; i++) {
        ActivityDisplayData data;
        if (m_activitiesPanel->GetActivityData(i, data)) {
            // Convert timestamp to wxDateTime
            wxDateTime activityDate;
            activityDate.Set(data.timestamp);

            // Check if activity is in visible date range (current month + adjacent days)
            // Compare only dates, not times
            wxDateTime activityDateOnly = activityDate;
            activityDateOnly.ResetTime();

            if (activityDateOnly >= startDate && activityDateOnly < endDate) {
                // Create date key in YYYYMMDD format
                int dateKey = activityDate.GetYear() * 10000 +
                             (activityDate.GetMonth() + 1) * 100 +
                             activityDate.GetDay();

                // Store copy of activity data (grouped by date)
                m_activitiesByDate[dateKey].push_back(data);
            }
        }
    }

    // Sort activities within each day (newest first)
    for (auto& pair : m_activitiesByDate) {
        std::sort(pair.second.begin(), pair.second.end(),
                 [](const ActivityDisplayData& a, const ActivityDisplayData& b) {
                     return a.timestamp > b.timestamp; // Descending order
                 });
    }

    // Calculate weekly summaries
    CalculateWeeklySummaries();
}

namespace {
// Parse a decimal from a display/.meta string. These are written with snprintf("%.2f"),
// which normally emits '.', but .meta files produced while LC_NUMERIC was a comma
// locale (e.g. lt_LT) contain "8,50" -- accept both separators.
bool ParseDecimal(wxString numStr, double* value) {
    numStr.Replace(",", ".");
    return numStr.ToCDouble(value);
}
}  // namespace

void CalendarPanel::CalculateWeeklySummaries() {
    m_weeklySummaries.clear();

    // Iterate through all activities and group by week row
    for (const auto& dayPair : m_activitiesByDate) {
        const std::vector<ActivityDisplayData>& activities = dayPair.second;

        for (const ActivityDisplayData& activity : activities) {
            if (activity.HasFlag(darauble::metadata::Flags::IGNORED)) {
                continue;  // Excluded from all weekly aggregates
            }

            // Get week row for this activity
            wxDateTime activityDate;
            activityDate.Set(activity.timestamp);
            int weekRow = GetWeekRow(activityDate);

            WeeklySummary& summary = m_weeklySummaries[weekRow];

            // Parse duration string (format: "H:MM:SS" or "M:SS" or "--:--")
            wxString duration = activity.duration;
            uint32_t seconds = 0;

            if (!duration.IsEmpty() && duration != "--:--") {
                wxArrayString parts = wxSplit(duration, ':');

                if (parts.GetCount() == 3) {
                    // Format: "H:MM:SS"
                    long hours, minutes, secs;
                    if (parts[0].ToLong(&hours) && parts[1].ToLong(&minutes) && parts[2].ToLong(&secs)) {
                        seconds = hours * 3600 + minutes * 60 + secs;
                    }
                } else if (parts.GetCount() == 2) {
                    // Format: "M:SS"
                    long minutes, secs;
                    if (parts[0].ToLong(&minutes) && parts[1].ToLong(&secs)) {
                        seconds = minutes * 60 + secs;
                    }
                }
            }

            summary.totalSeconds += seconds;

            // Track time by sport (for all activities, including those without distance)
            if (seconds > 0) {
                summary.timeBySport[activity.sport] += seconds;
            }

            // Parse distance string (format: "X.XX km" or "XXX m" or "X sets" or "X moves/poses")
            wxString distance = activity.distance;
            double meters = 0.0;

            if (!distance.IsEmpty() && distance != "--") {
                if (distance.Contains(" km")) {
                    // Extract the number before " km"
                    wxString numStr = distance.BeforeFirst(' ');
                    double km;
                    if (ParseDecimal(numStr, &km)) {
                        meters = km * 1000.0;
                    }
                } else if (distance.Contains(" m") && !distance.Contains("moves")) {
                    // Extract the number before " m" (but not "moves/poses")
                    wxString numStr = distance.BeforeFirst(' ');
                    long m;
                    if (numStr.ToLong(&m)) {
                        meters = static_cast<double>(m);
                    }
                }
                // Ignore "sets" and "moves/poses" for distance aggregation

                if (meters > 0.0) {
                    summary.totalDistance += meters;
                    summary.distanceBySport[activity.sport] += meters;
                }
            }

            // Parse impact load string (format: "X.XX km", running activities only)
            wxString impactLoadStr = activity.impactLoad;
            if (!impactLoadStr.IsEmpty() && impactLoadStr != "--") {
                if (impactLoadStr.Contains(" km")) {
                    // Extract the number before " km"
                    wxString numStr = impactLoadStr.BeforeFirst(' ');
                    double loadKm;
                    if (ParseDecimal(numStr, &loadKm)) {
                        summary.impactLoadBySport[activity.sport] += loadKm;
                    }
                }
            }

            // Parse MET string (format: "X.X" or "--")
            wxString metStr = activity.met;
            if (!metStr.IsEmpty() && metStr != "--" && seconds > 0) {
                double met;
                if (ParseDecimal(metStr, &met)) {
                    // Sum MET values
                    summary.metBySport[activity.sport] += met;
                }
            }
        }
    }
}

int CalendarPanel::GetWeekRow(const wxDateTime& date) const {
    // Get settings
    SettingsManager& settings = SettingsManager::Instance();
    int weekStartDay = settings.GetWeekStartDay();

    // Calculate first day offset
    wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
    int firstWeekday = firstDay.GetWeekDay();
    int offset;
    if (weekStartDay == 1) {  // Monday
        offset = (firstWeekday == 0) ? 6 : (firstWeekday - 1);
    } else {  // Sunday
        offset = firstWeekday;
    }

    // Calculate start date of the visible calendar (including previous month days)
    wxDateTime startDate = firstDay;
    if (offset > 0) {
        startDate -= wxDateSpan::Days(offset);
    }

    // Calculate difference in days from start date
    wxTimeSpan diff = date - startDate;
    int daysSinceStart = diff.GetDays();

    // Calculate row (0-based)
    int row = daysSinceStart / DAYS_IN_WEEK;

    return row;
}

std::vector<int> CalendarPanel::CalculateRowHeights(int cellWidth, int baseRowHeight) const {
    // Get settings
    SettingsManager& settings = SettingsManager::Instance();
    int weekStartDay = settings.GetWeekStartDay();

    // Calculate first day offset
    wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
    int firstWeekday = firstDay.GetWeekDay();
    int offset;
    if (weekStartDay == 1) {  // Monday
        offset = (firstWeekday == 0) ? 6 : (firstWeekday - 1);
    } else {  // Sunday
        offset = firstWeekday;
    }

    int daysInMonth = wxDateTime::GetNumberOfDays(m_currentDate.GetMonth(), m_currentDate.GetYear());
    int rowsNeeded = ((offset + daysInMonth - 1) / DAYS_IN_WEEK) + 1;

    // Count max activities per row
    std::vector<int> maxActivitiesPerRow(rowsNeeded, 0);

    // Calculate start date (including previous month days)
    wxDateTime startDate = firstDay;
    if (offset > 0) {
        startDate -= wxDateSpan::Days(offset);
    }

    // Iterate through all visible days (including adjacent months)
    int totalVisibleDays = rowsNeeded * DAYS_IN_WEEK;
    for (int dayIndex = 0; dayIndex < totalVisibleDays; dayIndex++) {
        wxDateTime cellDate = startDate + wxDateSpan::Days(dayIndex);
        int row = dayIndex / DAYS_IN_WEEK;

        int dateKey = cellDate.GetYear() * 10000 +
                     (cellDate.GetMonth() + 1) * 100 +
                     cellDate.GetDay();

        auto it = m_activitiesByDate.find(dateKey);
        if (it != m_activitiesByDate.end()) {
            int activityCount = it->second.size();
            maxActivitiesPerRow[row] = std::max(maxActivitiesPerRow[row], activityCount);
        }
    }

    // Calculate row heights based on max activities
    std::vector<int> rowHeights(rowsNeeded);
    int activityHeight = FromDIP(35);  // Height per activity
    int padding = FromDIP(3);          // Padding between activities
    int dayNumberHeight = FromDIP(30); // Space for day number

    for (int row = 0; row < rowsNeeded; row++) {
        if (maxActivitiesPerRow[row] == 0) {
            // No activities: use base height
            rowHeights[row] = baseRowHeight;
        } else {
            // Calculate height needed for all activities (including padding between them)
            // Formula: dayNumber + N * (activityHeight + padding) - padding + bottomMargin
            int neededHeight = dayNumberHeight +
                             (maxActivitiesPerRow[row] * (activityHeight + padding)) -
                             padding + FromDIP(10);
            rowHeights[row] = std::max(baseRowHeight, neededHeight);
        }
    }

    return rowHeights;
}

void CalendarPanel::UpdateCalendar() {
    // Force layout recalculation on next paint (month/activities changed)
    m_lastLayoutSize = wxSize(0, 0);

    // Get current date for comparison
    wxDateTime now = wxDateTime::Now();
    int currentYear = m_currentDate.GetYear();
    int currentMonth = m_currentDate.GetMonth();
    int nowYear = now.GetYear();
    int nowMonth = now.GetMonth();

    // Calculate if next month would be in the future
    int nextYear = currentYear;
    int nextMonth = currentMonth + 1;
    if (nextMonth > 11) {  // wxDateTime::Month is 0-based (0-11)
        nextMonth = 0;
        nextYear++;
    }
    bool nextMonthIsFuture = (nextYear > nowYear || (nextYear == nowYear && nextMonth > nowMonth));

    // Enable next button only if next month is not in the future
    m_nextButton->Enable(!nextMonthIsFuture);

    // Save current month to settings
    SettingsManager& settings = SettingsManager::Instance();
    settings.SetLastCalendarMonth(m_currentDate.GetYear(), m_currentDate.GetMonth() + 1);

    // Reload activities for the current month
    LoadActivitiesForMonth();

    // Redraw calendar
    if (m_calendarPanel) {
        m_calendarPanel->Refresh();
    }
}

void CalendarPanel::OnPaint(wxPaintEvent& event) {
    wxPaintDC dc(m_calendarPanel);

    // Apply scroll offset to DC (critical for scrolling to work!)
    m_calendarPanel->DoPrepareDC(dc);

    // Draw directly to paint DC (wxBufferedDC doesn't work correctly with scrolled windows!)
    DrawCalendar(dc);
}

void CalendarPanel::OnSize(wxSizeEvent& event) {
    m_calendarPanel->Refresh();
    event.Skip();
}

void CalendarPanel::DrawCalendar(wxDC& dc) {
    wxSize size = m_calendarPanel->GetClientSize();
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();

    if (size.GetWidth() <= 0 || size.GetHeight() <= 0) {
        return;
    }

    // Get week start day from settings
    SettingsManager& settings = SettingsManager::Instance();
    int weekStartDay = settings.GetWeekStartDay();  // 0=Sunday, 1=Monday

    // Calculate first day offset and rows needed
    wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
    int firstWeekday = firstDay.GetWeekDay();
    int offset;
    if (weekStartDay == 1) {  // Monday
        offset = (firstWeekday == 0) ? 6 : (firstWeekday - 1);
    } else {  // Sunday
        offset = firstWeekday;
    }
    int daysInMonth = wxDateTime::GetNumberOfDays(m_currentDate.GetMonth(), m_currentDate.GetYear());
    int rowsNeeded = ((offset + daysInMonth - 1) / DAYS_IN_WEEK) + 1;  // Calculate actual rows needed

    // Check if we need to recalculate layout (size changed or first time)
    bool needsRecalc = (m_lastLayoutSize != size) || m_cachedRowHeights.empty();

    if (needsRecalc) {
        m_lastLayoutSize = size;

        // Calculate cell dimensions
        m_cachedHeaderHeight = FromDIP(30);  // Fixed smaller height for day names
        int totalColumns = DAYS_IN_WEEK + (m_showWeeklySummaries ? 1 : 0);  // 7 or 8 columns
        m_cachedCellWidth = size.GetWidth() / totalColumns;
        int baseRowHeight = FromDIP(100);  // Minimum row height

        // Calculate dynamic row heights based on activities
        m_cachedRowHeights = CalculateRowHeights(m_cachedCellWidth, baseRowHeight);

        // Calculate total height needed for all activities
        int totalHeight = m_cachedHeaderHeight;
        for (int height : m_cachedRowHeights) {
            totalHeight += height;
        }

        // If calendar is smaller than window, expand rows proportionally to fill space
        int availableHeight = size.GetHeight();
        if (totalHeight < availableHeight) {
            int extraSpace = availableHeight - totalHeight;
            int extraPerRow = extraSpace / rowsNeeded;
            int remainder = extraSpace % rowsNeeded;

            for (int i = 0; i < rowsNeeded; i++) {
                m_cachedRowHeights[i] += extraPerRow;
                if (i < remainder) {
                    m_cachedRowHeights[i] += 1;  // Distribute remainder
                }
            }
            totalHeight = availableHeight;
        }

        // Calculate cumulative row Y positions (cache for click detection)
        m_cachedRowYPositions.resize(rowsNeeded + 1);
        m_cachedRowYPositions[0] = m_cachedHeaderHeight;
        for (int i = 0; i < rowsNeeded; i++) {
            m_cachedRowYPositions[i + 1] = m_cachedRowYPositions[i] + m_cachedRowHeights[i];
        }

        // Set virtual size for scrolling
        m_calendarPanel->SetVirtualSize(size.GetWidth(), totalHeight);
    }

    // Draw grid and day headers
    dc.SetPen(*wxLIGHT_GREY_PEN);
    dc.SetFont(GetFont());

    // Day headers
    wxString dayNames[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    int startIdx = (weekStartDay == 1) ? 1 : 0;  // Monday=1, Sunday=0

    for (int col = 0; col < DAYS_IN_WEEK; col++) {
        int dayIdx = (startIdx + col) % DAYS_IN_WEEK;
        wxRect headerRect(col * m_cachedCellWidth, 0, m_cachedCellWidth, m_cachedHeaderHeight);

        dc.SetBrush(wxBrush(wxColour(240, 240, 240)));
        dc.DrawRectangle(headerRect);

        dc.DrawLabel(dayNames[dayIdx], headerRect, wxALIGN_CENTER);
    }

    // Draw day cells (offset and daysInMonth already calculated above)
    wxDateTime today = wxDateTime::Today();

    // Create graphics context for rounded rectangles
    // Note: wxGraphicsContext doesn't work well with all DC types, so we'll use a fallback
    wxGraphicsContext* gc = nullptr;

    // Try to create from the DC if it's a supported type
    wxWindowDC* wdc = wxDynamicCast(&dc, wxWindowDC);
    wxMemoryDC* mdc = wxDynamicCast(&dc, wxMemoryDC);

    if (wdc) {
        gc = wxGraphicsContext::Create(*wdc);
    } else if (mdc) {
        gc = wxGraphicsContext::Create(*mdc);
    }

    // Graphics context ready (or will use fallback DC rendering)

    // Calculate start date (including previous month days if offset > 0)
    wxDateTime startDate = firstDay;
    if (offset > 0) {
        startDate -= wxDateSpan::Days(offset);
    }

    // Draw all visible days (including previous/next month days)
    int totalVisibleDays = rowsNeeded * DAYS_IN_WEEK;
    for (int dayIndex = 0; dayIndex < totalVisibleDays; dayIndex++) {
        wxDateTime cellDate = startDate + wxDateSpan::Days(dayIndex);
        int row = dayIndex / DAYS_IN_WEEK;
        int col = dayIndex % DAYS_IN_WEEK;

        wxRect cellRect(col * m_cachedCellWidth, m_cachedRowYPositions[row], m_cachedCellWidth, m_cachedRowHeights[row]);

        // Determine if this day is from current month or adjacent month
        bool isCurrentMonth = (cellDate.GetYear() == m_currentDate.GetYear() &&
                              cellDate.GetMonth() == m_currentDate.GetMonth());

        // Highlight today
        if (cellDate.IsSameDate(today)) {
            dc.SetBrush(wxBrush(wxColour(255, 255, 200)));  // Light yellow
            dc.DrawRectangle(cellRect);
        }

        // Draw cell background (white for current month, light gray for adjacent months)
        if (isCurrentMonth) {
            dc.SetBrush(*wxWHITE_BRUSH);
        } else {
            dc.SetBrush(wxBrush(wxColour(230, 230, 230)));  // Light gray for adjacent months
        }
        dc.DrawRectangle(cellRect);

        // Draw day number (ensure black text color)
        dc.SetTextForeground(*wxBLACK);
        dc.DrawLabel(wxString::Format("%d", cellDate.GetDay()),
                    wxRect(cellRect.x + FromDIP(5), cellRect.y + FromDIP(5),
                           cellRect.width - FromDIP(10), FromDIP(20)),
                    wxALIGN_LEFT | wxALIGN_TOP);

        // Draw activities for this day
        int dateKey = cellDate.GetYear() * 10000 +
                     (cellDate.GetMonth() + 1) * 100 +
                     cellDate.GetDay();

        auto it = m_activitiesByDate.find(dateKey);
        if (it != m_activitiesByDate.end() && !it->second.empty()) {
            const std::vector<ActivityDisplayData>& activities = it->second;

            int activityY = cellRect.y + FromDIP(30);  // Start below day number
            int activityHeight = FromDIP(35);  // Height per activity
            int padding = FromDIP(3);
            int cornerRadius = FromDIP(5);

            wxFont smallFont = dc.GetFont();
            smallFont.SetPointSize(smallFont.GetPointSize() - 1);

            wxFont boldFont = smallFont;
            boldFont.SetWeight(wxFONTWEIGHT_BOLD);

            for (const ActivityDisplayData& activity : activities) {
                // Gather colors for any set flags - these completely override the sport color
                std::vector<wxColour> flagColors;
                for (const std::string& flagId : activity.flags) {
                    flagColors.push_back(wxColour(darauble::metadata::Flags::getFlagColor(flagId)));
                }

                wxColour contrastBasisColor;
                if (!flagColors.empty()) {
                    int r = 0, g = 0, b = 0;
                    for (const auto& c : flagColors) {
                        r += c.Red();
                        g += c.Green();
                        b += c.Blue();
                    }
                    contrastBasisColor = wxColour(r / (int)flagColors.size(), g / (int)flagColors.size(), b / (int)flagColors.size());
                } else {
                    std::string colorHex = darauble::metadata::Sports::getSportColor(activity.sport, activity.subSport);
                    contrastBasisColor = wxColour(colorHex);
                }
                wxColour textColor = GuiUtils::GetContrastingTextColor(contrastBasisColor);

                wxRect actRect(cellRect.x + padding, activityY,
                              cellRect.width - 2 * padding, activityHeight);

                if (!flagColors.empty()) {
                    // Diagonal stripe pattern cycling through each active flag's color
                    GuiUtils::DrawDiagonalStripes(gc, dc, actRect, cornerRadius, flagColors, FromDIP(3));
                } else if (gc) {
                    // Use graphics context for smooth rounded rectangles
                    gc->SetBrush(wxBrush(contrastBasisColor));
                    gc->SetPen(wxPen(contrastBasisColor, 1));  // Same color as fill
                    gc->DrawRoundedRectangle(actRect.x, actRect.y,
                                            actRect.width, actRect.height,
                                            cornerRadius);
                } else {
                    // Fallback: use regular DC with rounded rectangles
                    dc.SetBrush(wxBrush(contrastBasisColor));
                    dc.SetPen(wxPen(contrastBasisColor, 1));  // Same color as fill
                    dc.DrawRoundedRectangle(actRect, cornerRadius);
                }

                // Draw activity icon and text
                int textX = actRect.x + FromDIP(5);
                int textY = actRect.y + FromDIP(1);  // Reduced top padding from 3 to 1
                int textWidth = actRect.width - FromDIP(10);

                // Draw sport icon if icon font is available
                int nameStartX = textX;
                int nameWidth = textWidth;
                if (m_iconFont.IsOk() && !activity.sportIcon.IsEmpty()) {
                    dc.SetFont(m_iconFont);
                    dc.SetTextForeground(textColor);
                    dc.DrawText(activity.sportIcon, textX, textY);

                    // Calculate icon width and adjust name position
                    wxSize iconSize = dc.GetTextExtent(activity.sportIcon);
                    nameStartX = textX + iconSize.GetWidth() + FromDIP(3);  // 3px spacing
                    nameWidth = textWidth - (iconSize.GetWidth() + FromDIP(3));
                }

                // Draw activity name with bold font
                dc.SetFont(boldFont);
                dc.SetTextForeground(textColor);

                wxString name = activity.name;
                if (dc.GetTextExtent(name).GetWidth() > nameWidth) {
                    while (name.length() > 0 && dc.GetTextExtent(name + "...").GetWidth() > nameWidth) {
                        name = name.Left(name.length() - 1);
                    }
                    name += "...";
                }
                dc.DrawText(name, nameStartX, textY);


                wxString data = activity.duration;

                if (!activity.distance.IsEmpty() && activity.distance != "--") {
                    data += ", " + activity.distance;
                }

                // Duration and distance on second line
                dc.SetFont(smallFont);
                textY += dc.GetCharHeight() + FromDIP(1);  // Reduced spacing from 2 to 1
                // dc.DrawText(activity.duration, textX, textY);
                if (dc.GetTextExtent(data).GetWidth() > textWidth) {
                    while (data.length() > 0 && dc.GetTextExtent(data + "...").GetWidth() > textWidth) {
                        data = data.Left(data.length() - 1);
                    }
                    data += "...";
                }

                dc.DrawText(data, textX, textY);

                // // Distance (if available)
                // if (!activity.distance.IsEmpty() && activity.distance != "--") {
                //     textY += dc.GetCharHeight() + FromDIP(2);
                //     dc.DrawText(activity.distance, textX, textY);
                // }

                activityY += activityHeight + padding;
            }

            dc.SetFont(GetFont());  // Restore original font
        }
    }

    // Draw weekly summaries if enabled
    if (m_showWeeklySummaries && !m_weeklySummaries.empty()) {
        int summaryX = DAYS_IN_WEEK * m_cachedCellWidth;  // X position of summary column

        wxFont smallFont = dc.GetFont();
        smallFont.SetPointSize(smallFont.GetPointSize() - 2);  // Smaller font for summaries
        dc.SetFont(smallFont);

        for (int weekRow = 0; weekRow < rowsNeeded; weekRow++) {
            auto it = m_weeklySummaries.find(weekRow);
            if (it == m_weeklySummaries.end()) {
                continue;  // No activities this week
            }

            const WeeklySummary& summary = it->second;
            wxRect summaryRect(summaryX, m_cachedRowYPositions[weekRow], m_cachedCellWidth, m_cachedRowHeights[weekRow]);

            // Draw border
            dc.SetPen(wxPen(wxColour(200, 200, 200), 1));
            dc.SetBrush(*wxWHITE_BRUSH);
            dc.DrawRectangle(summaryRect);

            // Draw summary text
            int textX = summaryRect.x + FromDIP(5);
            int textY = summaryRect.y + FromDIP(5);
            dc.SetTextForeground(*wxBLACK);

            // Format and draw total time and distance on one line
            wxString timeStr = FormatTimeString(summary.totalSeconds);

            // Combine time and distance on one line if distance exists
            if (summary.totalDistance > 0.0) {
                wxString totalStr = wxString::Format("%s, %.1f km", timeStr, summary.totalDistance / 1000.0);
                dc.DrawText(totalStr, textX, textY);
            } else {
                dc.DrawText(timeStr, textX, textY);
            }
            textY += dc.GetCharHeight() + FromDIP(3);

            // Draw time and distance breakdown by sport
            for (const auto& sportTimePair : summary.timeBySport) {
                uint8_t sportId = sportTimePair.first;
                uint32_t sportSeconds = sportTimePair.second;

                wxString sportLine = FormatSportSummaryLine(sportId, sportSeconds, summary);
                if (!sportLine.IsEmpty()) {
                    dc.DrawText(sportLine, textX, textY);
                    textY += dc.GetCharHeight() + FromDIP(1);

                    // Check if we're running out of space
                    if (textY > summaryRect.y + summaryRect.height - FromDIP(5)) {
                        break;
                    }
                }
            }
        }

        dc.SetFont(GetFont());  // Restore original font
    }

    delete gc;
}

void CalendarPanel::OnPrevMonth(wxCommandEvent& event) {
    m_currentDate.Subtract(wxDateSpan::Month());

    // Update UI controls (use flag to ignore events)
    m_updatingControls = true;
    m_monthChoice->SetSelection(m_currentDate.GetMonth());
    m_yearSpin->SetValue(m_currentDate.GetYear());
    m_updatingControls = false;

    UpdateCalendar();
}

void CalendarPanel::OnNextMonth(wxCommandEvent& event) {
    // Simply advance to next month
    m_currentDate.Add(wxDateSpan::Month());

    // Update UI controls (use flag to ignore events)
    m_updatingControls = true;
    m_monthChoice->SetSelection(m_currentDate.GetMonth());
    m_yearSpin->SetValue(m_currentDate.GetYear());
    m_updatingControls = false;

    UpdateCalendar();
}

void CalendarPanel::OnMonthChoice(wxCommandEvent& event) {
    // Ignore if we're programmatically updating
    if (m_updatingControls) {
        return;
    }

    int selectedMonth = m_monthChoice->GetSelection();
    int selectedYear = m_currentDate.GetYear();

    // Check if selected date is in the future
    wxDateTime now = wxDateTime::Now();
    if (selectedYear > now.GetYear() ||
        (selectedYear == now.GetYear() && selectedMonth > now.GetMonth())) {
        // Revert to current selection (use flag to prevent recursion)
        m_updatingControls = true;
        m_monthChoice->SetSelection(m_currentDate.GetMonth());
        m_updatingControls = false;
        return;
    }

    m_currentDate.SetMonth((wxDateTime::Month)selectedMonth);
    UpdateCalendar();
}

void CalendarPanel::OnYearSpin(wxSpinEvent& event) {
    // Ignore if we're programmatically updating
    if (m_updatingControls) {
        return;
    }

    int selectedYear = m_yearSpin->GetValue();
    int selectedMonth = m_currentDate.GetMonth();

    // Check if selected date is in the future
    wxDateTime now = wxDateTime::Now();
    if (selectedYear > now.GetYear() ||
        (selectedYear == now.GetYear() && selectedMonth > now.GetMonth())) {
        // Revert to current selection (use flag to prevent recursion)
        m_updatingControls = true;
        m_yearSpin->SetValue(m_currentDate.GetYear());
        m_updatingControls = false;
        return;
    }

    m_currentDate.SetYear(selectedYear);
    UpdateCalendar();
}

void CalendarPanel::OnSummaryToggle(wxCommandEvent& event) {
    m_showWeeklySummaries = m_summaryToggle->GetValue();

    // Save to settings
    SettingsManager& settings = SettingsManager::Instance();
    settings.SetShowWeeklySummaries(m_showWeeklySummaries);

    // Redraw calendar with new layout
    m_calendarPanel->Refresh();
}

CalendarPanel::ActivityHit CalendarPanel::HitTestActivity(const wxPoint& unscrolledPos) {
    ActivityHit result;

    // Use cached layout data from DrawCalendar (ensures perfect alignment!)
    if (m_cachedRowHeights.empty() || m_cachedRowYPositions.empty()) {
        return result;  // Layout not yet calculated
    }

    // Get week start day from settings
    SettingsManager& settings = SettingsManager::Instance();
    int weekStartDay = settings.GetWeekStartDay();

    // Calculate first day offset and rows needed (same as in DrawCalendar)
    wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
    int firstWeekday = firstDay.GetWeekDay();
    int offset;
    if (weekStartDay == 1) {  // Monday
        offset = (firstWeekday == 0) ? 6 : (firstWeekday - 1);
    } else {  // Sunday
        offset = firstWeekday;
    }
    int daysInMonth = wxDateTime::GetNumberOfDays(m_currentDate.GetMonth(), m_currentDate.GetYear());
    int rowsNeeded = ((offset + daysInMonth - 1) / DAYS_IN_WEEK) + 1;

    // Check if click is below header
    if (unscrolledPos.y < m_cachedHeaderHeight) {
        return result;
    }

    // Calculate which cell was clicked
    int col = unscrolledPos.x / m_cachedCellWidth;

    // Find which row was clicked based on Y position
    int row = -1;
    for (int i = 0; i < rowsNeeded; i++) {
        if (unscrolledPos.y >= m_cachedRowYPositions[i] && unscrolledPos.y < m_cachedRowYPositions[i + 1]) {
            row = i;
            break;
        }
    }

    // Ignore clicks in the summary column
    if (col >= DAYS_IN_WEEK) {
        return result;
    }

    if (col < 0 || row < 0 || row >= rowsNeeded) {
        return result;
    }

    // Calculate actual date for the clicked cell (including adjacent months)
    wxDateTime startDate = firstDay;
    if (offset > 0) {
        startDate -= wxDateSpan::Days(offset);
    }

    int dayIndex = row * DAYS_IN_WEEK + col;
    wxDateTime clickedDate = startDate + wxDateSpan::Days(dayIndex);

    // Get activities for this day
    int dateKey = clickedDate.GetYear() * 10000 +
                 (clickedDate.GetMonth() + 1) * 100 +
                 clickedDate.GetDay();

    auto it = m_activitiesByDate.find(dateKey);
    if (it == m_activitiesByDate.end() || it->second.empty()) {
        return result;
    }

    const std::vector<ActivityDisplayData>& activities = it->second;

    // Calculate cell rectangle using cached layout data (matches drawing exactly!)
    wxRect cellRect(col * m_cachedCellWidth, m_cachedRowYPositions[row], m_cachedCellWidth, m_cachedRowHeights[row]);

    // Check which activity was clicked
    int activityY = cellRect.y + FromDIP(30);
    int activityHeight = FromDIP(35);  // Must match drawing code
    int padding = FromDIP(3);

    for (size_t i = 0; i < activities.size(); i++) {
        wxRect actRect(cellRect.x + padding, activityY,
                      cellRect.width - 2 * padding, activityHeight);

        if (actRect.Contains(unscrolledPos)) {
            result.found = true;
            result.dateKey = dateKey;
            result.activityIndex = i;
            return result;
        }

        activityY += activityHeight + padding;
    }

    return result;
}

void CalendarPanel::OnCalendarClick(wxMouseEvent& event) {
    wxPoint clickPos = event.GetPosition();

    // Convert click position to unscrolled coordinates (account for scrolling)
    m_calendarPanel->CalcUnscrolledPosition(clickPos.x, clickPos.y, &clickPos.x, &clickPos.y);

    ActivityHit hit = HitTestActivity(clickPos);
    if (!hit.found) {
        return;
    }

    const ActivityDisplayData& activity = m_activitiesByDate[hit.dateKey][hit.activityIndex];

    // Activity clicked! Send event with file path (independent of Activities list filtering)
    wxCommandEvent selectionEvent(wxEVT_COMMAND_MENU_SELECTED, 2003); // ID_ActivitySelected
    selectionEvent.SetString(activity.filePath);  // Send file path, not index
    selectionEvent.SetEventObject(this);

    // Find parent notebook to switch to Details tab
    wxWindow* parent = GetParent();
    while (parent && !parent->IsKindOf(wxCLASSINFO(wxNotebook))) {
        parent = parent->GetParent();
    }
    if (parent) {
        wxNotebook* notebook = dynamic_cast<wxNotebook*>(parent);
        if (notebook) {
            // Find Details tab index
            for (size_t i = 0; i < notebook->GetPageCount(); i++) {
                if (notebook->GetPageText(i) == "Details") {
                    notebook->SetSelection(i);
                    break;
                }
            }
        }
    }

    // Post selection event to frame
    wxWindow* frame = this;
    while (frame && !frame->IsKindOf(wxCLASSINFO(wxFrame))) {
        frame = frame->GetParent();
    }
    if (frame) {
        wxPostEvent(frame, selectionEvent);
    }
}

void CalendarPanel::OnCalendarRightClick(wxMouseEvent& event) {
    wxPoint clickPos = event.GetPosition();
    m_calendarPanel->CalcUnscrolledPosition(clickPos.x, clickPos.y, &clickPos.x, &clickPos.y);

    ActivityHit hit = HitTestActivity(clickPos);
    if (!hit.found) {
        return;
    }

    int dateKey = hit.dateKey;
    size_t activityIndex = hit.activityIndex;
    const ActivityDisplayData& activity = m_activitiesByDate[dateKey][activityIndex];

    ActivityContextMenu::Show(m_calendarPanel, activity,
        [this, dateKey, activityIndex](const std::vector<std::string>& newFlags) {
            m_activitiesByDate[dateKey][activityIndex].flags = newFlags;
            if (m_activitiesPanel) {
                m_activitiesPanel->UpdateActivityFlags(m_activitiesByDate[dateKey][activityIndex].fullPath, newFlags);
            }
            CalculateWeeklySummaries();
            m_calendarPanel->Refresh();
        });
}


void CalendarPanel::OnMotion(wxMouseEvent& event) {
    if (m_cachedRowHeights.empty() || m_cachedCellWidth == 0) {
        event.Skip();
        return;
    }

    wxPoint pos = event.GetPosition();
    int scrollX, scrollY;
    m_calendarPanel->CalcUnscrolledPosition(0, 0, &scrollX, &scrollY);
    pos.y -= scrollY;  // Adjust for scrolling

    // Check if mouse is below header
    if (pos.y < m_cachedHeaderHeight) {
        HideTooltip();
        event.Skip();
        return;
    }

    // Find which row and column
    int row = -1;
    for (size_t i = 0; i < m_cachedRowHeights.size(); i++) {
        if (pos.y >= m_cachedRowYPositions[i] && pos.y < m_cachedRowYPositions[i] + m_cachedRowHeights[i]) {
            row = i;
            break;
        }
    }

    if (row == -1) {
        HideTooltip();
        event.Skip();
        return;
    }

    // Calculate column
    int totalCols = DAYS_IN_WEEK + (m_showWeeklySummaries ? 1 : 0);
    int col = pos.x / m_cachedCellWidth;

    if (col < 0 || col >= totalCols) {
        HideTooltip();
        event.Skip();
        return;
    }

    bool isSummary = (col == DAYS_IN_WEEK && m_showWeeklySummaries);

    // Check if tooltip is currently shown and mouse moved outside its bounds
    if (m_cellPopup && m_cellPopup->IsShown()) {
        wxPoint screenPos = m_calendarPanel->ClientToScreen(event.GetPosition());
        wxRect tooltipRect = m_cellPopup->GetScreenRect();

        // Hide if mouse is outside tooltip bounds (but keep tracking the cell)
        if (!tooltipRect.Contains(screenPos)) {
            HideTooltip(false);
        }
    }

    // Determine if we're in a different cell than currently tracked
    bool isDifferentCell = (m_tooltipRow != -1 && (row != m_tooltipRow || col != m_tooltipCol || isSummary != m_tooltipIsSummary));
    bool isSameCell = (m_tooltipRow == row && m_tooltipCol == col && m_tooltipIsSummary == isSummary);

    if (isDifferentCell) {
        // Mouse moved to a different cell, hide tooltip and reset tracking
        HideTooltip(true);
    }

    // Only show tooltip when hovering over a NEW summary cell (not the one we're currently tracking)
    // This prevents re-showing when mouse returns from tooltip to the same cell
    if (isSummary && m_tooltipRow == -1) {
        // Only show if we're not tracking any cell (tooltip was fully dismissed)
        ShowCellTooltip(row, col, isSummary);
    }

    event.Skip();
}

void CalendarPanel::OnLeaveWindow(wxMouseEvent& event) {
    HideTooltip();
    event.Skip();
}

bool CalendarPanel::ShowCellTooltip(int row, int col, bool isSummary) {
    wxString content;

    if (isSummary) {
        // Weekly summary tooltip
        content = FormatWeeklySummaryTooltip(row);
    } else {
        // Daily cell tooltip
        SettingsManager& settings = SettingsManager::Instance();
        int weekStartDay = settings.GetWeekStartDay();

        wxDateTime firstDay(1, m_currentDate.GetMonth(), m_currentDate.GetYear());
        int firstWeekday = firstDay.GetWeekDay();
        int offset = (weekStartDay == 1) ? ((firstWeekday == 0) ? 6 : (firstWeekday - 1)) : firstWeekday;

        int pos = row * DAYS_IN_WEEK + col;
        int day = pos - offset + 1;

        if (day >= 1 && day <= wxDateTime::GetNumberOfDays(m_currentDate.GetMonth(), m_currentDate.GetYear())) {
            int dateKey = m_currentDate.GetYear() * 10000 + (m_currentDate.GetMonth() + 1) * 100 + day;
            content = FormatDailyCellTooltip(dateKey);
        }
    }

    if (content.IsEmpty()) {
        return false;  // No content to show
    }

    // Create or update popup
    if (!m_cellPopup) {
        m_cellPopup = new CalendarCellPopup(this, this);
    }

    m_cellPopup->SetContent(content);

    // Calculate position: right-aligned to window, vertically aligned with the row
    wxSize popupSize = m_cellPopup->GetSize();

    // Get calendar panel's screen position and size
    wxPoint panelScreenPos = m_calendarPanel->GetScreenPosition();
    wxSize panelSize = m_calendarPanel->GetClientSize();

    // Calculate Y position based on row (add scroll offset)
    int scrollX, scrollY;
    m_calendarPanel->GetViewStart(&scrollX, &scrollY);
    int scrollUnitY;
    m_calendarPanel->GetScrollPixelsPerUnit(nullptr, &scrollUnitY);
    int scrollOffsetY = scrollY * scrollUnitY;

    int cellY = m_cachedRowYPositions[row] - scrollOffsetY;

    // Position tooltip: right edge aligned to panel right edge, top aligned with cell top
    int tooltipX = panelScreenPos.x + panelSize.GetWidth() - popupSize.GetWidth() - 10;  // 10px margin from right
    int tooltipY = panelScreenPos.y + cellY + 5;  // 5px below cell top

    m_cellPopup->Position(wxPoint(tooltipX, tooltipY), wxSize(0, 0));
    m_cellPopup->Popup();

    // Track which cell this tooltip belongs to
    m_tooltipRow = row;
    m_tooltipCol = col;
    m_tooltipIsSummary = isSummary;

    return true;  // Tooltip was shown
}

void CalendarPanel::HideTooltip(bool resetTracking) {
    if (m_cellPopup && m_cellPopup->IsShown()) {
        m_cellPopup->Dismiss();
    }

    // Only reset tooltip tracking if requested
    if (resetTracking) {
        m_tooltipRow = -1;
        m_tooltipCol = -1;
        m_tooltipIsSummary = false;
    }
}

wxString CalendarPanel::FormatTimeString(uint32_t seconds) {
    uint32_t hours = seconds / 3600;
    uint32_t minutes = (seconds % 3600) / 60;

    if (hours > 0) {
        return wxString::Format("%uh %um", hours, minutes);
    } else {
        return wxString::Format("%um", minutes);
    }
}

wxString CalendarPanel::GetSportName(uint8_t sportId) {
    auto sportIt = darauble::metadata::Sports::sportMetadata.find(sportId);
    if (sportIt != darauble::metadata::Sports::sportMetadata.end()) {
        return wxString::FromUTF8(sportIt->second.name);
    }
    return wxString::Format("Sport %d", sportId);
}

wxString CalendarPanel::FormatSportSummaryLine(uint8_t sportId, uint32_t sportSeconds, const WeeklySummary& summary) {
    if (sportSeconds == 0) {
        return wxEmptyString;
    }

    wxString sportName = GetSportName(sportId);
    wxString sportTimeStr = FormatTimeString(sportSeconds);
    wxString sportLine = sportName + ": " + sportTimeStr;

    // Add distance if available
    auto distIt = summary.distanceBySport.find(sportId);
    if (distIt != summary.distanceBySport.end() && distIt->second > 0.0) {
        sportLine += wxString::Format(", %.1f km", distIt->second / 1000.0);

        // Add impact load if available (only for distance activities)
        auto impactIt = summary.impactLoadBySport.find(sportId);
        if (impactIt != summary.impactLoadBySport.end() && impactIt->second > 0.0) {
            sportLine += wxString::Format(" +%.2f", impactIt->second);
        }
    }

    // Add MET sum if available
    auto metIt = summary.metBySport.find(sportId);
    if (metIt != summary.metBySport.end() && metIt->second > 0.0) {
        sportLine += wxString::Format(", MET: %.1f", metIt->second);
    }

    return sportLine;
}

wxString CalendarPanel::FormatDailyCellTooltip(int dateKey) {
    auto it = m_activitiesByDate.find(dateKey);
    if (it == m_activitiesByDate.end() || it->second.empty()) {
        return wxEmptyString;
    }

    const std::vector<ActivityDisplayData>& activities = it->second;

    // Only show tooltip if there are 3 or more activities (to avoid clutter for small lists)
    if (activities.size() < 3) {
        return wxEmptyString;
    }

    wxString content = wxString::Format("Activities (%zu):\n\n", activities.size());

    for (const ActivityDisplayData& activity : activities) {
        wxString line;
        
        // Sport name
        line += activity.sportName;
        
        // Duration
        if (!activity.duration.IsEmpty() && activity.duration != "--:--") {
            line += " - " + activity.duration;
        }
        
        // Distance
        if (!activity.distance.IsEmpty() && activity.distance != "--") {
            line += ", " + activity.distance;
        }
        
        // MET
        if (!activity.met.IsEmpty() && activity.met != "--") {
            line += ", MET: " + activity.met;
        }
        
        content += line + "\n";
    }

    return content;
}

wxString CalendarPanel::FormatWeeklySummaryTooltip(int weekRow) {
    auto it = m_weeklySummaries.find(weekRow);
    if (it == m_weeklySummaries.end()) {
        return wxEmptyString;
    }

    const WeeklySummary& summary = it->second;

    // Show tooltip if there are any activities
    if (summary.timeBySport.empty()) {
        return wxEmptyString;
    }

    wxString content = "Weekly Summary:\n\n";

    // Total time and distance
    wxString timeStr = FormatTimeString(summary.totalSeconds);

    if (summary.totalDistance > 0.0) {
        content += wxString::Format("Total: %s, %.1f km\n\n", timeStr, summary.totalDistance / 1000.0);
    } else {
        content += wxString::Format("Total: %s\n\n", timeStr);
    }

    // Sport breakdown
    for (const auto& sportTimePair : summary.timeBySport) {
        uint8_t sportId = sportTimePair.first;
        uint32_t sportSeconds = sportTimePair.second;

        wxString sportLine = FormatSportSummaryLine(sportId, sportSeconds, summary);
        if (!sportLine.IsEmpty()) {
            content += sportLine + "\n";
        }
    }

    return content;
}
