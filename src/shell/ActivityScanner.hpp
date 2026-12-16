#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/ActivityDisplayData.hpp"

namespace garmin_shell {

// One scanned activity plus its on-disk location relative to the scan root.
struct ScannedActivity {
    darauble::core::ActivityDisplayData data;
    std::string relativeDir;  // directory relative to scan root ("" = root)
};

/**
 * Recursively scans a directory tree for *.fit files and builds display data for
 * each, using the shared .meta cache (fast path) with a SessionScanner rebuild +
 * cache write (preserving user name) when the cache is missing or stale. This is
 * the TUI counterpart of the GUI's ActivitiesPanel scan loop, using the same core
 * MetadataCache and ActivityDisplayBuilder so results and .meta files are identical.
 */
class ActivityScanner {
public:
    // Called before each file: (files done, total files, file name).
    using ScanProgressFn = std::function<void(size_t, size_t, const std::string&)>;

    // Scan `rootDir`. Returns activities sorted by timestamp descending (newest first).
    static std::vector<ScannedActivity> Scan(const std::string& rootDir,
                                             const ScanProgressFn& progress = {});

    // Rebuild a single activity's display data from the FIT file (used after edits).
    // Returns true and fills `out` on success.
    static bool ScanOne(const std::string& fitFullPath, darauble::core::ActivityDisplayData& out);
};

} // namespace garmin_shell
