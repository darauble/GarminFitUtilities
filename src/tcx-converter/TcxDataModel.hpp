#pragma once

#include <string>
#include <vector>
#include <optional>
#include <ctime>
#include <cstdint>

namespace tcx {

struct Trackpoint {
    time_t timestamp;
    std::optional<double> latitude;       // degrees
    std::optional<double> longitude;      // degrees
    std::optional<double> altitude;       // meters
    std::optional<double> distance;       // meters (cumulative)
    std::optional<uint8_t> heartRate;     // bpm
    std::optional<double> speed;          // m/s (from TPX extension)
    std::optional<uint8_t> cadence;       // rpm/spm (from TPX extension)
    std::optional<uint16_t> power;        // watts (from TPX extension)
};

struct Lap {
    time_t startTime;
    double totalTimeSeconds;
    std::optional<double> distanceMeters;
    std::optional<double> maximumSpeed;
    std::optional<uint16_t> calories;
    std::optional<uint8_t> avgHeartRate;
    std::optional<uint8_t> maxHeartRate;
    std::optional<uint8_t> avgCadence;      // from LX extension
    std::optional<uint8_t> maxCadence;      // from LX extension
    std::optional<uint16_t> avgPower;       // from LX extension
    std::optional<uint16_t> maxPower;       // from LX extension
    std::optional<double> avgSpeed;         // from LX extension
    std::string intensity;                  // "Active" or "Resting"
    std::string triggerMethod;
    std::vector<Trackpoint> trackpoints;
};

struct Creator {
    std::string name;               // "Enduro 3"
    uint32_t unitId;                // 3509228688
    uint16_t productId;             // 4575
    uint16_t versionMajor;          // 20
    uint16_t versionMinor;          // 29
    uint16_t buildMajor;            // 0
    uint16_t buildMinor;            // 0
};

struct Activity {
    std::string sport;              // "Running", "Biking", "Other"
    time_t activityId;              // ISO 8601 timestamp
    std::vector<Lap> laps;
    std::optional<Creator> creator;

    // User-specified overrides (from command line)
    std::optional<uint8_t> sportOverride;
    std::optional<uint8_t> subsportOverride;
};

} // namespace tcx
