#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "binary-mapper.hpp"

namespace darauble {

// One point of the activity timeline (taken from the `record` messages).
// Values that are not available are NaN.
struct ShortenSample {
    double t;         // Seconds from the activity start
    double speed;     // m/s
    double distance;  // m
    double lat;       // degrees
    double lon;       // degrees
};

struct ShortenLap {
    double start;     // Seconds from the activity start
    double end;
};

// What the editor needs to know about the activity before shortening it.
struct ShortenInfo {
    uint32_t startTimestamp {0};   // Garmin (FIT) timestamp of the activity start
    double duration {0.0};         // Full length (total elapsed time), seconds
    bool hasGps {false};
    bool hasSpeed {false};
    std::vector<ShortenSample> samples;
    std::vector<ShortenLap> laps;
};

// Requested cut. Times are seconds from the activity start, the values are
// rounded to whole seconds (FIT timestamps have a one second resolution).
// An unset `start` keeps the beginning, an unset `end` (or one that is not
// before the end of the activity) keeps the end.
struct ShortenRange {
    std::optional<double> start;
    std::optional<double> end;
};

struct ShortenStats {
    double startSec {0.0};        // Selected window, seconds from the original start
    double endSec {0.0};
    double elapsed {0.0};         // New total elapsed time, s
    double timer {0.0};           // New total timer time, s
    double distance {0.0};        // New total distance, m (NaN if the file has no distances)
    double maxSpeed {0.0};        // m/s (NaN if unknown)
    size_t lapsOld {0}, lapsNew {0};
    size_t recordsOld {0}, recordsNew {0};
    size_t messagesOld {0}, messagesNew {0};
    size_t bytesOld {0}, bytesNew {0};
    // Things the editor could not recompute and therefore left as they were.
    std::vector<std::string> notes;
};

// Cuts the beginning and/or the end off a single-session activity FIT file.
//
// The new file is assembled from the original bytes: messages that are
// kept are copied verbatim (so unknown messages and developer fields survive),
// the summary messages (session, laps, activity, timer events, the final
// device_info block) are patched in place.
class ActivityShortener {
public:
    // Throws std::runtime_error if the file cannot be read or is not supported
    // (several sessions, compressed timestamps, no records, ...).
    explicit ActivityShortener(const std::filesystem::path& file);
    ~ActivityShortener();

    const ShortenInfo& info() const;

    // Build the shortened file. Returns the statistics of the result; if `out` is
    // given the file is written there, otherwise it is a dry run.
    // Throws std::runtime_error if the range is invalid.
    ShortenStats run(const ShortenRange& range, const std::optional<std::filesystem::path>& out = std::nullopt);

    // The bytes produced by the last successful run().
    const std::vector<uint8_t>& output() const;

    // "SS", "MM:SS" or "H:MM:SS", the seconds may have a fraction. Returns false for anything else.
    static bool parseTime(const std::string& text, double& seconds);
    // "M:SS", or "H:MM:SS" for an hour or more; a fraction is shown only if `withFraction`.
    static std::string formatTime(double seconds, bool withFraction = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace darauble
