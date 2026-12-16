#include "TcxParser.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <stdexcept>

namespace tcx {

Activity TcxParser::parse(const fs::path& tcxPath) {
    Activity activity;

    pugi::xml_document doc;
    pugi::xml_parse_result result = doc.load_file(tcxPath.c_str());

    if (!result) {
        throw std::runtime_error("Failed to load TCX file: " + tcxPath.string());
    }

    // Navigate to the Activities node
    pugi::xml_node database = doc.child("TrainingCenterDatabase");
    if (!database) {
        throw std::runtime_error("Invalid TCX file: missing <TrainingCenterDatabase> root element");
    }

    pugi::xml_node activities = database.child("Activities");
    if (!activities) {
        throw std::runtime_error("No <Activities> element found in TCX file");
    }

    pugi::xml_node activityNode = activities.child("Activity");
    if (!activityNode) {
        throw std::runtime_error("No <Activity> element found in TCX file");
    }

    // Parse activity sport attribute
    pugi::xml_attribute sportAttr = activityNode.attribute("Sport");
    if (sportAttr) {
        activity.sport = sportAttr.value();
    } else {
        activity.sport = "Other";
    }

    // Parse activity ID (timestamp)
    pugi::xml_node idNode = activityNode.child("Id");
    if (idNode) {
        activity.activityId = parseIso8601(idNode.child_value());
    } else {
        activity.activityId = 0;
    }

    // Parse all laps
    for (pugi::xml_node lapNode : activityNode.children("Lap")) {
        try {
            Lap lap = parseLap(lapNode);
            activity.laps.push_back(lap);
        } catch (const std::exception& e) {
            std::cerr << "Warning: Failed to parse lap: " << e.what() << std::endl;
        }
    }

    // Parse Creator (device info)
    pugi::xml_node creatorNode = activityNode.child("Creator");
    if (creatorNode) {
        try {
            activity.creator = parseCreator(creatorNode);
        } catch (const std::exception& e) {
            std::cerr << "Warning: Failed to parse creator: " << e.what() << std::endl;
        }
    }

    if (activity.laps.empty()) {
        throw std::runtime_error("No valid laps found in TCX file");
    }

    return activity;
}

time_t TcxParser::parseIso8601(const std::string& isoTime) {
    // Parse ISO 8601 timestamp: 2026-01-19T04:08:58.000Z
    std::tm tm = {};
    std::istringstream ss(isoTime);

    // Try parsing with milliseconds
    ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");

    if (ss.fail()) {
        throw std::runtime_error("Invalid ISO 8601 timestamp format: " + isoTime);
    }

    // Convert to Unix timestamp (UTC)
    time_t unixTime = timegm(&tm);

    return unixTime;
}

Lap TcxParser::parseLap(const pugi::xml_node& lapNode) {
    Lap lap;

    // Parse start time (required attribute)
    pugi::xml_attribute startTimeAttr = lapNode.attribute("StartTime");
    if (startTimeAttr) {
        lap.startTime = parseIso8601(startTimeAttr.value());
    } else {
        throw std::runtime_error("Lap missing StartTime attribute");
    }

    // Parse total time seconds (required)
    pugi::xml_node totalTimeNode = lapNode.child("TotalTimeSeconds");
    if (totalTimeNode) {
        lap.totalTimeSeconds = std::stod(totalTimeNode.child_value());
    } else {
        throw std::runtime_error("Lap missing TotalTimeSeconds");
    }

    // Parse optional fields
    lap.distanceMeters = getChildDouble(lapNode, "DistanceMeters");
    lap.maximumSpeed = getChildDouble(lapNode, "MaximumSpeed");

    pugi::xml_node caloriesNode = lapNode.child("Calories");
    if (caloriesNode) {
        lap.calories = static_cast<uint16_t>(std::stoul(caloriesNode.child_value()));
    }

    // Parse heart rate
    pugi::xml_node avgHrNode = lapNode.child("AverageHeartRateBpm");
    if (avgHrNode) {
        pugi::xml_node valueNode = avgHrNode.child("Value");
        if (valueNode) {
            lap.avgHeartRate = static_cast<uint8_t>(std::stoul(valueNode.child_value()));
        }
    }

    pugi::xml_node maxHrNode = lapNode.child("MaximumHeartRateBpm");
    if (maxHrNode) {
        pugi::xml_node valueNode = maxHrNode.child("Value");
        if (valueNode) {
            lap.maxHeartRate = static_cast<uint8_t>(std::stoul(valueNode.child_value()));
        }
    }

    // Parse intensity and trigger method
    pugi::xml_node intensityNode = lapNode.child("Intensity");
    if (intensityNode) {
        lap.intensity = intensityNode.child_value();
    }

    pugi::xml_node triggerNode = lapNode.child("TriggerMethod");
    if (triggerNode) {
        lap.triggerMethod = triggerNode.child_value();
    }

    // Parse extensions (LX - lap extensions)
    pugi::xml_node extensions = lapNode.child("Extensions");
    if (extensions) {
        // Find LX node (may have different namespace prefixes)
        pugi::xml_node lx = extensions.find_child([](pugi::xml_node node) {
            std::string name = node.name();
            return name.find("LX") != std::string::npos;
        });

        if (lx) {
            // Parse average values from LX extension
            pugi::xml_node avgSpeedNode = lx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("AvgSpeed") != std::string::npos;
            });
            if (avgSpeedNode) {
                lap.avgSpeed = std::stod(avgSpeedNode.child_value());
            }

            pugi::xml_node avgCadenceNode = lx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("AvgRunCadence") != std::string::npos ||
                       name.find("AvgBikeCadence") != std::string::npos;
            });
            if (avgCadenceNode) {
                lap.avgCadence = static_cast<uint8_t>(std::stoul(avgCadenceNode.child_value()));
            }

            pugi::xml_node maxCadenceNode = lx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("MaxRunCadence") != std::string::npos ||
                       name.find("MaxBikeCadence") != std::string::npos;
            });
            if (maxCadenceNode) {
                lap.maxCadence = static_cast<uint8_t>(std::stoul(maxCadenceNode.child_value()));
            }

            pugi::xml_node avgWattsNode = lx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("AvgWatts") != std::string::npos;
            });
            if (avgWattsNode) {
                lap.avgPower = static_cast<uint16_t>(std::stoul(avgWattsNode.child_value()));
            }

            pugi::xml_node maxWattsNode = lx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("MaxWatts") != std::string::npos;
            });
            if (maxWattsNode) {
                lap.maxPower = static_cast<uint16_t>(std::stoul(maxWattsNode.child_value()));
            }
        }
    }

    // Parse track points
    pugi::xml_node track = lapNode.child("Track");
    if (track) {
        for (pugi::xml_node tpNode : track.children("Trackpoint")) {
            try {
                Trackpoint tp = parseTrackpoint(tpNode);
                lap.trackpoints.push_back(tp);
            } catch (const std::exception& e) {
                std::cerr << "Warning: Failed to parse trackpoint: " << e.what() << std::endl;
            }
        }
    }

    return lap;
}

Trackpoint TcxParser::parseTrackpoint(const pugi::xml_node& tpNode) {
    Trackpoint tp;

    // Parse time (required)
    pugi::xml_node timeNode = tpNode.child("Time");
    if (timeNode) {
        tp.timestamp = parseIso8601(timeNode.child_value());
    } else {
        throw std::runtime_error("Trackpoint missing Time");
    }

    // Parse position (optional)
    pugi::xml_node positionNode = tpNode.child("Position");
    if (positionNode) {
        pugi::xml_node latNode = positionNode.child("LatitudeDegrees");
        pugi::xml_node lonNode = positionNode.child("LongitudeDegrees");

        if (latNode && lonNode) {
            tp.latitude = std::stod(latNode.child_value());
            tp.longitude = std::stod(lonNode.child_value());
        }
    }

    // Parse altitude (optional)
    tp.altitude = getChildDouble(tpNode, "AltitudeMeters");

    // Parse distance (optional)
    tp.distance = getChildDouble(tpNode, "DistanceMeters");

    // Parse heart rate (optional)
    pugi::xml_node hrNode = tpNode.child("HeartRateBpm");
    if (hrNode) {
        pugi::xml_node valueNode = hrNode.child("Value");
        if (valueNode) {
            tp.heartRate = static_cast<uint8_t>(std::stoul(valueNode.child_value()));
        }
    }

    // Parse extensions (TPX - trackpoint extensions)
    pugi::xml_node extensions = tpNode.child("Extensions");
    if (extensions) {
        // Find TPX node (may have different namespace prefixes)
        pugi::xml_node tpx = extensions.find_child([](pugi::xml_node node) {
            std::string name = node.name();
            return name.find("TPX") != std::string::npos;
        });

        if (tpx) {
            // Parse speed
            pugi::xml_node speedNode = tpx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("Speed") != std::string::npos;
            });
            if (speedNode) {
                tp.speed = std::stod(speedNode.child_value());
            }

            // Parse cadence (RunCadence or Cadence)
            pugi::xml_node cadenceNode = tpx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("RunCadence") != std::string::npos ||
                       name.find("Cadence") != std::string::npos;
            });
            if (cadenceNode) {
                tp.cadence = static_cast<uint8_t>(std::stoul(cadenceNode.child_value()));
            }

            // Parse power (Watts)
            pugi::xml_node wattsNode = tpx.find_child([](pugi::xml_node node) {
                std::string name = node.name();
                return name.find("Watts") != std::string::npos;
            });
            if (wattsNode) {
                tp.power = static_cast<uint16_t>(std::stoul(wattsNode.child_value()));
            }
        }
    }

    return tp;
}

Creator TcxParser::parseCreator(const pugi::xml_node& creatorNode) {
    Creator creator;

    // Parse name
    pugi::xml_node nameNode = creatorNode.child("Name");
    if (nameNode) {
        creator.name = nameNode.child_value();
    }

    // Parse unit ID
    pugi::xml_node unitIdNode = creatorNode.child("UnitId");
    if (unitIdNode) {
        creator.unitId = std::stoul(unitIdNode.child_value());
    } else {
        creator.unitId = 0;
    }

    // Parse product ID
    pugi::xml_node productIdNode = creatorNode.child("ProductID");
    if (productIdNode) {
        creator.productId = static_cast<uint16_t>(std::stoul(productIdNode.child_value()));
    } else {
        creator.productId = 0;
    }

    // Parse version
    pugi::xml_node versionNode = creatorNode.child("Version");
    if (versionNode) {
        pugi::xml_node majorNode = versionNode.child("VersionMajor");
        pugi::xml_node minorNode = versionNode.child("VersionMinor");
        pugi::xml_node buildMajorNode = versionNode.child("BuildMajor");
        pugi::xml_node buildMinorNode = versionNode.child("BuildMinor");

        if (majorNode) {
            creator.versionMajor = static_cast<uint16_t>(std::stoul(majorNode.child_value()));
        } else {
            creator.versionMajor = 0;
        }

        if (minorNode) {
            creator.versionMinor = static_cast<uint16_t>(std::stoul(minorNode.child_value()));
        } else {
            creator.versionMinor = 0;
        }

        if (buildMajorNode) {
            creator.buildMajor = static_cast<uint16_t>(std::stoul(buildMajorNode.child_value()));
        } else {
            creator.buildMajor = 0;
        }

        if (buildMinorNode) {
            creator.buildMinor = static_cast<uint16_t>(std::stoul(buildMinorNode.child_value()));
        } else {
            creator.buildMinor = 0;
        }
    }

    return creator;
}

std::optional<double> TcxParser::getChildDouble(const pugi::xml_node& parent, const char* childName) {
    pugi::xml_node child = parent.child(childName);
    if (child) {
        try {
            return std::stod(child.child_value());
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

template<typename T>
std::optional<T> TcxParser::getChildUInt(const pugi::xml_node& parent, const char* childName) {
    pugi::xml_node child = parent.child(childName);
    if (child) {
        try {
            return static_cast<T>(std::stoul(child.child_value()));
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

// Explicit template instantiations
template std::optional<uint8_t> TcxParser::getChildUInt<uint8_t>(const pugi::xml_node&, const char*);
template std::optional<uint16_t> TcxParser::getChildUInt<uint16_t>(const pugi::xml_node&, const char*);
template std::optional<uint32_t> TcxParser::getChildUInt<uint32_t>(const pugi::xml_node&, const char*);

} // namespace tcx
