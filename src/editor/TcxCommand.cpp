#include "TcxCommand.hpp"
#include "../tcx-converter/TcxToActivityConverter.hpp"
#include "../metadata/sports.hpp"
#include <cstring>
#include <iostream>
#include <filesystem>
#include <algorithm>
#include <cctype>

#include "CliUtils.hpp"

namespace fs = std::filesystem;

namespace darauble {

std::optional<TcxOptions> parseTcxArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('s', "sport", "Override the sport", "");
    parser.define('u', "sub-sport", "Override the sub-sport (requires --sport)", "");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    TcxOptions options;

    if (parser.isSet("sport")) {
        std::string sportStr = parser["sport"].s();
        options.sport = TcxCommand::lookupSportInBiMap(sportStr);

        if (!options.sport.has_value()) {
            error = "Unknown sport '" + sportStr + "'";
            return std::nullopt;
        }

        options.subSport = 0;  // Generic
    }

    if (parser.isSet("sub-sport")) {
        if (!options.sport.has_value()) {
            error = "--sub-sport requires --sport";
            return std::nullopt;
        }

        std::string subsportStr = parser["sub-sport"].s();
        options.subSport = TcxCommand::lookupSubsportInBiMap(subsportStr);

        if (!options.subSport.has_value()) {
            error = "Unknown subsport '" + subsportStr + "'";
            return std::nullopt;
        }
    }

    options.tcxFile = parser.positionals()[0];
    options.fitFile = parser.positionals()[1];

    return options;
}

void TcxCommand::convert(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseTcxArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    std::optional<uint8_t> sportOverride = options->sport;
    std::optional<uint8_t> subsportOverride = options->subSport;
    const std::string& tcxPath = options->tcxFile;
    const std::string& fitPath = options->fitFile;

    // Validate input file exists
    if (!fs::exists(tcxPath)) {
        std::cerr << "Error: TCX file does not exist: " << tcxPath << std::endl;
        return;
    }

    // Warn if output exists
    if (fs::exists(fitPath)) {
        std::cout << "Warning: Output file already exists and will be overwritten: " << fitPath << std::endl;
    }

    // Perform conversion
    try {
        tcx::TcxToActivityConverter::convert(tcxPath, fitPath, sportOverride, subsportOverride);
        std::cout << "\nSuccess! Activity file created: " << fitPath << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "\nError during conversion: " << e.what() << std::endl;
    }
}

void TcxCommand::help(int argc, char* argv[]) {
    std::cout << "Usage: " << argv[0] << " convert tcx [--sport SPORT [--sub-sport SUB_SPORT]] <TCX file> <FIT file>" << std::endl;
    std::cout << std::endl;
    std::cout << "  Convert a Garmin TCX (Training Center XML) file to FIT activity format." << std::endl;
    std::cout << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -s, --sport SPORT          (Optional) Override sport type (e.g., running, cycling, walking)" << std::endl;
    std::cout << "  -u, --sub-sport SUB_SPORT  (Optional) Override subsport (e.g., treadmill, road, trail)," << std::endl;
    std::cout << "                             requires --sport" << std::endl;
    std::cout << "  -h, --help                 Show this help." << std::endl;
    std::cout << std::endl;
    std::cout << "Arguments:" << std::endl;
    std::cout << "  <TCX file>   Path to input TCX file" << std::endl;
    std::cout << "  <FIT file>   Path to output FIT activity file" << std::endl;
    std::cout << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  # Use sport from TCX file (Running, Biking, or Other)" << std::endl;
    std::cout << "  " << argv[0] << " convert tcx activity.tcx activity.fit" << std::endl;
    std::cout << std::endl;
    std::cout << "  # Override sport to walking" << std::endl;
    std::cout << "  " << argv[0] << " convert tcx --sport walking activity.tcx activity.fit" << std::endl;
    std::cout << std::endl;
    std::cout << "  # Override sport and subsport" << std::endl;
    std::cout << "  " << argv[0] << " convert tcx --sport training --sub-sport yoga activity.tcx activity.fit" << std::endl;
    std::cout << std::endl;
    std::cout << "Notes:" << std::endl;
    std::cout << "  - TCX sport field limited to: Running, Biking, Other" << std::endl;
    std::cout << "  - Override if you need specific sport/subsport not in TCX" << std::endl;
    std::cout << "  - Sport/subsport names are case-insensitive" << std::endl;
}

const std::string TcxCommand::description() {
    return "convert TCX file to FIT activity format";
}

std::optional<uint8_t> TcxCommand::lookupSportInBiMap(const std::string& sportName) {
    std::string upper = toUpperCase(sportName);
    try {
        uint8_t sportId = metadata::Sports::names.atValue(upper);
        return sportId;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<uint8_t> TcxCommand::lookupSubsportInBiMap(const std::string& subsportName) {
    std::string upper = toUpperCase(subsportName);
    try {
        uint8_t subsportId = metadata::Sports::subNames.atValue(upper);
        return subsportId;
    } catch (...) {
        return std::nullopt;
    }
}

std::string TcxCommand::toUpperCase(const std::string& str) {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    return result;
}

} // namespace darauble
