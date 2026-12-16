#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

// NOTE: This class is now a thin wxString adapter over darauble::core::SettingsManager
// (see SettingsManager.cpp). It intentionally holds no wxConfig; the GUI and the TUI
// share one wx-free settings backend and one on-disk file.
class SettingsManager {
public:
    static SettingsManager& Instance();
    
    // Directory settings
    void SetLastDirectory(const wxString& path);
    wxString GetLastDirectory() const;
    
    // Window settings
    void SetWindowPosition(int x, int y);
    void GetWindowPosition(int& x, int& y) const;
    void SetWindowSize(int width, int height);
    void GetWindowSize(int& width, int& height) const;
    
    // View settings
    void SetLastViewMode(int mode);
    int GetLastViewMode() const;
    void SetLastTimeGranularity(int granularity);
    int GetLastTimeGranularity() const;

    // Data directory settings
    void SetDataDirectory(const wxString& path);
    wxString GetDataDirectory() const;

    // Calendar settings
    void SetWeekStartDay(int day);  // 0=Sunday, 1=Monday
    int GetWeekStartDay() const;
    void SetLastCalendarMonth(int year, int month);
    void GetLastCalendarMonth(int& year, int& month) const;
    void SetShowWeeklySummaries(bool show);
    bool GetShowWeeklySummaries() const;

    // Garmin Connect Personal API key (delegates to core: whitespace stripped,
    // settings file chmod 0600)
    void SetPersonalApiKey(const wxString& key);
    wxString GetPersonalApiKey() const;

    // Download from Garmin Connect: "Remember this folder" flag and the folder
    void SetDownloadRememberFolder(bool remember);
    bool GetDownloadRememberFolder() const;
    void SetDownloadFolder(const wxString& path);
    wxString GetDownloadFolder() const;

    // Generic settings methods
    void SetInt(const wxString& key, int value);
    int GetInt(const wxString& key, int defaultValue = 0) const;
    void SetString(const wxString& key, const wxString& value);
    wxString GetString(const wxString& key, const wxString& defaultValue = wxEmptyString) const;
    void DeleteKey(const wxString& key);
    
private:
    SettingsManager();
    ~SettingsManager();
    SettingsManager(const SettingsManager&) = delete;
    SettingsManager& operator=(const SettingsManager&) = delete;
};