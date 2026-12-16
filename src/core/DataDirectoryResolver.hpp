#pragma once

#include <string>
#include <vector>

namespace darauble::core {

/**
 * Wx-free data directory resolver. Mirrors the GUI's DataDirectoryResolver
 * priority order so both binaries locate data/sports-metadata.json et al.
 *
 * Priority:
 *   1. User-configured "data_directory" from settings.
 *   2. Standard system locations
 *      - Linux: /usr/share/garmin-disconnect/data, /usr/local/share/...
 *      - Windows: %PROGRAMDATA%/garmin-disconnect/data
 *   3. Development fallbacks relative to the executable (../data, ./data) and CWD.
 *
 * A directory is considered valid when it contains the marker file "osmconf.ini"
 * (same marker the GUI uses).
 */
class DataDirectoryResolver {
public:
    static std::string GetDataDirectory();
    static std::string FindDataFile(const std::string& relativePath);
    static std::vector<std::string> GetSearchPaths();

    // Test seam: point the resolver at an explicit executable path.
    static void SetExecutablePathForTesting(const std::string& path);

private:
    static bool IsValidDataDirectory(const std::string& path);
    static std::string GetUserConfiguredPath();
    static std::string ExecutableDir();
};

} // namespace darauble::core
