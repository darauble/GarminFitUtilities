#include "SettingsManager.hpp"
#include "IniFile.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace darauble::core {

SettingsManager& SettingsManager::Instance() {
    static SettingsManager instance;
    return instance;
}

SettingsManager::SettingsManager() : m_path(DefaultPath()) {}

std::string SettingsManager::DefaultPath() {
    // wxFileConfig for application "garmin-disconnect" resolves to
    // ~/.garmin-disconnect on Linux (confirmed against the live file).
    const char* home = std::getenv("HOME");
    std::string base = home ? home : ".";
    return base + "/.garmin-disconnect";
}

void SettingsManager::SetString(const std::string& key, const std::string& value) {
    IniFile ini;
    ini.Load(m_path);          // preserve everything already on disk
    ini.SetString(key, value);
    ini.Save(m_path);          // write-through, like wxConfig::Flush()
}

std::string SettingsManager::GetString(const std::string& key, const std::string& defaultValue) const {
    IniFile ini;
    ini.Load(m_path);
    return ini.GetString(key, defaultValue);
}

void SettingsManager::SetInt(const std::string& key, int value) {
    IniFile ini;
    ini.Load(m_path);
    ini.SetLong(key, value);
    ini.Save(m_path);
}

int SettingsManager::GetInt(const std::string& key, int defaultValue) const {
    IniFile ini;
    ini.Load(m_path);
    return static_cast<int>(ini.GetLong(key, defaultValue));
}

void SettingsManager::DeleteKey(const std::string& key) {
    IniFile ini;
    ini.Load(m_path);
    ini.DeleteKey(key);
    ini.Save(m_path);
}

void SettingsManager::DeleteGroup(const std::string& group) {
    IniFile ini;
    ini.Load(m_path);
    ini.DeleteGroup(group);
    ini.Save(m_path);
}

void SettingsManager::SetLastDirectory(const std::string& path) {
    SetString("/Directory/LastOpened", path);
}

std::string SettingsManager::GetLastDirectory() const {
    return GetString("/Directory/LastOpened", "");
}

void SettingsManager::SetWindowSize(int width, int height) {
    IniFile ini;
    ini.Load(m_path);
    ini.SetLong("/Window/Width", width);
    ini.SetLong("/Window/Height", height);
    ini.Save(m_path);
}

void SettingsManager::GetWindowSize(int& width, int& height) const {
    IniFile ini;
    ini.Load(m_path);
    width = static_cast<int>(ini.GetLong("/Window/Width", 1200));
    height = static_cast<int>(ini.GetLong("/Window/Height", 800));
}

void SettingsManager::SetDataDirectory(const std::string& path) {
    // GUI stores the user-configured resource dir under the root key
    // "data_directory" (see DataDirectoryResolver::GetUserConfiguredPath).
    SetString("data_directory", path);
}

std::string SettingsManager::GetDataDirectory() const {
    return GetString("data_directory", "");
}

void SettingsManager::SetWeekStartDay(int day) {
    SetInt("/Calendar/WeekStartDay", day);
}

int SettingsManager::GetWeekStartDay() const {
    return GetInt("/Calendar/WeekStartDay", 1);
}

static const char* kPersonalApiKeyPath = "/PersonalAPI/ApiKey";

std::string SettingsManager::NormalizeApiKey(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if (!std::isspace(c)) out.push_back(static_cast<char>(c));
    }
    return out;
}

void SettingsManager::SetPersonalApiKey(const std::string& key) {
    const std::string normalized = NormalizeApiKey(key);
    IniFile ini;
    ini.Load(m_path);
    if (normalized.empty()) {
        ini.DeleteKey(kPersonalApiKeyPath);
    } else {
        ini.SetString(kPersonalApiKeyPath, normalized);
    }
    ini.Save(m_path);

    // The file now holds a secret: owner read/write only. Later write-through
    // saves truncate in place (std::ofstream trunc), which keeps this mode.
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::permissions(m_path, fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ec);
}

std::string SettingsManager::GetPersonalApiKey() const {
    return NormalizeApiKey(GetString(kPersonalApiKeyPath, ""));
}

} // namespace darauble::core
