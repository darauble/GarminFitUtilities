#pragma once

#include <cstdint>
#include <ctime>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace darauble::connect {

// Pure planning logic of the Garmin Connect download (no network).

enum class DownloadMode { OnlyNewer, FullMonth };

struct LocalFit {
    std::string path;
    std::time_t created = 0;   // file_id.time_created (Unix)
    uintmax_t size = 0;
    uint16_t crc = 0;          // FIT file CRC (last 2 bytes, LE)
};

// FIT files directly in `dir` (one level, any name, ".fit" or compressed ".fit.7z"
// case-insensitive, hidden files skipped) with a readable file_id.time_created.
// For a ".fit.7z" size and crc describe the uncompressed FIT.
std::vector<LocalFit> ScanLocalFits(const std::string& dir);

// Newest time_created among `locals`; 0 if none.
std::time_t NewestCreated(const std::vector<LocalFit>& locals);

// Date range (YYYY-MM-DD, inclusive) to request for `year`/`month`.
// OnlyNewer starts at the local date of `newestLocal` (when it lies within the
// month); returns {"",""} when the month is entirely older than newestLocal.
std::pair<std::string, std::string> ComputeDateRange(int year, int month, DownloadMode mode,
                                                     std::time_t newestLocal);

enum class Match { New, Identical, Conflict };

struct Classification {
    Match match = Match::New;
    std::string identicalPath;              // Match::Identical
    std::vector<std::string> conflicting;   // Match::Conflict: locals with the same timestamp
};

// Same time_created + size + CRC -> Identical; same time_created otherwise -> Conflict.
Classification Classify(std::time_t created, uintmax_t size, uint16_t crc,
                        const std::vector<LocalFit>& locals);

// First free date name in `dir`: base.fit, base-01.fit, ... A name is free when
// neither the .fit nor its .meta exists and it is not in `reserved`.
std::string NextFreeName(const std::string& dir, std::time_t created,
                         const std::set<std::string>& reserved = {});

} // namespace darauble::connect
