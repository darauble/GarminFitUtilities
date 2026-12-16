#include "session-scanner.hpp"
#include "time-utils.hpp"

#include <fit_profile_ext.hpp>
#include <fit.hpp>
#include <fit_file_id_mesg.hpp>
#include <fit_sport_mesg.hpp>
#include <fit_user_profile_mesg.hpp>
#include <fit_workout_mesg.hpp>

namespace darauble {

void SessionScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    if (d.globalMessageNumber == FIT_MESG_NUM_FILE_ID) {
        // Handle file_id message to read product ID (always) and serial number (DETAILS mode only)
        for (const auto& fieldDef : d.fields) {
            uint64_t fieldOffset = m.offset + fieldDef.offset;

            if (fieldDef.fieldNumber == fit::FileIdMesg::FieldDefNum::Product) {
                uint16_t product = mapper.readU16(fieldOffset, d.architecture);
                // Only set if valid (not INVALID and not 0, which indicates unknown/missing product)
                if (product != FIT_UINT16_INVALID && product != 0) {
                    activityData.productId = product;
                }
            } else if (scanMode == SessionScanMode::DETAILS && fieldDef.fieldNumber == fit::FileIdMesg::FieldDefNum::SerialNumber) {
                uint32_t serial = mapper.readU32(fieldOffset, d.architecture);
                if (serial != FIT_UINT32Z_INVALID) {
                    activityData.serialNumber = serial;
                }
            }
        }
    } else if (d.globalMessageNumber == FIT_MESG_NUM_SPORT) {
        // Handle sport message for primary sport determination
        uint8_t sport = 0;
        uint8_t subSport = 0;

        for (const auto& fieldDef : d.fields) {
            if (fieldDef.fieldNumber == fit::SportMesg::FieldDefNum::Sport) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                sport = mapper.read(fieldOffset);
            } else if (fieldDef.fieldNumber == fit::SportMesg::FieldDefNum::SubSport) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                subSport = mapper.read(fieldOffset);
            } else if (fieldDef.fieldNumber == fit::SportMesg::FieldDefNum::Name && (activityData.activityName.empty())) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                std::string activityName = mapper.readString(fieldOffset, fieldDef.size);
                activityData.activityName = activityName;
            }
        }

        activityData.primarySport = sport;
        activityData.primarySubSport = subSport;
    } else if (d.globalMessageNumber == FIT_MESG_NUM_WORKOUT) {
        // Handle workout message for activity name if not already set
        for (const auto& fieldDef : d.fields) {
            if (fieldDef.fieldNumber == fit::WorkoutMesg::FieldDefNum::WktName) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                std::string workoutName = mapper.readString(fieldOffset, fieldDef.size);
                activityData.activityName = workoutName;
            }
        }
    } else if (d.globalMessageNumber == FIT_MESG_NUM_USER_PROFILE) {
        // Handle user_profile message
        for (const auto& fieldDef : d.fields) {
            // Read weight (in ALL modes for MET calculation)
            if (fieldDef.fieldNumber == fit::UserProfileMesg::FieldDefNum::Weight) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                uint16_t rawWeight = mapper.readU16(fieldOffset, d.architecture);

                if (rawWeight != FIT_UINT16_INVALID && rawWeight != 0) {
                    // Get scale/offset from FIT profile
                    const fit::Profile::FIELD* fieldInfo =
                        metadata::Profile::GetField(
                            FIT_MESG_NUM_USER_PROFILE,
                            fit::UserProfileMesg::FieldDefNum::Weight
                        );

                    // Apply scale and offset to convert to kg
                    if (fieldInfo) {
                        double weight_kg = rawWeight;
                        if (fieldInfo->scale > 0) {
                            weight_kg /= static_cast<double>(fieldInfo->scale);
                        }
                        if (fieldInfo->offset != 0) {
                            weight_kg += fieldInfo->offset;
                        }

                        // Store in activityData (will be copied to sessions later)
                        activityData.weight = static_cast<float>(weight_kg);
                    }
                }
            }

            // Read user name (DETAILS mode only)
            if (scanMode == SessionScanMode::DETAILS &&
                fieldDef.fieldNumber == fit::UserProfileMesg::FieldDefNum::FriendlyName) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                std::string userName = mapper.readString(fieldOffset, fieldDef.size);
                if (!userName.empty()) {
                    activityData.userName = userName;
                }
            }
        }

    } else if (d.globalMessageNumber == FIT_MESG_NUM_SESSION) {
        // Handle session message for activity data
        SessionData session;
        
        for (const auto& fieldDef : d.fields) {
            uint64_t fieldOffset = m.offset + fieldDef.offset;
            
            switch (fieldDef.fieldNumber) {
                case fit::SessionMesg::FieldDefNum::Timestamp:
                    session.timestamp = time_utils::garminToUnix(mapper.readU32(fieldOffset, d.architecture));
                    break;
                    
                case fit::SessionMesg::FieldDefNum::Sport:
                    session.sport = mapper.read(fieldOffset);
                    break;
                    
                case fit::SessionMesg::FieldDefNum::SubSport:
                    session.subSport = mapper.read(fieldOffset);
                    break;
                    
                case fit::SessionMesg::FieldDefNum::TotalElapsedTime:
                    if (fieldDef.size == 4) {
                        uint32_t timeMs = mapper.readU32(fieldOffset, d.architecture);
                        session.totalElapsedTime = timeMs / 1000.0;  // Convert ms to seconds
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::TotalTimerTime:
                    if (fieldDef.size == 4) {
                        uint32_t timeMs = mapper.readU32(fieldOffset, d.architecture);
                        session.totalTimerTime = timeMs / 1000.0;  // Convert ms to seconds
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::TotalDistance:
                    if (fieldDef.size == 4) {
                        uint32_t distanceCm = mapper.readU32(fieldOffset, d.architecture);
                        if (distanceCm != FIT_UINT32_INVALID && distanceCm != 0) {  // Check for invalid values
                            session.totalDistance = distanceCm / 100.0;  // Convert cm to meters
                        }
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::TotalCalories:
                    if (fieldDef.size == 2) {
                        session.totalCalories = mapper.readU16(fieldOffset, d.architecture);
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::AvgSpeed:
                    if (fieldDef.size == 2) {
                        uint16_t speed = mapper.readU16(fieldOffset, d.architecture);
                        if (speed != FIT_UINT16_INVALID) {  // Accept even 0 speed (valid for some activities)
                            session.avgSpeed = speed;
                        }
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::AvgHeartRate:
                    {
                        uint8_t hr = mapper.read(fieldOffset);
                        if (hr != FIT_UINT8_INVALID && hr != 0) {  // Check for invalid values
                            session.avgHeartRate = hr;
                        }
                    }
                    break;
                    
                case fit::SessionMesg::FieldDefNum::MaxHeartRate:
                    {
                        uint8_t hr = mapper.read(fieldOffset);
                        if (hr != FIT_UINT8_INVALID && hr != 0) {  // Check for invalid values
                            session.maxHeartRate = hr;
                        }
                    }
                    break;
                    
                case 151:  // Total sets field (for strength training)
                    if (fieldDef.size == 2) {
                        uint16_t sets = mapper.readU16(fieldOffset, d.architecture);
                        if (sets != FIT_UINT16_INVALID && sets != 0) {
                            session.totalSets = sets;
                        }
                    }
                    break;

                case fit::SessionMesg::FieldDefNum::NumLaps:
                    if (fieldDef.size == 2) {
                        uint16_t laps = mapper.readU16(fieldOffset, d.architecture);
                        if (laps != FIT_UINT16_INVALID) {
                            session.numLaps = laps;
                        }
                    }
                    break;

                case 221:  // Impact Load field (extended, from fit_profile_ext)
                    if (fieldDef.size == 4) {
                        uint32_t loadMeters = mapper.readU32(fieldOffset, d.architecture);
                        if (loadMeters != FIT_UINT32_INVALID && loadMeters != 0) {
                            session.impactLoad = loadMeters / 1000.0;  // Convert meters to kilometers
                        }
                    }
                    break;

                case fit::SessionMesg::FieldDefNum::TotalAscent:
                    if (fieldDef.size == 2) {
                        uint16_t ascent = mapper.readU16(fieldOffset, d.architecture);
                        if (ascent != FIT_UINT16_INVALID) {
                            session.totalAscent = ascent;
                        }
                    }
                    break;

                case fit::SessionMesg::FieldDefNum::TotalDescent:
                    if (fieldDef.size == 2) {
                        uint16_t descent = mapper.readU16(fieldOffset, d.architecture);
                        if (descent != FIT_UINT16_INVALID) {
                            session.totalDescent = descent;
                        }
                    }
                    break;
            }
        }

        // Read additional fields only in DETAILS mode
        if (scanMode == SessionScanMode::DETAILS) {
            for (const auto& fieldDef : d.fields) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;

                switch (fieldDef.fieldNumber) {
                    case 196:  // Resting calories (extended, from fit_profile_ext)
                        if (fieldDef.size == 2) {
                            session.restingCalories = mapper.readU16(fieldOffset, d.architecture);
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::TotalCycles:
                        {
                            uint32_t cycles = mapper.readU32(fieldOffset, d.architecture);
                            if (cycles != FIT_UINT32_INVALID && cycles != 0) {
                                session.totalCycles = cycles;
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::AvgCadence:
                        {
                            uint8_t cadence = mapper.read(fieldOffset);
                            if (cadence != FIT_UINT8_INVALID && cadence != 0) {
                                session.avgCadence = cadence;
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::TotalTrainingEffect:
                        {
                            uint8_t te = mapper.read(fieldOffset);
                            if (te != FIT_UINT8_INVALID && te != 0) {
                                const fit::Profile::FIELD* fieldInfo = metadata::Profile::GetField(FIT_MESG_NUM_SESSION, fit::SessionMesg::FieldDefNum::TotalTrainingEffect);
                                if (fieldInfo && fieldInfo->scale > 0) {
                                    session.totalTrainingEffect = te / static_cast<float>(fieldInfo->scale);
                                }
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::TotalAnaerobicTrainingEffect:
                        {
                            uint8_t ate = mapper.read(fieldOffset);
                            if (ate != FIT_UINT8_INVALID && ate != 0) {
                                const fit::Profile::FIELD* fieldInfo = metadata::Profile::GetField(FIT_MESG_NUM_SESSION, fit::SessionMesg::FieldDefNum::TotalAnaerobicTrainingEffect);
                                if (fieldInfo && fieldInfo->scale > 0) {
                                    session.totalAnaerobicTrainingEffect = ate / static_cast<float>(fieldInfo->scale);
                                }
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::TrainingLoadPeak:
                        {
                            int32_t load = mapper.readS32(fieldOffset, d.architecture);
                            if (load != FIT_SINT32_INVALID && load != 0) {
                                const fit::Profile::FIELD* fieldInfo = metadata::Profile::GetField(FIT_MESG_NUM_SESSION, fit::SessionMesg::FieldDefNum::TrainingLoadPeak);
                                if (fieldInfo && fieldInfo->scale > 0) {
                                    session.trainingLoadPeak = load / static_cast<float>(fieldInfo->scale);
                                }
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::AvgTemperature:
                        {
                            int8_t temp = mapper.readS(fieldOffset);
                            if (temp != FIT_SINT8_INVALID) {
                                session.avgTemperature = temp;
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::MinTemperature:
                        {
                            int8_t temp = mapper.readS(fieldOffset);
                            if (temp != FIT_SINT8_INVALID) {
                                session.minTemperature = temp;
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::MaxTemperature:
                        {
                            int8_t temp = mapper.readS(fieldOffset);
                            if (temp != FIT_SINT8_INVALID) {
                                session.maxTemperature = temp;
                            }
                        }
                        break;

                    case fit::SessionMesg::FieldDefNum::AvgRespirationRate:
                        {
                            uint8_t rr = mapper.read(fieldOffset);
                            if (rr != FIT_UINT8_INVALID) {
                                session.avgRespirationRate = rr;
                            }
                        }
                        break;
                    case fit::SessionMesg::FieldDefNum::EnhancedAvgRespirationRate:
                        {
                            // uint16, scale 100 (16.75 brpm = 1675)
                            uint16_t rr = mapper.readU16(fieldOffset, d.architecture);
                            if (rr != FIT_UINT16_INVALID) {
                                session.avgRespirationRate = static_cast<uint8_t>((rr + 50) / 100);
                            }
                        }
                        break;
                    case 178:  // Sweat Loss field
                        {
                            uint16_t sweat = mapper.readU16(fieldOffset, d.architecture);
                            if (sweat != FIT_UINT16_INVALID) {
                                session.sweatLoss = sweat;
                            }
                        }
                        break;
                }
            }
        }

        // Only add sessions that have meaningful data
        if (session.sport > 0 || session.totalElapsedTime > 0) {
            // Copy user name and weight from activityData to session
            session.userName = activityData.userName;
            session.weight = activityData.weight;
            activityData.sessions.push_back(session);
        }
    } else if (scanMode == SessionScanMode::DETAILS && d.globalMessageNumber == FIT_MESG_NUM_DEVICE_STATUS) {
        // Handle device_status message to track battery level (DETAILS mode only)
        for (const auto& fieldDef : d.fields) {
            if (fieldDef.fieldNumber == 2) {  // battery_status field
                uint64_t fieldOffset = m.offset + fieldDef.offset;
                uint8_t batteryStatus = mapper.read(fieldOffset);

                if (batteryStatus != FIT_UINT8_INVALID) {
                    // If this is the first battery reading, store it as start
                    if (activityData.batteryStart == FIT_UINT8_INVALID) {
                        activityData.batteryStart = batteryStatus;
                    }
                    // Always update the end value (last reading)
                    activityData.batteryEnd = batteryStatus;
                }
            }
        }
    } else if (scanMode == SessionScanMode::DETAILS && d.globalMessageNumber == FIT_MESG_NUM_SENSOR_SETTINGS) {
        // Handle sensor_settings message to collect paired sensors (DETAILS mode only)
        uint32_t antId = FIT_UINT32Z_INVALID;
        std::string sensorName;

        for (const auto& fieldDef : d.fields) {
            uint64_t fieldOffset = m.offset + fieldDef.offset;

            if (fieldDef.fieldNumber == 0) {  // ant_id field
                antId = mapper.readU32(fieldOffset, d.architecture);
            } else if (fieldDef.fieldNumber == 2) {  // name field
                sensorName = mapper.readString(fieldOffset, fieldDef.size);
            }
        }

        // Store sensor if it has valid ANT ID
        if (antId != FIT_UINT32Z_INVALID && antId != 0) {
            SensorInfo sensor;
            sensor.antId = antId;
            sensor.name = sensorName.empty() ? "Unknown Sensor" : sensorName;

            size_t sensorIndex = activityData.sensors.size();
            activityData.sensors.push_back(sensor);
            sensorsByAntId[antId] = sensorIndex;
        }
    } else if (scanMode == SessionScanMode::DETAILS && d.globalMessageNumber == FIT_MESG_NUM_DEVICE_INFO) {
        // Handle device_info message to get sensor battery/serial info (DETAILS mode only)
        uint32_t antId = FIT_UINT32Z_INVALID;
        uint32_t serialNumber = FIT_UINT32Z_INVALID;
        uint8_t batteryLevel = FIT_UINT8_INVALID;
        uint8_t batteryStatus = FIT_UINT8_INVALID;
        std::string productName;
        uint8_t deviceIndex = FIT_UINT8_INVALID;

        for (const auto& fieldDef : d.fields) {
            uint64_t fieldOffset = m.offset + fieldDef.offset;

            switch (fieldDef.fieldNumber) {
                case 0:  // DeviceIndex
                    deviceIndex = mapper.read(fieldOffset);
                    break;
                case 3:  // SerialNumber
                    serialNumber = mapper.readU32(fieldOffset, d.architecture);
                    break;
                case 11:  // BatteryStatus
                    batteryStatus = mapper.read(fieldOffset);
                    break;
                case 24:  // ANT ID (confirmed by garmin-edit)
                    antId = mapper.readU32(fieldOffset, d.architecture);
                    break;
                case 27:  // ProductName
                    productName = mapper.readString(fieldOffset, fieldDef.size);
                    break;
                case 32:  // BatteryLevel
                    batteryLevel = mapper.read(fieldOffset);
                    break;
            }
        }

        // Skip main device (deviceIndex == 0) as it's tracked separately
        if (deviceIndex == 0) {
            return;
        }

        // Store device_info for later processing (after sensor_settings are read)
        DeviceInfoTemp temp;
        temp.antId = antId;
        temp.serialNumber = serialNumber;
        temp.batteryLevel = batteryLevel;
        temp.batteryStatus = batteryStatus;
        temp.productName = productName;
        temp.deviceIndex = deviceIndex;
        pendingDeviceInfo.push_back(temp);
    }
}

void SessionScanner::end() {
    // Process all pending device_info messages now that sensor_settings have been read
    if (scanMode == SessionScanMode::DETAILS) {
        for (const auto& devInfo : pendingDeviceInfo) {
            // Try to match with sensor_settings by ANT ID
            if (devInfo.antId != FIT_UINT32Z_INVALID && devInfo.antId != 0) {
                auto it = sensorsByAntId.find(devInfo.antId);
                if (it != sensorsByAntId.end()) {
                    // Update existing sensor from sensor_settings
                    SensorInfo& sensor = activityData.sensors[it->second];

                    // Only update serial number on first occurrence
                    if (sensor.serialNumber == FIT_UINT32Z_INVALID && devInfo.serialNumber != FIT_UINT32Z_INVALID) {
                        sensor.serialNumber = devInfo.serialNumber;
                    }

                    // Track battery level start and end (like main device battery)
                    if (devInfo.batteryLevel != FIT_UINT8_INVALID) {
                        if (sensor.batteryLevelStart == FIT_UINT8_INVALID) {
                            sensor.batteryLevelStart = devInfo.batteryLevel;
                        }
                        sensor.batteryLevelEnd = devInfo.batteryLevel;  // Always update end value
                    }
                    if (devInfo.batteryStatus != FIT_UINT8_INVALID) {
                        sensor.batteryStatus = devInfo.batteryStatus;
                    }

                    // Use ProductName if sensor name is still "Unknown Sensor"
                    if (sensor.name == "Unknown Sensor" && !devInfo.productName.empty()) {
                        sensor.name = devInfo.productName;
                    }
                } else {
                    // ANT sensor not in sensor_settings - check if already added or create new entry
                    if (devInfo.serialNumber != FIT_UINT32Z_INVALID &&
                        processedDeviceSerials.count(devInfo.serialNumber) > 0) {
                        // Already added - find and update battery end value
                        for (auto& sensor : activityData.sensors) {
                            if (sensor.serialNumber == devInfo.serialNumber) {
                                if (devInfo.batteryLevel != FIT_UINT8_INVALID) {
                                    sensor.batteryLevelEnd = devInfo.batteryLevel;
                                }
                                if (devInfo.batteryStatus != FIT_UINT8_INVALID) {
                                    sensor.batteryStatus = devInfo.batteryStatus;
                                }
                                break;
                            }
                        }
                    } else {
                        // Create new sensor entry
                        SensorInfo sensor;
                        sensor.antId = devInfo.antId;
                        sensor.serialNumber = devInfo.serialNumber;
                        sensor.batteryLevelStart = devInfo.batteryLevel;
                        sensor.batteryLevelEnd = devInfo.batteryLevel;
                        sensor.batteryStatus = devInfo.batteryStatus;
                        sensor.name = devInfo.productName.empty() ? "Unknown Sensor" : devInfo.productName;

                        activityData.sensors.push_back(sensor);
                        if (devInfo.serialNumber != FIT_UINT32Z_INVALID) {
                            processedDeviceSerials.insert(devInfo.serialNumber);
                        }
                    }
                }
            } else {
                // Bluetooth sensor (no ANT ID) - check if already added or add directly if has battery or serial
                if ((devInfo.batteryLevel != FIT_UINT8_INVALID || devInfo.batteryStatus != FIT_UINT8_INVALID) &&
                    devInfo.serialNumber != FIT_UINT32Z_INVALID) {

                    if (processedDeviceSerials.count(devInfo.serialNumber) > 0) {
                        // Already added - find and update battery end value
                        for (auto& sensor : activityData.sensors) {
                            if (sensor.serialNumber == devInfo.serialNumber) {
                                if (devInfo.batteryLevel != FIT_UINT8_INVALID) {
                                    sensor.batteryLevelEnd = devInfo.batteryLevel;
                                }
                                if (devInfo.batteryStatus != FIT_UINT8_INVALID) {
                                    sensor.batteryStatus = devInfo.batteryStatus;
                                }
                                break;
                            }
                        }
                    } else {
                        // Create new Bluetooth sensor entry
                        SensorInfo sensor;
                        sensor.serialNumber = devInfo.serialNumber;
                        sensor.batteryLevelStart = devInfo.batteryLevel;
                        sensor.batteryLevelEnd = devInfo.batteryLevel;
                        sensor.batteryStatus = devInfo.batteryStatus;
                        sensor.name = devInfo.productName.empty() ? "Bluetooth Sensor" : devInfo.productName;

                        activityData.sensors.push_back(sensor);
                        processedDeviceSerials.insert(devInfo.serialNumber);
                    }
                }
            }
        }
    }

    // Detect multisport activities: if we have multiple sessions, mark as multisport
    if (activityData.sessions.size() > 1) {
        activityData.primarySport = FIT_SPORT_MULTISPORT;
        activityData.primarySubSport = FIT_SUB_SPORT_GENERIC;
    } else {
        // If only one session, ensure primary sport/subsport are from that session
        if (!activityData.sessions.empty() && activityData.primarySport == FIT_SPORT_GENERIC) {
            activityData.primarySport = activityData.sessions[0].sport;
            activityData.primarySubSport = activityData.sessions[0].subSport;
        }
    }

    // Copy weight from activityData to all sessions (user_profile may come after session messages)
    for (auto& session : activityData.sessions) {
        session.weight = activityData.weight;
    }

    // Calculate MET for each session
    for (auto& session : activityData.sessions) {
        calculateMET(session);
    }
}

void SessionScanner::calculateMET(SessionData& session) {
    // MET = (Total Calories × 200) / (Weight_kg × 3.5 × Duration_minutes)
    session.met = 0.0f;

    // Check if we have all required data
    if (session.totalCalories == 0 || session.totalCalories == FIT_UINT16_INVALID) {
        std::cout << "  MET calculation skipped: No calories data." << std::endl;
        return;
    }

    if (session.weight <= 0.0f) {
        std::cout << "  MET calculation skipped: No valid weight data." << std::endl;
        return;
    }

    if (session.totalTimerTime <= 0.0) {
        std::cout << "  MET calculation skipped: No valid duration data." << std::endl;
        return;
    }

    // Calculate MET using double precision
    float metCalc = session.totalCalories / session.weight;

    std::cout << "  Calculated METhr: " << metCalc 
                << " (calories=" << session.totalCalories
                << ", weight=" << session.weight << " kg)" << std::endl;
    // Cast to float for storage
    session.met = metCalc;
}

} // namespace darauble