#pragma once

#include <string>

namespace garmin_shell {

/**
 * Full-screen "Replace Track" editor of the TUI (the front-end of `garmin-edit replace
 * gpx`): replace the activity's GPS track with a GPX track and/or move it to another
 * place on the globe. The current and the new track are drawn side by side with Braille
 * characters (2x4 dots per cell), with a scale bar.
 *
 * Returns the path of the saved file, or "" if nothing was saved.
 */
std::string RunTrackScreen(const std::string& fitPath);

} // namespace garmin_shell
