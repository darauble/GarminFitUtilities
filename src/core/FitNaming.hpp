#pragma once

#include <cstdint>
#include <ctime>
#include <string>

namespace darauble::core {

/**
 * FIT file naming by creation date — the shared logic behind the
 * `garmin-rename-files` utility and the Garmin Connect download.
 *
 * A FIT file is named after its `file_id.time_created`, in LOCAL time:
 * `YYYY-MM-DD-HH-MM-SS.fit`. When that name is taken, a two-digit suffix is
 * appended: `YYYY-MM-DD-HH-MM-SS-01.fit`, `-02`, ...
 */
struct FitFileId {
    bool found = false;      // file_id with a valid time_created was found
    uint8_t type = 0xFF;     // file_id.type (4 = activity)
    std::time_t created = 0; // file_id.time_created as a Unix timestamp
};

// Reads file_id from a FIT file. found=false on any error or missing file_id.
FitFileId ReadFitFileId(const std::string& fitPath);

// "YYYY-MM-DD-HH-MM-SS" in local time.
std::string DateBaseName(std::time_t created);

// DateBaseName + ("-NN" when suffix > 0) + ".fit".
std::string DateFileName(std::time_t created, int suffix = 0);

enum class RenameStatus {
    Renamed,       // renamed (and the .meta sidecar too, if present)
    AlreadyNamed,  // already has the date name
    NoFileId,      // no file_id / time_created
    NotActivity,   // file_id.type != activity
    TargetExists,  // another file already has the date name
    Error,         // filesystem error (message has details)
};

struct RenameResult {
    RenameStatus status = RenameStatus::Error;
    std::time_t created = 0;
    uint8_t type = 0xFF;
    std::string newPath;        // set for Renamed / TargetExists / AlreadyNamed
    std::string oldMetaPath;    // sidecar renamed, if any
    std::string newMetaPath;
    std::string message;
};

// Renames an activity FIT file (and its sidecar, `x.meta` or `x.fit.meta`) to
// the date name in the same directory. A compressed `x.fit.7z` keeps `.fit.7z`. Never overwrites an existing file.
RenameResult RenameFitToDate(const std::string& fitPath);

} // namespace darauble::core
