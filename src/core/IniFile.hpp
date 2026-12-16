#pragma once

#include <map>
#include <string>
#include <vector>

namespace darauble::core {

/**
 * IniFile is a minimal, wxConfig-compatible INI reader/writer.
 *
 * It matches the on-disk dialect that wxWidgets' wxFileConfig produces on Linux
 * for the "garmin-disconnect" application (stored at ~/.garmin-disconnect):
 *
 *   - Root-level keys (no section) appear before the first [section] header.
 *   - Sections use "[Group]" and nested groups use "[Group/Subgroup]".
 *   - Entries are "key=value" (no spaces around '=' by default, but spaces are
 *     tolerated on read).
 *   - Values are stored verbatim (no quoting), UTF-8, with Unix (\n) newlines.
 *
 * wxConfig uses path-style keys like "/last_directory/gpx_export" which map to
 * section "last_directory", key "gpx_export". Root keys like "map_osm_file"
 * (leading '/', no further separator) map to the root (empty) section.
 *
 * Crucially, the whole file is preserved on a round-trip: keys and sections that
 * this application does not understand (e.g. FavoriteProducts written by the GUI)
 * are retained so the GUI and the TUI can share one settings file without
 * clobbering each other's data. Section and key insertion order is preserved.
 */
class IniFile {
public:
    IniFile() = default;

    // Load from a file. Missing file is not an error (empty config).
    bool Load(const std::string& path);

    // Save to a file, preserving section/key order. Uses Unix newlines and UTF-8.
    bool Save(const std::string& path) const;

    // wxConfig-style access. Path form "/Section/Key" or "/RootKey".
    // Section-less keys use the empty section.
    bool HasKey(const std::string& path) const;
    std::string GetString(const std::string& path, const std::string& def = "") const;
    long GetLong(const std::string& path, long def = 0) const;
    bool GetBool(const std::string& path, bool def = false) const;

    void SetString(const std::string& path, const std::string& value);
    void SetLong(const std::string& path, long value);
    void SetBool(const std::string& path, bool value);
    void DeleteKey(const std::string& path);
    // Remove a section and all its nested sections ("/A" removes [A] and [A/...]),
    // like wxConfig::DeleteGroup.
    void DeleteGroup(const std::string& path);

private:
    // A section is an ordered list of key/value entries.
    struct Section {
        std::string name;                                  // "" for root
        std::vector<std::pair<std::string, std::string>> entries;

        std::vector<std::pair<std::string, std::string>>::iterator find(const std::string& key);
        std::vector<std::pair<std::string, std::string>>::const_iterator find(const std::string& key) const;
    };

    std::vector<Section> m_sections;  // ordered; m_sections[0] may be root ("")

    // Split "/Section/Key" -> {"Section", "Key"}; "/RootKey" -> {"", "RootKey"}.
    static void SplitPath(const std::string& path, std::string& section, std::string& key);

    Section* FindSection(const std::string& name);
    const Section* FindSection(const std::string& name) const;
    Section& EnsureSection(const std::string& name);

    static std::string Trim(const std::string& s);
};

} // namespace darauble::core
