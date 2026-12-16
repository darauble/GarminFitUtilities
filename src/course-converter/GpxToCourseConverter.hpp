#pragma once

#include "CourseDataModel.hpp"
#include <filesystem>

namespace fs = std::filesystem;

namespace darauble {

class GpxToCourseConverter {
public:
    // Convert GPX file to FIT course file
    static void convert(const fs::path& gpxPath, const fs::path& fitPath,
                       const CourseOptions& options);
};

} // namespace darauble
