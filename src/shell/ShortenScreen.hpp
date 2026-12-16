#pragma once

#include <string>

namespace garmin_shell {

/**
 * Full-screen "Shorten Activity" editor of the TUI: cut the beginning and/or the end of
 * the activity, with a stylised speed graph (block characters, the removed part is
 * dimmed and the new start/end are marked with dotted vertical lines).
 *
 * Returns the path of the saved file, or "" if nothing was saved.
 */
std::string RunShortenScreen(const std::string& fitPath);

} // namespace garmin_shell
