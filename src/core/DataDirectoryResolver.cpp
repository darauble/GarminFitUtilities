#include "DataDirectoryResolver.hpp"
#include "SettingsManager.hpp"

#include <cstdlib>
#include <filesystem>

#if defined(__linux__)
#include <unistd.h>
#include <limits.h>
#endif

namespace fs = std::filesystem;

namespace darauble::core {

static std::string g_execPathOverride;

void DataDirectoryResolver::SetExecutablePathForTesting(const std::string& path) {
    g_execPathOverride = path;
}

std::string DataDirectoryResolver::ExecutableDir() {
    if (!g_execPathOverride.empty()) {
        return fs::path(g_execPathOverride).parent_path().string();
    }
#if defined(__linux__)
    char buf[PATH_MAX];
    ssize_t len = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return fs::path(buf).parent_path().string();
    }
#endif
    return fs::current_path().string();
}

std::string DataDirectoryResolver::GetUserConfiguredPath() {
    std::string configPath = SettingsManager::Instance().GetDataDirectory();
    if (!configPath.empty() && fs::is_directory(configPath)) {
        return configPath;
    }
    return "";
}

std::vector<std::string> DataDirectoryResolver::GetSearchPaths() {
    std::vector<std::string> paths;

    std::string userPath = GetUserConfiguredPath();
    if (!userPath.empty()) {
        paths.push_back(userPath);
    }

#if defined(_WIN32)
    if (const char* programData = std::getenv("PROGRAMDATA")) {
        paths.push_back(std::string(programData) + "\\garmin-disconnect\\data");
    }
#else
    paths.push_back("/usr/share/garmin-disconnect/data");
    paths.push_back("/usr/local/share/garmin-disconnect/data");
    if (const char* home = std::getenv("HOME")) {
        paths.push_back(std::string(home) + "/.local/share/garmin-disconnect/data");
    }
#endif

    // Development fallbacks relative to the executable.
    std::string execDir = ExecutableDir();
    if (!execDir.empty()) {
        paths.push_back((fs::path(execDir) / ".." / "data").lexically_normal().string());
        paths.push_back((fs::path(execDir) / "data").string());
        // build/ layout: exe in build/, data in ../data (project root).
        paths.push_back((fs::path(execDir) / ".." / ".." / "data").lexically_normal().string());
    }

    // Current working directory fallback.
    paths.push_back((fs::current_path() / "data").string());

    return paths;
}

bool DataDirectoryResolver::IsValidDataDirectory(const std::string& path) {
    if (path.empty() || !fs::is_directory(path)) {
        return false;
    }
    return fs::exists(fs::path(path) / "osmconf.ini");
}

std::string DataDirectoryResolver::GetDataDirectory() {
    for (const auto& path : GetSearchPaths()) {
        if (IsValidDataDirectory(path)) {
            return path;
        }
    }
    return "";
}

std::string DataDirectoryResolver::FindDataFile(const std::string& relativePath) {
    std::string dataDir = GetDataDirectory();
    if (dataDir.empty()) {
        return "";
    }
    fs::path full = fs::path(dataDir) / relativePath;
    if (fs::exists(full)) {
        return full.string();
    }
    return "";
}

} // namespace darauble::core
