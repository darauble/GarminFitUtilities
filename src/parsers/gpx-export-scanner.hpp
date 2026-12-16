#pragma once

#include "binary-scanner.hpp"
#include <vector>
#include <string>
#include <cmath>
#include <cstdint>

namespace darauble {

struct GpxTrackPoint {
    double latitude;      // degrees
    double longitude;     // degrees
    double elevation;     // meters (NaN if missing)
    uint32_t timestamp;   // FIT timestamp (seconds since Dec 31, 1989)

    GpxTrackPoint()
        : latitude(0.0)
        , longitude(0.0)
        , elevation(std::numeric_limits<double>::quiet_NaN())
        , timestamp(0) {}

    bool hasElevation() const { return !std::isnan(elevation); }
};

struct GpxTrack {
    std::string name;              // Activity/session name
    std::string type;              // Sport name (from metadata)
    uint8_t sport;                 // FIT sport ID
    uint8_t subSport;              // FIT subsport ID
    uint32_t startTimestamp;       // FIT timestamp
    std::vector<GpxTrackPoint> points;

    GpxTrack()
        : sport(0)
        , subSport(0)
        , startTimestamp(0) {}
};

class GpxExportScanner : public BinaryScanner {
private:
    std::vector<GpxTrack> tracks;
    GpxTrack currentTrack;
    bool inSession;

public:
    GpxExportScanner(BinaryMapper& mapper);
    virtual ~GpxExportScanner() = default;

    virtual void reset() override;
    virtual void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;
    virtual void end() override;

    const std::vector<GpxTrack>& getTracks() const { return tracks; }
    bool hasValidData() const;
};

} // namespace darauble
