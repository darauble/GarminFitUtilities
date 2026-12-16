#pragma once

#include <string>
#include <unordered_map>

namespace darauble::metadata {

// Metadata structure for activity flags - a name and a display color.
// Unlike sports, flag IDs are plain strings with no FIT SDK enum backing.
struct FlagMetadata {
    std::string name;              // Display name
    std::string backgroundColor;   // Hex color for calendar display (e.g., "#E6E6E6")
};

class Flags {
public:
    // Flag metadata, loaded from JSON at startup, keyed by flag id (e.g. "IGNORED")
    static std::unordered_map<std::string, FlagMetadata> flagMetadata;

    // Load metadata from JSON file (same file as Sports::LoadMetadata, "flags" section)
    // Returns true on success, false on failure (with detailed error message)
    static bool LoadMetadata(const std::string& jsonPath, std::string& errorMsg);

    static std::string getFlagName(const std::string& flagId);
    static std::string getFlagColor(const std::string& flagId);

    // The one flag with hardcoded behavior: excludes an activity from Calendar
    // weekly-summary aggregates (see CalendarPanel::CalculateWeeklySummaries).
    // Every other flag is purely cosmetic (name + color only).
    static constexpr const char* IGNORED = "IGNORED";
};

}
