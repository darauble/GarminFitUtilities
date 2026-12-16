#include "health-snapshot-scanner.hpp"

#include <algorithm>

#include <fit_record_mesg.hpp>
#include <fit_session_mesg.hpp>

#include "../metadata/fit_profile_ext.hpp"
#include "../utils/time-utils.hpp"

namespace darauble {

namespace {

constexpr uint8_t kSessionAvgSpo2 = 194;
constexpr uint8_t kSessionAvgStress = 195;
constexpr uint8_t kSessionSdrrHrv = 197;
constexpr uint8_t kSessionRmssdHrv = 198;
constexpr uint8_t kSessionMaxStress = 201;
constexpr uint8_t kSessionMinSpo2 = 227;
constexpr uint8_t kSessionMaxSpo2 = 228;
constexpr uint8_t kRecordSpo2 = 133;

// An unsigned field of 1, 2 or 4 bytes; NaN when invalid.
double readUnsigned(BinaryMapper& mapper, const FitDefinitionMessage& d, const FitFieldDefinition& f,
                    uint64_t offset, double scale = 1.0) {
    switch (f.size) {
        case 1: {
            uint8_t v = mapper.read(offset);
            return v == FIT_UINT8_INVALID ? NAN : v / scale;
        }
        case 2: {
            uint16_t v = mapper.readU16(offset, d.architecture);
            return v == FIT_UINT16_INVALID ? NAN : v / scale;
        }
        case 4: {
            uint32_t v = mapper.readU32(offset, d.architecture);
            return v == FIT_UINT32_INVALID ? NAN : v / scale;
        }
        default:
            return NAN;
    }
}

void fillFromSeries(HealthSnapshotStat& stat, const std::vector<double>& values) {
    if (values.empty()) {
        return;
    }
    auto [mn, mx] = std::minmax_element(values.begin(), values.end());
    if (std::isnan(stat.min)) stat.min = *mn;
    if (std::isnan(stat.max)) stat.max = *mx;
    if (std::isnan(stat.avg)) {
        double sum = 0;
        for (double v : values) sum += v;
        stat.avg = sum / values.size();
    }
}

} // namespace

bool HealthSnapshotData::hasSeries(double HealthSnapshotSample::*member) const {
    return std::any_of(samples.begin(), samples.end(),
                       [member](const HealthSnapshotSample& s) { return !std::isnan(s.*member); });
}

std::vector<double> HealthSnapshotData::series(double HealthSnapshotSample::*member) const {
    std::vector<double> out;
    out.reserve(samples.size());
    for (const auto& s : samples) {
        out.push_back(s.*member);
    }
    return out;
}

std::string StressLevelName(double stress) {
    if (std::isnan(stress) || stress < 0) return "";
    if (stress <= 25) return "Rest";
    if (stress <= 50) return "Low";
    if (stress <= 75) return "Medium";
    return "High";
}

HealthSnapshotScanner::HealthSnapshotScanner(BinaryMapper& mapper) : BinaryScanner(mapper) {}

void HealthSnapshotScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    if (d.globalMessageNumber == FIT_MESG_NUM_SESSION) {
        readSession(d, m);
    } else if (d.globalMessageNumber == FIT_MESG_NUM_RECORD) {
        readRecord(d, m);
    }
}

void HealthSnapshotScanner::readSession(const FitDefinitionMessage& d, const FitDataMessage& m) {
    bool snapshot = false;
    HealthSnapshotData s;

    for (const auto& f : d.fields) {
        if (f.developer) continue;
        uint64_t offset = m.offset + f.offset;

        switch (f.fieldNumber) {
            case fit::SessionMesg::FieldDefNum::Sport:
                snapshot = mapper.read(offset) == FIT_SPORT_HEALTH_SNAPSHOT;
                break;
            case fit::SessionMesg::FieldDefNum::StartTime: {
                double t = readUnsigned(mapper, d, f, offset);
                if (!std::isnan(t)) s.startTime = time_utils::garminToUnix(static_cast<uint32_t>(t));
                break;
            }
            case fit::SessionMesg::FieldDefNum::TotalElapsedTime: {
                double t = readUnsigned(mapper, d, f, offset, 1000.0);
                if (!std::isnan(t)) s.duration = t;
                break;
            }
            case fit::SessionMesg::FieldDefNum::AvgHeartRate:
                s.heartRate.avg = readUnsigned(mapper, d, f, offset);
                break;
            case fit::SessionMesg::FieldDefNum::MaxHeartRate:
                s.heartRate.max = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionAvgSpo2:
                s.spo2.avg = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionMinSpo2:
                s.spo2.min = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionMaxSpo2:
                s.spo2.max = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionAvgStress:
                s.stress.avg = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionMaxStress:
                s.stress.max = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionSdrrHrv:
                s.sdrr = readUnsigned(mapper, d, f, offset);
                break;
            case kSessionRmssdHrv:
                s.rmssd = readUnsigned(mapper, d, f, offset);
                break;
            case fit::SessionMesg::FieldDefNum::EnhancedAvgRespirationRate:
                s.respiration.avg = readUnsigned(mapper, d, f, offset, 100.0);
                break;
            case fit::SessionMesg::FieldDefNum::EnhancedMinRespirationRate:
                s.respiration.min = readUnsigned(mapper, d, f, offset, 100.0);
                break;
            case fit::SessionMesg::FieldDefNum::EnhancedMaxRespirationRate:
                s.respiration.max = readUnsigned(mapper, d, f, offset, 100.0);
                break;
            default:
                break;
        }
    }

    if (snapshot && !m_isSnapshot) {
        m_isSnapshot = true;
        s.samples = std::move(m_data.samples);  // records may come before the session
        m_data = std::move(s);
    }
}

void HealthSnapshotScanner::readRecord(const FitDefinitionMessage& d, const FitDataMessage& m) {
    HealthSnapshotSample sample;
    uint32_t timestamp = FIT_UINT32_INVALID;

    for (const auto& f : d.fields) {
        if (f.developer) continue;
        uint64_t offset = m.offset + f.offset;

        switch (f.fieldNumber) {
            case fit::RecordMesg::FieldDefNum::Timestamp:
                if (f.size == 4) timestamp = mapper.readU32(offset, d.architecture);
                break;
            case fit::RecordMesg::FieldDefNum::HeartRate:
                sample.heartRate = readUnsigned(mapper, d, f, offset);
                break;
            case kRecordSpo2:
                sample.spo2 = readUnsigned(mapper, d, f, offset);
                break;
            case fit::RecordMesg::FieldDefNum::CurrentStress:
                sample.stress = readUnsigned(mapper, d, f, offset, 100.0);
                break;
            case fit::RecordMesg::FieldDefNum::EnhancedRespirationRate:
                sample.respiration = readUnsigned(mapper, d, f, offset, 100.0);
                break;
            default:
                break;
        }
    }

    if (timestamp == FIT_UINT32_INVALID) {
        return;
    }
    if (m_firstTimestamp == 0) {
        m_firstTimestamp = timestamp;
    }
    sample.seconds = static_cast<double>(timestamp) - m_firstTimestamp;
    m_data.samples.push_back(sample);
}

void HealthSnapshotScanner::end() {
    if (!m_isSnapshot) {
        return;
    }

    auto valid = [this](double HealthSnapshotSample::*member) {
        std::vector<double> out;
        for (const auto& s : m_data.samples) {
            if (!std::isnan(s.*member)) out.push_back(s.*member);
        }
        return out;
    };

    fillFromSeries(m_data.heartRate, valid(&HealthSnapshotSample::heartRate));
    fillFromSeries(m_data.spo2, valid(&HealthSnapshotSample::spo2));
    fillFromSeries(m_data.stress, valid(&HealthSnapshotSample::stress));
    fillFromSeries(m_data.respiration, valid(&HealthSnapshotSample::respiration));

    if (m_data.startTime == 0 && m_firstTimestamp != 0) {
        m_data.startTime = time_utils::garminToUnix(m_firstTimestamp);
    }
}

} // namespace darauble
