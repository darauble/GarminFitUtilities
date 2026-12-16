#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <bimap.hpp>
#include <fit.hpp>

namespace darauble::metadata {

// Metadata structure for sports - includes icon, allowed subsports, category, and color
struct SportMetadata {
    uint8_t id;                            // Sport ID (use SDK constants like FIT_SPORT_RUNNING)
    std::string name;                      // Display name
    std::string iconChar;                  // Unicode character from connect-icons.ttf
    std::vector<uint8_t> allowedSubsports; // List of allowed subsports (must include GENERIC)
    std::string category;                  // Category: "Endurance", "Strength", "Water", etc.
    std::string backgroundColor;           // Hex color for calendar/UI display (e.g., "#00CC00")
};

// Metadata structure for subsports - includes icon and optional color override
struct SubSportMetadata {
    uint8_t id;                            // Subsport ID (use SDK constants like FIT_SUB_SPORT_TREADMILL)
    std::string name;                      // Display name
    std::string iconChar;                  // Unicode character from connect-icons.ttf
    std::string backgroundColor;           // Optional hex color (empty = use parent sport color)
};

class Sports {
public:
    // Existing BiMaps (UNCHANGED - remain source of truth for name lookups)
    static const containers::BiMap<uint8_t, std::string> names;
    static const containers::BiMap<uint8_t, std::string> subNames;

    // Full metadata maps (loaded from JSON at startup)
    static std::unordered_map<uint8_t, SportMetadata> sportMetadata;
    static std::unordered_map<uint8_t, SubSportMetadata> subSportMetadata;

    // Load metadata from JSON file
    // Returns true on success, false on failure (with detailed error message)
    static bool LoadMetadata(const std::string& jsonPath, std::string& errorMsg);

    // Helper methods for accessing metadata
    static bool isSubsportValidForSport(uint8_t sportId, uint8_t subsportId);
    static std::vector<uint8_t> getAllowedSubsports(uint8_t sportId);
    static std::string getSportIcon(uint8_t sportId);
    static std::string getSubSportIcon(uint8_t subsportId);
    static std::string getSportCategory(uint8_t sportId);
    static std::string getSportColor(uint8_t sportId, uint8_t subsportId = 0);  // 0 = GENERIC
};

}