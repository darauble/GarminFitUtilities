#pragma once

#include <string>

namespace darauble::core {

/**
 * Wx-free SettingsManager. Reads and writes the SAME on-disk file as the GUI's
 * wxConfig-based settings (~/.garmin-disconnect on Linux), in a wxFileConfig-
 * compatible INI dialect, so the settings file is fully reusable between the GUI
 * (garmin-disconnect) and the TUI (garmin-shell).
 *
 * To avoid clobbering settings the other program owns, every mutating call
 * reloads the file, applies the change, and writes it back, preserving unknown
 * keys/sections (see IniFile). This mirrors wxConfig's write-through behaviour
 * (each setter flushes).
 *
 * Keys use wxConfig path syntax, e.g. "/last_directory/gpx_export" or a root key
 * like "map_osm_file".
 */
class SettingsManager {
public:
    static SettingsManager& Instance();

    // Directory settings
    void SetLastDirectory(const std::string& path);
    std::string GetLastDirectory() const;

    // Window settings (kept for parity; TUI may ignore geometry)
    void SetWindowSize(int width, int height);
    void GetWindowSize(int& width, int& height) const;

    // Data directory (user-configured resource dir)
    void SetDataDirectory(const std::string& path);
    std::string GetDataDirectory() const;

    // Calendar settings (shared with GUI)
    void SetWeekStartDay(int day);   // 0=Sunday, 1=Monday
    int GetWeekStartDay() const;

    // Garmin Connect Personal API key ([PersonalAPI] ApiKey). The setter strips
    // all whitespace (a key pasted into a wrapped field may carry newlines), an
    // empty result deletes the key, and the settings file is chmod'ed to 0600
    // because it now holds a secret.
    void SetPersonalApiKey(const std::string& key);
    std::string GetPersonalApiKey() const;
    static std::string NormalizeApiKey(const std::string& raw);

    // Generic settings
    void SetInt(const std::string& key, int value);
    int GetInt(const std::string& key, int defaultValue = 0) const;
    void SetString(const std::string& key, const std::string& value);
    std::string GetString(const std::string& key, const std::string& defaultValue = "") const;
    void DeleteKey(const std::string& key);
    void DeleteGroup(const std::string& group);

    // Absolute path of the settings file being used.
    const std::string& FilePath() const { return m_path; }

    // Test seam: override the settings file path (defaults to ~/.garmin-disconnect).
    void SetFilePathForTesting(const std::string& path) { m_path = path; }

private:
    SettingsManager();
    SettingsManager(const SettingsManager&) = delete;
    SettingsManager& operator=(const SettingsManager&) = delete;

    static std::string DefaultPath();

    std::string m_path;
};

} // namespace darauble::core
