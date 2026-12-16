#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "ActivityDisplayData.hpp"

namespace darauble::core {

/**
 * Wx-free MetadataCache. Reads and writes the SAME .meta sidecar files as the
 * GUI, byte-for-byte compatible:
 *
 *   - UTF-8, Unix (\n) line endings.
 *   - Two header comment lines + one blank line.
 *   - "key=value" entries in a fixed key order.
 *   - Unknown/extra keys are appended after the ordered ones.
 *   - Validation via the FIT file checksum (last 2 bytes, little-endian).
 *   - For a ".fit.7z", the archive's size and mtime are kept as well
 *     ("compressed_size", "compressed_mtime"); when they match, the archive is
 *     not decompressed to read the checksum.
 *
 * This is a direct STL port of gui/utils/MetadataCache; the GUI now delegates to
 * this class so there is a single implementation of the sidecar format.
 */
class MetadataCache {
public:
    // True when the .meta exists and its checksum matches the FIT file. For a
    // ".fit.7z" with matching compressed_size/compressed_mtime nothing is
    // decompressed. With `stampCompressed`, a ".fit.7z" whose stamps are missing
    // or outdated but whose checksum still matches gets them written into its
    // .meta (scans pass true; read-only callers keep the default).
    static bool IsCacheValid(const std::string& fitFilePath, bool stampCompressed = false);
    static bool LoadFromCache(const std::string& fitFilePath, ActivityDisplayData& data);
    static bool SaveToCache(const std::string& fitFilePath, const ActivityDisplayData& data,
                            bool preserveName = false);

    // Checksum from FIT file (last 2 bytes, little-endian). 0 on error.
    static uint16_t GetFitChecksum(const std::string& fitFilePath);

    // Writes compressed_size/compressed_mtime of a ".fit.7z" into its existing,
    // valid .meta (e.g. right after compression). False if not compressed, no
    // valid .meta, or writing failed.
    static bool StampCompressed(const std::string& fitFilePath);

    // Path to the ".meta" sidecar for a given FIT file.
    static std::string GetMetaFilePath(const std::string& fitFilePath);

    // The key/value pairs SaveToCache() writes for `data` (all keys except
    // "checksum", which comes from the FIT file).
    static std::map<std::string, std::string> ToKeyValues(const ActivityDisplayData& data);

    // Raw key/value pairs of the FIT file's ".meta" sidecar (empty if none).
    // Does not validate the checksum; see IsCacheValid().
    static std::map<std::string, std::string> ReadMetaValues(const std::string& fitFilePath);

private:
    static std::map<std::string, std::string> ReadKeyValueFile(const std::string& filePath);
    static bool WriteKeyValueFile(const std::string& filePath,
                                  const std::map<std::string, std::string>& data);
    static std::string Trim(const std::string& s);
    // Adds compressed_size/compressed_mtime of a ".fit.7z" to `meta` (no-op otherwise).
    static void AddCompressedStamp(const std::string& fitFilePath,
                                   std::map<std::string, std::string>& meta);
    // True if `meta` holds stamps equal to the ".fit.7z"'s current size and mtime.
    static bool CompressedStampMatches(const std::string& fitFilePath,
                                       const std::map<std::string, std::string>& meta);
};

} // namespace darauble::core
