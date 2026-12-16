#pragma once

#include "CourseDataModel.hpp"
#include "../writers/binary-writer.hpp"
#include "../writers/message-definition.hpp"
#include "../writers/data-message.hpp"
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;

namespace darauble {

class CourseFitBuilder {
private:
    CourseData& courseData;
    BinaryWriter writer;

    // Message definition tracking
    size_t fileIdDefIndex;
    size_t courseDefIndex;
    size_t lapDefIndex;
    size_t eventDefIndex;
    size_t recordDefIndex;
    size_t coursePointDefIndex;

    std::vector<std::unique_ptr<MessageDefinition>> definitions;
    std::vector<std::unique_ptr<DataMessage>> messages;

    // Helper methods to create message definitions
    void createFileIdDefinition();
    void createCourseDefinition();
    void createLapDefinition();
    void createEventDefinition();
    void createRecordDefinition();
    void createCoursePointDefinition();

    // Helper methods to create data messages
    void createFileIdMessage();
    void createCourseMessage();
    void createLapMessages();
    void createEventMessage(bool isStart, uint32_t timestamp);
    void createRecordMessages();
    void createCoursePointMessage(const Waypoint& waypoint, uint32_t messageIndex);

    // Convert meters per second to millimeters per second
    uint16_t msToMms(double ms) const;

public:
    explicit CourseFitBuilder(CourseData& data);

    // Build all messages
    void build();

    // Write to file
    void save(const fs::path& outputPath);
};

} // namespace darauble
