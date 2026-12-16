
#include <algorithm>

#include "directory-scanner.hpp"


namespace darauble {

static std::string to_lowercase(const std::string& str) {
    std::string lower;

    std::transform(str.begin(), str.end(), std::back_inserter(lower), [](unsigned char c) {
        return std::tolower(c);
    });

    return lower;
}

// A filter entry is a lower-case file name suffix, so ".fit.7z" works too.
static bool matches(const std::vector<std::string>& filter, const fs::path& p) {
    if (filter.empty()) return true;
    const std::string name = to_lowercase(p.filename().string());
    for (const auto& suffix : filter) {
        if (name.size() >= suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return true;
        }
    }
    return false;
}

void DirectoryScanner::scan(const fs::path& directory) {
    if (fs::is_regular_file(directory)) {
        if (matches(filter, directory)) {
            handler.handle(directory);
        }
    } else if (fs::is_directory(directory)) {
        for (const auto& entry : fs::recursive_directory_iterator(directory)) {
            if (entry.is_regular_file()) {
                if (matches(filter, entry.path())) {
                    handler.handle(entry.path());
                }
            }
        }
    } else {
        throw std::runtime_error("Not a file or directory: " + directory.string());
    }
}

} // namespace darauble
