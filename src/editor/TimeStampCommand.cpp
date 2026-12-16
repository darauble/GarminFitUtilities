#include "TimeStampCommand.hpp"
#include "../utils/time-utils.hpp"

#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>

#include <fit_profile_ext.hpp>

#include "binary-mapper.hpp"
#include "CliUtils.hpp"
#include "timestamp-scanner.hpp"

namespace darauble {

std::optional<TimeStampSetOptions> parseTimeStampSetArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('t', "time", "New start time, YYYY-MM-DD-HH:mm:ss", "");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    if (!parser.isSet("time")) {
        error = "Missing --time";
        return std::nullopt;
    }

    TimeStampSetOptions options;
    options.time = parser["time"].s();

    std::tm ts = {};
    std::istringstream ss(options.time);
    ss >> std::get_time(&ts, "%Y-%m-%d-%H:%M:%S");

    if (ss.fail()) {
        error = "Failed to parse --time '" + options.time + "', expected YYYY-MM-DD-HH:mm:ss";
        return std::nullopt;
    }

    options.file = parser.positionals()[0];
    options.newFile = parser.positionals()[1];

    return options;
}

void TimeStampCommand::show(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    CommandArgsParser parser = cli::makeParser();

    if (!cli::parseCommand(parser, argc, argv, 1, error)) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(parser.positionals()[0]);
        TimestampScanner scanner(mapper);
        scanner.scan();

        for (const auto& ts : scanner.timestampIds()) {
            uint64_t offset = ts.offset;
            int64_t garminTs = mapper.readU32(offset, ts.definition.architecture);
            std::time_t unixTs = time_utils::garminToUnix(garminTs);
            std::tm stdTs = *std::localtime(&unixTs);

            auto messageMeta = metadata::Profile::GetMesg(ts.definition.globalMessageNumber);

            std::cout << "Message #" << std::setw(3) << ts.definition.globalMessageNumber << " "
                << std::setw(16) << (messageMeta ? messageMeta->name : "")
                << " " << std::setw(16) << ts.fieldName << ":"
                << " Garmin " << garminTs
                << ", Unix " << unixTs
                // << " timestamp " << mapper.readU32(offset, ts.definition.architecture)
                << ", local " << std::put_time(&stdTs, "%Y-%m-%d-%H:%M:%S")
                << " @" << ts.offset << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void TimeStampCommand::set(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseTimeStampSetArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(options->file);
        TimestampScanner scanner(mapper);
        scanner.scan();

        int64_t newTs = 0;
        std::time_t unixTs;

        {
            std::tm ts = {};
            std::istringstream ss(options->time);
            ss >> std::get_time(&ts, "%Y-%m-%d-%H:%M:%S");
            
            if (ss.fail()) {
                throw std::runtime_error("Failed to parse the timestamp");
            }

            unixTs = std::mktime(&ts);
            newTs = time_utils::unixToGarmin(unixTs);
        }

        int64_t oldTs = 0;
        int64_t diff = 0;

        for (const auto& ts : scanner.timestampIds()) {
            uint64_t offset = ts.offset;
            int64_t recordTs = mapper.readU32(offset, ts.definition.architecture);

            if (oldTs == 0 || recordTs < oldTs) {
                oldTs = recordTs;
            }
        }

        diff = newTs - oldTs;

        std::cout << "New time: " << options->time << ", Unix " << unixTs << ", Garmin " << newTs
            << ", difference from oldest " << diff << " s." << std::endl;

        if (diff == 0) {
            std::cerr << "The new timestamp is the same as the oldest one." << std::endl;
            return;
        }

        // BinaryMapper newMapper(argv[5], mapper);
        uint64_t counter = 0;

        for (const auto& ts : scanner.timestampIds()) {
            uint64_t offset = ts.offset;
            int64_t oldTs = mapper.readU32(offset, ts.definition.architecture);
            int64_t newTs = oldTs + diff;
            
            offset = ts.offset;
            
            mapper.write(offset, (uint32_t)newTs, ts.definition.architecture);
            counter++;
        }

        mapper.writeCRC();
        mapper.save(options->newFile);
        std::cout << "Updated " << counter << " timestamps." << std::endl;
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
    
}

void TimeStampCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " show timestamp <file name>" << std::endl;
    std::cout << "      show all the messages that have timestamps in them and their offsets" << std::endl;
    std::cout << "  " << argv[0] << " set timestamp --time <timestamp> <file name> <new file name>" << std::endl;
    std::cout << "      Sets the given time stamp on *earliest* of the file's timestamp." << std::endl;
    std::cout << "      Updates all the other time stamps by difference between oldest original and new timestamp." << std::endl;
    std::cout << "      Writes the changes to a new file (or overwrites the old one if the same path is given)." << std::endl;
    std::cout << "      Time stamp format is YYYY-MM-DD-HH:mm:ss. 24 hours and note the dash between date and time." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -t, --time TIME      (set) New start time, YYYY-MM-DD-HH:mm:ss (local time)." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Example:" << std::endl;
    std::cout << "  " << argv[0] << " set timestamp --time 2026-10-01-06:30:00 activity.fit modified.fit" << std::endl;
}

const std::string TimeStampCommand::description() {
    return "show or modify the starting timestamp of the workout";
}


} // namespace darauble
