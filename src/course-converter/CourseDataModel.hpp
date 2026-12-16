#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>

namespace darauble {

// Activity types from Locus GPX extensions
enum class ActivityType {
    NO_ACTIVITY,
    HIKING,
    WALKING,
    RUNNING,
    CYCLING
};

// Track point with position, elevation, and optional timestamp
struct TrackPoint {
    double latitude;   // degrees
    double longitude;  // degrees
    double elevation;  // meters
    std::optional<uint32_t> timestamp;  // FIT timestamp (seconds since UTC 00:00 Dec 31 1989)

    // Calculated fields (filled by CourseCalculator)
    double distance;   // cumulative distance in meters
    double speed;      // speed in m/s

    double totalAscent;   // cumulative ascent in meters
    double totalDescent;  // cumulative descent in meters
};

// Waypoint with position, name, and navigation action
struct Waypoint {
    double latitude;   // degrees
    double longitude;  // degrees
    std::string name;
    std::string locusAction;  // left, right, sharp_left, etc.

    // Navigation insertion tracking
    int insertAfterIndex;  // Track point index after which to insert this waypoint (-1 = not assigned)
    double distanceAtPoint;  // Distance along course where waypoint occurs

    Waypoint() : latitude(0), longitude(0), insertAfterIndex(-1), distanceAtPoint(0) {}
};

// Lap information
struct Lap {
    int startIndex;  // Track point index where lap starts
    int endIndex;    // Track point index where lap ends
    double distance; // Lap distance in meters
    uint32_t startTime;  // FIT timestamp
    uint32_t endTime;    // FIT timestamp

    double totalAscent;   // cumulative ascent in meters
    double totalDescent;  // cumulative descent in meters
};

// Complete course data parsed from GPX
struct CourseData {
    std::string courseName;
    ActivityType activityType;
    std::vector<TrackPoint> trackPoints;
    std::vector<Waypoint> waypoints;
    std::vector<Lap> laps;

    CourseData() : activityType(ActivityType::NO_ACTIVITY) {}
};

// Options for course generation
struct CourseOptions {
    double lapDistanceMeters;  // 0 = single lap for entire course
    double speedKmh;           // 0 = use default speed for activity type
    bool useGpxTimestamps;     // true = use GPX timestamps, false = calculate from speed

    CourseOptions() : lapDistanceMeters(0), speedKmh(0), useGpxTimestamps(false) {}
};

} // namespace darauble
