#pragma once

#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace darauble {

// A position in degrees. NaN means "no position".
struct GeoPoint {
    double lat {NAN};
    double lon {NAN};

    bool valid() const { return !std::isnan(lat) && !std::isnan(lon); }
};

namespace geo {

// A rigid rotation of the globe that takes `from` to `to` and keeps the north
// direction at `from` pointing north at `to`.
//
// Distances and angles are preserved exactly (it is a rotation of the sphere), so a
// track keeps its shape and its size wherever it is moved: a 1 km square near the
// North Cape stays a 1 km square on the equator. Simply adding the latitude and
// longitude differences would stretch the track east-west by cos(old lat)/cos(new lat)
// (more than 2.5 times for 68 degrees north -> the equator).
class SphereMove {
public:
    SphereMove(const GeoPoint& from, const GeoPoint& to);
    GeoPoint apply(const GeoPoint& p) const;

private:
    double r[3][3] {};
};

// Great-circle distance in meters.
double distance(const GeoPoint& a, const GeoPoint& b);

// Initial bearing from a to b, degrees 0..360 (0 = north, 90 = east).
double bearing(const GeoPoint& a, const GeoPoint& b);

// Parse one coordinate: "54.6872", "-33.9", "54.6872N", "25.28 E", decimal comma allowed.
// N/S are accepted only for a latitude, E/W only for a longitude. Checks the range.
bool parseCoordinate(const std::string& text, bool latitude, double& value);

// Parse "lat, lon", "lat lon", "lat;lon", "54.68N 25.27E", "54,68 25,27" (decimal commas
// when separated by spaces). Checks the ranges.
bool parseLatLon(const std::string& text, GeoPoint& point);

// "54.687200, 25.279700"
std::string formatLatLon(const GeoPoint& point, int decimals = 6);

} // namespace geo

struct TrackReplaceOptions {
    // Update only the session's start and end positions (records are left as they are).
    bool sessionOnly {false};
    // Interpolate between the GPX points by distance (every record gets its own point);
    // otherwise each record gets the next GPX point at or after its distance.
    bool advanced {false};
    // Move the source track (the GPX track, or the activity's own track if there is no
    // GPX) so that it starts here; see geo::SphereMove.
    std::optional<GeoPoint> moveTo;
};

struct TrackReplaceStats {
    size_t records {0};             // records whose coordinates were written
    size_t sourcePoints {0};        // points of the source track
    double sourceDistance {0.0};    // length of the source track, m
    double fitDistance {NAN};       // distance of the activity (last record), m
    size_t sessions {0};            // sessions updated
    size_t laps {0};                // laps updated
    GeoPoint start, end;            // new start and end of the (first) session
    std::vector<std::string> notes;
};

// Replaces the GPS track of an activity with a GPX track and/or moves it to another
// place on the globe. Front-end for `garmin-edit replace gpx`, the GUI and the TUI.
//
// The file is patched in place (in memory): only position fields are written, so the
// structure, unknown messages and developer fields stay as they are.
//
// Records: positions (the distance along the source track follows the record's
// `distance`; without distances the records are spread along the track by time).
// Sessions and laps: start/end positions and the bounding box (nec/swc) are recalculated
// from the new record positions in their time window, where those fields exist.
// In session-only mode only the session start/end are set (to the ends of the source).
class TrackReplacer {
public:
    // Throws std::runtime_error if the file cannot be read or parsed.
    explicit TrackReplacer(const std::filesystem::path& file);
    ~TrackReplacer();

    // Valid record positions of the activity, in file order.
    const std::vector<GeoPoint>& track() const;
    // Number of records that have position fields (valid or not).
    size_t recordCount() const;
    // Total distance from the records, m (NaN if the records have no distance).
    double distance() const;
    // Start of the session (first valid record position if the session has none).
    GeoPoint start() const;

    // Read the track points of a GPX file. Throws if it cannot be read or has fewer than
    // two points.
    static std::vector<GeoPoint> readGpx(const std::filesystem::path& file);
    // Length of a track, m.
    static double trackLength(const std::vector<GeoPoint>& points);

    // Build the new file: `gpx` may be null (then `options.moveTo` is required and the
    // activity's own track is moved). Writes to `out` if given, otherwise a dry run.
    // Throws std::runtime_error when there is nothing to do or it cannot be done.
    TrackReplaceStats run(const std::vector<GeoPoint>* gpx, const TrackReplaceOptions& options,
                          const std::optional<std::filesystem::path>& out = std::nullopt);

    // Valid record positions produced by the last run() (in session-only mode: unchanged).
    const std::vector<GeoPoint>& resultTrack() const;
    // The source track of the last run(), after the move.
    const std::vector<GeoPoint>& sourceTrack() const;
    // The bytes produced by the last run().
    const std::vector<uint8_t>& output() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace darauble
