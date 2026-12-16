#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <map>
#include <set>

#include "binary-scanner.hpp"
#include "sports.hpp"
#include "../utils/conversions.hpp"

#include <fit_profile.hpp>
#include <fit_session_mesg.hpp>
#include <fit.hpp>
#include <iostream>
#include <cstdio>

namespace darauble {

// Scan mode controls which fields are read from FIT files
enum class SessionScanMode {
    LIST,      // Read only fields needed for activity list (minimal, fast)
    DETAILS    // Read all session fields for detailed view (comprehensive, slower)
};

struct SessionData {
    // Fields always read (LIST mode - needed for activity list)
    time_t timestamp = 0;
    uint8_t sport = 0;
    uint8_t subSport = 0;
    double totalElapsedTime = 0.0;    // seconds
    double totalTimerTime = 0.0;      // seconds
    double totalDistance = 0.0;       // meters
    uint16_t totalCalories = 0;
    uint16_t avgSpeed = 0;            // m/s * 1000
    uint16_t avgHeartRate = 0;        // bpm
    uint16_t maxHeartRate = 0;        // bpm
    uint16_t totalSets = 0;           // total sets (for strength training)
    uint16_t numLaps = 0;             // number of laps/moves/poses (needed for Yoga/Pilates display)
    double impactLoad = 0.0;          // Impact Load (field 221, running activities) - kilometers
    uint16_t totalAscent = 0;         // meters
    uint16_t totalDescent = 0;        // meters
    float weight = 0.0f;              // User body weight in kg (from user_profile message)
    float met = 0.0f;                 // Metabolic Equivalent of Task (calculated)

    // Fields read only in DETAILS mode (for detail panel)
    uint32_t totalCycles = 0;         // total steps/strokes/revolutions
    uint8_t avgCadence = 0;           // spm/rpm
    float totalTrainingEffect = 0.0f; // final value (FIT: uint8 / 10.0)
    float totalAnaerobicTrainingEffect = 0.0f; // final value (FIT: uint8 / 10.0)
    float trainingLoadPeak = 0.0f;    // final value (FIT: sint32 / 65536.0)
    int8_t avgTemperature = FIT_SINT8_INVALID;        // Celsius
    int8_t minTemperature = FIT_SINT8_INVALID;      // Celsius (FIT_SINT8_INVALID)
    int8_t maxTemperature = FIT_SINT8_INVALID;      // Celsius (FIT_SINT8_INVALID)
    uint8_t avgRespirationRate = 0;   // breaths per minute
    uint16_t sweatLoss = 0;          // ml
    uint16_t restingCalories = FIT_UINT16_INVALID; // kcal (field 196, extended): resting part of totalCalories
    std::string userName;            // user name from user_profile message (field 67)

    std::string getSportName() const {
        // Special case: Generic subsport (0) shows parent sport name
        if (subSport == FIT_SUB_SPORT_GENERIC && sport != FIT_SPORT_INVALID) {
            auto sportIt = metadata::Sports::sportMetadata.find(sport);
            if (sportIt != metadata::Sports::sportMetadata.end()) {
                return sportIt->second.name;
            }
        }

        // Try subsport first (if not generic)
        if (subSport > 0) {
            auto subSportIt = metadata::Sports::subSportMetadata.find(subSport);
            if (subSportIt != metadata::Sports::subSportMetadata.end()) {
                return subSportIt->second.name;
            }
        }

        // Fall back to sport
        auto sportIt = metadata::Sports::sportMetadata.find(sport);
        if (sportIt != metadata::Sports::sportMetadata.end()) {
            return sportIt->second.name;
        }

        return "Unknown";
    }

    std::string getSportIcon() const {
        // Special case: Generic subsport (0) shows parent sport icon
        if (subSport == FIT_SUB_SPORT_GENERIC && sport != FIT_SPORT_INVALID) {
            auto sportIt = metadata::Sports::sportMetadata.find(sport);
            if (sportIt != metadata::Sports::sportMetadata.end()) {
                return sportIt->second.iconChar;
            }
        }

        // Try subsport first (if not generic)
        if (subSport > 0) {
            auto subSportIt = metadata::Sports::subSportMetadata.find(subSport);
            if (subSportIt != metadata::Sports::subSportMetadata.end()) {
                return subSportIt->second.iconChar;
            }
        }

        // Fall back to sport
        auto sportIt = metadata::Sports::sportMetadata.find(sport);
        if (sportIt != metadata::Sports::sportMetadata.end()) {
            return sportIt->second.iconChar;
        }

        return "";
    }

    std::string getFormattedTime(uint64_t timeSeconds) const {
        if (timeSeconds <= 0) return "--:--";
        int totalSeconds = static_cast<int>(timeSeconds);
        int hours = totalSeconds / 3600;
        int minutes = (totalSeconds % 3600) / 60;
        int seconds = totalSeconds % 60;
        
        if (hours > 0) {
            return std::to_string(hours) + ":" + 
                   (minutes < 10 ? "0" : "") + std::to_string(minutes) + ":" +
                   (seconds < 10 ? "0" : "") + std::to_string(seconds);
        } else {
            return std::to_string(minutes) + ":" + 
                   (seconds < 10 ? "0" : "") + std::to_string(seconds);
        }
    }

    std::string getFormattedDuration() const {
        return getFormattedTime(static_cast<uint64_t>(totalElapsedTime));

        // if (totalElapsedTime <= 0) return "--:--";
        // int totalSeconds = static_cast<int>(totalElapsedTime);
        // int hours = totalSeconds / 3600;
        // int minutes = (totalSeconds % 3600) / 60;
        // int seconds = totalSeconds % 60;
        
        // if (hours > 0) {
        //     return std::to_string(hours) + ":" + 
        //            (minutes < 10 ? "0" : "") + std::to_string(minutes) + ":" +
        //            (seconds < 10 ? "0" : "") + std::to_string(seconds);
        // } else {
        //     return std::to_string(minutes) + ":" + 
        //            (seconds < 10 ? "0" : "") + std::to_string(seconds);
        // }
    }

    std::string getFormattedTimerTime() const {
        return getFormattedTime(static_cast<uint64_t>(totalTimerTime));
    }
    
    std::string getFormattedDistance() const {
        return getFormattedDistance(sport, subSport);
    }
    
    std::string getFormattedDistance(uint8_t sportId, uint8_t subSportId) const {
        // Strength training-specific formatting (show sets as "Work")
        std::cout << "  SessionData::getFormattedDistance called. Sport: "
                  << static_cast<int>(sportId)
                  << ", SubSport: " << static_cast<int>(subSportId) << std::endl;
        if (sportId == FIT_SPORT_TRAINING && subSportId == FIT_SUB_SPORT_STRENGTH_TRAINING) {
            if (totalSets > 0) {
                return std::to_string(totalSets) + " sets";
            } else {
                return "-- sets";
            }
        }

        // Yoga/Pilates-specific formatting (show moves/poses as "Work")
        if ((sportId == FIT_SPORT_TRAINING || sportId == FIT_SPORT_FITNESS_EQUIPMENT) &&
            (subSportId == FIT_SUB_SPORT_YOGA || subSportId == FIT_SUB_SPORT_PILATES)) {
            if (numLaps > 0) {
                return std::to_string(numLaps) + " moves/poses";
            } else {
                return "-- moves/poses";
            }
        }

        // Swimming-specific formatting
        if (sportId == FIT_SPORT_SWIMMING) {
            // Check for invalid values using FIT SDK constants
            if (totalDistance <= 0 || totalDistance >= FIT_UINT32_INVALID) return "--";
            
            if (totalDistance < 2000.0) {
                // Show in meters for shorter distances
                char buffer[32];
                snprintf(buffer, sizeof(buffer), "%.0f", totalDistance);
                return std::string(buffer) + " m";
            }
        }
        
        // Default distance-based formatting
        if (totalDistance <= 0 || totalDistance >= FIT_UINT32_INVALID) return "--";
        
        double km = totalDistance / 1000.0;
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "%.2f", km);
        return std::string(buffer) + " km";
    }
    
    std::string getFormattedSpeed() const {
        return getFormattedSpeed(sport, subSport);
    }
    
    std::string getFormattedSpeed(uint8_t sportId, uint8_t subSportId) const {
        double speedKmh = 0.0;
        
        // Try to get speed from avgSpeed field first
        if (avgSpeed > 0 && avgSpeed < FIT_UINT16_INVALID) {
            double speedMs = avgSpeed / 1000.0;  // Convert from m/s * 1000 to m/s
            speedKmh = speedMs * 3.6;     // Convert to km/h
        }
        // Fallback: calculate speed from distance and time
        else if (totalDistance > 0 && totalDistance < FIT_UINT32_INVALID && 
                 totalElapsedTime > 0) {
            double distanceKm = totalDistance / 1000.0;  // Convert m to km
            double timeHours = totalElapsedTime / 3600.0;  // Convert seconds to hours
            speedKmh = distanceKm / timeHours;
        }
        
        // If still no valid speed
        if (speedKmh <= 0) {
            return "--";
        }
        
        // Strength training-specific formatting (show duration as "Result")
        if (sportId == FIT_SPORT_TRAINING && subSportId == FIT_SUB_SPORT_STRENGTH_TRAINING) {
            if (totalElapsedTime > 0) {
                int totalSeconds = static_cast<int>(totalElapsedTime);
                int minutes = totalSeconds / 60;
                int seconds = totalSeconds % 60;
                return std::to_string(minutes) + ":" + 
                       (seconds < 10 ? "0" : "") + std::to_string(seconds) + " duration";
            } else {
                return "--:-- duration";
            }
        }
        
        // Swimming-specific formatting
        if (sportId == FIT_SPORT_SWIMMING) {
            // Calculate pace per 100m
            double speedMs = speedKmh / 3.6;  // Convert km/h to m/s
            double pace100m = conversions::SpeedToSwimPace(speedMs);
            std::string paceStr = conversions::FormatSwimPace(pace100m);
            return paceStr + " /100m";
        }

        // Default formatting for other sports
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "%.2f", speedKmh);
        std::string speedStr(buffer);

        // Calculate pace in min/km using utility function
        std::string paceStr = conversions::FormatPaceFromSpeed(speedKmh);
        return speedStr + " km/h, " + paceStr + " /km";
    }
    
    std::string getFormattedHeartRate() const {
        if (avgHeartRate <= 0) return "--";
        return std::to_string(avgHeartRate);
    }

    std::string getFormattedLaps() const {
        if (numLaps <= 0) return "--";
        return std::to_string(numLaps);
    }

    // Garmin Connect's "Active Calories": total minus the resting (BMR) part.
    // Returns -1 when either value is missing.
    int getActiveCalories() const {
        if (totalCalories == 0 || totalCalories == FIT_UINT16_INVALID ||
            restingCalories == FIT_UINT16_INVALID || restingCalories > totalCalories) {
            return -1;
        }
        return totalCalories - restingCalories;
    }

    std::string getFormattedImpactLoad() const {
        if (impactLoad <= 0.0) return "--";
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "%.2f", impactLoad);
        return std::string(buffer) + " km";
    }

    std::string getFormattedAscent() const {
        if (totalAscent == 0) return "--";
        return std::to_string(totalAscent) + " m";
    }

    std::string getFormattedDescent() const {
        if (totalDescent == 0) return "--";
        return std::to_string(totalDescent) + " m";
    }
};

struct SensorInfo {
    std::string name;                      // Sensor name from sensor_settings or ProductName from device_info
    uint32_t antId = FIT_UINT32Z_INVALID;  // ANT ID from sensor_settings
    uint32_t serialNumber = FIT_UINT32Z_INVALID;  // Serial number from device_info
    uint8_t batteryLevelStart = FIT_UINT8_INVALID;  // First battery percentage reading
    uint8_t batteryLevelEnd = FIT_UINT8_INVALID;    // Last battery percentage reading
    uint8_t batteryStatus = FIT_UINT8_INVALID;      // Battery status from device_info field 11

    // Get battery display string
    std::string getBatteryDisplay() const {
        if (batteryLevelStart != FIT_UINT8_INVALID && batteryLevelEnd != FIT_UINT8_INVALID) {
            if (batteryLevelStart == batteryLevelEnd) {
                // Same battery level (no significant decline)
                return std::to_string(batteryLevelStart) + "%";
            } else {
                // Show battery decline
                return std::to_string(batteryLevelStart) + "% → " + std::to_string(batteryLevelEnd) + "%";
            }
        } else if (batteryLevelStart != FIT_UINT8_INVALID) {
            // Only start value available
            return std::to_string(batteryLevelStart) + "%";
        } else if (batteryLevelEnd != FIT_UINT8_INVALID) {
            // Only end value available
            return std::to_string(batteryLevelEnd) + "%";
        } else if (batteryStatus != FIT_UINT8_INVALID) {
            // Battery status enum values: 1=new, 2=good, 3=ok, 4=low, 5=critical
            switch (batteryStatus) {
                case 1: return "New";
                case 2: return "Good";
                case 3: return "OK";
                case 4: return "Low";
                case 5: return "Critical";
                default: return "--";
            }
        }
        return "--";
    }
};

struct ActivityData {
    std::string fileName;
    std::string activityName;
    uint8_t primarySport = 0;
    uint8_t primarySubSport = 0;
    std::vector<SessionData> sessions;
    uint16_t productId = FIT_UINT16_INVALID;      // Device product ID from file_id message Field #2
    uint32_t serialNumber = FIT_UINT32Z_INVALID;  // Device serial number from file_id message Field #3
    uint8_t batteryStart = FIT_UINT8_INVALID;     // Battery percentage at start of activity
    uint8_t batteryEnd = FIT_UINT8_INVALID;       // Battery percentage at end of activity
    std::vector<SensorInfo> sensors;              // List of sensors used during activity
    std::string userName;                         // User name from user_profile message (field 67)
    float weight = 0.0f;                          // User body weight in kg (from user_profile message)

    // Aggregate data from all sessions
    SessionData getAggregatedData() const {
        if (sessions.empty()) return SessionData{};
        
        SessionData aggregated;
        aggregated.sport = primarySport;
        aggregated.subSport = primarySubSport;
        aggregated.timestamp = sessions[0].timestamp;  // Use first session timestamp
        aggregated.userName = userName;  // Copy user name from activity data

        // Sum up values from all sessions
        for (const auto& session : sessions) {
            aggregated.totalElapsedTime += session.totalElapsedTime;
            aggregated.totalTimerTime += session.totalTimerTime;
            aggregated.totalDistance += session.totalDistance;
            aggregated.totalCalories += session.totalCalories;
            aggregated.totalSets += session.totalSets;

            // Detail-only fields (sum them up)
            aggregated.totalCycles += session.totalCycles;
            aggregated.totalAscent += session.totalAscent;
            aggregated.totalDescent += session.totalDescent;
            aggregated.numLaps += session.numLaps;
            aggregated.trainingLoadPeak += session.trainingLoadPeak;
            aggregated.impactLoad += session.impactLoad;
            aggregated.met += session.met;
        }

        // Resting calories: summed only if every session has them.
        uint32_t resting = 0;
        for (const auto& session : sessions) {
            if (session.restingCalories == FIT_UINT16_INVALID) { resting = FIT_UINT16_INVALID; break; }
            resting += session.restingCalories;
        }
        aggregated.restingCalories = static_cast<uint16_t>(std::min<uint32_t>(resting, FIT_UINT16_INVALID));

        // Calculate weighted averages for heart rate, speed, and detail fields
        double totalTimeForAvg = 0;
        double weightedHR = 0;
        double weightedSpeed = 0;
        double weightedCadence = 0;
        double weightedTE = 0;
        double weightedAnaerobicTE = 0;
        double weightedTemp = 0;
        double weightedRespiration = 0;
        uint16_t maxHR = 0;
        int8_t minTemp = FIT_SINT8_INVALID; // FIT_SINT8_INVALID
        int8_t maxTemp = FIT_SINT8_INVALID; // FIT_SINT8_INVALID

        for (const auto& session : sessions) {
            if (session.totalElapsedTime > 0) {
                totalTimeForAvg += session.totalElapsedTime;
                weightedHR += session.avgHeartRate * session.totalElapsedTime;
                weightedSpeed += session.avgSpeed * session.totalElapsedTime;
                weightedCadence += session.avgCadence * session.totalElapsedTime;
                weightedTE += session.totalTrainingEffect * session.totalElapsedTime;
                weightedAnaerobicTE += session.totalAnaerobicTrainingEffect * session.totalElapsedTime;
                weightedTemp += session.avgTemperature * session.totalElapsedTime;
                weightedRespiration += session.avgRespirationRate * session.totalElapsedTime;
                maxHR = std::max(maxHR, session.maxHeartRate);
                if (session.minTemperature != FIT_SINT8_INVALID) {
                    minTemp = std::min(minTemp, session.minTemperature);
                }
                if (session.maxTemperature != FIT_SINT8_INVALID) {
                    maxTemp = std::min(maxTemp, session.maxTemperature);
                }
                aggregated.sweatLoss += session.sweatLoss;
            }
        }

        if (totalTimeForAvg > 0) {
            aggregated.avgHeartRate = static_cast<uint16_t>(weightedHR / totalTimeForAvg);
            aggregated.avgSpeed = static_cast<uint16_t>(weightedSpeed / totalTimeForAvg);
            aggregated.avgCadence = static_cast<uint8_t>(weightedCadence / totalTimeForAvg);
            aggregated.totalTrainingEffect = static_cast<float>(weightedTE / totalTimeForAvg);
            aggregated.totalAnaerobicTrainingEffect = static_cast<float>(weightedAnaerobicTE / totalTimeForAvg);
            aggregated.avgTemperature = static_cast<int8_t>(weightedTemp / totalTimeForAvg);
            aggregated.avgRespirationRate = static_cast<uint8_t>(weightedRespiration / totalTimeForAvg);
        }

        aggregated.maxHeartRate = maxHR;
        aggregated.minTemperature = minTemp;
        aggregated.maxTemperature = maxTemp;

        // Copy weight from first session (same for all sessions)
        if (!sessions.empty()) {
            aggregated.weight = sessions[0].weight;
        }

        return aggregated;
    }
    
    std::string getPrimarySportName() const {
        // Special case: Generic subsport (0) shows parent sport name
        if (primarySubSport == FIT_SUB_SPORT_GENERIC && primarySport != FIT_SPORT_INVALID) {
            auto sportIt = metadata::Sports::sportMetadata.find(primarySport);
            if (sportIt != metadata::Sports::sportMetadata.end()) {
                return sportIt->second.name;
            }
        }

        // Try subsport first (if not generic)
        if (primarySubSport > 0) {
            auto subSportIt = metadata::Sports::subSportMetadata.find(primarySubSport);
            if (subSportIt != metadata::Sports::subSportMetadata.end()) {
                return subSportIt->second.name;
            }
        }

        // Fall back to sport
        auto sportIt = metadata::Sports::sportMetadata.find(primarySport);
        if (sportIt != metadata::Sports::sportMetadata.end()) {
            return sportIt->second.name;
        }

        return "Unknown";
    }

    std::string getPrimarySportIcon() const {
        // Special case: Generic subsport (0) shows parent sport icon
        if (primarySubSport == FIT_SUB_SPORT_GENERIC && primarySport != FIT_SPORT_INVALID) {
            auto sportIt = metadata::Sports::sportMetadata.find(primarySport);
            if (sportIt != metadata::Sports::sportMetadata.end()) {
                return sportIt->second.iconChar;
            }
        }

        // Try subsport first (if not generic)
        if (primarySubSport > 0) {
            auto subSportIt = metadata::Sports::subSportMetadata.find(primarySubSport);
            if (subSportIt != metadata::Sports::subSportMetadata.end()) {
                return subSportIt->second.iconChar;
            }
        }

        // Fall back to sport
        auto sportIt = metadata::Sports::sportMetadata.find(primarySport);
        if (sportIt != metadata::Sports::sportMetadata.end()) {
            return sportIt->second.iconChar;
        }

        return "";
    }

    bool isMultisport() const {
        return primarySport == FIT_SPORT_MULTISPORT;
    }
};

class SessionScanner : public BinaryScanner {
private:
    std::string fileName;
    ActivityData activityData;
    SessionScanMode scanMode;

    // Temporary storage for sensor correlation (ANT ID -> sensor info index in activityData.sensors)
    std::map<uint32_t, size_t> sensorsByAntId;
    // Track all device_info messages by serial number to deduplicate
    std::set<uint32_t> processedDeviceSerials;

    // Temporary storage for device_info data (processed in end() after sensor_settings)
    struct DeviceInfoTemp {
        uint32_t antId;
        uint32_t serialNumber;
        uint8_t batteryLevel;
        uint8_t batteryStatus;
        std::string productName;
        uint8_t deviceIndex;
    };
    std::vector<DeviceInfoTemp> pendingDeviceInfo;

    // MET calculation helper
    void calculateMET(SessionData& session);

public:
    SessionScanner(std::string _fileName, BinaryMapper& _mapper, SessionScanMode _mode = SessionScanMode::LIST) :
        fileName(_fileName),
        BinaryScanner(_mapper),
        scanMode(_mode) {
        activityData.fileName = fileName;
    }
    
    virtual ~SessionScanner() = default;

    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;
    void end() override;
    
    const ActivityData& getData() const {
        return activityData;
    }
    
    bool hasData() const {
        return !activityData.sessions.empty() || activityData.primarySport > 0;
    }
};

} // namespace darauble