#include "DetailsBuilder.hpp"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <sstream>

#include "ActivityDisplayBuilder.hpp"

#include "binary-mapper.hpp"
#include "fit_profile_ext.hpp"
#include "health-snapshot-scanner.hpp"
#include "session-scanner.hpp"

namespace darauble::core {

static std::string fmtInt(const char* suffix, long v) {
    return std::to_string(v) + suffix;
}

// "16.8", or "17" for whole numbers.
static std::string fmtNum(double v) {
    char b[32];
    if (std::fabs(v - std::round(v)) < 0.05) {
        std::snprintf(b, sizeof(b), "%.0f", v);
    } else {
        std::snprintf(b, sizeof(b), "%.1f", v);
    }
    return b;
}

static std::string fmtRange(const darauble::HealthSnapshotStat& s, const std::string& unit) {
    if (std::isnan(s.min) || std::isnan(s.max)) return "";
    return fmtNum(s.min) + "-" + fmtNum(s.max) + unit;
}

static DetailsSection BuildDevices(const darauble::ActivityData& activityData) {
    DetailsSection devices;
    devices.title = "Devices";
    if (activityData.productId != FIT_UINT16_INVALID) {
        devices.rows.emplace_back("Product:",
            ActivityDisplayBuilder::GetProductDisplayString(activityData.productId));
    } else {
        devices.rows.emplace_back("Product:", "--");
    }
    if (activityData.serialNumber != FIT_UINT32Z_INVALID) {
        devices.rows.emplace_back("Serial:", std::to_string(activityData.serialNumber));
    } else {
        devices.rows.emplace_back("Serial:", "--");
    }
    if (activityData.batteryStart != FIT_UINT8_INVALID && activityData.batteryEnd != FIT_UINT8_INVALID) {
        char b[32];
        if (activityData.batteryStart == activityData.batteryEnd) {
            std::snprintf(b, sizeof(b), "%u%%", activityData.batteryStart);
        } else {
            std::snprintf(b, sizeof(b), "%u%% \xE2\x86\x92 %u%%",
                          activityData.batteryStart, activityData.batteryEnd);
        }
        devices.rows.emplace_back("Battery:", b);
    } else {
        devices.rows.emplace_back("Battery:", "--");
    }
    // Sensors with battery info.
    for (const auto& sensor : activityData.sensors) {
        std::string batt = sensor.getBatteryDisplay();
        std::string name = sensor.name.empty() ? "Sensor" : sensor.name;
        devices.rows.emplace_back("  " + name + ":", batt);
    }
    return devices;
}

// Health Snapshot sections. Returns false if the file is not a snapshot.
static bool BuildSnapshot(const std::string& fitFullPath, const darauble::ActivityData& activityData,
                          ActivityDetails& out) {
    using namespace darauble;

    HealthSnapshotData snap;
    try {
        BinaryMapper mapper(fitFullPath);
        HealthSnapshotScanner scanner(mapper);
        scanner.scan();
        if (!scanner.isSnapshot()) {
            return false;
        }
        snap = scanner.getData();
    } catch (const std::exception&) {
        return false;
    }

    if (snap.duration > 0) {
        out.header += "  |  " + SessionData().getFormattedTime(static_cast<uint64_t>(std::lround(snap.duration)))
                    + " measurement";
    }

    auto addStat = [&](const char* title, const char* measure, const HealthSnapshotStat& stat,
                       const std::string& unit, double HealthSnapshotSample::*member,
                       const std::string& avgSuffix = "") {
        if (!stat.valid()) return;
        DetailsSection sec;
        sec.title = title;
        sec.measure = measure;
        sec.rows.emplace_back("Average:", fmtNum(stat.avg) + unit + avgSuffix);
        std::string range = fmtRange(stat, unit);
        if (!range.empty()) sec.rows.emplace_back("Range:", range);
        if (snap.hasSeries(member)) sec.series = snap.series(member);
        out.sections.push_back(std::move(sec));
    };

    addStat("Heart Rate", "hr", snap.heartRate, " bpm", &HealthSnapshotSample::heartRate);

    if (!std::isnan(snap.rmssd) || !std::isnan(snap.sdrr)) {
        DetailsSection hrv;
        hrv.title = "HRV";
        hrv.measure = "hrv";
        if (!std::isnan(snap.rmssd)) hrv.rows.emplace_back("RMSSD:", fmtNum(snap.rmssd) + " ms");
        if (!std::isnan(snap.sdrr)) hrv.rows.emplace_back("SDRR:", fmtNum(snap.sdrr) + " ms");
        hrv.rows.emplace_back("Note:", "spot reading");
        out.sections.push_back(std::move(hrv));
    }

    addStat("Pulse Ox", "spo2", snap.spo2, " %", &HealthSnapshotSample::spo2);
    std::string level = StressLevelName(snap.stress.avg);
    addStat("Stress", "stress", snap.stress, "", &HealthSnapshotSample::stress,
            level.empty() ? "" : " (" + level + ")");
    addStat("Respiration", "resp", snap.respiration, " brpm", &HealthSnapshotSample::respiration);

    out.sections.push_back(BuildDevices(activityData));
    return true;
}

bool DetailsBuilder::Build(const std::string& fitFullPath,
                           const std::string& displayName,
                           ActivityDetails& out) {
    using namespace darauble;

    ActivityData activityData;
    try {
        BinaryMapper mapper(fitFullPath);
        SessionScanner scanner(fitFullPath, mapper, SessionScanMode::DETAILS);
        scanner.scan();
        if (!scanner.hasData()) {
            return false;
        }
        activityData = scanner.getData();
    } catch (const std::exception&) {
        return false;
    }

    SessionData s = activityData.getAggregatedData();

    // Header: date | name | user
    std::string dateStr;
    if (s.timestamp > 0) {
        std::time_t t = static_cast<std::time_t>(s.timestamp);
        std::tm tmv{};
#if defined(_WIN32)
        localtime_s(&tmv, &t);
#else
        localtime_r(&t, &tmv);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmv);
        dateStr = buf;
    }
    out.header = dateStr;
    if (!displayName.empty()) out.header += "  |  " + displayName;
    if (!activityData.userName.empty()) out.header += "  |  " + activityData.userName;

    if (activityData.primarySport == FIT_SPORT_HEALTH_SNAPSHOT &&
        BuildSnapshot(fitFullPath, activityData, out)) {
        return true;
    }

    // --- 1. Activity ------------------------------------------------------
    DetailsSection activity;
    activity.title = "Activity";
    activity.rows.emplace_back("Sport:", activityData.getPrimarySportName());
    activity.rows.emplace_back("Distance:",
        s.getFormattedDistance(activityData.primarySport, activityData.primarySubSport));
    activity.rows.emplace_back("Pace/Speed:",
        s.getFormattedSpeed(activityData.primarySport, activityData.primarySubSport));
    activity.rows.emplace_back("Laps:", s.getFormattedLaps());
    activity.rows.emplace_back("Ascent:", s.getFormattedAscent());
    activity.rows.emplace_back("Descent:", s.getFormattedDescent());
    if (s.impactLoad > 0.0) {
        activity.rows.emplace_back("Impact Load:", s.getFormattedImpactLoad());
    }
    out.sections.push_back(std::move(activity));

    // --- 2. Training Details ---------------------------------------------
    DetailsSection training;
    training.title = "Training Details";
    auto fmt1 = [](float v) {
        char b[16];
        std::snprintf(b, sizeof(b), "%.1f", v);
        return std::string(b);
    };
    training.rows.emplace_back("Aerobic TE:",
        s.totalTrainingEffect > 0.0f ? fmt1(s.totalTrainingEffect) : "--");
    training.rows.emplace_back("Anaerobic TE:",
        s.totalAnaerobicTrainingEffect > 0.0f ? fmt1(s.totalAnaerobicTrainingEffect) : "--");
    training.rows.emplace_back("Exercise Load:",
        s.trainingLoadPeak > 0.0f ? fmt1(s.trainingLoadPeak) : "--");
    training.rows.emplace_back("Avg HR:",
        s.avgHeartRate > 0 ? fmtInt(" bpm", s.avgHeartRate) : "--");
    training.rows.emplace_back("Max HR:",
        s.maxHeartRate > 0 ? fmtInt(" bpm", s.maxHeartRate) : "--");
    training.rows.emplace_back("Total Time:", s.getFormattedDuration());
    training.rows.emplace_back("Workout Time:", s.getFormattedTimerTime());
    training.rows.emplace_back("Total Calories:",
        (s.totalCalories > 0 && s.totalCalories != FIT_UINT16_INVALID)
            ? fmtInt(" kcal", s.totalCalories) : "--");
    training.rows.emplace_back("Active Calories:",
        s.getActiveCalories() >= 0 ? fmtInt(" kcal", s.getActiveCalories()) : "--");
    training.rows.emplace_back("MET:", s.met > 0.0f ? fmt1(s.met) : "--");
    training.rows.emplace_back("Avg Respiration:",
        s.avgRespirationRate > 0 ? fmtInt(" brpm", s.avgRespirationRate) : "--");
    out.sections.push_back(std::move(training));

    // --- 3. Other Metrics -------------------------------------------------
    DetailsSection other;
    other.title = "Other Metrics";
    if (s.avgTemperature != FIT_SINT8_INVALID && s.minTemperature != FIT_SINT8_INVALID) {
        char b[48];
        if (s.maxTemperature != FIT_SINT8_INVALID) {
            std::snprintf(b, sizeof(b), "%d\xC2\xB0""C (%d-%d\xC2\xB0""C)",
                          s.avgTemperature, s.minTemperature, s.maxTemperature);
        } else {
            std::snprintf(b, sizeof(b), "%d\xC2\xB0""C", s.avgTemperature);
        }
        other.rows.emplace_back("Temperature:", b);
    } else {
        other.rows.emplace_back("Temperature:", "--");
    }
    other.rows.emplace_back("Sweat Loss:",
        (s.sweatLoss > 0 && s.sweatLoss != FIT_UINT16_INVALID) ? fmtInt(" ml", s.sweatLoss) : "--");
    out.sections.push_back(std::move(other));

    // --- 4. Devices -------------------------------------------------------
    out.sections.push_back(BuildDevices(activityData));

    return true;
}

// Display width of a UTF-8 string (code points; the labels are plain text).
static size_t displayWidth(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) != 0x80) ++n;
    }
    return n;
}

std::string DetailsBuilder::FormatText(const ActivityDetails& details) {
    size_t labelWidth = 0;
    for (const auto& sec : details.sections) {
        for (const auto& kv : sec.rows) {
            labelWidth = std::max(labelWidth, displayWidth(kv.first));
        }
    }

    std::ostringstream os;
    os << details.header << "\n";
    for (const auto& sec : details.sections) {
        os << "\n== " << sec.title << " ==\n";
        for (const auto& kv : sec.rows) {
            os << "  " << kv.first << std::string(labelWidth - displayWidth(kv.first) + 1, ' ')
               << kv.second << "\n";
        }
    }
    return os.str();
}

} // namespace darauble::core
