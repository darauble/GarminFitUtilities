#include "ConvertCommand.hpp"

#include <cstring>
#include <iostream>
#include <filesystem>
#include "../parsers/binary-mapper.hpp"
#include "../parsers/gpx-export-scanner.hpp"
#include "../writers/gpx-writer.hpp"
#include "CliUtils.hpp"

namespace fs = std::filesystem;

namespace darauble {

void ConvertCommand::convert(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    // Command format: garmin-edit convert gpx <fit_file> <gpx_file>
    std::string error;
    CommandArgsParser parser = cli::makeParser();

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        std::cout << "Error: " << error << std::endl;
        help(argc, argv);
        return;
    }

    std::string subCommand = argv[2];
    std::string fitFile = parser.positionals()[0];
    std::string outputFile = parser.positionals()[1];

    if (subCommand == "gpx") {
        // Convert FIT to GPX
        if (!fs::exists(fitFile)) {
            std::cout << "Error: FIT file not found: " << fitFile << std::endl;
            return;
        }

        try {
            BinaryMapper mapper(fitFile);
            GpxExportScanner scanner(mapper);
            scanner.scan();

            if (!scanner.hasValidData()) {
                std::cout << "Error: No GPS coordinate data found in FIT file" << std::endl;
                return;
            }

            std::string errorMsg;
            if (!GpxWriter::write(scanner.getTracks(), outputFile, errorMsg)) {
                std::cout << "Error: Failed to write GPX file: " << errorMsg << std::endl;
                return;
            }

            std::cout << "Successfully exported to GPX: " << outputFile << std::endl;
        }
        catch (const std::exception& e) {
            std::cout << "Error: " << e.what() << std::endl;
        }
    }
    else {
        std::cout << "Error: Unknown convert subcommand: " << subCommand << std::endl;
        std::cout << "Supported subcommands: gpx, course" << std::endl;
        help(argc, argv);
    }
}

void ConvertCommand::help(int argc, char* argv[]) {
    std::cout << "\nUsage: " << argv[0] << " convert <subcommand> <input> <output>\n" << std::endl;
    std::cout << "Subcommands:" << std::endl;
    std::cout << "  gpx <fit_file> <gpx_file>      Convert FIT file to GPX format" << std::endl;
    std::cout << "  course <gpx_file> <fit_file>   Convert GPX file to FIT course format" << std::endl;
    std::cout << "\nExamples:" << std::endl;
    std::cout << "  " << argv[0] << " convert gpx activity.fit activity.gpx" << std::endl;
    std::cout << "  " << argv[0] << " convert course route.gpx route.fit" << std::endl;
}

const std::string ConvertCommand::description() {
    return "Convert between FIT and GPX formats";
}

} // namespace darauble
