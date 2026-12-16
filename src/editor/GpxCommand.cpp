#include "GpxCommand.hpp"

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <vector>

#include "CliUtils.hpp"
#include "gpx-trkpt.hpp"

namespace darauble {

std::optional<GpxShowOptions> parseGpxShowArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('d', "distance", "Show the number of points and the total distance");

    if (!cli::parseCommand(parser, argc, argv, 1, error)) {
        return std::nullopt;
    }

    if (!parser["distance"].b()) {
        error = "Nothing to show, use --distance";
        return std::nullopt;
    }

    return GpxShowOptions {true, parser.positionals()[0]};
}

std::optional<GpxReplaceOptions> parseGpxReplaceArgs(int argc, char* argv[], std::string& error) {
    // --move takes two values (latitude and longitude), which the parser does not support,
    // and the values may be negative ("-33.9" would look like a switch). Take it out first.
    std::optional<GeoPoint> moveTo;
    std::vector<char*> rest(argv, argv + std::min(argc, cli::FIRST_ARG));

    for (int i = cli::FIRST_ARG; i < argc; i++) {
        std::string arg = argv[i];

        if (arg == "--") {
            rest.insert(rest.end(), argv + i, argv + argc);
            break;
        }

        bool isMove = arg == "--move" || arg == "-m";
        bool inlineMove = arg.rfind("--move=", 0) == 0;

        if (!isMove && !inlineMove) {
            rest.push_back(argv[i]);
            continue;
        }

        if (moveTo) {
            error = "--move given more than once";
            return std::nullopt;
        }

        GeoPoint point;

        if (inlineMove) {
            // --move=LAT,LON
            if (!geo::parseLatLon(arg.substr(7), point)) {
                error = "Invalid --move point '" + arg.substr(7) + "', expected LAT,LON in degrees";
                return std::nullopt;
            }
        } else {
            if (i + 2 >= argc) {
                error = "--move needs two values: LAT LON";
                return std::nullopt;
            }

            if (!geo::parseCoordinate(argv[i + 1], true, point.lat)) {
                error = std::string("Invalid --move latitude '") + argv[i + 1] + "', expected -90..90 degrees";
                return std::nullopt;
            }

            if (!geo::parseCoordinate(argv[i + 2], false, point.lon)) {
                error = std::string("Invalid --move longitude '") + argv[i + 2] + "', expected -180..180 degrees";
                return std::nullopt;
            }

            i += 2;
        }

        moveTo = point;
    }

    CommandArgsParser parser = cli::makeParser();
    parser.define('s', "session", "Update only the session start and end points");
    parser.define('a', "advanced", "Interpolate the GPX track for every record by distance");

    int restArgc = static_cast<int>(rest.size());
    rest.push_back(nullptr);

    if (parser.parse(restArgc, rest.data(), cli::FIRST_ARG) != 0) {
        error = parser.error();
        return std::nullopt;
    }

    const auto& files = parser.positionals();
    size_t expected = files.size() == 2 && moveTo ? 2 : 3;

    if (files.size() != expected) {
        error = "Expected 3 file arguments (FIT, GPX, new FIT)"
            + std::string(moveTo ? " or 2 (FIT, new FIT) with --move" : "")
            + ", got " + std::to_string(files.size());
        return std::nullopt;
    }

    GpxReplaceOptions options;
    options.sessionOnly = parser["session"].b();
    options.advanced = parser["advanced"].b();
    options.moveTo = moveTo;

    if (options.sessionOnly && options.advanced) {
        error = "--session and --advanced cannot be used together";
        return std::nullopt;
    }

    options.fitFile = files[0];

    if (expected == 3) {
        options.gpxFile = files[1];
        options.newFitFile = files[2];
    } else {
        options.newFitFile = files[1];

        if (options.advanced) {
            error = "--advanced needs a GPX file";
            return std::nullopt;
        }
    }

    return options;
}

void GpxCommand::show(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseGpxShowArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        auto trackpoints = parsers::ReadTrackpoints(options->gpxFile, true);

        if (trackpoints.empty()) {
            std::cerr << "No trackpoints found in " << options->gpxFile << std::endl;
            return;
        }

        std::cout << "Total points: " << trackpoints.size() << std::endl;
        std::cout << "Total distance: " << trackpoints.at(trackpoints.size() - 1).cumulative_distance << " m" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void GpxCommand::replace(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseGpxReplaceArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        TrackReplacer replacer(options->fitFile);
        std::vector<GeoPoint> gpx;

        if (!options->gpxFile.empty()) {
            gpx = TrackReplacer::readGpx(options->gpxFile);
        }

        TrackReplaceOptions run;
        run.sessionOnly = options->sessionOnly;
        run.advanced = options->advanced;
        run.moveTo = options->moveTo;

        std::error_code ec;

        if (fs::exists(options->newFitFile, ec) && fs::equivalent(options->newFitFile, options->fitFile, ec)) {
            std::cerr << "The new FIT file cannot be the original file." << std::endl;
            return;
        }

        TrackReplaceStats stats = replacer.run(options->gpxFile.empty() ? nullptr : &gpx, run, fs::path(options->newFitFile));

        if (options->gpxFile.empty()) {
            std::cout << "Moved the track";
        } else {
            std::cout << "Replaced the track with " << stats.sourcePoints << " GPX points ("
                      << std::fixed << std::setprecision(2) << stats.sourceDistance / 1000.0 << " km)";
            if (options->moveTo) std::cout << ", moved";
        }

        if (options->moveTo) std::cout << " to start at " << geo::formatLatLon(*options->moveTo);

        std::cout << "." << std::endl;
        std::cout << "Records: " << stats.records << ", sessions: " << stats.sessions << ", laps: " << stats.laps << std::endl;

        for (const auto& note : stats.notes) {
            std::cout << "Note: " << note << "." << std::endl;
        }

        std::cout << "Saved " << options->newFitFile << std::endl;
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void GpxCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " show gpx --distance <GPX file>" << std::endl;
    std::cout << "      Show the number of GPX trackpoints and the total distance." << std::endl;
    std::cout << "  " << argv[0] << " replace gpx [--session | --advanced] [--move LAT LON] <FIT file> <GPX file> <new FIT file>" << std::endl;
    std::cout << "      Replace coordinates in the FIT file with those from the GPX file. The records are matched" << std::endl;
    std::cout << "      with the GPX track by their distance; the start/end positions and the bounding boxes of" << std::endl;
    std::cout << "      the session and the laps are recalculated from the new record positions." << std::endl;
    std::cout << "  " << argv[0] << " replace gpx [--session] --move LAT LON <FIT file> <new FIT file>" << std::endl;
    std::cout << "      Move the activity's own track so that it starts at LAT LON." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -d, --distance       (show) Show the number of points and the total distance." << std::endl;
    std::cout << "  -a, --advanced       (replace) Interpolate along the GPX track, so that every record gets its own" << std::endl;
    std::cout << "                       point at its distance (recommended). Without it each record gets the next" << std::endl;
    std::cout << "                       GPX point at or after its distance." << std::endl;
    std::cout << "  -s, --session        (replace) Update only the session's start and end points" << std::endl;
    std::cout << "                       (sometimes useful for a different generic location)." << std::endl;
    std::cout << "  -m, --move LAT LON   (replace) Move the track (the GPX one, or the activity's own without a GPX" << std::endl;
    std::cout << "                       file) so that it starts at LAT LON, in decimal degrees (south and west are" << std::endl;
    std::cout << "                       negative, or use 33.92S 18.42E). The track is rotated over the globe, so its" << std::endl;
    std::cout << "                       shape, size and orientation to the north are kept. Also --move=LAT,LON." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl;
}

const std::string GpxCommand::description() {
    return "display GPX trackpoints with distance calculation, replace or move the track of an activity";
}

} // namespace darauble