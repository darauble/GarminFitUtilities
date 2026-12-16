/**
 * Test program for FIT file writer
 * Creates an activity file with 10 records, a session, and a lap
 */

#include "binary-writer.hpp"
#include "binary-builder.hpp"
#include "field-utils.hpp"

#include <iostream>
#include <ctime>

using namespace darauble;

class TestActivityBuilder : public BinaryBuilder {
public:
    TestActivityBuilder(BinaryWriter& writer) : BinaryBuilder(writer) {}

    void createMessages() override {
        std::cout << "\n=== Creating FIT Activity File ===" << std::endl;

        // Current time as base timestamp (Unix)
        uint64_t baseTime = std::time(nullptr);
        std::cout << "Base timestamp (Unix): " << baseTime << std::endl;

        // Define file_id message
        std::cout << "\n--- Defining file_id message ---" << std::endl;
        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("product", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("serial_number", FIT_BASE_TYPE_UINT32Z)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);

        // Create file_id data
        std::cout << "Creating file_id data message" << std::endl;
        newDataMessage("file_id")
            .setField("type", static_cast<uint64_t>(4))  // FIT_FILE_ACTIVITY
            .setField("manufacturer", static_cast<uint64_t>(255))  // Development
            .setField("product", static_cast<uint64_t>(0))
            .setField("serial_number", static_cast<uint64_t>(12345))
            .setField("time_created", baseTime);

        // Define record message
        std::cout << "\n--- Defining record message ---" << std::endl;
        definitionMessage("record", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("distance", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("altitude", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("speed", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("cadence", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("power", FIT_BASE_TYPE_UINT16);

        // Create 10 record messages (simulating a short activity)
        std::cout << "\n--- Creating 10 record messages ---" << std::endl;
        // Starting position: approximately Vilnius, Lithuania
        int32_t baseLat = 548971660;   // ~54.8972° in semicircles
        int32_t baseLon = 238773080;   // ~23.8773° in semicircles

        for (int i = 0; i < 10; i++) {
            uint64_t timestamp = baseTime + i;
            int32_t lat = baseLat + (i * 100);  // Move slightly north
            int32_t lon = baseLon + (i * 50);   // Move slightly east
            uint32_t distance = i * 10000;      // 100 meters per second (distance in cm)
            uint16_t altitude = static_cast<uint16_t>((150 + i) * 5 + 500);  // ~150-159m
            uint16_t speed = 2778;              // ~10 km/h in mm/s
            uint8_t heartRate = static_cast<uint8_t>(145 + (i % 5));
            uint8_t cadence = static_cast<uint8_t>(85 + (i % 3));
            uint16_t power = static_cast<uint16_t>(200 + (i * 2));

            std::cout << "Record " << (i+1) << ": timestamp=" << timestamp
                      << ", lat=" << lat << ", lon=" << lon
                      << ", distance=" << distance << "cm"
                      << ", hr=" << static_cast<int>(heartRate) << "bpm" << std::endl;

            newDataMessage("record")
                .setField("timestamp", timestamp)
                .setField("position_lat", static_cast<int64_t>(lat))
                .setField("position_long", static_cast<int64_t>(lon))
                .setField("distance", static_cast<uint64_t>(distance))
                .setField("altitude", static_cast<uint64_t>(altitude))
                .setField("speed", static_cast<uint64_t>(speed))
                .setField("heart_rate", static_cast<uint64_t>(heartRate))
                .setField("cadence", static_cast<uint64_t>(cadence))
                .setField("power", static_cast<uint64_t>(power));
        }

        // Define lap message
        std::cout << "\n--- Defining lap message ---" << std::endl;
        definitionMessage("lap", 2)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("avg_speed", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("max_speed", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("avg_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("avg_cadence", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("max_cadence", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("total_calories", FIT_BASE_TYPE_UINT16);

        // Create lap message
        std::cout << "Creating lap data message" << std::endl;
        uint64_t lapEndTime = baseTime + 9;
        uint32_t elapsedTime = 9 * 1000;  // 9 seconds in ms
        uint32_t totalDistance = 90000;    // 900m in cm

        newDataMessage("lap")
            .setField("timestamp", lapEndTime)
            .setField("start_time", baseTime)
            .setField("start_position_lat", static_cast<int64_t>(baseLat))
            .setField("start_position_long", static_cast<int64_t>(baseLon))
            .setField("end_position_lat", static_cast<int64_t>(baseLat + 900))
            .setField("end_position_long", static_cast<int64_t>(baseLon + 450))
            .setField("total_elapsed_time", static_cast<uint64_t>(elapsedTime))
            .setField("total_timer_time", static_cast<uint64_t>(elapsedTime))
            .setField("total_distance", static_cast<uint64_t>(totalDistance))
            .setField("avg_speed", static_cast<uint64_t>(2778))
            .setField("max_speed", static_cast<uint64_t>(2900))
            .setField("avg_heart_rate", static_cast<uint64_t>(147))
            .setField("max_heart_rate", static_cast<uint64_t>(149))
            .setField("avg_cadence", static_cast<uint64_t>(86))
            .setField("max_cadence", static_cast<uint64_t>(87))
            .setField("total_calories", static_cast<uint64_t>(15));

        // Define session message
        std::cout << "\n--- Defining session message ---" << std::endl;
        definitionMessage("session", 3)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("total_calories", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("avg_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("avg_cadence", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("max_cadence", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("avg_speed", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("max_speed", FIT_BASE_TYPE_UINT16);

        // Create session message
        std::cout << "Creating session data message" << std::endl;
        newDataMessage("session")
            .setField("timestamp", lapEndTime)
            .setField("start_time", baseTime)
            .setField("start_position_lat", static_cast<int64_t>(baseLat))
            .setField("start_position_long", static_cast<int64_t>(baseLon))
            .setField("total_elapsed_time", static_cast<uint64_t>(elapsedTime))
            .setField("total_timer_time", static_cast<uint64_t>(elapsedTime))
            .setField("total_distance", static_cast<uint64_t>(totalDistance))
            .setField("sport", static_cast<uint64_t>(1))  // Cycling
            .setField("sub_sport", static_cast<uint64_t>(0))  // Generic
            .setField("total_calories", static_cast<uint64_t>(15))
            .setField("avg_heart_rate", static_cast<uint64_t>(147))
            .setField("max_heart_rate", static_cast<uint64_t>(149))
            .setField("avg_cadence", static_cast<uint64_t>(86))
            .setField("max_cadence", static_cast<uint64_t>(87))
            .setField("avg_speed", static_cast<uint64_t>(2778))
            .setField("max_speed", static_cast<uint64_t>(2900));

        // Define activity message
        std::cout << "\n--- Defining activity message ---" << std::endl;
        definitionMessage("activity", 4)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("num_sessions", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("event", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("event_type", FIT_BASE_TYPE_ENUM);

        // Create activity message
        std::cout << "Creating activity data message" << std::endl;
        newDataMessage("activity")
            .setField("timestamp", lapEndTime)
            .setField("total_timer_time", static_cast<uint64_t>(elapsedTime))
            .setField("num_sessions", static_cast<uint64_t>(1))
            .setField("type", static_cast<uint64_t>(0))    // Manual
            .setField("event", static_cast<uint64_t>(26))   // Activity
            .setField("event_type", static_cast<uint64_t>(1));  // Stop

        std::cout << "\n=== Message creation complete ===" << std::endl;
    }
};

int main(int argc, char* argv[]) {
    try {
        std::cout << "FIT Activity Writer Test Program" << std::endl;
        std::cout << "=================================" << std::endl;

        // Create writer
        BinaryWriter writer;

        // Create builder
        TestActivityBuilder builder(writer);

        // Build the FIT file
        builder.build();

        // Save to file
        std::string filename = (argc > 1) ? argv[1] : "test_activity.fit";
        writer.save(filename);

        std::cout << "\n✓ Success! FIT file written to: " << filename << std::endl;
        std::cout << "\nYou can validate this file using:" << std::endl;
        std::cout << "  java -jar FitCSVTool.jar -b " << filename << std::endl;
        std::cout << "  or import it into Garmin Connect" << std::endl;

        return 0;

    } catch (const std::exception& e) {
        std::cerr << "\n✗ Error: " << e.what() << std::endl;
        return 1;
    }
}
