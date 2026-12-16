#pragma once

#include "TcxDataModel.hpp"
#include <filesystem>
#include <pugixml.hpp>

namespace fs = std::filesystem;

namespace tcx {

class TcxParser {
public:
    static Activity parse(const fs::path& tcxPath);

private:
    static time_t parseIso8601(const std::string& isoTime);
    static Lap parseLap(const pugi::xml_node& lapNode);
    static Trackpoint parseTrackpoint(const pugi::xml_node& tpNode);
    static Creator parseCreator(const pugi::xml_node& creatorNode);

    // Helper to safely get optional numeric values
    template<typename T>
    static std::optional<T> getOptionalValue(const pugi::xml_node& node, T defaultVal = T());

    // Helper to safely get child text as double
    static std::optional<double> getChildDouble(const pugi::xml_node& parent, const char* childName);

    // Helper to safely get child text as uint
    template<typename T>
    static std::optional<T> getChildUInt(const pugi::xml_node& parent, const char* childName);
};

} // namespace tcx
