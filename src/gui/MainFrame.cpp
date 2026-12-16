#include "MainFrame.hpp"
#include "version.hpp"
#include "panels/ActivitiesPanel.hpp"
#include "panels/ActivityDetailsPanel.hpp"
#include "panels/FileTreePanel.hpp"
#include "panels/ProductEditorPanel.hpp"
#include "panels/RawEditorPanel.hpp"
#include "panels/PointsPanel.hpp"
#include "panels/RenamePanel.hpp"
#include "panels/MapPanel.hpp"
#include "panels/CalendarPanel.hpp"
#include "panels/share/SharePanel.hpp"
#include "dialogs/SettingsDialog.hpp"
#include "dialogs/GarminDownloadDialog.hpp"
#include "utils/MetadataCache.hpp"
#include "utils/CompressActions.hpp"
#include "utils/ScanProgress.hpp"
#include "icon/garmin-disconnect-icon.h"
#include "../parsers/binary-mapper.hpp"
#include "../parsers/session-scanner.hpp"
#include <wx/stream.h>
#include <wx/mstream.h>
#include <wx/progdlg.h>
#include <fit_date_time.hpp>
#include <iostream>

wxBEGIN_EVENT_TABLE(MainFrame, wxFrame)
    EVT_MENU(ID_Exit, MainFrame::OnExit)
    EVT_MENU(ID_About, MainFrame::OnAbout)
    EVT_MENU(ID_Open, MainFrame::OnOpen)
    EVT_MENU(ID_Settings, MainFrame::OnSettings)
    EVT_MENU(ID_Refresh, MainFrame::OnRefresh)
    EVT_MENU(ID_RebuildMetadata, MainFrame::OnRebuildMetadata)
    EVT_MENU(ID_CompressDirectory, MainFrame::OnCompressDirectory)
    EVT_MENU(ID_TreeSelection, MainFrame::OnTreeSelection)
    EVT_MENU(ID_ActivitySelected, MainFrame::OnActivitySelected)
    EVT_BUTTON(ID_PreviousActivity, MainFrame::OnPreviousActivity)
    EVT_BUTTON(ID_NextActivity, MainFrame::OnNextActivity)
    EVT_BUTTON(ID_DownloadGarmin, MainFrame::OnDownloadGarmin)
    EVT_MENU(ID_DownloadGarmin, MainFrame::OnDownloadGarmin)
    EVT_NOTEBOOK_PAGE_CHANGED(wxID_ANY, MainFrame::OnTabChanged)
    EVT_CLOSE(MainFrame::OnClose)
wxEND_EVENT_TABLE()

MainFrame::MainFrame()
    : wxFrame(nullptr, wxID_ANY,
              wxString::Format("%s v%s", GARMIN_FIT_UTILITIES_APP_NAME, GARMIN_FIT_UTILITIES_VERSION_STRING),
              wxDefaultPosition, FromDIP(wxSize(1200, 800))),
      m_notebook(nullptr),
      m_splitter(nullptr),
      m_prevButton(nullptr),
      m_nextButton(nullptr),
      m_dataLoaded(false),
      m_selectedActivityIndex(-1),
      m_currentTabIndex(0),
      m_currentActivityPath() {
    
    // Set minimum size
    SetMinSize(FromDIP(wxSize(800, 600)));
    
    // Set application icon
    wxMemoryInputStream iconStream(garmin_disconnect_png, garmin_disconnect_png_len);
    wxImage iconImage(iconStream, wxBITMAP_TYPE_PNG);
    if (iconImage.IsOk()) {
        wxIcon icon;
        icon.CopyFromBitmap(wxBitmap(iconImage));
        SetIcon(icon);
    }
    
    // Create UI components
    CreateMenuBar();
    CreateStatusBar();
    CreateMainLayout();
    
    Bind(EVT_ACTIVITY_FILES_CHANGED, &MainFrame::OnActivityFilesChanged, this);

    // Load settings and apply them
    LoadSettings();
    
    // Center the frame if no saved position
    int x, y;
    SettingsManager::Instance().GetWindowPosition(x, y);
    if (x == -1 || y == -1) {
        Center();
    }
}

void MainFrame::CreateMenuBar() {
    wxMenuBar* menuBar = new wxMenuBar();
    
    // File menu
    wxMenu* fileMenu = new wxMenu();
    fileMenu->Append(ID_Open, "&Open Directory...\tCtrl+O", "Open directory containing FIT files");
    fileMenu->AppendSeparator();
    fileMenu->Append(ID_Refresh, "&Refresh\tF5", "Refresh current directory");
    fileMenu->Append(ID_DownloadGarmin, "&Download from Garmin Connect...\tF6",
                     "Download a month of activities via the Garmin Connect Personal API");
    fileMenu->AppendSeparator();
    fileMenu->Append(ID_Exit, "E&xit\tCtrl+Q", "Quit this program");
    menuBar->Append(fileMenu, "&File");
    
    // Tools menu
    wxMenu* toolsMenu = new wxMenu();
    toolsMenu->Append(ID_Settings, "&Settings...", "Configure application settings");
    toolsMenu->AppendSeparator();
    toolsMenu->Append(ID_RebuildMetadata, "&Rebuild Metadata...", "Rebuild .meta cache files for all visible activities");
    toolsMenu->Append(ID_CompressDirectory, "&Compress...",
                      "Compress all FIT files in the selected folder and its subfolders (x.fit -> x.fit.7z)");
    menuBar->Append(toolsMenu, "&Tools");
    
    // Help menu
    wxMenu* helpMenu = new wxMenu();
    helpMenu->Append(ID_About, "&About...\tF1", "Show about dialog");
    menuBar->Append(helpMenu, "&Help");
    
    SetMenuBar(menuBar);
}

void MainFrame::CreateStatusBar() {
    wxFrame::CreateStatusBar(2);
    SetStatusText("Ready", 0);
    SetStatusText("No directory selected", 1);
}

void MainFrame::CreateMainLayout() {
    // Create main splitter window
    m_splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                      wxSP_3D | wxSP_LIVE_UPDATE);
    
    // Create a panel to hold notebook and navigation buttons
    wxPanel* rightPanel = new wxPanel(m_splitter);
    wxBoxSizer* rightSizer = new wxBoxSizer(wxVERTICAL);
    
    // Create navigation button bar
    wxBoxSizer* navSizer = new wxBoxSizer(wxHORIZONTAL);
    m_prevButton = new wxButton(rightPanel, ID_PreviousActivity, wxString::FromUTF8("◀"), wxDefaultPosition, FromDIP(wxSize(50, 36)));
    m_nextButton = new wxButton(rightPanel, ID_NextActivity, wxString::FromUTF8("▶"), wxDefaultPosition, FromDIP(wxSize(50, 36)));
    
    // Set tooltips
    m_prevButton->SetToolTip("Previous activity");
    m_nextButton->SetToolTip("Next activity");
    m_downloadButton = new wxButton(rightPanel, ID_DownloadGarmin, wxString::FromUTF8("\U0001F5D8"),
                                    wxDefaultPosition, FromDIP(wxSize(50, 36)));
    m_downloadButton->SetToolTip("Download from Garmin Connect (F6)");
    
    // Disable buttons initially (no selection)
    m_prevButton->Enable(false);
    m_nextButton->Enable(false);
    
    navSizer->AddSpacer(5);
    navSizer->Add(m_prevButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
    navSizer->Add(m_nextButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
    navSizer->Add(m_downloadButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    navSizer->AddStretchSpacer();
    
    // Create notebook for tabs
    m_notebook = new wxNotebook(rightPanel, wxID_ANY);
    
    // Create panels
    m_activitiesPanel = std::make_unique<ActivitiesPanel>(m_notebook);
    m_activityDetailsPanel = std::make_unique<ActivityDetailsPanel>(m_notebook);
    m_fileTreePanel = std::make_unique<FileTreePanel>(m_splitter);
    m_productEditorPanel = std::make_unique<ProductEditorPanel>(m_notebook);
    m_rawEditorPanel = std::make_unique<RawEditorPanel>(m_notebook);
    m_pointsPanel = std::make_unique<PointsPanel>(m_notebook);
    m_renamePanel = std::make_unique<RenamePanel>(m_notebook);
    m_mapPanel = std::make_unique<MapPanel>(m_notebook);
    m_calendarPanel = std::make_unique<CalendarPanel>(m_notebook);
    m_sharePanel = std::make_unique<SharePanel>(m_notebook);

    // Link ActivitiesPanel to CalendarPanel for activity data
    m_calendarPanel->SetActivitiesPanel(m_activitiesPanel.get());

    // Add pages to notebook
    m_notebook->AddPage(m_activitiesPanel.get(), "Activities", true);
    m_notebook->AddPage(m_calendarPanel.get(), "Calendar");
    m_notebook->AddPage(m_activityDetailsPanel.get(), "Details");
    m_notebook->AddPage(m_mapPanel.get(), "Map");
    m_notebook->AddPage(m_sharePanel.get(), "Share");
    m_notebook->AddPage(m_productEditorPanel.get(), "Editor");
    m_notebook->AddPage(m_rawEditorPanel.get(), "Raw Editor");
    m_notebook->AddPage(m_pointsPanel.get(), "Points & Mapping");
    m_notebook->AddPage(m_renamePanel.get(), "File Rename");


    // Register panels that implement IActivityPanel interface
    m_activityPanels[m_activityDetailsPanel.get()] = m_activityDetailsPanel.get();
    m_activityPanels[m_productEditorPanel.get()] = m_productEditorPanel.get();
    m_activityPanels[m_rawEditorPanel.get()] = m_rawEditorPanel.get();
    m_activityPanels[m_pointsPanel.get()] = m_pointsPanel.get();
    m_activityPanels[m_renamePanel.get()] = m_renamePanel.get();
    m_activityPanels[m_mapPanel.get()] = m_mapPanel.get();
    m_activityPanels[m_sharePanel.get()] = m_sharePanel.get();

    // Layout right panel
    rightSizer->Add(navSizer, 0, wxEXPAND | wxALL, 2);
    rightSizer->Add(m_notebook, 1, wxEXPAND);
    rightPanel->SetSizer(rightSizer);
    
    // Set up splitter
    m_splitter->SplitVertically(m_fileTreePanel.get(), rightPanel, 300);
    m_splitter->SetMinimumPaneSize(200);
}

void MainFrame::OnExit(wxCommandEvent& WXUNUSED(event)) {
    Close(true);
}

void MainFrame::OnAbout(wxCommandEvent& WXUNUSED(event)) {
    wxString aboutText = wxString::Format(
        "%s v%s\n\n"
        "%s\n\n"
        "Built on: %s %s\n"
        "%s\n\n"
        "Features:\n"
        "• Activity analysis and visualization\n"
        "• File editing and modification (Product ID, timestamps)\n"
        "• Points visited tracking with GPS coordinates\n"
        "• Batch file operations and renaming\n"
        "• Drag & drop file management\n"
        "• Cross-platform file manager integration\n"
        "• Context menus and keyboard shortcuts\n\n"
        "Command-line utilities included:\n"
        "• garmin-edit - File analysis and editing\n"
        "• garmin-rename-files - Batch renaming\n"
        "• garmin-points-visited - Coordinate tracking\n\n"
        "For more information visit:\n%s",
        GARMIN_FIT_UTILITIES_APP_NAME,
        GARMIN_FIT_UTILITIES_VERSION_STRING,
        GARMIN_FIT_UTILITIES_DESCRIPTION,
        GARMIN_FIT_UTILITIES_BUILD_DATE,
        GARMIN_FIT_UTILITIES_BUILD_TIME,
        GARMIN_FIT_UTILITIES_COPYRIGHT,
        GARMIN_FIT_UTILITIES_WEBSITE
    );
    
    wxMessageBox(aboutText,
                 wxString::Format("About %s", GARMIN_FIT_UTILITIES_APP_NAME),
                 wxOK | wxICON_INFORMATION);
}

void MainFrame::OnOpen(wxCommandEvent& WXUNUSED(event)) {
    wxDirDialog dialog(this, "Choose directory containing FIT files", m_currentDirectory);
    
    if (dialog.ShowModal() == wxID_OK) {
        wxString newPath = dialog.GetPath();
        LoadDirectory(newPath);
    }
}

void MainFrame::OnSettings(wxCommandEvent& WXUNUSED(event)) {
    SettingsDialog dialog(this);
    if (dialog.ShowModal() == wxID_OK) {
        // Settings were changed, update map panels with new OSM file
        SettingsManager& settings = SettingsManager::Instance();
        std::string osmFile = settings.GetString("map_osm_file", "").ToStdString();

        if (m_mapPanel) {
            m_mapPanel->SetOSMFile(osmFile);
        }
    }
}

void MainFrame::OnRebuildMetadata(wxCommandEvent& WXUNUSED(event)) {
    if (!m_activitiesPanel) {
        wxMessageBox("No activities panel available.", "Error", wxOK | wxICON_ERROR);
        return;
    }

    int activityCount = m_activitiesPanel->GetActivityCount();
    if (activityCount == 0) {
        wxMessageBox("No activities visible in the current list.", "Information", wxOK | wxICON_INFORMATION);
        return;
    }

    // Ask for confirmation
    wxString message = wxString::Format(
        "This will rebuild metadata cache files (.meta) for all %d visible activities.\n\n"
        "User-edited names will be preserved, but all other cached data will be refreshed from FIT files.\n\n"
        "Continue?",
        activityCount
    );

    int result = wxMessageBox(message, "Rebuild Metadata", wxYES_NO | wxICON_QUESTION);
    if (result != wxYES) {
        return;
    }

    // Create progress dialog
    wxProgressDialog progress(
        "Rebuilding Metadata",
        "Processing activities...",
        activityCount,
        this,
        wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME
    );

    int processed = 0;
    int succeeded = 0;
    int failed = 0;

    // Process each activity
    for (int i = 0; i < activityCount; i++) {
        ActivityDisplayData displayData;
        if (!m_activitiesPanel->GetActivityData(i, displayData)) {
            failed++;
            continue;
        }

        // Update progress
        wxString msg = wxString::Format("Processing: %s", displayData.name);
        if (!progress.Update(i, msg)) {
            // User cancelled
            wxMessageBox(
                wxString::Format("Cancelled after processing %d of %d activities.\n%d succeeded, %d failed.",
                                processed, activityCount, succeeded, failed),
                "Rebuild Cancelled",
                wxOK | wxICON_INFORMATION
            );
            return;
        }

        try {
            // Re-scan the FIT file
            wxString fullPath = displayData.fullPath;
            darauble::BinaryMapper mapper(fullPath.ToStdString());
            darauble::SessionScanner scanner(fullPath.ToStdString(), mapper, darauble::SessionScanMode::LIST);
            scanner.scan();

            if (scanner.hasData()) {
                const darauble::ActivityData& activityData = scanner.getData();

                // Rebuild display data from fresh scan
                ActivityDisplayData freshData;
                freshData.filePath = displayData.filePath;
                freshData.fullPath = displayData.fullPath;

                // Use ActivitiesPanel's helper function to populate all fields
                ActivitiesPanel::PopulateDisplayDataFromScan(freshData, activityData);

                // Save to cache with preserveName=true to keep user edits
                if (MetadataCache::SaveToCache(fullPath, freshData, true)) {
                    succeeded++;
                } else {
                    failed++;
                }
            } else {
                failed++;
            }
        } catch (const std::exception& e) {
            wxLogError("Failed to rebuild metadata for %s: %s", displayData.name, e.what());
            failed++;
        }

        processed++;
    }

    // Show completion message
    progress.Update(activityCount);

    // Refresh the activities list to show updated data (without reloading the tree)
    if (m_activitiesPanel) {
        m_activitiesPanel->Refresh();
    }

    wxMessageBox(
        wxString::Format("Metadata rebuild complete.\n\n%d succeeded\n%d failed",
                        succeeded, failed),
        "Rebuild Complete",
        wxOK | wxICON_INFORMATION
    );
}

void MainFrame::OnCompressDirectory(wxCommandEvent& WXUNUSED(event)) {
    wxString folder = !m_selectedFolder.IsEmpty() ? m_selectedFolder : m_currentDirectory;
    if (folder.IsEmpty()) {
        wxMessageBox("No directory selected. Use File > Open Directory first.",
                     "Compress", wxOK | wxICON_INFORMATION);
        return;
    }
    CompressActions::CompressDirectory(this, folder);
}

// A file was renamed on disk (x.fit -> x.fit.7z): reload the list and the calendar,
// keeping the selection and the cached current activity.
void MainFrame::OnActivityFilesChanged(wxCommandEvent& WXUNUSED(event)) {
    if (!m_activitiesPanel) return;

    auto resolve = [](const wxString& path) -> wxString {
        if (path.IsEmpty() || wxFileExists(path)) return path;
        wxString compressed = path + ".7z";
        return wxFileExists(compressed) ? compressed : wxString();
    };

    wxString selectedFull;
    int sel = m_activitiesPanel->GetSelectedListIndex();
    if (sel >= 0) {
        ActivityDisplayData data;
        if (m_activitiesPanel->GetActivityDataByPath(m_activitiesPanel->GetListItemPath(sel), data)) {
            selectedFull = resolve(data.fullPath);
        }
    }
    m_currentActivityPath = resolve(m_currentActivityPath);

    m_activitiesPanel->Refresh();
    if (m_calendarPanel) {
        m_calendarPanel->ReloadActivities();
    }

    if (!selectedFull.IsEmpty()) {
        for (int i = 0; i < m_activitiesPanel->GetListItemCount(); ++i) {
            ActivityDisplayData data;
            if (m_activitiesPanel->GetActivityDataByPath(m_activitiesPanel->GetListItemPath(i), data) &&
                data.fullPath == selectedFull) {
                m_activitiesPanel->SetListSelection(i);
                break;
            }
        }
    }
}

void MainFrame::OnRefresh(wxCommandEvent& WXUNUSED(event)) {
    if (!m_currentDirectory.IsEmpty()) {
        LoadDirectory(m_currentDirectory);
    } else {
        wxMessageBox("No directory selected. Use File > Open Directory first.", 
                     "Refresh", wxOK | wxICON_INFORMATION);
    }
}

void MainFrame::LoadDirectory(const wxString& path) {
    if (path.IsEmpty()) return;
    m_selectedFolder.clear();  // the tree is rebuilt with the root selected
    
    SetStatusText("Loading: " + path, 1);
    SetStatusText("Scanning files...", 0);
    
    // Check if directory exists and is accessible
    if (!wxDirExists(path)) {
        wxMessageBox("Directory does not exist or is not accessible: " + path,
                     "Error", wxOK | wxICON_ERROR);
        return;
    }
    
    m_currentDirectory = path;

    // Clear cached activity when loading new directory
    m_currentActivityPath.Clear();

    // Save the directory setting
    SettingsManager::Instance().SetLastDirectory(path);

    // Update panels with new directory. The scans check the .meta of every FIT
    // file; a progress dialog appears if that takes a while (first run, new folder).
    {
        const int passes = (m_fileTreePanel && m_fileTreePanel->IsTimeMode()) ? 2 : 1;
        ScanProgress progress(this, path, passes);
        RefreshAllPanels();
    }

    // Update UI state
    m_dataLoaded = true;
    if (m_activitiesPanel) {
        int count = m_activitiesPanel->GetActivityCount();
        SetStatusText(wxString::Format("Number of Activities: %d", count), 0);
    } else {
        SetStatusText("Number of Activities: 0", 0);
    }
    SetStatusText("Directory: " + path, 1);
}

void MainFrame::RefreshAllPanels() {
    if (m_currentDirectory.IsEmpty()) return;

    // Clear cached activity before refresh
    m_currentActivityPath.Clear();

    // Update file tree panel
    if (m_fileTreePanel) {
        m_fileTreePanel->SetDirectory(m_currentDirectory);
    }
    
    // Update activities panel
    if (m_activitiesPanel) {
        m_activitiesPanel->SetDirectory(m_currentDirectory);
    }

    // Update calendar panel
    if (m_calendarPanel) {
        m_calendarPanel->SetDirectory(m_currentDirectory);
    }

    // Other panels don't need directory updates for basic functionality
}

void MainFrame::LoadSettings() {
    SettingsManager& settings = SettingsManager::Instance();
    
    // Restore window size and position
    int width, height, x, y;
    settings.GetWindowSize(width, height);
    settings.GetWindowPosition(x, y);
    
    SetSize(width, height);
    if (x != -1 && y != -1) {
        SetPosition(wxPoint(x, y));
    }
    
    // Restore last directory if it exists
    wxString lastDir = settings.GetLastDirectory();
    if (!lastDir.IsEmpty() && wxDirExists(lastDir)) {
        // After the frame is shown: loading a large or never-cached directory
        // takes a while, and the window (with its progress dialog) should be
        // visible meanwhile instead of nothing at all.
        CallAfter([this, lastDir]() { LoadDirectory(lastDir); });
    }
    
    // Restore view mode and granularity settings
    if (m_fileTreePanel) {
        // These will be applied when the panel is fully created
        // For now, we'll implement this after the file tree panel updates
    }
}

void MainFrame::SaveSettings() {
    SettingsManager& settings = SettingsManager::Instance();
    
    // Save window size and position
    wxSize size = GetSize();
    wxPoint pos = GetPosition();
    
    settings.SetWindowSize(size.GetWidth(), size.GetHeight());
    settings.SetWindowPosition(pos.x, pos.y);
    
    // Current directory is already saved in LoadDirectory()
    // View settings will be saved by panels when they change
}

void MainFrame::OnClose(wxCloseEvent& event) {
    SaveSettings();
    event.Skip(); // Continue with default close handling
}

void MainFrame::OnTreeSelection(wxCommandEvent& event) {
    wxString selectedPath = event.GetString();

    // Remember the selected folder as the default download target.
    if (!selectedPath.StartsWith("TIME:") && wxDirExists(selectedPath)) {
        m_selectedFolder = selectedPath;
    } else {
        m_selectedFolder.clear();
    }
    
    // Update activities panel to filter by selected path or time
    if (m_activitiesPanel) {
        if (selectedPath == m_currentDirectory) {
            // Root directory selected - clear all filters
            m_activitiesPanel->SetFilterPath("");
            m_activitiesPanel->ClearTimeFilter();
        } else if (selectedPath.StartsWith("TIME:")) {
            // Time hierarchy selection - parse and apply time filter
            wxString timeData = selectedPath.AfterFirst(':'); // Remove "TIME:" prefix
            wxArrayString parts = wxSplit(timeData, ',');

            // Parse time components: YEAR,MONTH,WEEK,DAY,HOUR
            int year = -1, month = -1, week = -1, day = -1, hour = -1;

            if (parts.size() >= 1 && !parts[0].IsEmpty()) {
                long val;
                if (parts[0].ToLong(&val)) year = val;
            }
            if (parts.size() >= 2 && !parts[1].IsEmpty()) {
                long val;
                if (parts[1].ToLong(&val)) month = val;
            }
            if (parts.size() >= 3 && !parts[2].IsEmpty()) {
                long val;
                if (parts[2].ToLong(&val)) week = val;
            }
            if (parts.size() >= 4 && !parts[3].IsEmpty()) {
                long val;
                if (parts[3].ToLong(&val)) day = val;
            }
            if (parts.size() >= 5 && !parts[4].IsEmpty()) {
                long val;
                if (parts[4].ToLong(&val)) hour = val;
            }

            // Apply time filter
            m_activitiesPanel->SetTimeFilter(year, month, week, day, hour);
        } else {
            // Subdirectory selected - filter to that path
            m_activitiesPanel->ClearTimeFilter();
            m_activitiesPanel->SetFilterPath(selectedPath);
        }
    }
}

void MainFrame::OnDownloadGarmin(wxCommandEvent& WXUNUSED(event)) {
    wxString folder = !m_selectedFolder.IsEmpty() ? m_selectedFolder : m_currentDirectory;
    if (folder.IsEmpty()) {
        folder = wxGetHomeDir();
    }
    if (RunGarminDownload(this, folder) && !m_currentDirectory.IsEmpty()) {
        LoadDirectory(m_currentDirectory);
    }
}

void MainFrame::OnPreviousActivity(wxCommandEvent& WXUNUSED(event)) {
    if (!m_activitiesPanel) return;

    // Get total number of items in list control (visual count)
    int listItemCount = m_activitiesPanel->GetListItemCount();
    if (listItemCount == 0) return;

    // Get current selection in list control
    int currentIndex = m_activitiesPanel->GetSelectedListIndex();

    int newIndex;
    if (currentIndex == -1) {
        // No selection, select the first item
        newIndex = 0;
    } else {
        // Go to next item, wrap around to first if at end
        newIndex = currentIndex + 1;
        if (newIndex >= listItemCount) {
            newIndex = 0;
        }
    }

    // Update selection in list control (triggers OnActivitySelected event)
    m_activitiesPanel->SetListSelection(newIndex);
}

void MainFrame::OnNextActivity(wxCommandEvent& WXUNUSED(event)) {
    if (!m_activitiesPanel) return;

    // Get total number of items in list control (visual count)
    int listItemCount = m_activitiesPanel->GetListItemCount();
    if (listItemCount == 0) return;

    // Get current selection in list control
    int currentIndex = m_activitiesPanel->GetSelectedListIndex();

    int newIndex;
    if (currentIndex == -1) {
        // No selection, select the first item
        newIndex = 0;
    } else {
        // Go to previous item, wrap around to last if at beginning
        newIndex = currentIndex - 1;
        if (newIndex < 0) {
            newIndex = listItemCount - 1;
        }
    }

    // Update selection in list control (triggers OnActivitySelected event)
    m_activitiesPanel->SetListSelection(newIndex);
}

void MainFrame::OnActivitySelected(wxCommandEvent& event) {
    // Get the selected file path from the event (relative path)
    wxString filePath = event.GetString();

    if (m_activityDetailsPanel && m_activitiesPanel) {
        ActivityDisplayData activityData;
        bool hasData = m_activitiesPanel->GetActivityDataByPath(filePath, activityData);

        if (hasData) {
            // Cache only the absolute path (no more relative path needed!)
            m_currentActivityPath = activityData.fullPath;

            // Notify the currently active tab
            std::string filePathStr = activityData.fullPath.ToStdString();
            NotifyTabActivation(m_currentTabIndex, filePathStr);

            m_prevButton->Enable(true);
            m_nextButton->Enable(true);
        } else {
            // Clear selection
            m_currentActivityPath.Clear();
            NotifyTabActivation(m_currentTabIndex, "");
            m_prevButton->Enable(false);
            m_nextButton->Enable(false);
        }
    }
}

void MainFrame::UpdateActivitySelection() {
    if (!m_activitiesPanel || !m_activityDetailsPanel) return;

    // Get activity data from the activities panel
    ActivityDisplayData activityData;
    bool hasData = m_activitiesPanel->GetActivityData(m_selectedActivityIndex, activityData);

    if (hasData) {
        // Update the selection in the activities list
        // NOTE: SetSelection will trigger OnActivitySelected event which calls NotifyTabActivation
        m_activitiesPanel->SetSelection(m_selectedActivityIndex);

        // DON'T call NotifyTabActivation here - SetSelection already triggers OnActivitySelected
        // which calls NotifyTabActivation. Calling it here causes double scanning!

        // Enable navigation buttons
        m_prevButton->Enable(true);
        m_nextButton->Enable(true);
    } else {
        // Clear selection
        m_selectedActivityIndex = -1;
        m_activityDetailsPanel->ClearSelection();

        // DON'T notify tab - no selection means no file to load
        // The ClearSelection already handles clearing the panel

        // Disable navigation buttons
        m_prevButton->Enable(false);
        m_nextButton->Enable(false);
    }
}

std::string MainFrame::GetCurrentActivityFilePath() const {
    // Simply return the cached activity path
    // The cache is updated by:
    // 1. OnActivitySelected (when clicking from Activities list or Calendar)
    // 2. OnTabChanged when switching to Activities tab (syncs with list selection)
    return m_currentActivityPath.ToStdString();
}

void MainFrame::NotifyTabActivation(int tabIndex, const std::string& activityFilePath) {
    // Get the panel at the specified tab index
    wxWindow* panel = m_notebook->GetPage(tabIndex);
    if (!panel) {
        return;
    }

    // Check if this panel implements IActivityPanel
    auto it = m_activityPanels.find(panel);
    if (it != m_activityPanels.end()) {
        it->second->OnTabActivated(activityFilePath);
    }
}

void MainFrame::OnTabChanged(wxBookCtrlEvent& event) {
    int newTabIndex = event.GetSelection();
    int oldTabIndex = m_currentTabIndex;

    // Skip if same tab (shouldn't happen, but be safe)
    if (newTabIndex == oldTabIndex) {
        event.Skip();
        return;
    }

    // Notify old tab it's being deactivated
    if (oldTabIndex >= 0 && oldTabIndex < m_notebook->GetPageCount()) {
        wxWindow* oldPanel = m_notebook->GetPage(oldTabIndex);
        auto it = m_activityPanels.find(oldPanel);
        if (it != m_activityPanels.end()) {
            it->second->OnTabDeactivated();
        }
    }

    // Update current tab index
    m_currentTabIndex = newTabIndex;

    // Special handling for Activities tab
    if (newTabIndex == TAB_ACTIVITIES && m_activitiesPanel) {
        // If there's a selection in Activities list, update the cached activity
        int selectedIndex = m_activitiesPanel->GetSelectedListIndex();
        
        if (selectedIndex >= 0) {
            wxString filePath = m_activitiesPanel->GetListItemPath(selectedIndex);
            
            if (!filePath.IsEmpty()) {
                ActivityDisplayData activityData;
                if (m_activitiesPanel->GetActivityDataByPath(filePath, activityData)) {
                    // Update cached activity to the selected one in the list
                    m_currentActivityPath = activityData.fullPath;
                }
            }
        }
    }

    // Special handling for Calendar tab
    if (newTabIndex == TAB_CALENDAR && m_calendarPanel && m_activitiesPanel) {
        // Navigate calendar to the relevant activity's month
        int listCount = m_activitiesPanel->GetListItemCount();
        if (listCount > 0) {
            int targetIndex = -1;

            // First check if there's a selected activity
            int selectedIndex = m_activitiesPanel->GetSelectedListIndex();
            if (selectedIndex >= 0) {
                targetIndex = selectedIndex;  // Use selected activity
            } else {
                targetIndex = 0;  // Use topmost visible activity
            }

            // Get file path from list control
            wxString filePath = m_activitiesPanel->GetListItemPath(targetIndex);
            if (!filePath.IsEmpty()) {
                ActivityDisplayData activityData;
                if (m_activitiesPanel->GetActivityDataByPath(filePath, activityData)) {
                    wxDateTime activityDate;
                    activityDate.Set(activityData.timestamp);
                    m_calendarPanel->NavigateToDate(activityDate);
                }
            }
        }
    }

    // Get current activity file path
    std::string activityFilePath = GetCurrentActivityFilePath();

    // Notify new tab it's being activated
    NotifyTabActivation(newTabIndex, activityFilePath);

    event.Skip();
}

MainFrame::~MainFrame() {
    // Manually remove all pages from the notebook before unique_ptr destructors run
    // This prevents the segfault that occurs when wxNotebook tries to delete already-destroyed panels
    if (m_notebook) {
        // Remove all pages without deleting them (the unique_ptr destructors will handle deletion)
        while (m_notebook->GetPageCount() > 0) {
            m_notebook->RemovePage(0);
        }
    }
}