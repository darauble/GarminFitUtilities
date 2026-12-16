#include "GpxToCourseConverter.hpp"
#include "GpxParser.hpp"
#include "CourseCalculator.hpp"
#include "CourseFitBuilder.hpp"
#include <iostream>

namespace darauble {

void GpxToCourseConverter::convert(const fs::path& gpxPath, const fs::path& fitPath,
                                   const CourseOptions& options) {
    std::cout << "\n=== GPX to FIT Course Conversion ===" << std::endl;
    std::cout << "Input:  " << gpxPath << std::endl;
    std::cout << "Output: " << fitPath << std::endl;

    // Step 1: Parse GPX file
    std::cout << "\n[1/5] Parsing GPX file..." << std::endl;
    CourseData courseData = GpxParser::parse(gpxPath);

    // Step 2: Calculate distances and speeds
    std::cout << "\n[2/5] Calculating distances and speeds..." << std::endl;
    CourseCalculator::calculateDistancesAndSpeeds(courseData, options);

    // Step 3: Generate laps
    std::cout << "\n[3/5] Generating laps..." << std::endl;
    CourseCalculator::generateLaps(courseData, options);

    // Step 4: Assign waypoints to track points
    std::cout << "\n[4/5] Assigning waypoints to track points..." << std::endl;
    CourseCalculator::assignWaypointsToTrackPoints(courseData);

    // Step 5: Build and write FIT file
    std::cout << "\n[5/5] Building FIT file..." << std::endl;
    CourseFitBuilder builder(courseData);
    builder.build();
    builder.save(fitPath);

    std::cout << "\n=== Conversion Complete ===" << std::endl;
}

} // namespace darauble
