#include "gpx-writer.hpp"

#include <pugixml.hpp>
#include "../utils/time-utils.hpp"
#include "../metadata/sports.hpp"
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <locale>
#include <cstdio>

namespace darauble {

std::string GpxWriter::formatTimestamp(uint32_t fitTimestamp) {
    time_t unixTime = time_utils::garminToUnix(fitTimestamp);
    struct tm* timeinfo = gmtime(&unixTime);
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S.000Z", timeinfo);
    return std::string(buffer);
}

// Helper function to format double with period as decimal separator (locale-independent)
static std::string formatDouble(double value, int precision) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());  // Use C locale (always uses period)
    oss << std::fixed << std::setprecision(precision) << value;
    return oss.str();
}

std::string GpxWriter::getSportTypeName(uint8_t sport, uint8_t subSport) {
    // Use sportMetadata for friendly names
    auto it = metadata::Sports::sportMetadata.find(sport);
    std::string sportName;

    if (it != metadata::Sports::sportMetadata.end()) {
        sportName = it->second.name;
    } else {
        // Fallback to BiMap if metadata not loaded
        if (metadata::Sports::names.containsKey(sport)) {
            sportName = metadata::Sports::names.atKey(sport);
        } else {
            sportName = "other";
        }
    }

    // Convert to lowercase for GPX
    std::transform(sportName.begin(), sportName.end(), sportName.begin(), ::tolower);
    return sportName;
}

bool GpxWriter::write(const std::vector<GpxTrack>& tracks,
                      const std::string& outputPath,
                      std::string& errorMsg) {
    if (tracks.empty()) {
        errorMsg = "No tracks to export";
        return false;
    }

    try {
        pugi::xml_document doc;

        // Add XML declaration
        pugi::xml_node declaration = doc.prepend_child(pugi::node_declaration);
        declaration.append_attribute("version") = "1.0";
        declaration.append_attribute("encoding") = "UTF-8";

        // Create GPX root element
        pugi::xml_node gpx = doc.append_child("gpx");
        gpx.append_attribute("creator") = "Garmin Disconnect";
        gpx.append_attribute("version") = "1.1";
        gpx.append_attribute("xsi:schemaLocation") =
            "http://www.topografix.com/GPX/1/1 http://www.topografix.com/GPX/1/1/gpx.xsd";
        gpx.append_attribute("xmlns") = "http://www.topografix.com/GPX/1/1";
        gpx.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";

        // Add metadata
        pugi::xml_node metadata = gpx.append_child("metadata");
        pugi::xml_node link = metadata.append_child("link");
        link.append_attribute("href") = "darauble.wordpress.com";
        link.append_child("text").text().set("Garmin Disconnect");

        // Use first track's start time for metadata timestamp
        if (tracks[0].startTimestamp != 0) {
            std::string timeStr = formatTimestamp(tracks[0].startTimestamp);
            metadata.append_child("time").text().set(timeStr.c_str());
        }

        // Add each track
        for (const auto& track : tracks) {
            if (track.points.empty()) {
                continue;  // Skip empty tracks
            }

            pugi::xml_node trk = gpx.append_child("trk");

            // Track name
            std::string trackName = track.name.empty() ? "Activity" : track.name;
            trk.append_child("name").text().set(trackName.c_str());

            // Track type (sport name in lowercase)
            std::string sportType = getSportTypeName(track.sport, track.subSport);
            trk.append_child("type").text().set(sportType.c_str());

            // Track segment
            pugi::xml_node trkseg = trk.append_child("trkseg");

            // Add each track point
            for (const auto& point : track.points) {
                pugi::xml_node trkpt = trkseg.append_child("trkpt");

                // Latitude and longitude as attributes (always use period as decimal separator)
                trkpt.append_attribute("lat") = formatDouble(point.latitude, 14).c_str();
                trkpt.append_attribute("lon") = formatDouble(point.longitude, 14).c_str();

                // Elevation (optional - only if available, always use period as decimal separator)
                if (point.hasElevation()) {
                    trkpt.append_child("ele").text().set(formatDouble(point.elevation, 1).c_str());
                }

                // Time (required)
                std::string timeStr = formatTimestamp(point.timestamp);
                trkpt.append_child("time").text().set(timeStr.c_str());
            }
        }

        // Save to file
        if (!doc.save_file(outputPath.c_str(), "  ")) {
            errorMsg = "Failed to write GPX file to: " + outputPath;
            return false;
        }

        return true;
    }
    catch (const std::exception& e) {
        errorMsg = std::string("Exception while writing GPX: ") + e.what();
        return false;
    }
}

} // namespace darauble
