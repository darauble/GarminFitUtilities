#include "TcxToActivityConverter.hpp"
#include "TcxParser.hpp"
#include "ActivityFitBuilder.hpp"
#include "../writers/binary-writer.hpp"
#include <iostream>

namespace tcx {

void TcxToActivityConverter::convert(
    const fs::path& tcxPath,
    const fs::path& fitPath,
    std::optional<uint8_t> sportOverride,
    std::optional<uint8_t> subsportOverride)
{
    std::cout << "Converting TCX to FIT activity..." << std::endl;
    std::cout << "  Input:  " << tcxPath << std::endl;
    std::cout << "  Output: " << fitPath << std::endl;

    // Pass 1: Parse TCX file
    Activity activity = TcxParser::parse(tcxPath);
    activity.sportOverride = sportOverride;
    activity.subsportOverride = subsportOverride;

    std::cout << "  Sport: " << activity.sport << std::endl;
    std::cout << "  Laps: " << activity.laps.size() << std::endl;

    size_t totalTrackpoints = 0;
    for (const auto& lap : activity.laps) {
        totalTrackpoints += lap.trackpoints.size();
    }
    std::cout << "  Trackpoints: " << totalTrackpoints << std::endl;

    // Pass 2: Build FIT file
    darauble::BinaryWriter writer;
    ActivityFitBuilder builder(activity, writer);
    builder.build();
    builder.save(fitPath);

    std::cout << "Conversion complete!" << std::endl;
}

} // namespace tcx
