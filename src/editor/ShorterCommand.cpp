#include "ShorterCommand.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>

#include "ActivityShortener.hpp"
#include "CliUtils.hpp"

namespace darauble {

std::optional<ShorterReplaceOptions> parseShorterReplaceArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('s', "start", "New start, time from the beginning of the activity", "");
    parser.define('e', "end", "New end, time from the beginning of the activity", "");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    if (!parser.isSet("start") && !parser.isSet("end")) {
        error = "Missing --start and/or --end, at least one of them is required";
        return std::nullopt;
    }

    ShorterReplaceOptions options;

    for (const char* name : {"start", "end"}) {
        if (!parser.isSet(name)) continue;

        double seconds;

        if (!ActivityShortener::parseTime(parser[name].s(), seconds)) {
            error = std::string("Invalid --") + name + " value '" + parser[name].s() + "', expected [H:]MM:SS or seconds";
            return std::nullopt;
        }

        (std::string(name) == "start" ? options.start : options.end) = seconds;
    }

    if (options.start && options.end && *options.end <= *options.start) {
        error = "--end must be after --start";
        return std::nullopt;
    }

    options.inputFile = parser.positionals()[0];
    options.outputFile = parser.positionals()[1];

    std::error_code ec;

    if (std::filesystem::exists(options.outputFile, ec)
        && std::filesystem::equivalent(options.inputFile, options.outputFile, ec)) {
        error = "The new file must differ from the original";
        return std::nullopt;
    }

    return options;
}

void ShorterCommand::replace(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseShorterReplaceArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        ActivityShortener shortener(options->inputFile);
        const auto& info = shortener.info();

        ShortenRange range;
        range.start = options->start;
        range.end = options->end;

        ShortenStats stats = shortener.run(range, std::filesystem::path(options->outputFile));

        std::cout << "Activity length: " << ActivityShortener::formatTime(info.duration, true)
            << " -> " << ActivityShortener::formatTime(stats.elapsed, true)
            << " (" << ActivityShortener::formatTime(stats.startSec) << " - "
            << ActivityShortener::formatTime(stats.endSec, stats.endSec == info.duration) << ")" << std::endl;

        if (!std::isnan(stats.distance)) {
            std::cout << "Distance: " << std::fixed << std::setprecision(2) << stats.distance / 1000.0 << " km" << std::endl;
        }

        std::cout << "Laps: " << stats.lapsOld << " -> " << stats.lapsNew << std::endl;
        std::cout << "Records: " << stats.recordsOld << " -> " << stats.recordsNew << std::endl;
        std::cout << "Messages: " << stats.messagesOld << " -> " << stats.messagesNew
            << ", file size: " << stats.bytesOld << " -> " << stats.bytesNew << " bytes" << std::endl;

        for (const auto& note : stats.notes) {
            std::cout << "Note: " << note << std::endl;
        }

        std::cout << "Saved to " << options->outputFile << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

void ShorterCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " replace shorter [--start <time>] [--end <time>] <FIT file> <new FIT file>" << std::endl;
    std::cout << "      Cut the beginning and/or the end off a single-session activity, e.g. when" << std::endl;
    std::cout << "      the timer was not stopped. Records and the other repeating messages outside" << std::endl;
    std::cout << "      the range are dropped, the session, laps and the last device_info are adjusted." << std::endl;
    std::cout << "      Calories, steps, ascent/descent, time in zones and training load are not recomputed." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -s, --start <time>   New start, counted from the beginning of the activity." << std::endl;
    std::cout << "  -e, --end <time>     New end, counted from the beginning of the activity." << std::endl;
    std::cout << "                       At least one of --start and --end is required." << std::endl;
    std::cout << "                       Time is [H:]MM:SS or plain seconds, e.g. 33:58, 1:02:03 or 2038." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl;
}

const std::string ShorterCommand::description() {
    return "cut the beginning and/or the end of an activity";
}

} // namespace darauble
