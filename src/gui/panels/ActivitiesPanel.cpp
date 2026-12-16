#include "ActivitiesPanel.hpp"
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/datetime.h>
#include <wx/textdlg.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/renderer.h>
#include <wx/dcbuffer.h>
#include <wx/wrapsizer.h>
#include "parsers/session-scanner.hpp"
#include "parsers/binary-mapper.hpp"
#include "utils/MetadataCache.hpp"
#include "utils/ScanProgress.hpp"
#include "FitArchive.hpp"
#include "utils/ActivityRenamer.hpp"
#include "utils/ActivityContextMenu.hpp"
#include "utils/GuiUtils.hpp"
#include "utils/DataDirectoryResolver.hpp"
#include "metadata/sports.hpp"
#include "../MainFrame.hpp"
#include <fit.hpp>
#include <filesystem>
#include <algorithm>

// ========================================
// SearchFilterState - Holds all search/filter criteria
// ========================================
struct SearchFilterState {
    wxString nameFilter;
    wxDateTime fromDate, toDate;
    bool hasFromDate = false;
    bool hasToDate = false;
    double distanceFromKm = -1.0;
    double distanceToKm = -1.0;
    std::set<uint8_t> selectedSportIds;     // Sport filter (AND with subsports)
    std::set<uint8_t> selectedSubSportIds;  // Subsport filter (OR within set)

    bool IsEmpty() const {
        return nameFilter.IsEmpty() &&
               !hasFromDate &&
               !hasToDate &&
               distanceFromKm < 0.0 &&
               distanceToKm < 0.0 &&
               selectedSportIds.empty() &&
               selectedSubSportIds.empty();
    }

    void Clear() {
        nameFilter.Clear();
        fromDate = wxDateTime();
        toDate = wxDateTime();
        hasFromDate = false;
        hasToDate = false;
        distanceFromKm = -1.0;
        distanceToKm = -1.0;
        selectedSportIds.clear();
        selectedSubSportIds.clear();
    }
};

// ========================================
// SportCategoryButton - Custom toggle button with icon + text
// ========================================
class SportCategoryButton : public wxWindow {
public:
    SportCategoryButton(wxWindow* parent, wxWindowID id,
                       const wxString& iconChar,
                       const wxString& label,
                       const wxFont& iconFont)
        : wxWindow(parent, id),
          m_iconChar(iconChar),
          m_labelText(label),
          m_iconFont(iconFont),
          m_normalFont(parent->GetFont()),
          m_toggled(false),
          m_sportId(0xFF) {

        // Calculate required size
        wxClientDC dc(this);

        dc.SetFont(m_iconFont);
        wxSize iconSize = dc.GetTextExtent(m_iconChar);

        dc.SetFont(m_normalFont);
        wxSize textSize = dc.GetTextExtent(m_labelText);

        // Total size: icon + spacing + text + padding
        int width = iconSize.GetWidth() + 5 + textSize.GetWidth() + 20;  // 20px padding
        int height = wxMax(iconSize.GetHeight(), textSize.GetHeight()) + 10;  // 10px padding

        SetMinSize(wxSize(width, height));

        UpdateAppearance();

        // Bind events
        Bind(wxEVT_PAINT, &SportCategoryButton::OnPaint, this);
        Bind(wxEVT_LEFT_DOWN, &SportCategoryButton::OnLeftDown, this);
    }

    void SetToggled(bool toggled) {
        m_toggled = toggled;
        UpdateAppearance();
    }

    bool IsToggled() const {
        return m_toggled;
    }

    uint8_t GetSportId() const {
        return m_sportId;
    }

    void SetSportId(uint8_t sportId) {
        m_sportId = sportId;
    }

private:
    void UpdateAppearance() {
        if (m_toggled) {
            // Light blue background when toggled
            SetBackgroundColour(wxColour(173, 216, 230));
        } else {
            // Default system background
            SetBackgroundColour(wxNullColour);
        }
        Refresh();
    }

    void OnPaint(wxPaintEvent& event) {
        wxPaintDC dc(this);
        wxRect rect = GetClientRect();

        // Draw rounded background
        wxColour bgColor = GetBackgroundColour();
        if (!bgColor.IsOk()) {
            bgColor = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
        }
        dc.SetBrush(wxBrush(bgColor));
        dc.SetPen(wxPen(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW), 1));
        dc.DrawRoundedRectangle(rect.x, rect.y, rect.width, rect.height, 5);  // 5px radius

        // Measure text extents
        dc.SetFont(m_iconFont);
        wxSize iconSize = dc.GetTextExtent(m_iconChar);

        dc.SetFont(m_normalFont);
        wxSize textSize = dc.GetTextExtent(m_labelText);

        // Calculate total width and starting position for centering
        int totalWidth = iconSize.GetWidth() + 5 + textSize.GetWidth();  // 5px spacing
        int startX = (rect.GetWidth() - totalWidth) / 2;
        int centerY = rect.GetHeight() / 2;

        // Draw icon with icon font
        dc.SetFont(m_iconFont);
        dc.SetTextForeground(*wxBLACK);
        int iconY = centerY - iconSize.GetHeight() / 2;
        dc.DrawText(m_iconChar, startX, iconY);

        // Draw text with normal font
        dc.SetFont(m_normalFont);
        dc.SetTextForeground(*wxBLACK);
        int textX = startX + iconSize.GetWidth() + 5;
        int textY = centerY - textSize.GetHeight() / 2;
        dc.DrawText(m_labelText, textX, textY);
    }

    void OnLeftDown(wxMouseEvent& event) {
        // Generate a button click event
        wxCommandEvent evt(wxEVT_BUTTON, GetId());
        evt.SetEventObject(this);
        GetEventHandler()->ProcessEvent(evt);
    }

    wxString m_iconChar;
    wxString m_labelText;
    wxFont m_iconFont;
    wxFont m_normalFont;
    bool m_toggled;
    uint8_t m_sportId;
};

// Static helper function to populate ActivityDisplayData from scanned ActivityData
// This is used by both ScanDirectoryRecursive and MainFrame::OnRebuildMetadata
void ActivitiesPanel::PopulateDisplayDataFromScan(ActivityDisplayData& displayData,
                                                    const darauble::ActivityData& activityData) {
    auto aggregated = activityData.getAggregatedData();

    // Store timestamp for sorting
    displayData.timestamp = aggregated.timestamp;

    // Format timestamp as date
    if (aggregated.timestamp > 0) {
        wxDateTime activityTime(aggregated.timestamp);
        displayData.date = activityTime.Format("%Y-%m-%d %H:%M");
    } else {
        displayData.date = "Unknown Date";
    }

    displayData.name = wxString::FromUTF8(activityData.activityName);
    displayData.sportIcon = wxString::FromUTF8(activityData.getPrimarySportIcon());
    displayData.sportName = wxString::FromUTF8(activityData.getPrimarySportName());
    displayData.sport = activityData.primarySport;
    displayData.subSport = activityData.primarySubSport;
    if (activityData.isMultisport()) {
        displayData.sportName += wxString::Format(" (%zu sessions)", activityData.sessions.size());
    }

    displayData.duration = wxString::FromUTF8(aggregated.getFormattedTimerTime());
    displayData.distance = wxString::FromUTF8(aggregated.getFormattedDistance(activityData.primarySport, activityData.primarySubSport));
    displayData.speedPace = wxString::FromUTF8(aggregated.getFormattedSpeed(activityData.primarySport, activityData.primarySubSport));
    displayData.heartRate = wxString::FromUTF8(aggregated.getFormattedHeartRate());
    displayData.laps = wxString::FromUTF8(aggregated.getFormattedLaps());
    displayData.impactLoad = wxString::FromUTF8(aggregated.getFormattedImpactLoad());
    displayData.ascent = wxString::FromUTF8(aggregated.getFormattedAscent());
    displayData.descent = wxString::FromUTF8(aggregated.getFormattedDescent());

    // Format MET (show 1 decimal place, or "--" if not available)
    if (aggregated.met > 0.0f) {
        displayData.met = wxString::Format("%.1f", aggregated.met);
    } else {
        displayData.met = "--";
    }

    // Populate product information
    displayData.productId = activityData.productId;
    if (activityData.productId != FIT_UINT16_INVALID) {
        // Use utility function to format product display
        displayData.productName = GuiUtils::GetProductDisplayString(activityData.productId);
    } else {
        displayData.productName = "--";
    }
}

// Event table for DragDropListCtrl
wxBEGIN_EVENT_TABLE(DragDropListCtrl, wxListCtrl)
    EVT_LIST_BEGIN_DRAG(wxID_ANY, DragDropListCtrl::OnBeginDrag)
    EVT_LIST_ITEM_RIGHT_CLICK(wxID_ANY, DragDropListCtrl::OnRightClick)
    EVT_KEY_DOWN(DragDropListCtrl::OnKeyDown)
    EVT_CHAR(DragDropListCtrl::OnChar)
    EVT_PAINT(DragDropListCtrl::OnPaint)
wxEND_EVENT_TABLE()

wxBEGIN_EVENT_TABLE(ActivitiesPanel, wxPanel)
    EVT_LIST_ITEM_SELECTED(wxID_ANY, ActivitiesPanel::OnItemSelected)
    EVT_LIST_ITEM_ACTIVATED(wxID_ANY, ActivitiesPanel::OnItemDoubleClicked)
    EVT_BUTTON(ID_REFRESH_BUTTON, ActivitiesPanel::OnRefreshClicked)
    EVT_BUTTON(ID_DETAILS_BUTTON, ActivitiesPanel::OnDetailsClicked)
    EVT_BUTTON(ID_SEARCH_TOGGLE_BUTTON, ActivitiesPanel::OnSearchToggle)
    EVT_BUTTON(ID_APPLY_SEARCH_BUTTON, ActivitiesPanel::OnApplySearch)
    EVT_BUTTON(ID_CLEAR_FILTERS_BUTTON, ActivitiesPanel::OnClearFilters)
    EVT_LIST_END_LABEL_EDIT(wxID_ANY, ActivitiesPanel::OnEndLabelEdit)
    // Sport category button events (1110-1121)
    EVT_BUTTON(ID_SPORT_RUNNING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_CYCLING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_WALKING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_HIKING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_TRAINING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_SWIMMING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_MULTISPORT, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_DIVING, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_WINTER, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_WATER, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_OTHER, ActivitiesPanel::OnSportCategoryClicked)
    EVT_BUTTON(ID_SPORT_INCIDENTS, ActivitiesPanel::OnSportCategoryClicked)
    // Subsport button events (1200-1299) - handled dynamically in OnSubsportClicked
wxEND_EVENT_TABLE()

// DragDropListCtrl implementation
DragDropListCtrl::DragDropListCtrl(ActivitiesPanel* parent, wxWindowID id)
    : wxListCtrl(parent, id, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_EDIT_LABELS),
      m_activitiesPanel(parent),
      m_hasIconFont(false) {
    // wxLC_EDIT_LABELS enables in-place editing
}

void DragDropListCtrl::SetItemIconFont(long item) {
    // Intentionally left empty - not needed for simple Unicode icon display
}

void DragDropListCtrl::OnPaint(wxPaintEvent& event) {
    // wxListCtrl on GTK doesn't support custom painting per-column easily
    // We'll use a different approach - CallAfter to paint over the text
    event.Skip();

    if (!m_hasIconFont) {
        return;
    }

    // Schedule repainting of icon column after default paint completes
    CallAfter([this]() {
        if (!m_hasIconFont) return;

        wxClientDC dc(this);

        // Get visible items range
        long topItem = GetTopItem();
        long visibleItems = GetCountPerPage();
        long itemCount = GetItemCount();

        for (long i = topItem; i < wxMin(topItem + visibleItems + 1, itemCount); i++) {
            // Get the bounding rect for column 0 (icon column)
            wxRect itemRect;
            if (!GetSubItemRect(i, 0, itemRect)) {
                continue;
            }

            // Get the icon text from column 0
            wxListItem item;
            item.SetId(i);
            item.SetColumn(0);
            item.SetMask(wxLIST_MASK_TEXT);
            if (!GetItem(item)) {
                continue;
            }

            wxString iconText = item.GetText();
            if (iconText.IsEmpty()) {
                continue;
            }

            // Clear the default text area (paint over it)
            dc.SetBrush(wxBrush(GetBackgroundColour()));
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.DrawRectangle(itemRect);

            // "<icon> <marker>": the icon with the icon font, the compressed marker
            // (after a space) with the normal font.
            wxString iconPart = iconText.BeforeFirst(' ');
            wxString markerPart = iconText.Contains(" ") ? iconText.AfterFirst(' ') : wxString();
            dc.SetTextForeground(*wxBLACK);

            dc.SetFont(m_iconFont);
            wxSize iconExtent = iconPart.IsEmpty() ? wxSize(0, 0) : dc.GetTextExtent(iconPart);
            dc.SetFont(GetFont());
            wxSize markerExtent = markerPart.IsEmpty() ? wxSize(0, 0) : dc.GetTextExtent(markerPart);
            const int gap = (!iconPart.IsEmpty() && !markerPart.IsEmpty()) ? FromDIP(4) : 0;

            // Center the pair in the column
            int x = itemRect.x + (itemRect.width - iconExtent.GetWidth() - gap - markerExtent.GetWidth()) / 2;
            if (!iconPart.IsEmpty()) {
                dc.SetFont(m_iconFont);
                dc.DrawText(iconPart, x, itemRect.y + (itemRect.height - iconExtent.GetHeight()) / 2);
                x += iconExtent.GetWidth() + gap;
            }
            if (!markerPart.IsEmpty()) {
                dc.SetFont(GetFont());
                dc.DrawText(markerPart, x, itemRect.y + (itemRect.height - markerExtent.GetHeight()) / 2);
            }
        }
    });
}

void DragDropListCtrl::OnBeginDrag(wxListEvent& event) {
    long itemIndex = event.GetIndex();
    bool shiftPressed = wxGetKeyState(WXK_SHIFT);
    
    if (m_activitiesPanel) {
        m_activitiesPanel->StartDragDrop(itemIndex, shiftPressed);
    }
}

void DragDropListCtrl::OnRightClick(wxListEvent& event) {
    long itemIndex = event.GetIndex();
    
    if (m_activitiesPanel && itemIndex >= 0) {
        m_activitiesPanel->ShowContextMenu(itemIndex);
    }
}

void DragDropListCtrl::OnKeyDown(wxKeyEvent& event) {
    int keyCode = event.GetKeyCode();

    if (keyCode == WXK_F2) {
        // F2 pressed - start editing the Name column
        long selectedItem = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (selectedItem != -1) {
            StartEditing(selectedItem, 1); // Column 1 is Name
        }
    } else {
        event.Skip();
    }
}

void DragDropListCtrl::OnChar(wxKeyEvent& event) {
    // Handle character events if needed
    event.Skip();
}

void DragDropListCtrl::StartEditing(long item, int column) {
    if (item < 0 || item >= GetItemCount()) {
        return;
    }

    // In wxListCtrl with wxLC_EDIT_LABELS, EditLabel() only works for column 0
    // For other columns, we need a workaround
    if (column == 1) {
        // We'll use a text control overlay for editing
        // But first, let's try the simpler approach: temporarily swap columns
        // Actually, wxListCtrl doesn't support editing arbitrary columns directly
        // We need to use EditLabel which only works on the first column

        // Workaround: Get the name value, let them edit the first visible text
        wxString nameValue = GetItemText(item, 1);

        // Create a custom edit
        if (m_activitiesPanel) {
            m_activitiesPanel->StartEditingName(item);
        }
    }
}

ActivitiesPanel::ActivitiesPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY),
      m_listCtrl(nullptr),
      m_refreshButton(nullptr),
      m_detailsButton(nullptr),
      m_searchPanel(nullptr),
      m_searchToggleButton(nullptr),
      m_nameSearchCtrl(nullptr),
      m_fromDatePicker(nullptr),
      m_toDatePicker(nullptr),
      m_distanceFromCtrl(nullptr),
      m_distanceToCtrl(nullptr),
      m_applySearchButton(nullptr),
      m_clearFiltersButton(nullptr),
      m_selectedSportCategoryIndex(-1),
      m_subsportPanel(nullptr),
      m_subsportSizer(nullptr),
      m_filtersActive(false),
      m_hasIconFont(false),
      m_useTimeFilter(false),
      m_filterYear(-1),
      m_filterMonth(-1),
      m_filterWeek(-1),
      m_filterDay(-1),
      m_filterHour(-1) {

    LoadIconFont();
    CreateLayout();
}

void ActivitiesPanel::CreateLayout() {
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);

    // Control buttons
    wxBoxSizer* buttonSizer = new wxBoxSizer(wxHORIZONTAL);
    m_refreshButton = new wxButton(this, ID_REFRESH_BUTTON, "Refresh");
    m_detailsButton = new wxButton(this, ID_DETAILS_BUTTON, "Details");
    m_detailsButton->Enable(false);
    m_searchToggleButton = new wxButton(this, ID_SEARCH_TOGGLE_BUTTON, "Search");

    buttonSizer->Add(m_refreshButton, 0, wxRIGHT, 5);
    buttonSizer->Add(m_detailsButton, 0, wxRIGHT, 5);
    buttonSizer->Add(m_searchToggleButton, 0, wxRIGHT, 5);
    buttonSizer->AddStretchSpacer();
    
    // Activity list with drag & drop support
    m_listCtrl = new DragDropListCtrl(this, wxID_ANY);

    // Load icon font for the list control
    wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
        if (wxFont::AddPrivateFont(fontPath)) {
            wxFont iconFont = wxFont(wxFontInfo(11).FaceName("connect-icons"));  // Use default size for list
            if (iconFont.IsOk()) {
                m_listCtrl->SetIconFont(iconFont);
            }
        }
    }

    // Add columns - icon column first (unnamed)
    m_listCtrl->AppendColumn("", wxLIST_FORMAT_CENTER, 40);  // Icon column (will show Unicode icon chars)
    m_listCtrl->AppendColumn("Date", wxLIST_FORMAT_LEFT, 120);
    m_listCtrl->AppendColumn("Name", wxLIST_FORMAT_LEFT, 150);
    m_listCtrl->AppendColumn("Sport", wxLIST_FORMAT_LEFT, 100);
    m_listCtrl->AppendColumn("Duration", wxLIST_FORMAT_LEFT, 80);
    m_listCtrl->AppendColumn("Work", wxLIST_FORMAT_LEFT, 80);
    m_listCtrl->AppendColumn("Result", wxLIST_FORMAT_LEFT, 150);
    m_listCtrl->AppendColumn("Avg HR", wxLIST_FORMAT_LEFT, 60);
    m_listCtrl->AppendColumn("Device", wxLIST_FORMAT_LEFT, 100);
    m_listCtrl->AppendColumn("File", wxLIST_FORMAT_LEFT, 200);
    
    // Add sample data for demonstration
    long index = m_listCtrl->InsertItem(0, "2025-01-15");
    m_listCtrl->SetItem(index, 1, "Morning Run");
    m_listCtrl->SetItem(index, 2, "Running");
    m_listCtrl->SetItem(index, 3, "45:32");
    m_listCtrl->SetItem(index, 4, "8.5 km");
    m_listCtrl->SetItem(index, 5, "5:21 /km");
    m_listCtrl->SetItem(index, 6, "145");
    m_listCtrl->SetItem(index, 7, "sample-activity.fit");
    
    // Create search panel
    CreateSearchPanel();

    // Layout
    mainSizer->Add(buttonSizer, 0, wxEXPAND | wxALL, 5);
    mainSizer->Add(m_searchPanel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);
    mainSizer->Add(m_listCtrl, 1, wxEXPAND | wxALL, 5);

    SetSizer(mainSizer);
}

void ActivitiesPanel::OnItemSelected(wxListEvent& event) {
    m_detailsButton->Enable(true);

    // Notify parent about selection change
    long selectedIndex = event.GetIndex();

    // Get the file path from the list (column 9) instead of using the index
    // This is important when filters are active - the list index doesn't match m_activityData index
    wxListItem item;
    item.SetId(selectedIndex);
    item.SetColumn(9);  // Column 9 contains filePath
    item.SetMask(wxLIST_MASK_TEXT);
    if (!m_listCtrl->GetItem(item)) {
        return; // Failed to get item
    }
    wxString filePath = item.GetText();

    // Send a command event to the MainFrame with the file path
    wxCommandEvent selectionEvent(wxEVT_COMMAND_MENU_SELECTED, 2003); // ID_ActivitySelected
    selectionEvent.SetString(filePath);  // Send file path instead of index
    selectionEvent.SetEventObject(this);
    
    // Find the MainFrame (traverse up the parent hierarchy)
    wxWindow* parent = GetParent();
    while (parent && !dynamic_cast<wxFrame*>(parent)) {
        parent = parent->GetParent();
    }
    
    if (parent) {
        parent->GetEventHandler()->AddPendingEvent(selectionEvent);
    }
}

void ActivitiesPanel::OnItemDoubleClicked(wxListEvent& event) {
    // wxMessageBox("Activity details dialog would open here", "Activity Details", 
    //              wxOK | wxICON_INFORMATION);
    OnDetailsClicked(event);
}

void ActivitiesPanel::SetDirectory(const wxString& path) {
    m_currentDirectory = path;
    m_filterPath.Clear(); // Clear any existing filter when setting new directory
    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::LoadActivitiesFromDirectory() {
    if (m_currentDirectory.IsEmpty()) return;
    
    // Clear existing data
    m_listCtrl->DeleteAllItems();
    m_activityData.clear();
    
    // Determine which directory to scan
    wxString scanPath = m_currentDirectory;
    if (!m_filterPath.IsEmpty()) {
        scanPath = m_filterPath;
    }
    
    // Start recursive scan to collect data
    ScanDirectoryRecursive(scanPath);
    
    // Sort and populate the list
    PopulateListFromData();
}

void ActivitiesPanel::ScanDirectoryRecursive(const wxString& path, const wxString& relativePath) {
    wxDir dir(path);
    if (!dir.IsOpened()) return;
    
    wxString filename;
    
    // First, scan for FIT files (*.fit and compressed *.fit.7z) in current directory
    bool cont = dir.GetFirst(&filename, wxEmptyString, wxDIR_FILES);
    while (cont) {
        if (!darauble::core::IsFitPath(std::string(filename.utf8_str()))) {
            cont = dir.GetNext(&filename);
            continue;
        }
        ScanProgress::Step(filename);
        wxString fullPath = path + wxFileName::GetPathSeparator() + filename;
        wxString displayPath = relativePath.IsEmpty() ? filename : 
                              relativePath + wxFileName::GetPathSeparator() + filename;
        
        // Try to load from cache first
        ActivityDisplayData displayData;
        displayData.filePath = displayPath;
        displayData.fullPath = fullPath;

        bool loadedFromCache = false;
        if (MetadataCache::IsCacheValid(fullPath, /*stampCompressed=*/true)) {
            if (MetadataCache::LoadFromCache(fullPath, displayData)) {
                loadedFromCache = true;
            }
        }

        // Parse FIT file if not loaded from cache
        if (!loadedFromCache) {
            try {
                std::filesystem::path fitPath(fullPath.ToStdString());
                darauble::BinaryMapper mapper(fitPath);
                darauble::SessionScanner scanner(filename.ToStdString(), mapper);

                scanner.scan();
            
            if (scanner.hasData()) {
                const auto& activityData = scanner.getData();

                // Use helper function to populate display data
                PopulateDisplayDataFromScan(displayData, activityData);

                // Save to cache (preserveName=true to preserve user-edited names during refresh)
                MetadataCache::SaveToCache(fullPath, displayData, true);

                // Reload from cache to get the preserved name in memory
                MetadataCache::LoadFromCache(fullPath, displayData);
                } else {
                    // Fallback for files that couldn't be parsed
                    displayData.timestamp = 0;
                    displayData.date = "Parse Error";
                    displayData.name = "";
                    displayData.sportName = "Unknown";
                    displayData.sport = 0;
                    displayData.subSport = 0;
                    displayData.duration = "--:--";
                    displayData.distance = "--";
                    displayData.speedPace = "--";
                    displayData.heartRate = "--";
                    displayData.laps = "--";
                }

            } catch (const std::exception& e) {
                // Handle parsing errors gracefully
                displayData.timestamp = 0;
                displayData.date = "Parse Error";
                displayData.name = "";
                displayData.sportName = "Error";
                displayData.sport = 0;
                displayData.subSport = 0;
                displayData.duration = "--:--";
                displayData.distance = "--";
                displayData.speedPace = "--";
                displayData.heartRate = "--";
                displayData.laps = "--";
            }
        }

        // Apply time filtering (for both cached and freshly parsed data)
        if (m_useTimeFilter && displayData.timestamp > 0) {
            wxDateTime activityTime(displayData.timestamp);

            bool passesFilter = true;

            // Week filter (ISO week number, optional)
            // NOTE: Process week filter FIRST because weeks can span both month AND year boundaries
            if (m_filterWeek != -1) {
                int activityWeek = activityTime.GetWeekOfYear(wxDateTime::Monday_First);
                int activityISOYear = GetISOWeekYear(activityTime);

                // Must match BOTH the week number AND the ISO week-year
                // This prevents W01 from 2024, 2023, etc. from appearing in 2025's W01
                if (activityWeek != m_filterWeek || activityISOYear != m_filterYear) {
                    passesFilter = false;
                }
                // For week filtering, we skip calendar month/year checks
                // because a week can include files from adjacent calendar months/years
                // Example: W01 of ISO-year 2025 can include Dec 30-31 from calendar-year 2024
                // Example: W40 of 2025 includes Sept 29-30 and Oct 1-5
            }
            else {
                // Year filter (required when NOT filtering by week)
                if (m_filterYear != -1 && activityTime.GetYear() != m_filterYear) {
                    passesFilter = false;
                }

                // Month filter (1-based, optional, only when NOT filtering by week)
                if (passesFilter && m_filterMonth != -1 && (activityTime.GetMonth() + 1) != m_filterMonth) {
                    passesFilter = false;
                }
            }

            // Day filter (optional)
            if (passesFilter && m_filterDay != -1 && activityTime.GetDay() != m_filterDay) {
                passesFilter = false;
            }

            // Hour filter (optional)
            if (passesFilter && m_filterHour != -1 && activityTime.GetHour() != m_filterHour) {
                passesFilter = false;
            }

            // Skip this file if it doesn't pass the time filter
            if (!passesFilter) {
                cont = dir.GetNext(&filename);
                continue;
            }
        }

        m_activityData.push_back(displayData);
        
        cont = dir.GetNext(&filename);
    }
    
    // Always scan subdirectories recursively 
    // (This ensures clicking any folder shows all files from that folder and below)
    cont = dir.GetFirst(&filename, "", wxDIR_DIRS);
    while (cont) {
        wxString subPath = path + wxFileName::GetPathSeparator() + filename;
        wxString newRelativePath = relativePath.IsEmpty() ? filename : 
                                 relativePath + wxFileName::GetPathSeparator() + filename;
        ScanDirectoryRecursive(subPath, newRelativePath);
        cont = dir.GetNext(&filename);
    }
}

void ActivitiesPanel::SetFilterPath(const wxString& filterPath) {
    m_filterPath = filterPath;
    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::SetTimeFilter(int year, int month, int week, int day, int hour) {
    m_useTimeFilter = true;
    m_filterYear = year;
    m_filterMonth = month;
    m_filterWeek = week;
    m_filterDay = day;
    m_filterHour = hour;

    // Clear path filter when using time filter
    m_filterPath.Clear();

    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::ClearTimeFilter() {
    m_useTimeFilter = false;
    m_filterYear = -1;
    m_filterMonth = -1;
    m_filterWeek = -1;
    m_filterDay = -1;
    m_filterHour = -1;
    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::Refresh() {
    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::PopulateListFromData() {
    // Use the filtering system to populate the list
    // This will apply any active filters or show all activities if no filters are active
    ApplyFilters();
}

void ActivitiesPanel::OnRefreshClicked(wxCommandEvent& event) {
    LoadActivitiesFromDirectory();
}

void ActivitiesPanel::OnDetailsClicked(wxCommandEvent& event) {
    // Check if there's a selected activity
    long selectedIndex = m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (selectedIndex < 0) {
        return; // No selection
    }

    // Get the file path from the list (column 9) instead of using the index
    // This is important when filters are active - the list index doesn't match m_activityData index
    wxListItem item;
    item.SetId(selectedIndex);
    item.SetColumn(9);  // Column 9 contains filePath
    item.SetMask(wxLIST_MASK_TEXT);
    if (!m_listCtrl->GetItem(item)) {
        return; // Failed to get item
    }
    wxString filePath = item.GetText();

    // Send activity selected event with the file path
    wxCommandEvent selectionEvent(wxEVT_COMMAND_MENU_SELECTED, 2003); // ID_ActivitySelected
    selectionEvent.SetString(filePath);  // Send file path instead of index
    selectionEvent.SetEventObject(this);

    // Find the notebook by traversing up the parent hierarchy
    wxWindow* parent = GetParent();
    while (parent && !parent->IsKindOf(wxCLASSINFO(wxNotebook))) {
        parent = parent->GetParent();
    }

    if (parent) {
        wxNotebook* notebook = dynamic_cast<wxNotebook*>(parent);
        if (notebook) {
            // Find Details tab index and switch to it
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

int ActivitiesPanel::GetActivityCount() const {
    return static_cast<int>(m_activityData.size());
}

bool ActivitiesPanel::GetActivityData(int index, ActivityDisplayData& data) const {
    if (index < 0 || index >= static_cast<int>(m_activityData.size())) {
        return false;
    }

    data = m_activityData[index];
    return true;
}

bool ActivitiesPanel::GetActivityDataByPath(const wxString& filePath, ActivityDisplayData& data) const {
    // Search for activity by file path in m_activityData
    for (const auto& activity : m_activityData) {
        if (activity.filePath == filePath) {
            data = activity;
            return true;
        }
    }
    return false;  // Activity not found
}

void ActivitiesPanel::SetSelection(int index) {
    if (index < 0 || index >= m_listCtrl->GetItemCount()) {
        // Clear selection
        long selected = m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (selected != -1) {
            m_listCtrl->SetItemState(selected, 0, wxLIST_STATE_SELECTED);
        }
        return;
    }
    
    // Clear previous selection
    long selected = m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (selected != -1) {
        m_listCtrl->SetItemState(selected, 0, wxLIST_STATE_SELECTED);
    }
    
    // Set new selection
    m_listCtrl->SetItemState(index, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    m_listCtrl->EnsureVisible(index); // Scroll to make the item visible
}

// List control navigation (visual order)
int ActivitiesPanel::GetListItemCount() const {
    return m_listCtrl->GetItemCount();
}

int ActivitiesPanel::GetSelectedListIndex() const {
    return m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

wxString ActivitiesPanel::GetListItemPath(int listIndex) const {
    if (listIndex < 0 || listIndex >= m_listCtrl->GetItemCount()) {
        return wxEmptyString;
    }

    // Get file path from column 9
    wxListItem item;
    item.SetId(listIndex);
    item.SetColumn(9);
    item.SetMask(wxLIST_MASK_TEXT);

    if (!m_listCtrl->GetItem(item)) {
        return wxEmptyString;
    }

    return item.GetText();
}

void ActivitiesPanel::SetListSelection(int listIndex) {
    if (listIndex < 0 || listIndex >= m_listCtrl->GetItemCount()) {
        // Clear selection
        long selected = m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (selected != -1) {
            m_listCtrl->SetItemState(selected, 0, wxLIST_STATE_SELECTED);
        }
        return;
    }

    // Clear previous selection
    long selected = m_listCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (selected != -1) {
        m_listCtrl->SetItemState(selected, 0, wxLIST_STATE_SELECTED);
    }

    // Set new selection
    m_listCtrl->SetItemState(listIndex, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    m_listCtrl->EnsureVisible(listIndex);

    // Trigger selection event
    wxCommandEvent selectionEvent(wxEVT_COMMAND_MENU_SELECTED, 2003);
    wxString filePath = GetListItemPath(listIndex);
    selectionEvent.SetString(filePath);
    selectionEvent.SetEventObject(this);
    wxPostEvent(GetParent(), selectionEvent);
}

void ActivitiesPanel::StartDragDrop(long itemIndex, bool moveOperation) {
    // Get the relative file path from the list (column 9)
    wxListItem item;
    item.SetId(itemIndex);
    item.SetColumn(9);  // Column 9 contains filePath (relative)
    item.SetMask(wxLIST_MASK_TEXT);
    if (!m_listCtrl->GetItem(item)) {
        return; // Failed to get item
    }
    wxString relativeFilePath = item.GetText();

    // Look up the full path from m_activityData by matching the relative path
    wxString fullPath;
    for (const auto& activity : m_activityData) {
        if (activity.filePath == relativeFilePath) {
            fullPath = activity.fullPath;
            break;
        }
    }

    if (fullPath.IsEmpty()) {
        return;
    }

    // Create a file data object with the FIT file path
    wxFileDataObject fileData;
    fileData.AddFile(fullPath);

    // Create drag source
    wxDropSource dragSource(this);
    dragSource.SetData(fileData);

    // Perform drag operation
    wxDragResult result = dragSource.DoDragDrop(moveOperation ? wxDrag_DefaultMove : wxDrag_CopyOnly);

    // Handle the result if needed
    if (result == wxDragMove && moveOperation) {
        // File was moved successfully - could update UI if needed
        // For now, just refresh the list to reflect any changes
        LoadActivitiesFromDirectory();
    }
}

void ActivitiesPanel::ShowContextMenu(long itemIndex) {
    // Validate item index
    if (itemIndex < 0 || itemIndex >= static_cast<long>(m_activityData.size())) {
        return;
    }

    wxString filePath = GetListItemPath(itemIndex);
    ActivityDisplayData activity;
    if (!GetActivityDataByPath(filePath, activity)) {
        return;
    }

    ActivityContextMenu::Show(this, activity, [this, filePath](const std::vector<std::string>& newFlags) {
        for (auto& a : m_activityData) {
            if (a.filePath == filePath) {
                a.flags = newFlags;
                break;
            }
        }
    });
}

void ActivitiesPanel::UpdateActivityFlags(const wxString& fullPath, const std::vector<std::string>& flags) {
    for (auto& a : m_activityData) {
        if (a.fullPath == fullPath) {
            a.flags = flags;
            break;
        }
    }
}

void ActivitiesPanel::StartEditingName(long listIndex) {
    // Validate list index
    if (listIndex < 0 || listIndex >= m_listCtrl->GetItemCount()) {
        return;
    }

    // Get file path from list control (column 9)
    wxString filePath = GetListItemPath(listIndex);
    if (filePath.IsEmpty()) {
        return;
    }

    // Find activity data by file path
    ActivityDisplayData activityData;
    if (!GetActivityDataByPath(filePath, activityData)) {
        return;
    }

    wxString currentName = activityData.name;
    wxString fitFilePath = activityData.fullPath;

    // Use ActivityRenamer utility
    ActivityRenamer::RenameActivity(
        this,
        fitFilePath,
        currentName,
        [this, filePath, listIndex](const wxString& newName) {
            // Update the activity data in memory by file path
            for (auto& activity : m_activityData) {
                if (activity.filePath == filePath) {
                    activity.name = newName;
                    break;
                }
            }

            // Update the list control display
            m_listCtrl->SetItem(listIndex, 2, newName);
        }
    );
}

void ActivitiesPanel::OnEndLabelEdit(wxListEvent& event) {
    // This event is triggered when inline editing completes
    // We're using a dialog instead, so this might not be used
    // But we keep it for potential future inline editing
    event.Skip();
}

int ActivitiesPanel::GetISOWeekYear(const wxDateTime& date) {
    int weekNum = date.GetWeekOfYear(wxDateTime::Monday_First);
    int calendarYear = date.GetYear();
    wxDateTime::Month month = date.GetMonth();

    // If it's December and week number is 1, it belongs to next year
    if (month == wxDateTime::Dec && weekNum == 1) {
        return calendarYear + 1;
    }
    // If it's January and week number is 52 or 53, it belongs to previous year
    else if (month == wxDateTime::Jan && weekNum >= 52) {
        return calendarYear - 1;
    }
    // Otherwise, ISO week-year matches calendar year
    else {
        return calendarYear;
    }
}

// ========================================
// Search/Filter Implementation
// ========================================

void ActivitiesPanel::LoadIconFont() {
    wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
        if (wxFont::AddPrivateFont(fontPath)) {
            m_iconFont = wxFont(wxFontInfo(11).FaceName("connect-icons"));
            if (m_iconFont.IsOk()) {
                m_hasIconFont = true;
            }
        }
    }
}

void ActivitiesPanel::CreateSearchPanel() {
    m_searchPanel = new wxPanel(this, wxID_ANY);
    wxBoxSizer* panelSizer = new wxBoxSizer(wxVERTICAL);

    // Row 1: Text search fields
    wxBoxSizer* row1Sizer = new wxBoxSizer(wxHORIZONTAL);

    // Name filter
    row1Sizer->Add(new wxStaticText(m_searchPanel, wxID_ANY, "Name:"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    m_nameSearchCtrl = new wxTextCtrl(m_searchPanel, wxID_ANY, "",
                                      wxDefaultPosition, wxSize(FromDIP(150), -1),
                                      wxTE_PROCESS_ENTER);
    row1Sizer->Add(m_nameSearchCtrl, 0, wxRIGHT, 10);

    // Date From filter
    row1Sizer->Add(new wxStaticText(m_searchPanel, wxID_ANY, "From:"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    m_fromDatePicker = new wxDatePickerCtrl(m_searchPanel, wxID_ANY, wxDefaultDateTime,
                                             wxDefaultPosition, wxSize(FromDIP(120), -1),
                                             wxDP_DEFAULT | wxDP_ALLOWNONE);
    row1Sizer->Add(m_fromDatePicker, 0, wxRIGHT, 10);

    // Date To filter
    row1Sizer->Add(new wxStaticText(m_searchPanel, wxID_ANY, "To:"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    m_toDatePicker = new wxDatePickerCtrl(m_searchPanel, wxID_ANY, wxDefaultDateTime,
                                          wxDefaultPosition, wxSize(FromDIP(120), -1),
                                          wxDP_DEFAULT | wxDP_ALLOWNONE);
    row1Sizer->Add(m_toDatePicker, 0, wxRIGHT, 10);

    // Distance filter
    row1Sizer->Add(new wxStaticText(m_searchPanel, wxID_ANY, "Distance (km):"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    m_distanceFromCtrl = new wxTextCtrl(m_searchPanel, wxID_ANY, "",
                                        wxDefaultPosition, wxSize(FromDIP(60), -1),
                                        wxTE_PROCESS_ENTER);
    row1Sizer->Add(m_distanceFromCtrl, 0, wxRIGHT, 5);
    row1Sizer->Add(new wxStaticText(m_searchPanel, wxID_ANY, "-"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    m_distanceToCtrl = new wxTextCtrl(m_searchPanel, wxID_ANY, "",
                                      wxDefaultPosition, wxSize(FromDIP(60), -1),
                                      wxTE_PROCESS_ENTER);
    row1Sizer->Add(m_distanceToCtrl, 0, wxRIGHT, 10);

    // Apply button
    m_applySearchButton = new wxButton(m_searchPanel, ID_APPLY_SEARCH_BUTTON, "Apply");
    row1Sizer->Add(m_applySearchButton, 0);

    m_clearFiltersButton = new wxButton(m_searchPanel, ID_CLEAR_FILTERS_BUTTON, "Clear");
    row1Sizer->Add(m_clearFiltersButton, 0);

    // Bind ENTER key support for text controls
    m_nameSearchCtrl->Bind(wxEVT_TEXT_ENTER, &ActivitiesPanel::OnApplySearch, this);
    m_distanceFromCtrl->Bind(wxEVT_TEXT_ENTER, &ActivitiesPanel::OnApplySearch, this);
    m_distanceToCtrl->Bind(wxEVT_TEXT_ENTER, &ActivitiesPanel::OnApplySearch, this);

    panelSizer->Add(row1Sizer, 0, wxEXPAND | wxALL, 5);

    // Row 2: Sport category buttons
    wxBoxSizer* row2Sizer = new wxBoxSizer(wxHORIZONTAL);
    CreateSportCategoryButtons(row2Sizer);
    panelSizer->Add(row2Sizer, 0, wxEXPAND | wxALL, 5);

    // Row 3: Subsport buttons (dynamic, initially hidden)
    m_subsportPanel = new wxPanel(m_searchPanel, wxID_ANY);
    m_subsportSizer = new wxWrapSizer(wxHORIZONTAL);
    m_subsportPanel->SetSizer(m_subsportSizer);
    m_subsportPanel->Hide();
    panelSizer->Add(m_subsportPanel, 0, wxEXPAND | wxALL, 5);

    m_searchPanel->SetSizer(panelSizer);

    // Clear date pickers to ensure they start empty (no filter)
    // On GTK, wxDP_ALLOWNONE may cause UI issues, but we need invalid dates
    // wxInvalidDateTime should work better than wxDefaultDateTime
    wxDateTime invalidDate;  // Default constructor creates invalid date
    m_fromDatePicker->SetValue(invalidDate);
    m_toDatePicker->SetValue(invalidDate);

    m_searchPanel->Hide(); // Initially hidden
}

void ActivitiesPanel::CreateSportCategoryButtons(wxSizer* sizer) {
    // Define the 12 sport category buttons with their sport IDs and labels
    struct SportButtonDef {
        int eventId;
        uint8_t sportId;  // FIT_UINT8_INVALID (0xFF) for meta-categories
        wxString label;
        wxString iconChar;
    };

    std::vector<SportButtonDef> buttonDefs = {
        {ID_SPORT_RUNNING, FIT_SPORT_RUNNING, "Running", darauble::metadata::Sports::getSportIcon(FIT_SPORT_RUNNING)},
        {ID_SPORT_CYCLING, FIT_SPORT_CYCLING, "Cycling", darauble::metadata::Sports::getSportIcon(FIT_SPORT_CYCLING)},
        {ID_SPORT_WALKING, FIT_SPORT_WALKING, "Walking", darauble::metadata::Sports::getSportIcon(FIT_SPORT_WALKING)},
        {ID_SPORT_HIKING, FIT_SPORT_HIKING, "Hiking", darauble::metadata::Sports::getSportIcon(FIT_SPORT_HIKING)},
        {ID_SPORT_TRAINING, FIT_SPORT_TRAINING, "Training", darauble::metadata::Sports::getSportIcon(FIT_SPORT_TRAINING)},
        {ID_SPORT_SWIMMING, FIT_SPORT_SWIMMING, "Swimming", darauble::metadata::Sports::getSportIcon(FIT_SPORT_SWIMMING)},
        {ID_SPORT_MULTISPORT, FIT_SPORT_MULTISPORT, "Multisport", darauble::metadata::Sports::getSportIcon(FIT_SPORT_MULTISPORT)},
        {ID_SPORT_DIVING, FIT_SPORT_DIVING, "Diving", darauble::metadata::Sports::getSportIcon(FIT_SPORT_DIVING)},
        {ID_SPORT_WINTER, FIT_UINT8_INVALID, "Winter", "\uF187"},
        {ID_SPORT_WATER, FIT_UINT8_INVALID, "Water", "\uF180"},
        {ID_SPORT_OTHER, FIT_UINT8_INVALID, "Other", "\u2022"},
        {ID_SPORT_INCIDENTS, FIT_SPORT_INCIDENT, "Incidents", darauble::metadata::Sports::getSportIcon(FIT_SPORT_INCIDENT)},
    };

    m_sportCategoryButtons.clear();

    for (const auto& def : buttonDefs) {
        // Create button with icon + text
        SportCategoryButton* btn = new SportCategoryButton(
            m_searchPanel,
            def.eventId,
            def.iconChar,
            def.label,
            m_iconFont
        );
        btn->SetSportId(def.sportId);

        m_sportCategoryButtons.push_back(btn);
        sizer->Add(btn, 0, wxRIGHT, 5);
    }
}

void ActivitiesPanel::UpdateSubsportButtons() {
    // Clear existing subsport buttons
    for (auto* btn : m_subsportButtons) {
        btn->Destroy();
    }
    m_subsportButtons.clear();

    // Get IDs for the selected category
    // For categories 0-7: these are SUBSPORT IDs
    // For categories 8, 9, 10: these are SPORT IDs
    std::vector<uint8_t> ids = GetSubsportsForCategory(m_selectedSportCategoryIndex);

    if (ids.empty()) {
        // Nothing to show
        m_subsportPanel->Show(false);
        return;
    }

    // Determine if we're showing sports or subsports
    bool isShowingSports = (m_selectedSportCategoryIndex >= 8 && m_selectedSportCategoryIndex <= 10);

    // Create buttons
    int buttonId = ID_SUBSPORT_BUTTON_START;
    for (uint8_t id : ids) {
        if (buttonId > ID_SUBSPORT_BUTTON_END) {
            break;  // Too many items
        }

        wxString iconChar;
        wxString name;

        if (isShowingSports) {
            // This is a SPORT ID - get sport icon and name
            iconChar = wxString::FromUTF8(darauble::metadata::Sports::getSportIcon(id));
            auto it = darauble::metadata::Sports::sportMetadata.find(id);
            if (it != darauble::metadata::Sports::sportMetadata.end()) {
                name = wxString::FromUTF8(it->second.name);
            } else {
                name = wxString::FromUTF8(darauble::metadata::Sports::names.atKey(id));
            }
        } else {
            // This is a SUBSPORT ID - get subsport icon and name
            iconChar = wxString::FromUTF8(darauble::metadata::Sports::getSubSportIcon(id));
            auto it = darauble::metadata::Sports::subSportMetadata.find(id);
            if (it != darauble::metadata::Sports::subSportMetadata.end()) {
                name = wxString::FromUTF8(it->second.name);
            } else {
                name = wxString::FromUTF8(darauble::metadata::Sports::subNames.atKey(id));
            }
        }

        // Create button
        SportCategoryButton* btn = new SportCategoryButton(
            m_subsportPanel,
            buttonId,
            iconChar,
            name,
            m_iconFont
        );
        btn->SetSportId(id);  // Store the ID (sport or subsport depending on category)

        // Bind click event
        btn->Bind(wxEVT_BUTTON, &ActivitiesPanel::OnSubsportClicked, this);

        m_subsportButtons.push_back(btn);
        m_subsportSizer->Add(btn, 0, wxRIGHT, 5);

        buttonId++;
    }

    // Show panel
    m_subsportPanel->Show(true);
    m_subsportPanel->Layout();
}

void ActivitiesPanel::OnSearchToggle(wxCommandEvent& event) {
    bool show = !m_searchPanel->IsShown();
    m_searchPanel->Show(show);

    if (!show) {
        ClearAllFilters();
        ApplyFilters();
    }

    Layout();
}

void ActivitiesPanel::OnApplySearch(wxCommandEvent& event) {
    // Check if any filters are active
    bool hasTextFilters = !m_nameSearchCtrl->GetValue().Trim().IsEmpty() ||
                          m_fromDatePicker->GetValue().IsValid() ||
                          m_toDatePicker->GetValue().IsValid() ||
                          !m_distanceFromCtrl->GetValue().Trim().IsEmpty() ||
                          !m_distanceToCtrl->GetValue().Trim().IsEmpty();

    bool hasSportFilters = (m_selectedSportCategoryIndex >= 0);

    m_filtersActive = hasTextFilters || hasSportFilters;

    ApplyFilters();
}

void ActivitiesPanel::OnClearFilters(wxCommandEvent& event) {
    ClearAllFilters();
    ApplyFilters();
}

void ActivitiesPanel::OnSportCategoryClicked(wxCommandEvent& event) {
    int categoryIndex = event.GetId() - ID_SPORT_RUNNING;

    if (m_selectedSportCategoryIndex == categoryIndex) {
        // Deselect - clicking the same button
        m_sportCategoryButtons[categoryIndex]->SetToggled(false);
        m_selectedSportCategoryIndex = -1;

        // Hide subsport panel
        m_subsportPanel->Show(false);

        // Clear subsport buttons
        for (auto* btn : m_subsportButtons) {
            btn->Destroy();
        }
        m_subsportButtons.clear();
    } else {
        // Deselect previous button if any
        if (m_selectedSportCategoryIndex >= 0 &&
            m_selectedSportCategoryIndex < static_cast<int>(m_sportCategoryButtons.size())) {
            m_sportCategoryButtons[m_selectedSportCategoryIndex]->SetToggled(false);
        }

        // Select new button
        m_selectedSportCategoryIndex = categoryIndex;
        m_sportCategoryButtons[categoryIndex]->SetToggled(true);

        // Update subsport buttons
        UpdateSubsportButtons();
    }

    // Check if any filters are active
    bool hasTextFilters = !m_nameSearchCtrl->GetValue().Trim().IsEmpty() ||
                          m_fromDatePicker->GetValue().IsValid() ||
                          m_toDatePicker->GetValue().IsValid() ||
                          !m_distanceFromCtrl->GetValue().Trim().IsEmpty() ||
                          !m_distanceToCtrl->GetValue().Trim().IsEmpty();

    bool hasSportFilters = (m_selectedSportCategoryIndex >= 0);

    m_filtersActive = hasTextFilters || hasSportFilters;

    // Apply filters immediately (sport filters apply immediately)
    ApplyFilters();

    Layout();
}

void ActivitiesPanel::OnSubsportClicked(wxCommandEvent& event) {
    int subsportIndex = event.GetId() - ID_SUBSPORT_BUTTON_START;

    if (subsportIndex < 0 || subsportIndex >= static_cast<int>(m_subsportButtons.size())) {
        return;
    }

    auto* btn = m_subsportButtons[subsportIndex];

    // Toggle the button state (multi-select)
    bool newToggled = !btn->IsToggled();
    btn->SetToggled(newToggled);

    // Check if any filters are active
    bool hasTextFilters = !m_nameSearchCtrl->GetValue().Trim().IsEmpty() ||
                          m_fromDatePicker->GetValue().IsValid() ||
                          m_toDatePicker->GetValue().IsValid() ||
                          !m_distanceFromCtrl->GetValue().Trim().IsEmpty() ||
                          !m_distanceToCtrl->GetValue().Trim().IsEmpty();

    bool hasSportFilters = (m_selectedSportCategoryIndex >= 0);

    m_filtersActive = hasTextFilters || hasSportFilters;

    // Apply filters immediately (sport filters apply immediately)
    ApplyFilters();
}

void ActivitiesPanel::ApplyFilters() {
    // Update status bar
    wxWindow* parent = GetParent();
    while (parent && !dynamic_cast<MainFrame*>(parent)) {
        parent = parent->GetParent();
    }
    if (MainFrame* mainFrame = dynamic_cast<MainFrame*>(parent)) {
        mainFrame->SetOperationStatus("Searching/Filtering...");
    }

    m_filteredActivityData.clear();

    if (!m_filtersActive) {
        // No filters - show all activities
        m_filteredActivityData = m_activityData;
    } else {
        // Apply filters
        for (const auto& activity : m_activityData) {
            if (MatchesTextFilters(activity) && MatchesSportFilters(activity)) {
                m_filteredActivityData.push_back(activity);
            }
        }
    }

    // Repopulate list with filtered data
    m_listCtrl->DeleteAllItems();
    PopulateListFromDataInternal(m_filteredActivityData);

    // Update status bar with activity count
    if (MainFrame* mainFrame = dynamic_cast<MainFrame*>(parent)) {
        int count = m_listCtrl->GetItemCount();
        mainFrame->SetOperationStatus(wxString::Format("Number of Activities: %d", count));
    }
}

bool ActivitiesPanel::MatchesTextFilters(const ActivityDisplayData& data) const {
    // Name: case-insensitive substring
    wxString nameFilter = m_nameSearchCtrl->GetValue().Trim();
    if (!nameFilter.IsEmpty()) {
        if (!data.name.Lower().Contains(nameFilter.Lower())) {
            return false;
        }
    }

    // Date From: timestamp >= fromDate (00:00:00)
    wxDateTime fromDate = m_fromDatePicker->GetValue();
    if (fromDate.IsValid()) {
        wxDateTime activityDate(data.timestamp);
        fromDate.SetHour(0).SetMinute(0).SetSecond(0);
        if (activityDate < fromDate) {
            return false;
        }
    }

    // Date To: timestamp <= toDate (23:59:59)
    wxDateTime toDate = m_toDatePicker->GetValue();
    if (toDate.IsValid()) {
        wxDateTime activityDate(data.timestamp);
        toDate.SetHour(23).SetMinute(59).SetSecond(59);
        if (activityDate > toDate) {
            return false;
        }
    }

    // Distance: parse "8.50 km" -> 8.50, compare as numbers
    wxString distFromStr = m_distanceFromCtrl->GetValue().Trim();
    wxString distToStr = m_distanceToCtrl->GetValue().Trim();

    if (!distFromStr.IsEmpty() || !distToStr.IsEmpty()) {
        double activityDistKm = ParseDistanceString(data.distance);

        // Debug output
        printf("Distance filter: activity='%s', distance='%s', parsed=%.2f km\n",
               data.name.mb_str().data(), data.distance.mb_str().data(), activityDistKm);

        // If distance filter is active and activity has no valid distance, exclude it
        if (activityDistKm < 0.0) {
            printf("  -> EXCLUDED (no valid distance)\n");
            return false;
        }

        if (!distFromStr.IsEmpty()) {
            // Replace comma with period for locale-independent parsing
            wxString distFromNormalized = distFromStr;
            distFromNormalized.Replace(",", ".");

            double distFrom;
            if (distFromNormalized.ToDouble(&distFrom)) {
                printf("  Checking From: %.2f < %.2f? ", activityDistKm, distFrom);
                if (activityDistKm < distFrom) {
                    printf("YES -> EXCLUDED\n");
                    return false;
                }
                printf("NO\n");
            }
        }

        if (!distToStr.IsEmpty()) {
            // Replace comma with period for locale-independent parsing
            wxString distToNormalized = distToStr;
            distToNormalized.Replace(",", ".");

            double distTo;
            if (distToNormalized.ToDouble(&distTo)) {
                printf("  Checking To: %.2f > %.2f? ", activityDistKm, distTo);
                if (activityDistKm > distTo) {
                    printf("YES -> EXCLUDED\n");
                    return false;
                }
                printf("NO\n");
            }
        }
        printf("  -> INCLUDED\n");
    }

    return true;  // All text filters matched
}

bool ActivitiesPanel::MatchesSportFilters(const ActivityDisplayData& data) const {
    // No sport filter active
    if (m_selectedSportCategoryIndex < 0) {
        return true;
    }

    // Get sport IDs for the selected category
    std::vector<uint8_t> categorySportIds = GetSportIdsForCategory(m_selectedSportCategoryIndex);

    // Determine if third row contains sports or subsports
    bool thirdRowIsSports = (m_selectedSportCategoryIndex >= 8 && m_selectedSportCategoryIndex <= 10);

    // Collect selected IDs from third row buttons
    std::set<uint8_t> selectedIds;
    for (const auto* btn : m_subsportButtons) {
        if (btn->IsToggled()) {
            selectedIds.insert(btn->GetSportId());
        }
    }

    if (thirdRowIsSports) {
        // For Winter/Water/Other categories:
        // Third row shows SPORT buttons
        if (selectedIds.empty()) {
            // No specific sports selected - match any sport in the category
            for (uint8_t sportId : categorySportIds) {
                if (data.sport == sportId) {
                    return true;
                }
            }
            return false;
        } else {
            // Specific sports selected - match only those sports
            return selectedIds.find(data.sport) != selectedIds.end();
        }
    } else {
        // For specific sport categories (0-7):
        // First check if activity's sport matches the category
        bool sportMatches = false;
        for (uint8_t sportId : categorySportIds) {
            if (data.sport == sportId) {
                sportMatches = true;
                break;
            }
        }

        if (!sportMatches) {
            return false;
        }

        // If subsports are selected in third row, check if activity matches
        if (!selectedIds.empty()) {
            return selectedIds.find(data.subSport) != selectedIds.end();
        }

        // No subsports selected - match the sport regardless of subsport
        return true;
    }
}

void ActivitiesPanel::ClearAllFilters() {
    // Clear text filter controls
    m_nameSearchCtrl->Clear();
    m_fromDatePicker->SetValue(wxDefaultDateTime);
    m_toDatePicker->SetValue(wxDefaultDateTime);
    m_distanceFromCtrl->Clear();
    m_distanceToCtrl->Clear();

    // Clear sport category selection
    if (m_selectedSportCategoryIndex >= 0 &&
        m_selectedSportCategoryIndex < static_cast<int>(m_sportCategoryButtons.size())) {
        m_sportCategoryButtons[m_selectedSportCategoryIndex]->SetToggled(false);
    }
    m_selectedSportCategoryIndex = -1;

    // Clear subsport buttons
    for (auto* btn : m_subsportButtons) {
        delete btn;
    }
    m_subsportButtons.clear();
    m_subsportPanel->Hide();

    // Clear filter state
    m_filtersActive = false;

    Layout();
}

void ActivitiesPanel::PopulateListFromDataInternal(const std::vector<ActivityDisplayData>& data) {
    // Make a copy of the data so we can sort it
    std::vector<ActivityDisplayData> sortedData = data;

    // Sort by timestamp descending (newest first)
    std::sort(sortedData.begin(), sortedData.end(),
              [](const ActivityDisplayData& a, const ActivityDisplayData& b) {
                  return a.timestamp > b.timestamp;  // Descending order
              });

    // Populate the list control
    for (const auto& activity : sortedData) {
        int itemIndex = m_listCtrl->GetItemCount();
        // Column 0: sport icon, then the compressed marker (📚︎) for *.fit.7z files
        wxString iconColumn = activity.sportIcon;
        if (darauble::core::IsCompressedFitPath(std::string(activity.fullPath.utf8_str()))) {
            iconColumn += " " + wxString::FromUTF8(darauble::core::kCompressedMarker);
        }
        long index = m_listCtrl->InsertItem(itemIndex, iconColumn);
        m_listCtrl->SetItem(index, 1, activity.date);
        m_listCtrl->SetItem(index, 2, activity.name);
        m_listCtrl->SetItem(index, 3, activity.sportName);
        m_listCtrl->SetItem(index, 4, activity.duration);
        m_listCtrl->SetItem(index, 5, activity.distance);
        m_listCtrl->SetItem(index, 6, activity.speedPace);
        m_listCtrl->SetItem(index, 7, activity.heartRate);
        m_listCtrl->SetItem(index, 8, activity.productName);
        m_listCtrl->SetItem(index, 9, activity.filePath);
    }

    // If no activities found (and we have filters active), show filter message
    if (sortedData.empty()) {
        if (m_filtersActive) {
            long index = m_listCtrl->InsertItem(0, "No activities found");
            m_listCtrl->SetItem(index, 1, "");
            m_listCtrl->SetItem(index, 2, "Try adjusting your filters");
        } else {
            long index = m_listCtrl->InsertItem(0, "No FIT files found");
            m_listCtrl->SetItem(index, 1, "");
            m_listCtrl->SetItem(index, 2, "");
            m_listCtrl->SetItem(index, 3, "");
            m_listCtrl->SetItem(index, 4, "");
            m_listCtrl->SetItem(index, 5, "");
            m_listCtrl->SetItem(index, 6, m_filterPath.IsEmpty() ?
                                "Try opening a different directory" :
                                "No files in selected folder");
        }
    }

    // Auto-size columns to fit content
    for (int col = 0; col < m_listCtrl->GetColumnCount(); col++) {
        m_listCtrl->SetColumnWidth(col, wxLIST_AUTOSIZE);

        // Also check header width and use the larger of content vs header
        int headerWidth = m_listCtrl->GetColumnWidth(col);
        m_listCtrl->SetColumnWidth(col, wxLIST_AUTOSIZE_USEHEADER);
        int contentWidth = m_listCtrl->GetColumnWidth(col);

        m_listCtrl->SetColumnWidth(col, wxMax(headerWidth, contentWidth));
    }
}

std::vector<uint8_t> ActivitiesPanel::GetSportIdsForCategory(int categoryIndex) const {
    std::vector<uint8_t> sportIds;

    // Category index mapping (from button order):
    // 0=Running, 1=Cycling, 2=Walking, 3=Hiking, 4=Training, 5=Swimming,
    // 6=Multisport, 7=Diving, 8=Winter, 9=Water, 10=Other, 11=Incidents

    if (categoryIndex >= 0 && categoryIndex <= 7) {
        // Single sport categories (buttons 0-7)
        uint8_t sportIdMap[] = {
            FIT_SPORT_RUNNING,    // 0
            FIT_SPORT_CYCLING,    // 1
            FIT_SPORT_WALKING,    // 2
            FIT_SPORT_HIKING,     // 3
            FIT_SPORT_TRAINING,   // 4
            FIT_SPORT_SWIMMING,   // 5
            FIT_SPORT_MULTISPORT, // 6
            FIT_SPORT_DIVING      // 7
        };
        sportIds.push_back(sportIdMap[categoryIndex]);
    }
    else if (categoryIndex == 8) {
        // Winter Sports - collect all sports with category="Winter"
        for (const auto& pair : darauble::metadata::Sports::sportMetadata) {
            if (darauble::metadata::Sports::getSportCategory(pair.first) == "Winter") {
                sportIds.push_back(pair.first);
            }
        }
    }
    else if (categoryIndex == 9) {
        // Water Sports - collect all sports with category="Water"
        for (const auto& pair : darauble::metadata::Sports::sportMetadata) {
            if (darauble::metadata::Sports::getSportCategory(pair.first) == "Water") {
                sportIds.push_back(pair.first);
            }
        }
    }
    else if (categoryIndex == 10) {
        // Other - all sports NOT covered by buttons 0-9, 11
        std::set<uint8_t> coveredSports;

        // Add buttons 0-7 (single sports)
        coveredSports.insert(FIT_SPORT_RUNNING);
        coveredSports.insert(FIT_SPORT_CYCLING);
        coveredSports.insert(FIT_SPORT_WALKING);
        coveredSports.insert(FIT_SPORT_HIKING);
        coveredSports.insert(FIT_SPORT_TRAINING);
        coveredSports.insert(FIT_SPORT_SWIMMING);
        coveredSports.insert(FIT_SPORT_MULTISPORT);
        coveredSports.insert(FIT_SPORT_DIVING);

        // Add button 11 (Incidents)
        coveredSports.insert(FIT_SPORT_INCIDENT);

        // Add all Winter sports
        for (const auto& pair : darauble::metadata::Sports::sportMetadata) {
            if (darauble::metadata::Sports::getSportCategory(pair.first) == "Winter") {
                coveredSports.insert(pair.first);
            }
        }

        // Add all Water sports
        for (const auto& pair : darauble::metadata::Sports::sportMetadata) {
            if (darauble::metadata::Sports::getSportCategory(pair.first) == "Water") {
                coveredSports.insert(pair.first);
            }
        }

        // Add all sports NOT in coveredSports
        for (const auto& pair : darauble::metadata::Sports::sportMetadata) {
            if (coveredSports.find(pair.first) == coveredSports.end()) {
                sportIds.push_back(pair.first);
            }
        }
    }
    else if (categoryIndex == 11) {
        // Incidents
        sportIds.push_back(FIT_SPORT_INCIDENT);
    }

    return sportIds;
}

std::vector<uint8_t> ActivitiesPanel::GetSubsportsForCategory(int categoryIndex) const {
    // Category index mapping:
    // 0-7: Running, Cycling, Walking, Hiking, Training, Swimming, Multisport, Diving
    // 8: Winter Sports, 9: Water Sports, 10: Other, 11: Incidents

    // For specific sports (0-7), return SUBSPORTS
    if (categoryIndex >= 0 && categoryIndex <= 7) {
        std::vector<uint8_t> subsportIds;
        std::vector<uint8_t> sportIds = GetSportIdsForCategory(categoryIndex);

        if (sportIds.size() == 1) {
            uint8_t sportId = sportIds[0];
            auto it = darauble::metadata::Sports::sportMetadata.find(sportId);
            if (it != darauble::metadata::Sports::sportMetadata.end()) {
                for (uint8_t subsport : it->second.allowedSubsports) {
                    if (subsport != FIT_SUB_SPORT_GENERIC) {
                        subsportIds.push_back(subsport);
                    }
                }
            }
        }

        // Don't show if no subsports (only GENERIC)
        if (subsportIds.empty()) {
            return {};
        }

        return subsportIds;
    }

    // For meta-categories (Winter, Water, Other), return SPORTS (not subsports!)
    // The third row will show sport buttons, not subsport buttons
    if (categoryIndex == 8 || categoryIndex == 9 || categoryIndex == 10) {
        return GetSportIdsForCategory(categoryIndex);
    }

    // For Incidents (11), no subsports
    return {};
}

double ActivitiesPanel::ParseDistanceString(const wxString& distStr) const {
    // Parse distance from formatted string like "8.50 km" or "8,50 km" or "500 m" or "--"
    if (distStr.IsEmpty() || distStr == "--") {
        return -1.0;
    }

    // Only parse strings ending with " km" or " m" (reject "sets", "moves/poses", etc.)
    bool isKilometers = distStr.EndsWith(" km");
    bool isMeters = distStr.EndsWith(" m");

    if (!isKilometers && !isMeters) {
        return -1.0;  // Not a distance (probably "sets", "moves/poses", etc.)
    }

    // Extract numeric part (everything before the space)
    wxString numStr = distStr.BeforeFirst(' ').Trim();

    // Replace comma with period for locale-independent parsing
    numStr.Replace(",", ".");

    double distance;
    // Use C locale parsing to avoid locale issues
    if (!numStr.ToCDouble(&distance)) {
        return -1.0;  // Invalid format
    }

    // Convert meters to kilometers if needed
    if (isMeters) {
        distance = distance / 1000.0;
    }

    return distance;
}

