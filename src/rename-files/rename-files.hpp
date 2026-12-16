#pragma once

#include "directory-scanner.hpp"

namespace darauble {

// Front-end of the `garmin-rename-files` utility: renames each activity FIT file
// (and its .meta sidecar) by creation date via core::RenameFitToDate().
class FitFileHandler : public IFileHandler {
public:
    void handle(const fs::path& filename) override;
};

} // namespace darauble
