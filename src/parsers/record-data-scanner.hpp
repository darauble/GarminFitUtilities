#pragma once
#include "binary-scanner.hpp"
#include "../utils/time-utils.hpp"
#include <cmath>
#include <vector>
#include <cstdint>
#include <ctime>
#include <fit.hpp>

namespace darauble {

struct RecordPoint {
    time_t timestamp;          // Unix timestamp (converted from Garmin timestamp)
    uint8_t heartRate;         // BPM (FIT_UINT8_INVALID if missing)
    int32_t altitude;          // meters * 5 + offset (enhanced), or FIT_SINT32_INVALID
    uint8_t cadence;           // spm/rpm (FIT_UINT8_INVALID if missing)
    int8_t temperature;        // Celsius (FIT_SINT8_INVALID if missing)
    uint32_t speed;            // m/s * 1000 (enhanced), or FIT_UINT32_INVALID
    int32_t positionLat;       // semicircles (for coordinate correlation)
    int32_t positionLong;      // semicircles (for coordinate correlation)
    double spo2 = NAN;         // % (record +spo2, field 133; Health Snapshot)
    double stress = NAN;       // 0-100 (current_stress, scale 100)
    double respiration = NAN;  // breaths/min (enhanced_respiration_rate, scale 100)

    RecordPoint()
        : timestamp(0)
        , heartRate(FIT_UINT8_INVALID)
        , altitude(FIT_SINT32_INVALID)
        , cadence(FIT_UINT8_INVALID)
        , temperature(FIT_SINT8_INVALID)
        , speed(FIT_UINT32_INVALID)
        , positionLat(FIT_SINT32_INVALID)
        , positionLong(FIT_SINT32_INVALID)
    {}

    // Helper methods to check if field is valid
    bool hasTimestamp() const { return timestamp != 0; }
    bool hasHeartRate() const { return heartRate != FIT_UINT8_INVALID; }
    bool hasAltitude() const { return altitude != FIT_SINT32_INVALID; }
    bool hasCadence() const { return cadence != FIT_UINT8_INVALID; }
    bool hasTemperature() const { return temperature != FIT_SINT8_INVALID; }
    bool hasSpeed() const { return speed != FIT_UINT32_INVALID; }
    bool hasPosition() const { return positionLat != FIT_SINT32_INVALID && positionLong != FIT_SINT32_INVALID; }
};

struct TimeSeriesData {
    std::vector<RecordPoint> points;
    time_t startTimestamp;     // First valid timestamp (Unix time)
    time_t endTimestamp;       // Last valid timestamp (Unix time)

    TimeSeriesData()
        : startTimestamp(0)
        , endTimestamp(0)
    {}

    bool hasData() const { return !points.empty(); }
    size_t size() const { return points.size(); }

    // Get min/max for each metric (excluding invalid values)
    void getHeartRateRange(uint8_t& min, uint8_t& max) const;
    void getAltitudeRange(int32_t& min, int32_t& max) const;
    void getCadenceRange(uint8_t& min, uint8_t& max) const;
    void getTemperatureRange(int8_t& min, int8_t& max) const;
    void getSpeedRange(uint32_t& min, uint32_t& max) const;
};

class RecordDataScanner : public BinaryScanner {
public:
    RecordDataScanner(BinaryMapper& mapper);
    virtual ~RecordDataScanner() = default;

    void reset() override;
    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;
    void end() override;

    const TimeSeriesData& getData() const { return m_data; }
    bool hasData() const { return m_data.hasData(); }

private:
    TimeSeriesData m_data;
};

} // namespace darauble
