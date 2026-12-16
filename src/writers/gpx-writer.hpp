#pragma once

#include "../parsers/gpx-export-scanner.hpp"
#include <string>

namespace darauble {

class GpxWriter {
public:
    // Write GPX file from scanner data
    // Returns true on success, false on error
    static bool write(const std::vector<GpxTrack>& tracks,
                     const std::string& outputPath,
                     std::string& errorMsg);

private:
    static std::string formatTimestamp(uint32_t fitTimestamp);
    static std::string getSportTypeName(uint8_t sport, uint8_t subSport);
};

} // namespace darauble
