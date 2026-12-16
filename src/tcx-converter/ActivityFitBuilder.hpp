#pragma once

#include "TcxDataModel.hpp"
#include "../writers/binary-writer.hpp"
#include "../writers/message-definition.hpp"
#include "../writers/data-message.hpp"
#include <memory>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <filesystem>

namespace fs = std::filesystem;

namespace tcx {

struct TimeInZoneData {
    std::vector<uint32_t> hrZoneTimes;      // milliseconds in each zone (7 zones)
    std::vector<uint32_t> powerZoneTimes;   // milliseconds in each zone (7 zones)
    uint8_t maxHeartRate;
    uint8_t thresholdHeartRate;
    uint16_t functionalThresholdPower;
};

class ActivityFitBuilder {
public:
    ActivityFitBuilder(const Activity& activity, darauble::BinaryWriter& writer);

    void build();
    void save(const fs::path& outputPath);

private:
    const Activity& m_activity;
    darauble::BinaryWriter& m_writer;

    std::vector<std::unique_ptr<darauble::MessageDefinition>> m_definitions;
    std::vector<std::unique_ptr<darauble::DataMessage>> m_messages;

    // Definition indices
    size_t m_fileIdDefIndex;
    size_t m_fileCreatorDefIndex;
    size_t m_deviceInfoDefIndex;
    size_t m_activityDefIndex;
    size_t m_sessionDefIndex;
    size_t m_timeInZoneDefIndex;
    size_t m_lapDefIndex;
    std::vector<size_t> m_recordDefIndices;  // Multiple definitions for redefinition

    // Aggregated data (calculated during build)
    struct SessionData {
        time_t timestamp;
        time_t startTime;
        uint32_t totalElapsedTime;  // milliseconds
        uint32_t totalTimerTime;    // milliseconds
        uint32_t totalDistance;     // centimeters
        uint16_t totalCalories;
        double avgSpeed;            // m/s
        double maxSpeed;            // m/s
        uint8_t avgHeartRate;
        uint8_t maxHeartRate;
        uint8_t minHeartRate;
        uint8_t avgCadence;
        uint8_t maxCadence;
        uint16_t avgPower;
        uint16_t maxPower;
        uint16_t totalAscent;       // meters
        uint16_t totalDescent;      // meters
        int32_t startLat;           // semicircles
        int32_t startLong;          // semicircles
        int32_t endLat;             // semicircles
        int32_t endLong;            // semicircles
    };
    SessionData m_sessionData;
    TimeInZoneData m_timeInZoneData;

    // Definition creation
    void createFileIdDefinition();
    void createFileCreatorDefinition();
    void createDeviceInfoDefinition();
    void createActivityDefinition();
    void createSessionDefinition();
    void createTimeInZoneDefinition();
    void createLapDefinition();
    void createRecordDefinition(const std::unordered_set<std::string>& fields);

    // Message creation
    void createFileIdMessage();
    void createFileCreatorMessage();
    void createDeviceInfoMessages();
    void createActivityMessage();
    void createSessionMessage();
    void createTimeInZoneMessage();
    void createLapMessages();
    void createRecordMessages();

    // Helpers
    void calculateSessionData();
    void calculateTimeInZoneData();
    void analyzeRecordFields();
    std::pair<uint8_t, uint8_t> getSportValues();
    int32_t degreesToSemicircles(double degrees);
    uint16_t metersPerSecondToMillimetersPerSecond(double mps);
    int calculateHRZone(uint8_t hr, uint8_t maxHR);
    int calculatePowerZone(uint16_t power, uint16_t ftp);

    // Field set tracking for record redefinition
    std::vector<std::unordered_set<std::string>> m_recordFieldSets;
    std::unordered_map<size_t, size_t> m_trackpointDefIndexMap;  // Maps trackpoint index to definition index
};

} // namespace tcx
