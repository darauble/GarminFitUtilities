#include "CourseFitBuilder.hpp"
#include "CourseCalculator.hpp"
#include "convert.hpp"
#include <fit_profile.hpp>
#include <iostream>
#include <ctime>

namespace darauble {

CourseFitBuilder::CourseFitBuilder(CourseData& data)
    : courseData(data)
    , fileIdDefIndex(0)
    , courseDefIndex(0)
    , lapDefIndex(0)
    , eventDefIndex(0)
    , recordDefIndex(0)
    , coursePointDefIndex(0) {
}

void CourseFitBuilder::build() {
    std::cout << "CourseFitBuilder: Building FIT course file..." << std::endl;

    // Create message definitions (these define the structure)
    createFileIdDefinition();
    createCourseDefinition();
    createLapDefinition();
    createEventDefinition();
    createRecordDefinition();
    createCoursePointDefinition();

    // Create data messages (these contain the actual data)
    createFileIdMessage();
    createCourseMessage();
    createLapMessages();
    createEventMessage(true, courseData.trackPoints.front().timestamp.value());  // Timer start
    createRecordMessages();
    createEventMessage(false, courseData.trackPoints.back().timestamp.value());  // Timer stop

    std::cout << "CourseFitBuilder: Created " << messages.size() << " data messages" << std::endl;
}

void CourseFitBuilder::save(const fs::path& outputPath) {
    writer.writeEmptyHeader();
    writer.setProtocolVersion(20);
    writer.setProfileVersion(2117);

    // Write all messages
    for (size_t i = 0; i < messages.size(); ++i) {
        const auto& msg = messages[i];
        const auto* def = msg->getDefinition();

        // Write definition if not yet written
        if (!def->isWritten()) {
            writer.writeDefinitionMessage(*def);
            const_cast<MessageDefinition*>(def)->markAsWritten();
        }

        // Write data message
        writer.writeDataMessage(*msg);
    }

    writer.finalize();
    writer.save(outputPath);

    std::cout << "CourseFitBuilder: Saved FIT file to " << outputPath << std::endl;
}

void CourseFitBuilder::createFileIdDefinition() {
    auto def = std::make_unique<MessageDefinition>("file_id", 0);
    def->addFieldDefinition("type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("product", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("serial_number", FIT_BASE_TYPE_UINT32Z);
    def->calculateOffsets();

    fileIdDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createCourseDefinition() {
    // Calculate required size for course name (add 1 for null terminator)
    size_t nameSize = courseData.courseName.length() + 1;

    auto def = std::make_unique<MessageDefinition>("course", 1);
    def->addFieldDefinition("name", FIT_BASE_TYPE_STRING, nameSize);
    def->addFieldDefinition("sport", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM);
    def->calculateOffsets();

    courseDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createLapDefinition() {
    auto def = std::make_unique<MessageDefinition>("lap", 2);
    def->addFieldDefinition("message_index", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("end_position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("end_position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("total_ascent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_descent", FIT_BASE_TYPE_UINT16);
    def->calculateOffsets();

    lapDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createEventDefinition() {
    auto def = std::make_unique<MessageDefinition>("event", 3);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("event", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event_type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("event_group", FIT_BASE_TYPE_UINT8);
    def->calculateOffsets();

    eventDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createRecordDefinition() {
    auto def = std::make_unique<MessageDefinition>("record", 4);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("distance", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("altitude", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("speed", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_ascent", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("total_descent", FIT_BASE_TYPE_UINT16);
    def->calculateOffsets();

    recordDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createCoursePointDefinition() {
    // Find maximum waypoint name length
    size_t maxNameSize = 1;  // At least 1 for null terminator
    for (const auto& waypoint : courseData.waypoints) {
        size_t nameLen = waypoint.name.length() + 1;  // +1 for null terminator
        if (nameLen > maxNameSize) {
            maxNameSize = nameLen;
        }
    }

    auto def = std::make_unique<MessageDefinition>("course_point", 5);
    def->addFieldDefinition("message_index", FIT_BASE_TYPE_UINT16);
    def->addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32);
    def->addFieldDefinition("distance", FIT_BASE_TYPE_UINT32);
    def->addFieldDefinition("type", FIT_BASE_TYPE_ENUM);
    def->addFieldDefinition("name", FIT_BASE_TYPE_STRING, maxNameSize);
    def->calculateOffsets();

    coursePointDefIndex = definitions.size();
    definitions.push_back(std::move(def));
}

void CourseFitBuilder::createFileIdMessage() {
    auto msg = std::make_unique<DataMessage>("file_id", fileIdDefIndex, definitions[fileIdDefIndex].get());
    msg->initializeFields();

    msg->setField("type", static_cast<uint64_t>(FIT_FILE_COURSE));
    msg->setField("manufacturer", static_cast<uint64_t>(FIT_MANUFACTURER_DEVELOPMENT));
    msg->setField("product", static_cast<uint64_t>(65534));

    // Current time - DataMessage will convert to FIT timestamp automatically
    time_t now = time(nullptr);
    msg->setField("time_created", static_cast<uint64_t>(now));
    msg->setField("serial_number", static_cast<uint64_t>(0));

    messages.push_back(std::move(msg));
}

void CourseFitBuilder::createCourseMessage() {
    auto msg = std::make_unique<DataMessage>("course", courseDefIndex, definitions[courseDefIndex].get());
    msg->initializeFields();

    msg->setField("name", courseData.courseName);

    uint8_t sport, subSport;
    CourseCalculator::getSportValues(courseData.activityType, sport, subSport);
    msg->setField("sport", static_cast<uint64_t>(sport));
    msg->setField("sub_sport", static_cast<uint64_t>(subSport));

    messages.push_back(std::move(msg));
}

void CourseFitBuilder::createLapMessages() {
    for (size_t i = 0; i < courseData.laps.size(); ++i) {
        const Lap& lap = courseData.laps[i];
        auto msg = std::make_unique<DataMessage>("lap", lapDefIndex, definitions[lapDefIndex].get());
        msg->initializeFields();

        const TrackPoint& startPoint = courseData.trackPoints[lap.startIndex];
        const TrackPoint& endPoint = courseData.trackPoints[lap.endIndex];

        msg->setField("message_index", static_cast<uint64_t>(i));
        msg->setField("timestamp", static_cast<uint64_t>(lap.endTime));
        msg->setField("start_time", static_cast<uint64_t>(lap.startTime));
        msg->setField("start_position_lat", static_cast<int64_t>(fromDouble(startPoint.latitude)));
        msg->setField("start_position_long", static_cast<int64_t>(fromDouble(startPoint.longitude)));
        msg->setField("end_position_lat", static_cast<int64_t>(fromDouble(endPoint.latitude)));
        msg->setField("end_position_long", static_cast<int64_t>(fromDouble(endPoint.longitude)));

        uint32_t elapsedTime = (lap.endTime - lap.startTime) * 1000;  // Convert to milliseconds
        msg->setField("total_elapsed_time", static_cast<uint64_t>(elapsedTime));
        msg->setField("total_distance", static_cast<uint64_t>(lap.distance * 100));  // Convert to centimeters

        msg->setField("total_ascent", static_cast<uint64_t>(lap.totalAscent));
        msg->setField("total_descent", static_cast<uint64_t>(lap.totalDescent));

        messages.push_back(std::move(msg));
    }
}

void CourseFitBuilder::createEventMessage(bool isStart, uint32_t timestamp) {
    auto msg = std::make_unique<DataMessage>("event", eventDefIndex, definitions[eventDefIndex].get());
    msg->initializeFields();

    msg->setField("timestamp", static_cast<uint64_t>(timestamp));
    msg->setField("event", static_cast<uint64_t>(FIT_EVENT_TIMER));
    msg->setField("event_type", static_cast<uint64_t>(isStart ? FIT_EVENT_TYPE_START : FIT_EVENT_TYPE_STOP_ALL));
    msg->setField("event_group", static_cast<uint64_t>(0));

    messages.push_back(std::move(msg));
}

void CourseFitBuilder::createRecordMessages() {
    // Build a map of waypoints by their insertion index
    std::unordered_map<int, std::vector<const Waypoint*>> waypointsAtIndex;
    for (const Waypoint& waypoint : courseData.waypoints) {
        if (waypoint.insertAfterIndex >= 0) {
            waypointsAtIndex[waypoint.insertAfterIndex].push_back(&waypoint);
        }
    }

    uint32_t coursePointIndex = 0;

    for (size_t i = 0; i < courseData.trackPoints.size(); ++i) {
        const TrackPoint& point = courseData.trackPoints[i];

        // Create record message
        auto msg = std::make_unique<DataMessage>("record", recordDefIndex, definitions[recordDefIndex].get());
        msg->initializeFields();

        msg->setField("timestamp", static_cast<uint64_t>(point.timestamp.value()));
        msg->setField("position_lat", static_cast<int64_t>(fromDouble(point.latitude)));
        msg->setField("position_long", static_cast<int64_t>(fromDouble(point.longitude)));
        msg->setField("distance", static_cast<uint64_t>(point.distance * 100));  // cm
        msg->setField("altitude", static_cast<uint64_t>((point.elevation + 500) * 5));  // 1/5 m offset by 500m
        msg->setField("speed", static_cast<uint64_t>(msToMms(point.speed)));
        msg->setField("total_ascent", static_cast<uint64_t>(point.totalAscent));
        msg->setField("total_descent", static_cast<uint64_t>(point.totalDescent));

        messages.push_back(std::move(msg));

        // Check if any waypoints should be inserted after this record
        auto it = waypointsAtIndex.find(static_cast<int>(i));
        if (it != waypointsAtIndex.end()) {
            for (const Waypoint* waypoint : it->second) {
                createCoursePointMessage(*waypoint, coursePointIndex++);
            }
        }
    }
}

void CourseFitBuilder::createCoursePointMessage(const Waypoint& waypoint, uint32_t messageIndex) {
    auto msg = std::make_unique<DataMessage>("course_point", coursePointDefIndex,
                                             definitions[coursePointDefIndex].get());
    msg->initializeFields();

    // Use timestamp from the track point after which this waypoint is inserted
    int insertIdx = waypoint.insertAfterIndex;
    uint32_t timestamp = courseData.trackPoints[insertIdx].timestamp.value();

    msg->setField("message_index", static_cast<uint64_t>(messageIndex));
    msg->setField("timestamp", static_cast<uint64_t>(timestamp));
    msg->setField("position_lat", static_cast<int64_t>(fromDouble(waypoint.latitude)));
    msg->setField("position_long", static_cast<int64_t>(fromDouble(waypoint.longitude)));
    msg->setField("distance", static_cast<uint64_t>(waypoint.distanceAtPoint * 100));  // cm

    uint8_t coursePointType = CourseCalculator::mapWaypointToCoursePointType(waypoint.locusAction);
    msg->setField("type", static_cast<uint64_t>(coursePointType));
    msg->setField("name", waypoint.name);

    messages.push_back(std::move(msg));
}

uint16_t CourseFitBuilder::msToMms(double ms) const {
    return static_cast<uint16_t>(ms * 1000.0);
}

} // namespace darauble
