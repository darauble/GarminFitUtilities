#pragma once

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace darauble::core {

/**
 * Wx-free activity display model. Identical field set to the GUI's
 * ActivityDisplayData, but using std::string instead of wxString so it can be
 * shared by the TUI. The GUI keeps a thin wxString-based view that converts at
 * the boundary (see gui/models/ActivityData.hpp adapters).
 *
 * All string fields are UTF-8.
 */
struct ActivityDisplayData {
    std::string date;
    std::string name;         // Activity name from Sport message Field #3 (UTF-8)
    std::string sportIcon;    // Icon character from connect-icons.ttf font
    std::string sportName;
    std::string duration;
    std::string distance;
    std::string speedPace;
    std::string heartRate;
    std::string laps;
    std::string impactLoad;
    std::string ascent;
    std::string descent;
    std::string met;
    std::string filePath;     // Display path (relative)
    std::string fullPath;     // Absolute path (for file operations)
    time_t timestamp = 0;
    uint8_t sport = 0;
    uint8_t subSport = 0;
    uint16_t productId = 0;
    std::string productName;
    std::vector<std::string> flags;

    bool HasFlag(const std::string& flagId) const {
        return std::find(flags.begin(), flags.end(), flagId) != flags.end();
    }
};

} // namespace darauble::core
