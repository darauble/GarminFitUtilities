#include "DistanceCommand.hpp"

#include <cstring>
#include <iostream>
#include <iomanip>

#include "binary-mapper.hpp"
#include "CliUtils.hpp"
#include "distance-scanner.hpp"
#include "convert.hpp"
#include "formulae.hpp"

namespace darauble {

void DistanceCommand::show(int argc, char* argv[]) {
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
        DistanceScanner scanner(mapper);
        scanner.scan();

        double sessionDistance = scanner.getSessionDistance();
        const auto& coordinates = scanner.getRecordCoordinates();

        // Display activity distance from session message
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "Activity Distance: " << sessionDistance << " m";
        if (sessionDistance > 0) {
            std::cout << " (" << (sessionDistance / 1000.0) << " km)";
        }
        std::cout << std::endl;

        // Calculate distance from record messages using haversine
        if (coordinates.size() < 2) {
            std::cout << "Calculated Distance: N/A (insufficient GPS points: "
                      << coordinates.size() << ")" << std::endl;
            return;
        }

        double calculatedDistance = 0.0;
        size_t validSegments = 0;

        for (size_t i = 1; i < coordinates.size(); ++i) {
            const auto& prev = coordinates[i - 1];
            const auto& curr = coordinates[i];

            // Convert from semicircles to degrees
            double lat1 = fromInt32(prev.latitude);
            double lon1 = fromInt32(prev.longitude);
            double lat2 = fromInt32(curr.latitude);
            double lon2 = fromInt32(curr.longitude);

            // Calculate distance between consecutive points using haversine
            double segmentDistance = coordinates::haversine_degrees(lat1, lon1, lat2, lon2);
            calculatedDistance += segmentDistance;
            validSegments++;
        }

        std::cout << "Calculated Distance: " << calculatedDistance << " m";
        if (calculatedDistance > 0) {
            std::cout << " (" << (calculatedDistance / 1000.0) << " km)";
        }
        std::cout << std::endl;

        std::cout << "GPS Points: " << coordinates.size() << std::endl;

        // Show difference if both distances are available
        if (sessionDistance > 0 && calculatedDistance > 0) {
            double difference = calculatedDistance - sessionDistance;
            double percentDiff = (difference / sessionDistance) * 100.0;

            std::cout << "Difference: " << std::showpos << difference << " m"
                      << " (" << percentDiff << "%)" << std::noshowpos << std::endl;
        }

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

void DistanceCommand::help(int argc, char* argv[]) {
    std::cout << "Usage: " << argv[0] << " show distance <FIT file>" << std::endl;
    std::cout << "  Display distance information from a FIT activity file:" << std::endl;
    std::cout << "    - Activity Distance: from session message" << std::endl;
    std::cout << "    - Calculated Distance: calculated from GPS record points using haversine formula" << std::endl;
}

const std::string DistanceCommand::description() {
    return "display activity and calculated distance from FIT file";
}

} // namespace darauble