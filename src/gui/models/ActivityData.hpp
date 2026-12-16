#pragma once

#include <wx/string.h>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>

struct ActivityDisplayData {
    wxString date;
    wxString name;         // Activity name from Sport message Field #3 (UTF-8)
    wxString sportIcon;    // Icon character from connect-icons.ttf font
    wxString sportName;
    wxString duration;
    wxString distance;
    wxString speedPace;
    wxString heartRate;
    wxString laps;         // Number of laps/moves/poses (formatted as string)
    wxString impactLoad;   // Impact Load for running activities (formatted as string)
    wxString ascent;       // Total ascent in meters (formatted as string)
    wxString descent;      // Total descent in meters (formatted as string)
    wxString met;          // Metabolic Equivalent of Task (formatted as string, e.g., "8.3")
    wxString filePath;     // Display path (relative, for showing in UI)
    wxString fullPath;     // Full absolute path (for file operations)
    time_t timestamp;
    uint8_t sport;         // Numeric sport ID from FIT (for search optimization)
    uint8_t subSport;      // Numeric sub-sport ID from FIT (for search optimization)
    uint16_t productId;    // Device product ID from file_id message Field #2
    wxString productName;  // Product name from settings, or productId as string if not found
    std::vector<std::string> flags;  // Flag IDs from darauble::metadata::Flags::flagMetadata

    bool HasFlag(const std::string& flagId) const {
        return std::find(flags.begin(), flags.end(), flagId) != flags.end();
    }
};