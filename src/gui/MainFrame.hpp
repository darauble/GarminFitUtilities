#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/notebook.h>
#include <wx/splitter.h>
#include <memory>
#include <unordered_map>
#include "utils/SettingsManager.hpp"
#include "interfaces/IActivityPanel.hpp"

// Forward declarations for panels
class ActivitiesPanel;
class ActivityDetailsPanel;
class FileTreePanel;
class ProductEditorPanel;
class RawEditorPanel;
class PointsPanel;
class RenamePanel;
class MapPanel;
class CalendarPanel;
class SharePanel;

class MainFrame : public wxFrame {
public:
    MainFrame();
    virtual ~MainFrame();

    // Status bar helper methods (for child panels to update status)
    void SetOperationStatus(const wxString& text) { SetStatusText(text, 0); }
    void SetDirectoryStatus(const wxString& text) { SetStatusText(text, 1); }

private:
    enum {
        ID_Exit = wxID_EXIT,
        ID_About = wxID_ABOUT,
        ID_Open = wxID_OPEN,
        ID_Settings = 1001,
        ID_Refresh = 1002,
        ID_RebuildMetadata = 1003,
        ID_CompressDirectory = 1004,
        ID_TreeSelection = 2000,
        ID_PreviousActivity = 2001,
        ID_NextActivity = 2002,
        ID_ActivitySelected = 2003,
        ID_TabChanged = 2004,
        ID_DownloadGarmin = 2005
    };

    enum TabIndex {
        TAB_ACTIVITIES = 0,
        TAB_CALENDAR = 1,
        TAB_DETAILS = 2,
        TAB_MAP = 3,
        TAB_SHARE = 4,
        TAB_EDITOR = 5,
        TAB_RAW_EDITOR = 6,
        TAB_POINTS = 7,
        TAB_RENAME = 8
    };

    // Menu event handlers
    void OnExit(wxCommandEvent& event);
    void OnAbout(wxCommandEvent& event);
    void OnOpen(wxCommandEvent& event);
    void OnSettings(wxCommandEvent& event);
    void OnRefresh(wxCommandEvent& event);
    void OnRebuildMetadata(wxCommandEvent& event);
    void OnCompressDirectory(wxCommandEvent& event);
    void OnActivityFilesChanged(wxCommandEvent& event);
    void OnClose(wxCloseEvent& event);
    void OnTreeSelection(wxCommandEvent& event);
    void OnPreviousActivity(wxCommandEvent& event);
    void OnNextActivity(wxCommandEvent& event);
    void OnDownloadGarmin(wxCommandEvent& event);
    void OnActivitySelected(wxCommandEvent& event);
    void OnTabChanged(wxBookCtrlEvent& event);

    // Window layout
    void CreateMenuBar();
    void CreateStatusBar();
    void CreateMainLayout();

    // Main UI components
    wxNotebook* m_notebook;
    wxSplitterWindow* m_splitter;
    wxButton* m_prevButton;
    wxButton* m_nextButton;
    wxButton* m_downloadButton = nullptr;
    wxString m_selectedFolder;  // folder selected in the tree (download target)
    
    // Panels
    std::unique_ptr<ActivitiesPanel> m_activitiesPanel;
    std::unique_ptr<ActivityDetailsPanel> m_activityDetailsPanel;
    std::unique_ptr<FileTreePanel> m_fileTreePanel;
    std::unique_ptr<ProductEditorPanel> m_productEditorPanel;
    std::unique_ptr<RawEditorPanel> m_rawEditorPanel;
    std::unique_ptr<PointsPanel> m_pointsPanel;
    std::unique_ptr<RenamePanel> m_renamePanel;
    std::unique_ptr<MapPanel> m_mapPanel;
    std::unique_ptr<CalendarPanel> m_calendarPanel;
    std::unique_ptr<SharePanel> m_sharePanel;

    // Application state
    wxString m_currentDirectory;
    bool m_dataLoaded;
    int m_selectedActivityIndex; // -1 if no selection
    int m_currentTabIndex; // Currently active tab index
    wxString m_currentActivityPath; // Cached full path of currently viewed activity

    // Map of wxWindow* -> IActivityPanel* for panels that support tab activation
    std::unordered_map<wxWindow*, IActivityPanel*> m_activityPanels;
    
    // Internal methods
    void LoadDirectory(const wxString& path);
    void RefreshAllPanels();
    void LoadSettings();
    void SaveSettings();
    void UpdateActivitySelection();
    void NotifyTabActivation(int tabIndex, const std::string& activityFilePath);
    std::string GetCurrentActivityFilePath() const;

    wxDECLARE_EVENT_TABLE();
};