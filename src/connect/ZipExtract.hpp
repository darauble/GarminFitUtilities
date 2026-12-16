#pragma once

#include <string>

namespace darauble::connect {

// Extracts the first "*.fit" entry (case-insensitive) from an in-memory ZIP.
// Returns false with a message (listing the archive entries if no FIT is there).
bool ExtractFitFromZip(const std::string& zipBytes, std::string& fitBytes,
                       std::string& entryName, std::string& error);

} // namespace darauble::connect
