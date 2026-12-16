#include "record-data-scanner.hpp"
#include <fit_record_mesg.hpp>
#include "../metadata/fit_profile_ext.hpp"
#include <cmath>
#include <limits>

namespace darauble {

RecordDataScanner::RecordDataScanner(BinaryMapper& mapper)
    : BinaryScanner(mapper)
{
}

void RecordDataScanner::reset() {
    m_data = TimeSeriesData();
}

void RecordDataScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    // Only process RECORD messages
    if (d.globalMessageNumber != FIT_MESG_NUM_RECORD) {
        return;
    }

    RecordPoint point;

    // Iterate through all fields in this record
    for (const auto& fieldDef : d.fields) {
        if (fieldDef.developer) {
            continue;  // Skip developer fields
        }

        uint64_t offset = m.offset + fieldDef.offset;

        switch (fieldDef.fieldNumber) {
            case fit::RecordMesg::FieldDefNum::Timestamp: {  // 253
                if (fieldDef.size == 4) {
                    uint32_t garminTimestamp = mapper.readU32(offset, d.architecture);
                    if (garminTimestamp != FIT_UINT32_INVALID) {
                        // Convert immediately to Unix timestamp
                        point.timestamp = time_utils::garminToUnix(garminTimestamp);
                    }
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::HeartRate: {  // 3
                if (fieldDef.size == 1) {
                    point.heartRate = mapper.read(offset);
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::EnhancedAltitude: {  // 78 (preferred)
                if (fieldDef.size == 4) {
                    uint32_t alt = mapper.readU32(offset, d.architecture);
                    if (alt != FIT_UINT32_INVALID) {
                        // Store scaled value (will be converted to meters when displayed)
                        auto fieldMeta = metadata::Profile::GetField(FIT_MESG_NUM_RECORD, fieldDef.fieldNumber);
                        if (fieldMeta && fieldMeta->scale > 1) {
                            // Store as scaled integer to preserve precision
                            point.altitude = static_cast<int32_t>(alt);
                        } else {
                            point.altitude = static_cast<int32_t>(alt);
                        }
                    }
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::Altitude: {  // 2 (fallback)
                // Only use if enhanced_altitude not available
                if (point.altitude == FIT_SINT32_INVALID && fieldDef.size == 2) {
                    uint16_t alt = mapper.readU16(offset, d.architecture);
                    if (alt != FIT_UINT16_INVALID) {
                        // Store scaled value
                        point.altitude = static_cast<int32_t>(alt);
                    }
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::Cadence: {  // 4
                if (fieldDef.size == 1) {
                    point.cadence = mapper.read(offset);
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::Temperature: {  // 13
                if (fieldDef.size == 1) {
                    point.temperature = mapper.readS(offset);
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::EnhancedSpeed: {  // 73 (preferred)
                if (fieldDef.size == 4) {
                    uint32_t spd = mapper.readU32(offset, d.architecture);
                    if (spd != FIT_UINT32_INVALID) {
                        // Store scaled value (m/s * 1000)
                        point.speed = spd;
                    }
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::Speed: {  // 6 (fallback)
                // Only use if enhanced_speed not available
                if (point.speed == FIT_UINT32_INVALID && fieldDef.size == 2) {
                    uint16_t spd = mapper.readU16(offset, d.architecture);
                    if (spd != FIT_UINT16_INVALID) {
                        // Convert to same scale as enhanced_speed (m/s * 1000)
                        point.speed = static_cast<uint32_t>(spd);
                    }
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::PositionLat: {
                if (fieldDef.size == 4) {
                    point.positionLat = mapper.readS32(offset, d.architecture);
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::PositionLong: {
                if (fieldDef.size == 4) {
                    point.positionLong = mapper.readS32(offset, d.architecture);
                }
                break;
            }

            case 133: {  // +spo2 (fit_profile_ext)
                if (fieldDef.size == 1) {
                    uint8_t v = mapper.read(offset);
                    if (v != FIT_UINT8_INVALID) point.spo2 = v;
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::CurrentStress: {  // 116, scale 100
                if (fieldDef.size == 2) {
                    uint16_t v = mapper.readU16(offset, d.architecture);
                    if (v != FIT_UINT16_INVALID) point.stress = v / 100.0;
                }
                break;
            }

            case fit::RecordMesg::FieldDefNum::EnhancedRespirationRate: {  // 108, scale 100
                if (fieldDef.size == 2) {
                    uint16_t v = mapper.readU16(offset, d.architecture);
                    if (v != FIT_UINT16_INVALID) point.respiration = v / 100.0;
                }
                break;
            }
        }
    }

    // Only add point if it has a valid timestamp
    if (point.hasTimestamp()) {
        m_data.points.push_back(point);
    }
}

void RecordDataScanner::end() {
    // Calculate start and end timestamps
    if (!m_data.points.empty()) {
        m_data.startTimestamp = m_data.points.front().timestamp;
        m_data.endTimestamp = m_data.points.back().timestamp;
    }
}

// TimeSeriesData range methods
void TimeSeriesData::getHeartRateRange(uint8_t& min, uint8_t& max) const {
    min = 255;
    max = 0;

    for (const auto& point : points) {
        if (point.hasHeartRate()) {
            if (point.heartRate < min) min = point.heartRate;
            if (point.heartRate > max) max = point.heartRate;
        }
    }

    // If no valid data found, return safe defaults
    if (min == 255) min = 0;
}

void TimeSeriesData::getAltitudeRange(int32_t& min, int32_t& max) const {
    min = std::numeric_limits<int32_t>::max();
    max = std::numeric_limits<int32_t>::min();

    for (const auto& point : points) {
        if (point.hasAltitude()) {
            if (point.altitude < min) min = point.altitude;
            if (point.altitude > max) max = point.altitude;
        }
    }

    // If no valid data found, return safe defaults
    if (min == std::numeric_limits<int32_t>::max()) {
        min = 0;
        max = 0;
    }
}

void TimeSeriesData::getCadenceRange(uint8_t& min, uint8_t& max) const {
    min = 255;
    max = 0;

    for (const auto& point : points) {
        if (point.hasCadence()) {
            if (point.cadence < min) min = point.cadence;
            if (point.cadence > max) max = point.cadence;
        }
    }

    // If no valid data found, return safe defaults
    if (min == 255) min = 0;
}

void TimeSeriesData::getTemperatureRange(int8_t& min, int8_t& max) const {
    min = 127;
    max = -128;

    for (const auto& point : points) {
        if (point.hasTemperature()) {
            if (point.temperature < min) min = point.temperature;
            if (point.temperature > max) max = point.temperature;
        }
    }

    // If no valid data found, return safe defaults
    if (min == 127) {
        min = 0;
        max = 0;
    }
}

void TimeSeriesData::getSpeedRange(uint32_t& min, uint32_t& max) const {
    min = FIT_UINT32_INVALID;
    max = 0;

    for (const auto& point : points) {
        if (point.hasSpeed()) {
            if (point.speed < min) min = point.speed;
            if (point.speed > max) max = point.speed;
        }
    }

    // If no valid data found, return safe defaults
    if (min == FIT_UINT32_INVALID) min = 0;
}

} // namespace darauble
