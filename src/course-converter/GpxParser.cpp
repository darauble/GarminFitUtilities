#include "GpxParser.hpp"
#include "../utils/time-utils.hpp"
#include <pugixml.hpp>
#include <iostream>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace darauble {

CourseData GpxParser::parse(const fs::path& gpxFilePath) {
    CourseData courseData;

    pugi::xml_document doc;
    pugi::xml_parse_result result = doc.load_file(gpxFilePath.c_str());

    if (!result) {
        throw GpxParseException("Failed to load GPX file: " + gpxFilePath.string());
    }

    pugi::xml_node gpx = doc.child("gpx");
    if (!gpx) {
        throw GpxParseException("Invalid GPX file: missing <gpx> root element");
    }

    // Find track element
    pugi::xml_node trk = gpx.child("trk");
    if (!trk) {
        throw GpxParseException("No track (<trk>) found in GPX file");
    }

    // Extract course name
    pugi::xml_node nameNode = trk.child("name");
    if (nameNode) {
        courseData.courseName = nameNode.child_value();
    } else {
        courseData.courseName = "Unnamed Course";
    }

    // Extract activity type from Locus extensions
    pugi::xml_node extensions = trk.child("extensions");
    if (extensions) {
        // Try locus:activity (namespace prefix may vary)
        pugi::xml_node activity = extensions.find_child([](pugi::xml_node node) {
            std::string name = node.name();
            return name == "locus:activity" || name == "activity";
        });

        if (activity) {
            courseData.activityType = parseActivityType(activity.child_value());
        }
    }

    // Parse track segments and points
    for (pugi::xml_node trkseg : trk.children("trkseg")) {
        for (pugi::xml_node trkpt : trkseg.children("trkpt")) {
            TrackPoint point;

            // Latitude and longitude are required attributes
            pugi::xml_attribute latAttr = trkpt.attribute("lat");
            pugi::xml_attribute lonAttr = trkpt.attribute("lon");

            if (!latAttr || !lonAttr) {
                std::cerr << "Warning: Skipping track point without lat/lon" << std::endl;
                continue;
            }

            point.latitude = latAttr.as_double();
            point.longitude = lonAttr.as_double();

            // Elevation (optional)
            pugi::xml_node ele = trkpt.child("ele");
            if (ele) {
                point.elevation = std::stod(ele.child_value());
            } else {
                point.elevation = 0.0;
            }

            // Timestamp (optional)
            pugi::xml_node time = trkpt.child("time");
            if (time) {
                try {
                    point.timestamp = parseGpxTimestamp(time.child_value());
                } catch (const std::exception& e) {
                    std::cerr << "Warning: Failed to parse timestamp: " << e.what() << std::endl;
                    point.timestamp = std::nullopt;
                }
            } else {
                point.timestamp = std::nullopt;
            }

            // Initialize calculated fields
            point.distance = 0.0;
            point.speed = 0.0;

            courseData.trackPoints.push_back(point);
        }
    }

    if (courseData.trackPoints.empty()) {
        throw GpxParseException("No valid track points found in GPX file");
    }

    // Parse waypoints
    for (pugi::xml_node wpt : gpx.children("wpt")) {
        Waypoint waypoint;

        pugi::xml_attribute latAttr = wpt.attribute("lat");
        pugi::xml_attribute lonAttr = wpt.attribute("lon");

        if (!latAttr || !lonAttr) {
            std::cerr << "Warning: Skipping waypoint without lat/lon" << std::endl;
            continue;
        }

        waypoint.latitude = latAttr.as_double();
        waypoint.longitude = lonAttr.as_double();

        // Waypoint name (optional)
        pugi::xml_node name = wpt.child("name");
        if (name) {
            waypoint.name = name.child_value();
        }

        // Locus route point action
        pugi::xml_node wptExtensions = wpt.child("extensions");
        if (wptExtensions) {
            pugi::xml_node rteAction = wptExtensions.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name == "locus:rtePointAction" || name == "rtePointAction";
            });

            if (rteAction) {
                waypoint.locusAction = rteAction.child_value();
            }
        }

        courseData.waypoints.push_back(waypoint);
    }

    std::cout << "GpxParser: Parsed course '" << courseData.courseName << "' with "
              << courseData.trackPoints.size() << " track points and "
              << courseData.waypoints.size() << " waypoints" << std::endl;

    return courseData;
}

ActivityType GpxParser::parseActivityType(const std::string& locusActivity) {
    if (locusActivity == "hiking") return ActivityType::HIKING;
    if (locusActivity == "walking") return ActivityType::WALKING;
    if (locusActivity == "running") return ActivityType::RUNNING;
    if (locusActivity == "cycling") return ActivityType::CYCLING;
    if (locusActivity == "no_activity") return ActivityType::NO_ACTIVITY;

    std::cerr << "Warning: Unknown activity type '" << locusActivity
              << "', defaulting to NO_ACTIVITY" << std::endl;
    return ActivityType::NO_ACTIVITY;
}

uint32_t GpxParser::parseGpxTimestamp(const std::string& isoTimestamp) {
    // Parse ISO 8601 timestamp: 2024-01-15T10:30:45Z
    std::tm tm = {};
    std::istringstream ss(isoTimestamp);

    // Try parsing with different formats
    ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    if (ss.fail()) {
        ss.clear();
        ss.str(isoTimestamp);
        ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
    }

    if (ss.fail()) {
        throw GpxParseException("Invalid timestamp format: " + isoTimestamp);
    }

    // Convert to Unix timestamp
    time_t unixTime = timegm(&tm);

    // Validate timestamp is not before FIT epoch
    if (unixTime < time_utils::FIT_EPOCH_OFFSET) {
        throw GpxParseException("Timestamp predates FIT epoch (1989-12-31)");
    }

    // Return Unix timestamp - DataMessage will convert to FIT format
    return static_cast<uint32_t>(unixTime);
}

} // namespace darauble
