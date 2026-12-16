#include "ActivityFitBuilder.hpp"
#include "../metadata/sports.hpp"
#include <iostream>
#include <cmath>
#include <algorithm>

namespace tcx {

using darauble::BinaryWriter;
using darauble::MessageDefinition;
using darauble::DataMessage;

ActivityFitBuilder::ActivityFitBuilder(const Activity& activity, BinaryWriter& writer)
    : m_activity(activity), m_writer(writer)
{
    m_definitions.reserve(20);  // Reserve space to prevent reallocation
    m_messages.reserve(10000);  // Reserve for large number of records
}

void ActivityFitBuilder::build() {
    std::cout << "ActivityFitBuilder: Building FIT activity file..." << std::endl;

    // Calculate aggregated data first (needed for session and time_in_zone)
    calculateSessionData();
    calculateTimeInZoneData();

    // Create all message definitions
    createFileIdDefinition();
    createFileCreatorDefinition();
    createDeviceInfoDefinition();
    createActivityDefinition();
    createSessionDefinition();
    createTimeInZoneDefinition();
    createLapDefinition();

    // Analyze trackpoints and create record definitions
    analyzeRecordFields();

    // Create data messages in FIT-required order
    createFileIdMessage();
    createFileCreatorMessage();
    createDeviceInfoMessages();
    createActivityMessage();
    createSessionMessage();
    createTimeInZoneMessage();
    createLapMessages();
    createRecordMessages();

    std::cout << "ActivityFitBuilder: Created " << m_messages.size() << " data messages" << std::endl;
}

void ActivityFitBuilder::save(const fs::path& outputPath) {
    m_writer.writeEmptyHeader();
    m_writer.setProtocolVersion(20);
    m_writer.setProfileVersion(2117);

    // Write all messages
    for (size_t i = 0; i < m_messages.size(); ++i) {
        const auto& msg = m_messages[i];
        const auto* def = msg->getDefinition();

        // Write definition if not yet written
        if (!def->isWritten()) {
            m_writer.writeDefinitionMessage(*def);
            const_cast<MessageDefinition*>(def)->markAsWritten();
        }

        // Write data message
        m_writer.writeDataMessage(*msg);
    }

    m_writer.finalize();
    m_writer.save(outputPath);

    std::cout << "ActivityFitBuilder: Saved FIT file to " << outputPath << std::endl;
}

// ============ Definition Creation ============

void ActivityFitBuilder::createFileIdDefinition() {
    auto def = std::make_unique<MessageDefinition>("file_id", 0);
    def->addFieldDefinition("type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("product", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("serial_number", FIT_BASE_TYPE_UINT32Z);
    def->calculateOffsets();

    m_fileIdDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createFileCreatorDefinition() {
    auto def = std::make_unique<MessageDefinition>("file_creator", 1);
    def->addFieldDefinition("software_version", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("hardware_version", FIT_BASE_TYPE_UINT8);
    def->calculateOffsets();

    m_fileCreatorDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createDeviceInfoDefinition() {
    auto def = std::make_unique<MessageDefinition>("device_info", 2);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("device_index", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("device_type", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("product", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("software_version", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("serial_number", FIT_BASE_TYPE_UINT32Z);
    def->addFieldDefinition("source_type", FIT_BASE_TYPE_ENUM);
    def->calculateOffsets();

    m_deviceInfoDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createActivityDefinition() {
    auto def = std::make_unique<MessageDefinition>("activity", 3);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("num_sessions", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event_type", FIT_BASE_TYPE_ENUM);
    def->calculateOffsets();

    m_activityDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createSessionDefinition() {
    auto def = std::make_unique<MessageDefinition>("session", 4);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_calories", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("avg_speed", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("max_speed", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("avg_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("avg_cadence", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("max_cadence", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("avg_power", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("max_power", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_ascent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_descent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("sport", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("first_lap_index", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("num_laps", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("event", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event_type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("trigger", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("message_index", FIT_BASE_TYPE_UINT16);
    def->calculateOffsets();

    m_sessionDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createTimeInZoneDefinition() {
    auto def = std::make_unique<MessageDefinition>("time_in_zone", 5);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("reference_mesg", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("reference_index", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("time_in_hr_zone", FIT_BASE_TYPE_UINT32, 7);  // Array of 7
    def->addFieldDefinition("time_in_power_zone", FIT_BASE_TYPE_UINT32, 7);  // Array of 7
    def->addFieldDefinition("hr_calc_type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("pwr_calc_type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("threshold_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("functional_threshold_power", FIT_BASE_TYPE_UINT16);
    def->calculateOffsets();

    m_timeInZoneDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createLapDefinition() {
    auto def = std::make_unique<MessageDefinition>("lap", 6);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("end_position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("end_position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_calories", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("avg_speed", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("max_speed", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("avg_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("avg_cadence", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("max_cadence", FIT_BASE_TYPE_UINT8);
    def->addFieldDefinition("avg_power", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("max_power", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_ascent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_descent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("intensity", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("lap_trigger", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("sport", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event_type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("message_index", FIT_BASE_TYPE_UINT16);
    def->calculateOffsets();

    m_lapDefIndex = m_definitions.size();
    m_definitions.push_back(std::move(def));
}

void ActivityFitBuilder::createRecordDefinition(const std::unordered_set<std::string>& fields) {
    // Use a different local message number for each record definition variant
    // Local message numbers 0-7 are reserved for non-record messages
    // Record definitions will use local numbers starting from 8
    uint8_t localMsgNum = 8 + m_recordDefIndices.size();

    auto def = std::make_unique<MessageDefinition>("record", localMsgNum);

    // Always add timestamp
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);

    // Add fields based on presence
    if (fields.count("position_lat"))
        def->addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32);
    if (fields.count("position_long"))
        def->addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32);
    if (fields.count("altitude"))
        def->addFieldDefinition("altitude", FIT_BASE_TYPE_UINT16);
    if (fields.count("heart_rate"))
        def->addFieldDefinition("heart_rate", FIT_BASE_TYPE_UINT8);
    if (fields.count("cadence"))
        def->addFieldDefinition("cadence", FIT_BASE_TYPE_UINT8);
    if (fields.count("distance"))
        def->addFieldDefinition("distance", FIT_BASE_TYPE_UINT32);
    if (fields.count("speed"))
        def->addFieldDefinition("speed", FIT_BASE_TYPE_UINT16);
    if (fields.count("power"))
        def->addFieldDefinition("power", FIT_BASE_TYPE_UINT16);

    def->calculateOffsets();

    m_recordDefIndices.push_back(m_definitions.size());
    m_definitions.push_back(std::move(def));
}

// ============ Message Creation ============

void ActivityFitBuilder::createFileIdMessage() {
    auto msg = std::make_unique<DataMessage>("file_id", m_fileIdDefIndex, m_definitions[m_fileIdDefIndex].get());
    msg->initializeFields();

    msg->setField("type", static_cast<uint64_t>(FIT_FILE_ACTIVITY));
    msg->setField("manufacturer", static_cast<uint64_t>(FIT_MANUFACTURER_GARMIN));

    if (m_activity.creator.has_value()) {
        msg->setField("product", static_cast<uint64_t>(m_activity.creator->productId));
        msg->setField("serial_number", static_cast<uint64_t>(m_activity.creator->unitId));
    } else {
        msg->setField("product", static_cast<uint64_t>(0));
        msg->setField("serial_number", static_cast<uint64_t>(0));
    }

    msg->setField("time_created", static_cast<uint64_t>(m_activity.activityId));

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createFileCreatorMessage() {
    auto msg = std::make_unique<DataMessage>("file_creator", m_fileCreatorDefIndex, m_definitions[m_fileCreatorDefIndex].get());
    msg->initializeFields();

    if (m_activity.creator.has_value()) {
        uint16_t swVersion = m_activity.creator->versionMajor * 100 + m_activity.creator->versionMinor;
        msg->setField("software_version", static_cast<uint64_t>(swVersion));
    }

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createDeviceInfoMessages() {
    if (!m_activity.creator.has_value()) {
        return;
    }

    auto msg = std::make_unique<DataMessage>("device_info", m_deviceInfoDefIndex, m_definitions[m_deviceInfoDefIndex].get());
    msg->initializeFields();

    msg->setField("timestamp", static_cast<uint64_t>(m_activity.activityId));
    msg->setField("device_index", static_cast<uint64_t>(0));
    msg->setField("manufacturer", static_cast<uint64_t>(FIT_MANUFACTURER_GARMIN));
    msg->setField("product", static_cast<uint64_t>(m_activity.creator->productId));

    uint16_t swVersion = m_activity.creator->versionMajor * 100 + m_activity.creator->versionMinor;
    msg->setField("software_version", static_cast<uint64_t>(swVersion));
    msg->setField("serial_number", static_cast<uint64_t>(m_activity.creator->unitId));
    msg->setField("source_type", static_cast<uint64_t>(5));  // LOCAL

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createActivityMessage() {
    auto msg = std::make_unique<DataMessage>("activity", m_activityDefIndex, m_definitions[m_activityDefIndex].get());
    msg->initializeFields();

    msg->setField("timestamp", static_cast<uint64_t>(m_sessionData.timestamp));
    msg->setField("total_timer_time", static_cast<uint64_t>(m_sessionData.totalTimerTime));
    msg->setField("num_sessions", static_cast<uint64_t>(1));
    msg->setField("type", static_cast<uint64_t>(FIT_ACTIVITY_MANUAL));
    msg->setField("event", static_cast<uint64_t>(26));  // FIT_EVENT_ACTIVITY
    msg->setField("event_type", static_cast<uint64_t>(1));  // STOP

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createSessionMessage() {
    auto msg = std::make_unique<DataMessage>("session", m_sessionDefIndex, m_definitions[m_sessionDefIndex].get());
    msg->initializeFields();

    msg->setField("timestamp", static_cast<uint64_t>(m_sessionData.timestamp));
    msg->setField("start_time", static_cast<uint64_t>(m_sessionData.startTime));
    msg->setField("start_position_lat", static_cast<int64_t>(m_sessionData.startLat));
    msg->setField("start_position_long", static_cast<int64_t>(m_sessionData.startLong));
    msg->setField("total_elapsed_time", static_cast<uint64_t>(m_sessionData.totalElapsedTime));
    msg->setField("total_timer_time", static_cast<uint64_t>(m_sessionData.totalTimerTime));
    msg->setField("total_distance", static_cast<uint64_t>(m_sessionData.totalDistance));
    msg->setField("total_calories", static_cast<uint64_t>(m_sessionData.totalCalories));
    msg->setField("avg_speed", static_cast<uint64_t>(metersPerSecondToMillimetersPerSecond(m_sessionData.avgSpeed)));
    msg->setField("max_speed", static_cast<uint64_t>(metersPerSecondToMillimetersPerSecond(m_sessionData.maxSpeed)));
    msg->setField("avg_heart_rate", static_cast<uint64_t>(m_sessionData.avgHeartRate));
    msg->setField("max_heart_rate", static_cast<uint64_t>(m_sessionData.maxHeartRate));
    msg->setField("avg_cadence", static_cast<uint64_t>(m_sessionData.avgCadence));
    msg->setField("max_cadence", static_cast<uint64_t>(m_sessionData.maxCadence));
    msg->setField("avg_power", static_cast<uint64_t>(m_sessionData.avgPower));
    msg->setField("max_power", static_cast<uint64_t>(m_sessionData.maxPower));
    msg->setField("total_ascent", static_cast<uint64_t>(m_sessionData.totalAscent));
    msg->setField("total_descent", static_cast<uint64_t>(m_sessionData.totalDescent));

    auto [sport, subsport] = getSportValues();
    msg->setField("sport", static_cast<uint64_t>(sport));
    msg->setField("sub_sport", static_cast<uint64_t>(subsport));

    msg->setField("first_lap_index", static_cast<uint64_t>(0));
    msg->setField("num_laps", static_cast<uint64_t>(m_activity.laps.size()));
    msg->setField("event", static_cast<uint64_t>(8));  // FIT_EVENT_SESSION
    msg->setField("event_type", static_cast<uint64_t>(1));  // STOP
    msg->setField("trigger", static_cast<uint64_t>(0));  // ACTIVITY_END
    msg->setField("message_index", static_cast<uint64_t>(0));

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createTimeInZoneMessage() {
    auto msg = std::make_unique<DataMessage>("time_in_zone", m_timeInZoneDefIndex, m_definitions[m_timeInZoneDefIndex].get());
    msg->initializeFields();

    msg->setField("timestamp", static_cast<uint64_t>(m_sessionData.timestamp));
    msg->setField("reference_mesg", static_cast<uint64_t>(18));  // SESSION
    msg->setField("reference_index", static_cast<uint64_t>(0));

    // Set HR zone times (convert ms to seconds)
    std::vector<uint32_t> hrZoneSeconds(7);
    for (size_t i = 0; i < 7; ++i) {
        hrZoneSeconds[i] = m_timeInZoneData.hrZoneTimes[i] / 1000;
    }
    msg->setField("time_in_hr_zone", hrZoneSeconds);

    // Set power zone times (convert ms to seconds)
    std::vector<uint32_t> powerZoneSeconds(7);
    for (size_t i = 0; i < 7; ++i) {
        powerZoneSeconds[i] = m_timeInZoneData.powerZoneTimes[i] / 1000;
    }
    msg->setField("time_in_power_zone", powerZoneSeconds);

    msg->setField("hr_calc_type", static_cast<uint64_t>(0));  // AUTO
    msg->setField("pwr_calc_type", static_cast<uint64_t>(0));  // AUTO
    msg->setField("max_heart_rate", static_cast<uint64_t>(m_timeInZoneData.maxHeartRate));
    msg->setField("threshold_heart_rate", static_cast<uint64_t>(m_timeInZoneData.thresholdHeartRate));
    msg->setField("functional_threshold_power", static_cast<uint64_t>(m_timeInZoneData.functionalThresholdPower));

    m_messages.push_back(std::move(msg));
}

void ActivityFitBuilder::createLapMessages() {
    auto [sport, subsport] = getSportValues();

    for (size_t lapIdx = 0; lapIdx < m_activity.laps.size(); ++lapIdx) {
        const Lap& lap = m_activity.laps[lapIdx];

        auto msg = std::make_unique<DataMessage>("lap", m_lapDefIndex, m_definitions[m_lapDefIndex].get());
        msg->initializeFields();

        time_t lapEndTime = lap.startTime + static_cast<time_t>(lap.totalTimeSeconds);
        msg->setField("timestamp", static_cast<uint64_t>(lapEndTime));
        msg->setField("start_time", static_cast<uint64_t>(lap.startTime));

        // Find first and last trackpoints with coordinates
        int32_t startLat = FIT_SINT32_INVALID;
        int32_t startLong = FIT_SINT32_INVALID;
        int32_t endLat = FIT_SINT32_INVALID;
        int32_t endLong = FIT_SINT32_INVALID;

        for (const auto& tp : lap.trackpoints) {
            if (tp.latitude.has_value() && tp.longitude.has_value()) {
                int32_t lat = degreesToSemicircles(tp.latitude.value());
                int32_t lon = degreesToSemicircles(tp.longitude.value());
                if (startLat == FIT_SINT32_INVALID) {
                    startLat = lat;
                    startLong = lon;
                }
                endLat = lat;
                endLong = lon;
            }
        }

        msg->setField("start_position_lat", static_cast<int64_t>(startLat));
        msg->setField("start_position_long", static_cast<int64_t>(startLong));
        msg->setField("end_position_lat", static_cast<int64_t>(endLat));
        msg->setField("end_position_long", static_cast<int64_t>(endLong));

        uint32_t totalTimeMs = static_cast<uint32_t>(lap.totalTimeSeconds * 1000);
        msg->setField("total_elapsed_time", static_cast<uint64_t>(totalTimeMs));
        msg->setField("total_timer_time", static_cast<uint64_t>(totalTimeMs));

        if (lap.distanceMeters.has_value()) {
            uint32_t distanceCm = static_cast<uint32_t>(lap.distanceMeters.value() * 100);
            msg->setField("total_distance", static_cast<uint64_t>(distanceCm));
        }

        if (lap.calories.has_value()) {
            msg->setField("total_calories", static_cast<uint64_t>(lap.calories.value()));
        }

        if (lap.avgSpeed.has_value()) {
            msg->setField("avg_speed", static_cast<uint64_t>(metersPerSecondToMillimetersPerSecond(lap.avgSpeed.value())));
        }

        if (lap.maximumSpeed.has_value()) {
            msg->setField("max_speed", static_cast<uint64_t>(metersPerSecondToMillimetersPerSecond(lap.maximumSpeed.value())));
        }

        if (lap.avgHeartRate.has_value()) {
            msg->setField("avg_heart_rate", static_cast<uint64_t>(lap.avgHeartRate.value()));
        }

        if (lap.maxHeartRate.has_value()) {
            msg->setField("max_heart_rate", static_cast<uint64_t>(lap.maxHeartRate.value()));
        }

        if (lap.avgCadence.has_value()) {
            msg->setField("avg_cadence", static_cast<uint64_t>(lap.avgCadence.value()));
        }

        if (lap.maxCadence.has_value()) {
            msg->setField("max_cadence", static_cast<uint64_t>(lap.maxCadence.value()));
        }

        if (lap.avgPower.has_value()) {
            msg->setField("avg_power", static_cast<uint64_t>(lap.avgPower.value()));
        }

        if (lap.maxPower.has_value()) {
            msg->setField("max_power", static_cast<uint64_t>(lap.maxPower.value()));
        }

        // Calculate ascent/descent from trackpoints
        uint16_t ascent = 0;
        uint16_t descent = 0;
        double prevAlt = 0;
        bool firstAlt = true;

        for (const auto& tp : lap.trackpoints) {
            if (tp.altitude.has_value()) {
                if (!firstAlt) {
                    double diff = tp.altitude.value() - prevAlt;
                    if (diff > 0) {
                        ascent += static_cast<uint16_t>(diff);
                    } else {
                        descent += static_cast<uint16_t>(-diff);
                    }
                }
                prevAlt = tp.altitude.value();
                firstAlt = false;
            }
        }

        msg->setField("total_ascent", static_cast<uint64_t>(ascent));
        msg->setField("total_descent", static_cast<uint64_t>(descent));

        // Intensity: Active=0, Rest=1
        uint8_t intensity = (lap.intensity == "Active") ? 0 : 1;
        msg->setField("intensity", static_cast<uint64_t>(intensity));

        // Lap trigger: Manual=0, Distance=1, Location=2, Time=3, HeartRate=4
        uint8_t trigger = 0;  // Default to manual
        if (lap.triggerMethod == "Distance") trigger = 1;
        else if (lap.triggerMethod == "Location") trigger = 2;
        else if (lap.triggerMethod == "Time") trigger = 3;
        else if (lap.triggerMethod == "HeartRate") trigger = 4;
        msg->setField("lap_trigger", static_cast<uint64_t>(trigger));

        msg->setField("sport", static_cast<uint64_t>(sport));
        msg->setField("sub_sport", static_cast<uint64_t>(subsport));
        msg->setField("event", static_cast<uint64_t>(9));  // FIT_EVENT_LAP
        msg->setField("event_type", static_cast<uint64_t>(1));  // STOP
        msg->setField("message_index", static_cast<uint64_t>(lapIdx));

        m_messages.push_back(std::move(msg));
    }
}

void ActivityFitBuilder::createRecordMessages() {
    size_t globalTpIndex = 0;

    for (const auto& lap : m_activity.laps) {
        for (const auto& tp : lap.trackpoints) {
            // Find which definition to use for this trackpoint
            size_t defIndex = m_trackpointDefIndexMap[globalTpIndex];

            auto msg = std::make_unique<DataMessage>("record", defIndex, m_definitions[defIndex].get());
            msg->initializeFields();

            msg->setField("timestamp", static_cast<uint64_t>(tp.timestamp));

            if (tp.latitude.has_value() && tp.longitude.has_value()) {
                msg->setField("position_lat", static_cast<int64_t>(degreesToSemicircles(tp.latitude.value())));
                msg->setField("position_long", static_cast<int64_t>(degreesToSemicircles(tp.longitude.value())));
            }

            if (tp.altitude.has_value()) {
                uint16_t altValue = static_cast<uint16_t>((tp.altitude.value() + 500) * 5);
                msg->setField("altitude", static_cast<uint64_t>(altValue));
            }

            if (tp.heartRate.has_value()) {
                msg->setField("heart_rate", static_cast<uint64_t>(tp.heartRate.value()));
            }

            if (tp.cadence.has_value()) {
                msg->setField("cadence", static_cast<uint64_t>(tp.cadence.value()));
            }

            if (tp.distance.has_value()) {
                uint32_t distanceCm = static_cast<uint32_t>(tp.distance.value() * 100);
                msg->setField("distance", static_cast<uint64_t>(distanceCm));
            }

            if (tp.speed.has_value()) {
                msg->setField("speed", static_cast<uint64_t>(metersPerSecondToMillimetersPerSecond(tp.speed.value())));
            }

            if (tp.power.has_value()) {
                msg->setField("power", static_cast<uint64_t>(tp.power.value()));
            }

            m_messages.push_back(std::move(msg));
            globalTpIndex++;
        }
    }
}

// ============ Helper Functions ============

void ActivityFitBuilder::calculateSessionData() {
    m_sessionData = SessionData();

    // Find first and last trackpoints
    const Trackpoint* firstTp = nullptr;
    const Trackpoint* lastTp = nullptr;

    for (const auto& lap : m_activity.laps) {
        if (!lap.trackpoints.empty()) {
            if (!firstTp) {
                firstTp = &lap.trackpoints.front();
            }
            lastTp = &lap.trackpoints.back();
        }
    }

    if (!firstTp || !lastTp) {
        std::cerr << "Warning: No trackpoints found for session calculation" << std::endl;
        return;
    }

    m_sessionData.startTime = firstTp->timestamp;
    m_sessionData.timestamp = lastTp->timestamp;
    m_sessionData.totalElapsedTime = static_cast<uint32_t>((lastTp->timestamp - firstTp->timestamp) * 1000);

    // Calculate totals from laps
    m_sessionData.totalTimerTime = 0;
    m_sessionData.totalCalories = 0;
    double totalWeightedAvgHr = 0;
    double totalWeightedAvgCadence = 0;
    double totalWeightedAvgPower = 0;
    double totalLapTime = 0;
    double totalLapDistance = 0;  // Sum of lap distances in meters

    for (const auto& lap : m_activity.laps) {
        double lapTime = lap.totalTimeSeconds;
        m_sessionData.totalTimerTime += static_cast<uint32_t>(lapTime * 1000);

        if (lap.calories.has_value()) {
            m_sessionData.totalCalories += lap.calories.value();
        }

        if (lap.distanceMeters.has_value()) {
            totalLapDistance += lap.distanceMeters.value();
        }

        if (lap.avgHeartRate.has_value()) {
            totalWeightedAvgHr += lap.avgHeartRate.value() * lapTime;
        }

        if (lap.avgCadence.has_value()) {
            totalWeightedAvgCadence += lap.avgCadence.value() * lapTime;
        }

        if (lap.avgPower.has_value()) {
            totalWeightedAvgPower += lap.avgPower.value() * lapTime;
        }

        if (lap.maximumSpeed.has_value()) {
            m_sessionData.maxSpeed = std::max(m_sessionData.maxSpeed, lap.maximumSpeed.value());
        }

        if (lap.maxHeartRate.has_value()) {
            m_sessionData.maxHeartRate = std::max(m_sessionData.maxHeartRate, lap.maxHeartRate.value());
        }

        if (lap.maxCadence.has_value()) {
            m_sessionData.maxCadence = std::max(m_sessionData.maxCadence, lap.maxCadence.value());
        }

        if (lap.maxPower.has_value()) {
            m_sessionData.maxPower = std::max(m_sessionData.maxPower, lap.maxPower.value());
        }

        totalLapTime += lapTime;
    }

    // Calculate weighted averages
    if (totalLapTime > 0) {
        m_sessionData.avgHeartRate = static_cast<uint8_t>(totalWeightedAvgHr / totalLapTime);
        m_sessionData.avgCadence = static_cast<uint8_t>(totalWeightedAvgCadence / totalLapTime);
        m_sessionData.avgPower = static_cast<uint16_t>(totalWeightedAvgPower / totalLapTime);
    }

    // Calculate total distance and average speed from lap data
    if (totalLapDistance > 0) {
        m_sessionData.totalDistance = static_cast<uint32_t>(totalLapDistance * 100);  // Convert to cm
        if (m_sessionData.totalTimerTime > 0) {
            m_sessionData.avgSpeed = (totalLapDistance * 1000.0) / m_sessionData.totalTimerTime;  // m/s
        }
    } else if (lastTp->distance.has_value()) {
        // Fallback: use last trackpoint's distance if lap distances not available
        m_sessionData.totalDistance = static_cast<uint32_t>(lastTp->distance.value() * 100);  // Convert to cm
        if (m_sessionData.totalTimerTime > 0) {
            m_sessionData.avgSpeed = (lastTp->distance.value() * 1000.0) / m_sessionData.totalTimerTime;  // m/s
        }
    }

    // Calculate min HR from all trackpoints
    m_sessionData.minHeartRate = 255;
    for (const auto& lap : m_activity.laps) {
        for (const auto& tp : lap.trackpoints) {
            if (tp.heartRate.has_value() && tp.heartRate.value() > 0) {
                m_sessionData.minHeartRate = std::min(m_sessionData.minHeartRate, tp.heartRate.value());
            }
        }
    }

    // Calculate ascent/descent
    double prevAlt = 0;
    bool firstAlt = true;

    for (const auto& lap : m_activity.laps) {
        for (const auto& tp : lap.trackpoints) {
            if (tp.altitude.has_value()) {
                if (!firstAlt) {
                    double diff = tp.altitude.value() - prevAlt;
                    if (diff > 0) {
                        m_sessionData.totalAscent += static_cast<uint16_t>(diff);
                    } else {
                        m_sessionData.totalDescent += static_cast<uint16_t>(-diff);
                    }
                }
                prevAlt = tp.altitude.value();
                firstAlt = false;
            }
        }
    }

    // Find first/last coordinates
    m_sessionData.startLat = FIT_SINT32_INVALID;
    m_sessionData.startLong = FIT_SINT32_INVALID;
    m_sessionData.endLat = FIT_SINT32_INVALID;
    m_sessionData.endLong = FIT_SINT32_INVALID;

    for (const auto& lap : m_activity.laps) {
        for (const auto& tp : lap.trackpoints) {
            if (tp.latitude.has_value() && tp.longitude.has_value()) {
                int32_t lat = degreesToSemicircles(tp.latitude.value());
                int32_t lon = degreesToSemicircles(tp.longitude.value());
                if (m_sessionData.startLat == FIT_SINT32_INVALID) {
                    m_sessionData.startLat = lat;
                    m_sessionData.startLong = lon;
                }
                m_sessionData.endLat = lat;
                m_sessionData.endLong = lon;
            }
        }
    }
}

void ActivityFitBuilder::calculateTimeInZoneData() {
    m_timeInZoneData.hrZoneTimes.resize(7, 0);
    m_timeInZoneData.powerZoneTimes.resize(7, 0);

    // Use session max HR or default
    uint8_t maxHR = m_sessionData.maxHeartRate;
    if (maxHR == 0) maxHR = 197;

    // Estimate FTP from average power
    uint16_t ftp = static_cast<uint16_t>(m_sessionData.avgPower * 0.95);
    if (ftp == 0) ftp = 200;

    m_timeInZoneData.maxHeartRate = maxHR;
    m_timeInZoneData.thresholdHeartRate = static_cast<uint8_t>(maxHR * 0.9);
    m_timeInZoneData.functionalThresholdPower = ftp;

    // Iterate through all trackpoints
    for (const auto& lap : m_activity.laps) {
        for (size_t i = 0; i < lap.trackpoints.size(); ++i) {
            const auto& tp = lap.trackpoints[i];

            // Calculate time delta (assume 1 second or use actual)
            uint32_t deltaMs = 1000;
            if (i + 1 < lap.trackpoints.size()) {
                deltaMs = static_cast<uint32_t>((lap.trackpoints[i+1].timestamp - tp.timestamp) * 1000);
                if (deltaMs > 60000) deltaMs = 1000;  // Cap at 1 minute
            }

            // HR zone accumulation
            if (tp.heartRate.has_value()) {
                int zone = calculateHRZone(tp.heartRate.value(), maxHR);
                m_timeInZoneData.hrZoneTimes[zone] += deltaMs;
            }

            // Power zone accumulation
            if (tp.power.has_value()) {
                int zone = calculatePowerZone(tp.power.value(), ftp);
                m_timeInZoneData.powerZoneTimes[zone] += deltaMs;
            }
        }
    }
}

void ActivityFitBuilder::analyzeRecordFields() {
    size_t globalTpIndex = 0;

    for (const auto& lap : m_activity.laps) {
        for (const auto& tp : lap.trackpoints) {
            std::unordered_set<std::string> fields = {"timestamp"};

            if (tp.latitude.has_value()) fields.insert("position_lat");
            if (tp.longitude.has_value()) fields.insert("position_long");
            if (tp.altitude.has_value()) fields.insert("altitude");
            if (tp.heartRate.has_value()) fields.insert("heart_rate");
            if (tp.cadence.has_value()) fields.insert("cadence");
            if (tp.distance.has_value()) fields.insert("distance");
            if (tp.speed.has_value()) fields.insert("speed");
            if (tp.power.has_value()) fields.insert("power");

            // Check if this field set already exists
            size_t defIndex = SIZE_MAX;
            for (size_t i = 0; i < m_recordFieldSets.size(); ++i) {
                if (m_recordFieldSets[i] == fields) {
                    defIndex = m_recordDefIndices[i];
                    break;
                }
            }

            // Create new definition if needed
            if (defIndex == SIZE_MAX) {
                m_recordFieldSets.push_back(fields);
                createRecordDefinition(fields);
                defIndex = m_recordDefIndices.back();
            }

            m_trackpointDefIndexMap[globalTpIndex] = defIndex;
            globalTpIndex++;
        }
    }

    std::cout << "  Record definitions created: " << m_recordDefIndices.size() << std::endl;
}

std::pair<uint8_t, uint8_t> ActivityFitBuilder::getSportValues() {
    // If user provided overrides, use them
    if (m_activity.sportOverride.has_value()) {
        uint8_t sport = m_activity.sportOverride.value();
        uint8_t subsport = m_activity.subsportOverride.value_or(0);
        return {sport, subsport};
    }

    // Map TCX sport to FIT
    if (m_activity.sport == "Running") {
        return {FIT_SPORT_RUNNING, 0};
    } else if (m_activity.sport == "Biking") {
        return {FIT_SPORT_CYCLING, 0};
    } else {
        return {FIT_SPORT_GENERIC, 0};
    }
}

int32_t ActivityFitBuilder::degreesToSemicircles(double degrees) {
    return static_cast<int32_t>(degrees * (2147483648.0 / 180.0));
}

uint16_t ActivityFitBuilder::metersPerSecondToMillimetersPerSecond(double mps) {
    return static_cast<uint16_t>(mps * 1000);
}

int ActivityFitBuilder::calculateHRZone(uint8_t hr, uint8_t maxHR) {
    double pct = static_cast<double>(hr) / maxHR;
    if (pct < 0.60) return 0;
    if (pct < 0.70) return 1;
    if (pct < 0.80) return 2;
    if (pct < 0.90) return 3;
    if (pct < 0.95) return 4;
    if (pct <= 1.00) return 5;
    return 6;
}

int ActivityFitBuilder::calculatePowerZone(uint16_t power, uint16_t ftp) {
    double pct = static_cast<double>(power) / ftp;
    if (pct < 0.55) return 0;
    if (pct < 0.75) return 1;
    if (pct < 0.90) return 2;
    if (pct < 1.05) return 3;
    if (pct < 1.20) return 4;
    if (pct < 1.50) return 5;
    return 6;
}

} // namespace tcx
