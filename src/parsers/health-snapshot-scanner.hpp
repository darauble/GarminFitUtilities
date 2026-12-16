#pragma once

#include <cmath>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include "binary-scanner.hpp"

namespace darauble {

/**
 * Health Snapshot (sport 60): a 2-minute measurement of heart rate, HRV, Pulse Ox,
 * stress and respiration. The summary comes from the session message, the series
 * from the one-second records:
 *
 *   session  16/17 avg/max_heart_rate, 194 avg_spo2, 227/228 +min/+max_spo2,
 *            195 avg_stress, 201 +max_stress, 197 sdrr_hrv, 198 rmssd_hrv,
 *            169/180/170 enhanced_avg/min/max_respiration_rate (scale 100)
 *   record   3 heart_rate, 133 +spo2, 116 current_stress (scale 100),
 *            108 enhanced_respiration_rate (scale 100)
 *
 * Values that the session does not hold (minimum heart rate, minimum stress, and any
 * missing summary value) are computed from the records. Absent values are NaN.
 */
struct HealthSnapshotSample {
    double seconds = 0;    // from the first record
    double heartRate = NAN;    // bpm
    double spo2 = NAN;         // %
    double stress = NAN;       // 0-100
    double respiration = NAN;  // breaths/min
};

struct HealthSnapshotStat {
    double avg = NAN;
    double min = NAN;
    double max = NAN;
    bool valid() const { return !std::isnan(avg); }
};

struct HealthSnapshotData {
    time_t startTime = 0;          // Unix time
    double duration = 0;           // seconds (session total_elapsed_time)

    HealthSnapshotStat heartRate;  // bpm
    HealthSnapshotStat spo2;       // %
    HealthSnapshotStat stress;     // 0-100
    HealthSnapshotStat respiration;// breaths/min
    double rmssd = NAN;            // ms
    double sdrr = NAN;             // ms

    std::vector<HealthSnapshotSample> samples;

    bool hasSeries(double HealthSnapshotSample::*member) const;
    std::vector<double> series(double HealthSnapshotSample::*member) const;
};

// Garmin's stress level bands: Rest 0-25, Low 26-50, Medium 51-75, High 76-100.
std::string StressLevelName(double stress);

class HealthSnapshotScanner : public BinaryScanner {
public:
    explicit HealthSnapshotScanner(BinaryMapper& mapper);

    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;
    void end() override;

    // True when the file has a session with sport 60 (Health Snapshot).
    bool isSnapshot() const { return m_isSnapshot; }
    const HealthSnapshotData& getData() const { return m_data; }

private:
    void readSession(const FitDefinitionMessage& d, const FitDataMessage& m);
    void readRecord(const FitDefinitionMessage& d, const FitDataMessage& m);

    HealthSnapshotData m_data;
    bool m_isSnapshot {false};
    uint32_t m_firstTimestamp {0};
};

} // namespace darauble
