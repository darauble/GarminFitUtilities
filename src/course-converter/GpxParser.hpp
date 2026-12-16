#pragma once

#include "CourseDataModel.hpp"
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

namespace darauble {

class GpxParseException : public std::runtime_error {
public:
    explicit GpxParseException(const std::string& message)
        : std::runtime_error("GPX Parse Error: " + message) {}
};

class GpxParser {
public:
    // Parse GPX file and extract course data
    static CourseData parse(const fs::path& gpxFilePath);

private:
    // Helper methods
    static ActivityType parseActivityType(const std::string& locusActivity);
    static uint32_t parseGpxTimestamp(const std::string& isoTimestamp);
};

} // namespace darauble
