#include "SportCommand.hpp"

#include <cstring>
#include <iostream>
#include <iomanip>

#include "../parsers/binary-mapper.hpp"
#include "../parsers/sport-replacer.hpp"
#include "CliUtils.hpp"

namespace darauble {

std::optional<SportReplaceOptions> parseSportReplaceArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('s', "sport", "Sport name or number", "");
    parser.define('u', "sub-sport", "Sub-sport name or number", "");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    if (!parser.isSet("sport")) {
        error = "Missing --sport";
        return std::nullopt;
    }

    SportReplaceOptions options;

    try {
        options.sport = SportReplacer::parseSportInput(parser["sport"].s());

        if (parser.isSet("sub-sport")) {
            options.subSport = SportReplacer::parseSubSportInput(parser["sub-sport"].s());
        }
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }

    options.inputFile = parser.positionals()[0];
    options.outputFile = parser.positionals()[1];

    return options;
}

void SportCommand::replace(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseSportReplaceArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        uint8_t newSport = options->sport;
        std::optional<uint8_t> newSubSport = options->subSport;
        std::string inputFile = options->inputFile;
        std::string outputFile = options->outputFile;

        // Load and parse the FIT file
        BinaryMapper mapper(inputFile.c_str());

        std::cout << "File size: " << mapper.size() << " bytes" << std::endl;

        mapper.parse();

        if (!mapper.isParsed()) {
            std::cerr << "Error: Failed to parse file" << std::endl;
            return;
        }

        std::cout << "File parsed successfully!" << std::endl;
        std::cout << "Header size: " << +mapper.header().headerSize << std::endl;
        std::cout << "Protocol version: " << +mapper.header().protocolVersion << std::endl;
        std::cout << "Profile version: " << mapper.header().profileVersion << std::endl;
        std::cout << "Data size: " << mapper.header().dataSize << " bytes" << std::endl;
        std::cout << "CRC: " << mapper.CRC() << std::endl;

        // Create sport replacer and configure
        SportReplacer replacer(mapper);
        replacer.setSport(newSport);

        if (newSubSport.has_value()) {
            replacer.setSubSport(newSubSport);
        }

        // Validate single-sport activity
        std::string validationError;
        if (!replacer.validateSingleSport(validationError)) {
            std::cerr << validationError << std::endl;
            return;
        }

        std::cout << std::endl << "Modifying sport fields..." << std::endl;

        // Perform replacement
        auto result = replacer.replace();

        if (!result.success) {
            std::cerr << "Error: " << result.errorMessage << std::endl;
            return;
        }

        // Report results
        std::cout << "Sport replacement completed successfully!" << std::endl;
        std::cout << "Sport fields modified: " << result.sportFieldsModified << std::endl;

        if (newSubSport.has_value()) {
            std::cout << "SubSport fields modified: " << result.subSportFieldsModified << std::endl;
        } else {
            std::cout << "SubSport fields: unchanged (not specified)" << std::endl;
        }

        // Display modified message types
        if (!result.messageTypesCounts.empty()) {
            std::cout << std::endl << "Modified messages by type:" << std::endl;
            for (const auto& [messageType, count] : result.messageTypesCounts) {
                std::cout << "  " << std::left << std::setw(20) << messageType
                          << ": " << count << std::endl;
            }
        }

        // Write CRC and save
        mapper.writeCRC();
        mapper.save(outputFile.c_str());

        std::cout << std::endl << "File saved to: " << outputFile << std::endl;

    } catch (const std::invalid_argument& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        std::cerr << "Use 'help' for usage information." << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

void SportCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " replace sport --sport SPORT [--sub-sport SUB_SPORT] <input file> <output file>" << std::endl;
    std::cout << std::endl;
    std::cout << "Description:" << std::endl;
    std::cout << "  Replaces sport and optionally subsport values in a FIT activity file." << std::endl;
    std::cout << "  Only works with single-sport activities (not multisport)." << std::endl;
    std::cout << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -s, --sport SPORT          Sport value to set (required)." << std::endl;
    std::cout << "                             Can be numeric (0-255) or string name (e.g., RUNNING, cycling)" << std::endl;
    std::cout << "  -u, --sub-sport SUB_SPORT  Subsport value to set (optional)." << std::endl;
    std::cout << "                             Can be numeric (0-255) or string name (e.g., TRAIL, Road)" << std::endl;
    std::cout << "                             If omitted, subsport fields are left unchanged" << std::endl;
    std::cout << "  -h, --help                 Show this help." << std::endl;
    std::cout << std::endl;
    std::cout << "Arguments:" << std::endl;
    std::cout << "  input file    Path to the input FIT file" << std::endl;
    std::cout << "  output file   Path to save the modified FIT file" << std::endl;
    std::cout << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  " << argv[0] << " replace sport --sport RUNNING activity.fit modified.fit" << std::endl;
    std::cout << "      Replace sport with RUNNING, leave subsport unchanged" << std::endl;
    std::cout << std::endl;
    std::cout << "  " << argv[0] << " replace sport --sport 1 --sub-sport TRAIL activity.fit modified.fit" << std::endl;
    std::cout << "      Replace sport with 1 (RUNNING) and subsport with TRAIL" << std::endl;
    std::cout << std::endl;
    std::cout << "  " << argv[0] << " replace sport --sport cycling --sub-sport road activity.fit modified.fit" << std::endl;
    std::cout << "      Replace sport with cycling and subsport with road (case-insensitive)" << std::endl;
}

const std::string SportCommand::description() {
    return "replace sport and subsport values in FIT activity files";
}

} // namespace darauble