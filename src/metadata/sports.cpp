#include "sports.hpp"
#include "fit_profile_ext.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <json/json.h>

namespace darauble::metadata {

const containers::BiMap<uint8_t, std::string> Sports::names = {
    { FIT_SPORT_GENERIC, "OTHER" },
    { FIT_SPORT_RUNNING, "RUNNING" },
    { FIT_SPORT_CYCLING, "CYCLING" },
    { FIT_SPORT_TRANSITION, "TRANSITION" },
    { FIT_SPORT_FITNESS_EQUIPMENT, "FITNESS_EQUIPMENT" },
    { FIT_SPORT_SWIMMING, "SWIMMING" },
    { FIT_SPORT_BASKETBALL, "BASKETBALL" },
    { FIT_SPORT_SOCCER, "SOCCER" },
    { FIT_SPORT_TENNIS, "TENNIS" },
    { FIT_SPORT_AMERICAN_FOOTBALL, "AMERICAN_FOOTBALL" },
    { FIT_SPORT_TRAINING, "TRAINING" },
    { FIT_SPORT_WALKING, "WALKING" },
    { FIT_SPORT_CROSS_COUNTRY_SKIING, "CROSS_COUNTRY_SKIING" },
    { FIT_SPORT_ALPINE_SKIING, "ALPINE_SKIING" },
    { FIT_SPORT_SNOWBOARDING, "SNOWBOARDING" },
    { FIT_SPORT_ROWING, "ROWING" },
    { FIT_SPORT_MOUNTAINEERING, "MOUNTAINEERING" },
    { FIT_SPORT_HIKING, "HIKING" },
    { FIT_SPORT_MULTISPORT, "MULTISPORT" },
    { FIT_SPORT_PADDLING, "PADDLING" },
    { FIT_SPORT_FLYING, "FLYING" },
    { FIT_SPORT_E_BIKING, "E_BIKING" },
    { FIT_SPORT_MOTORCYCLING, "MOTORCYCLING" },
    { FIT_SPORT_BOATING, "BOATING" },
    { FIT_SPORT_DRIVING, "DRIVING" },
    { FIT_SPORT_GOLF, "GOLF" },
    { FIT_SPORT_HANG_GLIDING, "HANG_GLIDING" },
    { FIT_SPORT_HORSEBACK_RIDING, "HORSEBACK_RIDING" },
    { FIT_SPORT_HUNTING, "HUNTING" },
    { FIT_SPORT_FISHING, "FISHING" },
    { FIT_SPORT_INLINE_SKATING, "INLINE_SKATING" },
    { FIT_SPORT_ROCK_CLIMBING, "ROCK_CLIMBING" },
    { FIT_SPORT_SAILING, "SAILING" },
    { FIT_SPORT_ICE_SKATING, "ICE_SKATING" },
    { FIT_SPORT_SKY_DIVING, "SKY_DIVING" },
    { FIT_SPORT_SNOWSHOEING, "SNOWSHOEING" },
    { FIT_SPORT_SNOWMOBILING, "SNOWMOBILING" },
    { FIT_SPORT_STAND_UP_PADDLEBOARDING, "STAND_UP_PADDLEBOARDING" },
    { FIT_SPORT_SURFING, "SURFING" },
    { FIT_SPORT_WAKEBOARDING, "WAKEBOARDING" },
    { FIT_SPORT_WATER_SKIING, "WATER_SKIING" },
    { FIT_SPORT_KAYAKING, "KAYAKING" },
    { FIT_SPORT_RAFTING, "RAFTING" },
    { FIT_SPORT_WINDSURFING, "WINDSURFING" },
    { FIT_SPORT_KITESURFING, "KITESURFING" },
    { FIT_SPORT_TACTICAL, "TACTICAL" },
    { FIT_SPORT_JUMPMASTER, "JUMPMASTER" },
    { FIT_SPORT_BOXING, "BOXING" },
    { FIT_SPORT_FLOOR_CLIMBING, "FLOOR_CLIMBING" },
    { FIT_SPORT_BASEBALL, "BASEBALL" },
    { FIT_SPORT_HEALTH_SNAPSHOT, "HEALTH_SNAPSHOT" },
    { FIT_SPORT_STOPWATCH, "STOPWATCH" }, // EXT
    { FIT_SPORT_DIVING, "DIVING" },
    { FIT_SPORT_INCIDENT, "INCIDENT" }, // EXT
    { FIT_SPORT_HIIT, "HIIT" },
    { FIT_SPORT_RACKET, "RACKET" },
    { FIT_SPORT_WHEELCHAIR_PUSH_WALK, "WHEELCHAIR_PUSH_WALK" },
    { FIT_SPORT_WHEELCHAIR_PUSH_RUN, "WHEELCHAIR_PUSH_RUN" },
    { FIT_SPORT_MEDITATION, "MEDITATION" },
    { FIT_SPORT_DISC_GOLF, "DISC_GOLF" },
    { FIT_SPORT_CRICKET, "CRICKET" },
    { FIT_SPORT_RUGBY, "RUGBY" },
    { FIT_SPORT_HOCKEY, "HOCKEY" },
    { FIT_SPORT_LACROSSE, "LACROSSE" },
    { FIT_SPORT_VOLLEYBALL, "VOLLEYBALL" },
    { FIT_SPORT_WATER_TUBING, "WATER_TUBING" },
    { FIT_SPORT_WAKESURFING, "WAKESURFING" },
    { FIT_SPORT_MIXED_MARTIAL_ARTS, "MIXED_MARTIAL_ARTS" },
    { FIT_SPORT_OVERLAND, "OVERLAND" }, // EXT, only with subsport FIT_SUB_SPORT_OVERLAND
    { FIT_SPORT_SNORKELING, "SNORKELING" },
    { FIT_SPORT_DANCE, "DANCE" },
    { FIT_SPORT_JUMP_ROPE, "JUMP_ROPE" },
    { FIT_SPORT_MOBILITY, "MOBILITY" },
    { FIT_SPORT_ALL, "ALL" },
};

const containers::BiMap<uint8_t, std::string> Sports::subNames = {
    { FIT_SUB_SPORT_GENERIC, "GENERIC" },
    { FIT_SUB_SPORT_TREADMILL, "TREADMILL" },
    { FIT_SUB_SPORT_STREET, "STREET" },
    { FIT_SUB_SPORT_TRAIL, "TRAIL" },
    { FIT_SUB_SPORT_TRACK, "TRACK" },
    { FIT_SUB_SPORT_SPIN, "SPIN" },
    { FIT_SUB_SPORT_INDOOR_CYCLING, "INDOOR_CYCLING" },
    { FIT_SUB_SPORT_ROAD, "ROAD" },
    { FIT_SUB_SPORT_MOUNTAIN, "MOUNTAIN" },
    { FIT_SUB_SPORT_DOWNHILL, "DOWNHILL" },
    { FIT_SUB_SPORT_RECUMBENT, "RECUMBENT" },
    { FIT_SUB_SPORT_CYCLOCROSS, "CYCLOCROSS" },
    { FIT_SUB_SPORT_HAND_CYCLING, "HAND_CYCLING" },
    { FIT_SUB_SPORT_TRACK_CYCLING, "TRACK_CYCLING" },
    { FIT_SUB_SPORT_INDOOR_ROWING, "INDOOR_ROWING" },
    { FIT_SUB_SPORT_ELLIPTICAL, "ELLIPTICAL" },
    { FIT_SUB_SPORT_STAIR_CLIMBING, "STAIR_CLIMBING" },
    { FIT_SUB_SPORT_LAP_SWIMMING, "LAP_SWIMMING" },
    { FIT_SUB_SPORT_OPEN_WATER, "OPEN_WATER" },
    { FIT_SUB_SPORT_FLEXIBILITY_TRAINING, "FLEXIBILITY_TRAINING" },
    { FIT_SUB_SPORT_STRENGTH_TRAINING, "STRENGTH_TRAINING" },
    { FIT_SUB_SPORT_WARM_UP, "WARM_UP" },
    { FIT_SUB_SPORT_MATCH, "MATCH" },
    { FIT_SUB_SPORT_EXERCISE, "EXERCISE" },
    { FIT_SUB_SPORT_CHALLENGE, "CHALLENGE" },
    { FIT_SUB_SPORT_INDOOR_SKIING, "INDOOR_SKIING" },
    { FIT_SUB_SPORT_CARDIO_TRAINING, "CARDIO_TRAINING" },
    { FIT_SUB_SPORT_INDOOR_WALKING, "INDOOR_WALKING" },
    { FIT_SUB_SPORT_E_BIKE_FITNESS, "E_BIKE_FITNESS" },
    { FIT_SUB_SPORT_BMX, "BMX" },
    { FIT_SUB_SPORT_CASUAL_WALKING, "CASUAL_WALKING" },
    { FIT_SUB_SPORT_SPEED_WALKING, "SPEED_WALKING" },
    { FIT_SUB_SPORT_BIKE_TO_RUN_TRANSITION, "BIKE_TO_RUN_TRANSITION" },
    { FIT_SUB_SPORT_RUN_TO_BIKE_TRANSITION, "RUN_TO_BIKE_TRANSITION" },
    { FIT_SUB_SPORT_SWIM_TO_BIKE_TRANSITION, "SWIM_TO_BIKE_TRANSITION" },
    { FIT_SUB_SPORT_ATV, "ATV" },
    { FIT_SUB_SPORT_MOTOCROSS, "MOTOCROSS" },
    { FIT_SUB_SPORT_BACKCOUNTRY, "BACKCOUNTRY" },
    { FIT_SUB_SPORT_RESORT, "RESORT" },
    { FIT_SUB_SPORT_RC_DRONE, "RC_DRONE" },
    { FIT_SUB_SPORT_WINGSUIT, "WINGSUIT" },
    { FIT_SUB_SPORT_WHITEWATER, "WHITEWATER" },
    { FIT_SUB_SPORT_SKATE_SKIING, "SKATE_SKIING" },
    { FIT_SUB_SPORT_YOGA, "YOGA" },
    { FIT_SUB_SPORT_PILATES, "PILATES" },
    { FIT_SUB_SPORT_INDOOR_RUNNING, "INDOOR_RUNNING" },
    { FIT_SUB_SPORT_GRAVEL_CYCLING, "GRAVEL_CYCLING" },
    { FIT_SUB_SPORT_E_BIKE_MOUNTAIN, "E_BIKE_MOUNTAIN" },
    { FIT_SUB_SPORT_COMMUTING, "COMMUTING" },
    { FIT_SUB_SPORT_MIXED_SURFACE, "MIXED_SURFACE" },
    { FIT_SUB_SPORT_NAVIGATE, "NAVIGATE" },
    { FIT_SUB_SPORT_TRACK_ME, "TRACK_ME" },
    { FIT_SUB_SPORT_MAP, "MAP" },
    { FIT_SUB_SPORT_SINGLE_GAS_DIVING, "SINGLE_GAS_DIVING" },
    { FIT_SUB_SPORT_MULTI_GAS_DIVING, "MULTI_GAS_DIVING" },
    { FIT_SUB_SPORT_GAUGE_DIVING, "GAUGE_DIVING" },
    { FIT_SUB_SPORT_APNEA_DIVING, "APNEA_DIVING" },
    { FIT_SUB_SPORT_APNEA_HUNTING, "APNEA_HUNTING" },
    { FIT_SUB_SPORT_VIRTUAL_ACTIVITY, "VIRTUAL_ACTIVITY" },
    { FIT_SUB_SPORT_OBSTACLE, "OBSTACLE" },
    { FIT_SUB_SPORT_INCIDENT, "INCIDENT" },
    { FIT_SUB_SPORT_BREATHING, "BREATHING" },
    { FIT_SUB_SPORT_SAIL_RACE, "SAIL_RACE" },
    { FIT_SUB_SPORT_ULTRA, "ULTRA" },
    { FIT_SUB_SPORT_INDOOR_CLIMBING, "INDOOR_CLIMBING" },
    { FIT_SUB_SPORT_BOULDERING, "BOULDERING" },
    { FIT_SUB_SPORT_HIIT, "HIIT" },
    { FIT_SUB_SPORT_AMRAP, "AMRAP" },
    { FIT_SUB_SPORT_EMOM, "EMOM" },
    { FIT_SUB_SPORT_TABATA, "TABATA" },
    { FIT_SUB_SPORT_PICKLEBALL, "PICKLEBALL" },
    { FIT_SUB_SPORT_PADEL, "PADEL" },
    { FIT_SUB_SPORT_INDOOR_WHEELCHAIR_WALK, "INDOOR_WHEELCHAIR_WALK" },
    { FIT_SUB_SPORT_INDOOR_WHEELCHAIR_RUN, "INDOOR_WHEELCHAIR_RUN" },
    { FIT_SUB_SPORT_INDOOR_HAND_CYCLING, "INDOOR_HAND_CYCLING" },
    { FIT_SUB_SPORT_SQUASH, "SQUASH" },
    { FIT_SUB_SPORT_BADMINTON, "BADMINTON" },
    { FIT_SUB_SPORT_RACQUETBALL, "RACQUETBALL" },
    { FIT_SUB_SPORT_TABLE_TENNIS, "TABLE_TENNIS" },
    { FIT_SUB_SPORT_OVERLAND, "OVERLAND" }, // Overland, EXT
    { FIT_SUB_SPORT_FLY_CANOPY, "FLY_CANOPY" },
    { FIT_SUB_SPORT_FLY_PARAGLIDE, "FLY_PARAGLIDE" },
    { FIT_SUB_SPORT_FLY_PARAMOTOR, "FLY_PARAMOTOR" },
    { FIT_SUB_SPORT_FLY_PRESSURIZED, "FLY_PRESSURIZED" },
    { FIT_SUB_SPORT_FLY_NAVIGATE, "FLY_NAVIGATE" },
    { FIT_SUB_SPORT_FLY_TIMER, "FLY_TIMER" },
    { FIT_SUB_SPORT_FLY_ALTIMETER, "FLY_ALTIMETER" },
    { FIT_SUB_SPORT_FLY_WX, "FLY_WX" },
    { FIT_SUB_SPORT_FLY_VFR, "FLY_VFR" },
    { FIT_SUB_SPORT_FLY_IFR, "FLY_IFR" },
    { FIT_SUB_SPORT_RUCKING, "RUCKING" }, // Hiking, EXT
    { FIT_SUB_SPORT_ALL, "ALL" },
};

// Sport metadata - loaded from JSON at startup
std::unordered_map<uint8_t, SportMetadata> Sports::sportMetadata;

// Subsport metadata - loaded from JSON at startup
std::unordered_map<uint8_t, SubSportMetadata> Sports::subSportMetadata;

// Load metadata from JSON file
bool Sports::LoadMetadata(const std::string& jsonPath, std::string& errorMsg) {
    // Read JSON file
    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        errorMsg = "Failed to open sports metadata file: " + jsonPath + " (File not found or access denied)";
        return false;
    }

    // Parse JSON
    Json::CharReaderBuilder readerBuilder;
    Json::Value root;
    std::string parseErrors;

    if (!Json::parseFromStream(readerBuilder, file, &root, &parseErrors)) {
        errorMsg = "JSON parse error in " + jsonPath + ":\n" + parseErrors;
        return false;
    }

    // Validate JSON structure
    if (!root.isObject() || !root.isMember("sports") || !root.isMember("subsports")) {
        errorMsg = "Invalid JSON structure in " + jsonPath + ": Missing 'sports' or 'subsports' keys";
        return false;
    }

    // Clear existing data
    sportMetadata.clear();
    subSportMetadata.clear();

    // Load sports
    const Json::Value& sportsJson = root["sports"];
    if (!sportsJson.isObject()) {
        errorMsg = "Invalid 'sports' structure in " + jsonPath + ": Expected object";
        return false;
    }

    for (const auto& sportName : sportsJson.getMemberNames()) {
        const Json::Value& sportJson = sportsJson[sportName];

        // Validate sport has required fields
        if (!sportJson.isMember("id") || !sportJson.isMember("name") ||
            !sportJson.isMember("iconChar") || !sportJson.isMember("allowedSubsports") ||
            !sportJson.isMember("category") || !sportJson.isMember("backgroundColor")) {
            errorMsg = "Missing required field for sport '" + sportName + "' in " + jsonPath;
            return false;
        }

        // Get sport ID from BiMap
        std::string sportIdStr = sportJson["id"].asString();
        if (!names.containsValue(sportIdStr)) {
            errorMsg = "Invalid sport ID '" + sportIdStr + "' in " + jsonPath + " (not found in Sports::names BiMap)";
            return false;
        }
        uint8_t sportId = names.atValue(sportIdStr);

        // Parse allowed subsports array
        std::vector<uint8_t> allowedSubsports;
        const Json::Value& subsportsArray = sportJson["allowedSubsports"];
        if (!subsportsArray.isArray()) {
            errorMsg = "Invalid 'allowedSubsports' for sport '" + sportName + "' in " + jsonPath + ": Expected array";
            return false;
        }

        for (const auto& subName : subsportsArray) {
            std::string subNameStr = subName.asString();
            if (!subNames.containsValue(subNameStr)) {
                errorMsg = "Invalid subsport '" + subNameStr + "' for sport '" + sportName + "' in " + jsonPath + " (not found in Sports::subNames BiMap)";
                return false;
            }
            allowedSubsports.push_back(subNames.atValue(subNameStr));
        }

        // Create SportMetadata struct
        SportMetadata metadata;
        metadata.id = sportId;
        metadata.name = sportJson["name"].asString();
        metadata.iconChar = sportJson["iconChar"].asString();
        metadata.allowedSubsports = allowedSubsports;
        metadata.category = sportJson["category"].asString();
        metadata.backgroundColor = sportJson["backgroundColor"].asString();

        sportMetadata[sportId] = metadata;
    }

    // Load subsports
    const Json::Value& subsportsJson = root["subsports"];
    if (!subsportsJson.isObject()) {
        errorMsg = "Invalid 'subsports' structure in " + jsonPath + ": Expected object";
        return false;
    }

    for (const auto& subName : subsportsJson.getMemberNames()) {
        const Json::Value& subJson = subsportsJson[subName];

        // Validate subsport has required fields
        if (!subJson.isMember("id") || !subJson.isMember("name") ||
            !subJson.isMember("iconChar") || !subJson.isMember("backgroundColor")) {
            errorMsg = "Missing required field for subsport '" + subName + "' in " + jsonPath;
            return false;
        }

        // Get subsport ID from BiMap
        std::string subIdStr = subJson["id"].asString();
        if (!subNames.containsValue(subIdStr)) {
            errorMsg = "Invalid subsport ID '" + subIdStr + "' in " + jsonPath + " (not found in Sports::subNames BiMap)";
            return false;
        }
        uint8_t subId = subNames.atValue(subIdStr);

        // Create SubSportMetadata struct
        SubSportMetadata metadata;
        metadata.id = subId;
        metadata.name = subJson["name"].asString();
        metadata.iconChar = subJson["iconChar"].asString();
        metadata.backgroundColor = subJson["backgroundColor"].asString();

        subSportMetadata[subId] = metadata;
    }

    return true;
}

// Old hardcoded data removed - now loaded from JSON at application startup

// Helper method implementations
bool Sports::isSubsportValidForSport(uint8_t sportId, uint8_t subsportId) {
    if (subsportId == FIT_SUB_SPORT_GENERIC) return true;

    auto it = sportMetadata.find(sportId);
    if (it == sportMetadata.end()) return false;

    const auto& allowed = it->second.allowedSubsports;
    return std::find(allowed.begin(), allowed.end(), subsportId) != allowed.end();
}

std::vector<uint8_t> Sports::getAllowedSubsports(uint8_t sportId) {
    auto it = sportMetadata.find(sportId);
    if (it == sportMetadata.end()) {
        return {FIT_SUB_SPORT_GENERIC};
    }

    return it->second.allowedSubsports;
}

std::string Sports::getSportIcon(uint8_t sportId) {
    auto it = sportMetadata.find(sportId);
    return (it != sportMetadata.end()) ? it->second.iconChar : "\u2022";
}

std::string Sports::getSubSportIcon(uint8_t subsportId) {
    auto it = subSportMetadata.find(subsportId);
    return (it != subSportMetadata.end()) ? it->second.iconChar : "\u2022";
}

std::string Sports::getSportCategory(uint8_t sportId) {
    auto it = sportMetadata.find(sportId);
    return (it != sportMetadata.end()) ? it->second.category : "Other";
}

std::string Sports::getSportColor(uint8_t sportId, uint8_t subsportId) {
    // First check if subsport has a color override
    if (subsportId != FIT_SUB_SPORT_GENERIC) {
        auto subIt = subSportMetadata.find(subsportId);
        if (subIt != subSportMetadata.end() && !subIt->second.backgroundColor.empty()) {
            return subIt->second.backgroundColor;
        }
    }

    // Fall back to sport color
    auto sportIt = sportMetadata.find(sportId);
    if (sportIt != sportMetadata.end()) {
        return sportIt->second.backgroundColor;
    }

    // Default fallback
    return "#8B4513";  // Brown
}

} // namespace darauble::metadata
