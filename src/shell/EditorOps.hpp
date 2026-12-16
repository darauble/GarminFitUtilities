#pragma once

#include <cstdint>
#include <string>

namespace garmin_shell {

/**
 * Wx-free editor operations mirroring the GUI's ProductEditorPanel / GPX export /
 * rename logic, so garmin-shell performs identical file mutations and cache
 * handling.
 *
 * Cache policy (matches the GUI): FIT-modifying operations do NOT eagerly rewrite
 * the source's .meta. The cache is validated lazily by FIT checksum on the next
 * scan (IsCacheValid), which rebuilds it preserving the user name. Callers should
 * trigger a rescan of the affected file after a successful edit.
 */
class EditorOps {
public:
    struct Result {
        bool success = false;
        std::string message;   // human-readable outcome or error
    };

    // Read current product ID from a FIT file (FIT_UINT16_INVALID -> 0 returned as notFound).
    static bool ReadCurrentProductId(const std::string& fitFullPath, uint16_t& outProductId);

    // Replace product ID; write to outputPath (may equal source). Recalculates CRC.
    static Result ReplaceProduct(const std::string& srcFullPath,
                                 uint16_t oldProductId,
                                 uint16_t newProductId,
                                 const std::string& outputPath);

    // Read current sport/subSport (first session).
    static bool ReadCurrentSport(const std::string& fitFullPath,
                                 uint8_t& sport, uint8_t& subSport);

    // Replace sport/subSport in-place (saves to srcFullPath). Recalculates CRC.
    static Result ReplaceSport(const std::string& srcFullPath,
                               uint8_t newSport, uint8_t newSubSport);

    // Export the FIT track(s) to a GPX file at gpxOutputPath.
    static Result ExportGpx(const std::string& fitFullPath, const std::string& gpxOutputPath);

    // Rename: update ONLY the .meta sidecar's name (never the FIT). Mirrors F2.
    static Result RenameActivity(const std::string& fitFullPath, const std::string& newName);
};

} // namespace garmin_shell
