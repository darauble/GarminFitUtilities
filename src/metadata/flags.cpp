#include "flags.hpp"
#include <fstream>
#include <json/json.h>

namespace darauble::metadata {

std::unordered_map<std::string, FlagMetadata> Flags::flagMetadata;

bool Flags::LoadMetadata(const std::string& jsonPath, std::string& errorMsg) {
    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        errorMsg = "Failed to open flags metadata file: " + jsonPath + " (File not found or access denied)";
        return false;
    }

    Json::CharReaderBuilder readerBuilder;
    Json::Value root;
    std::string parseErrors;

    if (!Json::parseFromStream(readerBuilder, file, &root, &parseErrors)) {
        errorMsg = "JSON parse error in " + jsonPath + ":\n" + parseErrors;
        return false;
    }

    if (!root.isObject() || !root.isMember("flags")) {
        errorMsg = "Invalid JSON structure in " + jsonPath + ": Missing 'flags' key";
        return false;
    }

    const Json::Value& flagsJson = root["flags"];
    if (!flagsJson.isObject()) {
        errorMsg = "Invalid 'flags' structure in " + jsonPath + ": Expected object";
        return false;
    }

    flagMetadata.clear();

    for (const auto& flagId : flagsJson.getMemberNames()) {
        const Json::Value& flagJson = flagsJson[flagId];

        if (!flagJson.isMember("name") || !flagJson.isMember("backgroundColor")) {
            errorMsg = "Missing required field for flag '" + flagId + "' in " + jsonPath;
            return false;
        }

        FlagMetadata metadata;
        metadata.name = flagJson["name"].asString();
        metadata.backgroundColor = flagJson["backgroundColor"].asString();

        flagMetadata[flagId] = metadata;
    }

    return true;
}

std::string Flags::getFlagName(const std::string& flagId) {
    auto it = flagMetadata.find(flagId);
    return (it != flagMetadata.end()) ? it->second.name : flagId;
}

std::string Flags::getFlagColor(const std::string& flagId) {
    auto it = flagMetadata.find(flagId);
    return (it != flagMetadata.end()) ? it->second.backgroundColor : "#8B4513";
}

}
