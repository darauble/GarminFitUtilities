#pragma once

#include <string>
#include <utility>
#include <vector>

namespace darauble::core {

// A details subpanel: a title and a list of (label, value) rows.
struct DetailsSection {
    std::string title;
    std::vector<std::pair<std::string, std::string>> rows;
    // Optional time series for a sparkline (garmin-shell); NaN = no value. Not in FormatText().
    std::vector<double> series;
    // Measure the section shows, for coloring: "hr", "hrv", "spo2", "stress", "resp" or empty.
    std::string measure;
};

// The four textual subpanels for the F3 details view, plus a header line.
struct ActivityDetails {
    std::string header;                 // "date  |  name  |  user"
    std::vector<DetailsSection> sections;  // Activity, Training Details, Other Metrics, Devices
};

/**
 * A Health Snapshot (sport 60) gets its own sections instead: Heart Rate, HRV,
 * Pulse Ox, Stress, Respiration (each with its series) and Devices.
 *
 * Builds the textual details of a FIT file (garmin-shell F3 view and
 * `garmin-edit show activities --details`) using SessionScanner in DETAILS
 * mode, mirroring the four columns of the GUI ActivityDetailsPanel:
 *   1. Activity        (sport, distance, pace/speed, laps, ascent/descent, ...)
 *   2. Training Details(aerobic/anaerobic TE, exercise load, HR, times, calories, MET, respiration)
 *   3. Other Metrics   (temperature, sweat loss)
 *   4. Devices         (product, serial, battery, sensors)
 */
class DetailsBuilder {
public:
    // Returns true and fills `out` on success (file parsed).
    static bool Build(const std::string& fitFullPath,
                      const std::string& displayName,
                      ActivityDetails& out);

    // Plain text, one section after another: the header, then for each section
    // "== Title ==" and its rows with the labels padded to one width.
    static std::string FormatText(const ActivityDetails& details);
};

} // namespace darauble::core
