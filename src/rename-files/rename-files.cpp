#include "rename-files.hpp"

#include "FitNaming.hpp"

#include <iostream>

namespace darauble {

void FitFileHandler::handle(const fs::path& filename) {
    std::cout << "FIT file: " << filename.string() << std::endl;

    const core::RenameResult r = core::RenameFitToDate(filename.string());

    switch (r.status) {
        case core::RenameStatus::NoFileId:
        case core::RenameStatus::NotActivity:
        case core::RenameStatus::Error:
            std::cerr << "  " << r.message << std::endl;
            return;
        default:
            break;
    }

    std::cout << "  File created at: " << r.created << ", " << core::DateBaseName(r.created)
              << std::endl;

    if (r.status == core::RenameStatus::Renamed) {
        std::cout << "  Renaming to: " << r.newPath << std::endl;
        if (!r.newMetaPath.empty()) {
            std::cout << "  Renaming sidecar: " << r.oldMetaPath << " -> " << r.newMetaPath
                      << std::endl;
        }
    } else {
        std::cout << "  " << r.message << std::endl;
    }
}

} // namespace darauble
