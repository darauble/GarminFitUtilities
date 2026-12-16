#include "SettingsManager.hpp"
#include "../../core/SettingsManager.hpp"
#include <wx/datetime.h>

// The GUI SettingsManager is now a thin wxString<->std::string adapter over the
// wx-free core::SettingsManager, so the GUI and the TUI (garmin-shell) share a
// single implementation and a single on-disk file (~/.garmin-disconnect) in the
// exact wxConfig-compatible format. Unknown keys are preserved by core.

static darauble::core::SettingsManager& Core() {
    return darauble::core::SettingsManager::Instance();
}

SettingsManager& SettingsManager::Instance() {
    static SettingsManager instance;
    return instance;
}

SettingsManager::SettingsManager() = default;
SettingsManager::~SettingsManager() = default;

void SettingsManager::SetLastDirectory(const wxString& path) {
    Core().SetLastDirectory(path.ToStdString(wxConvUTF8));
}

wxString SettingsManager::GetLastDirectory() const {
    return wxString::FromUTF8(Core().GetLastDirectory());
}

void SettingsManager::SetWindowPosition(int x, int y) {
    Core().SetInt("/Window/X", x);
    Core().SetInt("/Window/Y", y);
}

void SettingsManager::GetWindowPosition(int& x, int& y) const {
    x = Core().GetInt("/Window/X", -1);
    y = Core().GetInt("/Window/Y", -1);
}

void SettingsManager::SetWindowSize(int width, int height) {
    Core().SetWindowSize(width, height);
}

void SettingsManager::GetWindowSize(int& width, int& height) const {
    Core().GetWindowSize(width, height);
}

void SettingsManager::SetLastViewMode(int mode) {
    Core().SetInt("/View/Mode", mode);
}

int SettingsManager::GetLastViewMode() const {
    return Core().GetInt("/View/Mode", 0);
}

void SettingsManager::SetLastTimeGranularity(int granularity) {
    Core().SetInt("/View/TimeGranularity", granularity);
}

int SettingsManager::GetLastTimeGranularity() const {
    return Core().GetInt("/View/TimeGranularity", 2);
}

void SettingsManager::SetDataDirectory(const wxString& path) {
    Core().SetString("/DataDirectory/Path", path.ToStdString(wxConvUTF8));
}

wxString SettingsManager::GetDataDirectory() const {
    return wxString::FromUTF8(Core().GetString("/DataDirectory/Path", ""));
}

void SettingsManager::SetWeekStartDay(int day) {
    Core().SetWeekStartDay(day);
}

int SettingsManager::GetWeekStartDay() const {
    return Core().GetWeekStartDay();
}

void SettingsManager::SetLastCalendarMonth(int year, int month) {
    Core().SetInt("/Calendar/LastYear", year);
    Core().SetInt("/Calendar/LastMonth", month);
}

void SettingsManager::GetLastCalendarMonth(int& year, int& month) const {
    wxDateTime now = wxDateTime::Now();
    year = Core().GetInt("/Calendar/LastYear", now.GetYear());
    month = Core().GetInt("/Calendar/LastMonth", now.GetMonth() + 1);
}

void SettingsManager::SetShowWeeklySummaries(bool show) {
    Core().SetInt("/Calendar/ShowWeeklySummaries", show ? 1 : 0);
}

bool SettingsManager::GetShowWeeklySummaries() const {
    return Core().GetInt("/Calendar/ShowWeeklySummaries", 1) != 0;
}

void SettingsManager::SetInt(const wxString& key, int value) {
    Core().SetInt(key.ToStdString(wxConvUTF8), value);
}

int SettingsManager::GetInt(const wxString& key, int defaultValue) const {
    return Core().GetInt(key.ToStdString(wxConvUTF8), defaultValue);
}

void SettingsManager::SetString(const wxString& key, const wxString& value) {
    Core().SetString(key.ToStdString(wxConvUTF8), value.ToStdString(wxConvUTF8));
}

wxString SettingsManager::GetString(const wxString& key, const wxString& defaultValue) const {
    return wxString::FromUTF8(
        Core().GetString(key.ToStdString(wxConvUTF8), defaultValue.ToStdString(wxConvUTF8)));
}

void SettingsManager::DeleteKey(const wxString& key) {
    Core().DeleteKey(key.ToStdString(wxConvUTF8));
}

void SettingsManager::SetPersonalApiKey(const wxString& key) {
    Core().SetPersonalApiKey(key.ToStdString(wxConvUTF8));
}

wxString SettingsManager::GetPersonalApiKey() const {
    return wxString::FromUTF8(Core().GetPersonalApiKey());
}

void SettingsManager::SetDownloadRememberFolder(bool remember) {
    Core().SetInt("/Download/RememberFolder", remember ? 1 : 0);
}

bool SettingsManager::GetDownloadRememberFolder() const {
    return Core().GetInt("/Download/RememberFolder", 0) != 0;
}

void SettingsManager::SetDownloadFolder(const wxString& path) {
    Core().SetString("/Download/Folder", path.ToStdString(wxConvUTF8));
}

wxString SettingsManager::GetDownloadFolder() const {
    return wxString::FromUTF8(Core().GetString("/Download/Folder", ""));
}
