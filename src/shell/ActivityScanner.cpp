#include "ActivityScanner.hpp"

#include <algorithm>
#include <filesystem>

#include "core/MetadataCache.hpp"
#include "core/ActivityDisplayBuilder.hpp"
#include "FitArchive.hpp"

#include "binary-mapper.hpp"
#include "session-scanner.hpp"

namespace fs = std::filesystem;

namespace garmin_shell {

static bool isFitFile(const fs::path& p) {
    return darauble::core::IsFitPath(p);  // *.fit and compressed *.fit.7z
}

bool ActivityScanner::ScanOne(const std::string& fitFullPath,
                              darauble::core::ActivityDisplayData& out) {
    using namespace darauble;
    try {
        BinaryMapper mapper(fitFullPath);
        SessionScanner scanner(fitFullPath, mapper, SessionScanMode::LIST);
        scanner.scan();
        if (!scanner.hasData()) {
            return false;
        }
        core::ActivityDisplayBuilder::PopulateFromScan(out, scanner.getData());
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<ScannedActivity> ActivityScanner::Scan(const std::string& rootDir,
                                                   const ScanProgressFn& progress) {
    using namespace darauble;
    std::vector<ScannedActivity> results;

    std::error_code ec;
    if (!fs::is_directory(rootDir, ec)) {
        return results;
    }

    fs::path root(rootDir);

    // List first, so the progress knows the total.
    std::vector<fs::directory_entry> entries;
    for (auto it = fs::recursive_directory_iterator(
             root, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        if (it->is_regular_file(ec) && isFitFile(it->path())) {
            entries.push_back(*it);
        }
    }

    for (size_t i = 0; i < entries.size(); ++i) {
        const fs::directory_entry& entry = entries[i];
        if (progress) {
            progress(i, entries.size(), entry.path().filename().string());
        }

        std::string fullPath = entry.path().string();

        core::ActivityDisplayData data;
        bool loaded = false;

        // Fast path: valid cache.
        if (core::MetadataCache::IsCacheValid(fullPath, /*stampCompressed=*/true)) {
            loaded = core::MetadataCache::LoadFromCache(fullPath, data);
        }

        // Slow path: (re)scan and refresh cache, preserving the user name.
        if (!loaded) {
            if (ScanOne(fullPath, data)) {
                core::MetadataCache::SaveToCache(fullPath, data, /*preserveName=*/true);
                // Re-load so a user-edited name in an existing .meta wins.
                core::ActivityDisplayData merged;
                if (core::MetadataCache::LoadFromCache(fullPath, merged)) {
                    data = merged;
                }
                loaded = true;
            }
        }

        if (!loaded) {
            continue;
        }

        data.fullPath = fullPath;
        fs::path rel = fs::relative(entry.path().parent_path(), root, ec);
        std::string relDir = (ec || rel == ".") ? "" : rel.string();
        data.filePath = relDir.empty() ? entry.path().filename().string()
                                       : (relDir + "/" + entry.path().filename().string());

        results.push_back(ScannedActivity{std::move(data), relDir});
    }

    std::sort(results.begin(), results.end(),
              [](const ScannedActivity& a, const ScannedActivity& b) {
                  return a.data.timestamp > b.data.timestamp;
              });

    return results;
}

} // namespace garmin_shell
