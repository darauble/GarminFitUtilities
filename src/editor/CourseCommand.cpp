#include "CourseCommand.hpp"
#include "../course-converter/GpxToCourseConverter.hpp"
#include "../course-converter/CourseDataModel.hpp"
#include <cstring>
#include <iostream>
#include <sstream>

#include "CliUtils.hpp"

namespace darauble {

std::optional<CourseCommandOptions> parseCourseArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('l', "lap", "Generate laps every N meters", 0.0);
    parser.define('s', "speed", "Speed in km/h", 0.0);
    parser.define('t', "gpx-timestamp", "Use GPX timestamps instead of calculated ones");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    CourseCommandOptions options;
    options.course.lapDistanceMeters = parser["lap"].d();
    options.course.speedKmh = parser["speed"].d();
    options.course.useGpxTimestamps = parser["gpx-timestamp"].b();

    if (options.course.lapDistanceMeters < 0) {
        error = "--lap must not be negative";
        return std::nullopt;
    }

    if (parser.isSet("speed") && options.course.speedKmh <= 0) {
        error = "--speed must be positive";
        return std::nullopt;
    }

    options.gpxFile = parser.positionals()[0];
    options.fitFile = parser.positionals()[1];

    return options;
}

void CourseCommand::set(int argc, char* argv[]) {
    std::cout << "WARNING: 'set course' is deprecated. Use 'convert course' instead.\n" << std::endl;
    convert(argc, argv);
}

void CourseCommand::convert(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto parsed = parseCourseArgs(argc, argv, error);

    if (!parsed) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    const std::string& gpxPath = parsed->gpxFile;
    const std::string& fitPath = parsed->fitFile;
    const CourseOptions& options = parsed->course;

    // Validate file paths
    if (!fs::exists(gpxPath)) {
        std::cerr << "Error: GPX file does not exist: " << gpxPath << std::endl;
        return;
    }

    // Check output file doesn't already exist (safety)
    if (fs::exists(fitPath)) {
        std::cout << "Warning: Output file already exists and will be overwritten: " << fitPath << std::endl;
    }

    // Perform conversion
    try {
        GpxToCourseConverter::convert(gpxPath, fitPath, options);
        std::cout << "\nSuccess! Course file created: " << fitPath << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "\nError during conversion: " << e.what() << std::endl;
    }
}

void CourseCommand::help(int argc, char* argv[]) {
    std::cout << "Usage: " << argv[0] << " convert course [--lap METERS] [--speed KMH] [--gpx-timestamp] <GPX file> <FIT course file>" << std::endl;
    std::cout << "       " << argv[0] << " set course [switches] <GPX file> <FIT course file>  (deprecated)" << std::endl;
    std::cout << std::endl;
    std::cout << "  Convert a GPX file to a Garmin FIT Course file." << std::endl;
    std::cout << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -l, --lap METERS     Generate laps every N meters (default: single lap)" << std::endl;
    std::cout << "  -s, --speed KMH      Override default speed for the activity type" << std::endl;
    std::cout << "  -t, --gpx-timestamp  Use GPX timestamps instead of calculated ones" << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl;
    std::cout << std::endl;
    std::cout << "Default speeds by activity type:" << std::endl;
    std::cout << "  walking: 6 km/h, hiking: 5 km/h, running: 9 km/h, cycling: 20 km/h" << std::endl;
    std::cout << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  " << argv[0] << " convert course route.gpx course.fit" << std::endl;
    std::cout << "  " << argv[0] << " convert course --lap 500 route.gpx course.fit" << std::endl;
    std::cout << "  " << argv[0] << " convert course --lap 1000 --speed 6 route.gpx course.fit" << std::endl;
    std::cout << "  " << argv[0] << " convert course --gpx-timestamp route.gpx course.fit" << std::endl;
    std::cout << std::endl;
    std::cout << "The GPX file should contain:" << std::endl;
    std::cout << "  - Track with name and points (lat, lon, elevation)" << std::endl;
    std::cout << "  - Optional: Locus extensions for activity type and waypoint actions" << std::endl;
}

const std::string CourseCommand::description() {
    return "convert GPX file to FIT course file";
}

} // namespace darauble
