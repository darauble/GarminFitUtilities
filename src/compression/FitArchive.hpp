#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace darauble::core {

/**
 * Compressed FIT files: `x.fit.7z`, a 7-Zip archive holding the single entry
 * `x.fit`. Everything that opens a FIT file goes through ReadFitBytes() (via
 * BinaryMapper), so the rest of the code does not care whether a file is
 * compressed. Writing to a path that ends with `.fit.7z` compresses.
 *
 * The `.meta` sidecar of `x.fit.7z` is `x.meta`, the same as for `x.fit`, and
 * the cached checksum is the CRC of the uncompressed FIT, so compressing a file
 * keeps its sidecar valid.
 *
 * Wx-free and FIT-SDK-free (libarchive only), so the parsers can link it.
 */

inline constexpr const char* kFitExtension = ".fit";
inline constexpr const char* kCompressedFitExtension = ".fit.7z";
inline constexpr const char* kCompressedMarker = "\U0001F4DA︎";  // 📚︎

// Case-insensitive ".fit.7z".
bool IsCompressedFitPath(const std::filesystem::path& p);

// Case-insensitive ".fit" or ".fit.7z".
bool IsFitPath(const std::filesystem::path& p);

// "x.fit.7z" -> "x.fit"; anything else is returned unchanged.
std::filesystem::path UncompressedFitPath(const std::filesystem::path& p);

// "x.fit" -> "x.fit.7z"; a compressed path is returned unchanged.
std::filesystem::path CompressedFitPath(const std::filesystem::path& p);

// File name without ".fit" / ".fit.7z": "dir/x.fit.7z" -> "x".
std::string FitStem(const std::filesystem::path& p);

// ".fit.7z" for a compressed path, else ".fit".
std::string FitExtensionOf(const std::filesystem::path& p);

// The whole (uncompressed) FIT file. Throws std::runtime_error.
std::vector<uint8_t> ReadFitBytes(const std::filesystem::path& p);

// Writes a FIT file; compresses when `p` ends with ".fit.7z". Throws std::runtime_error.
void WriteFitBytes(const std::filesystem::path& p, const uint8_t* data, size_t size);
inline void WriteFitBytes(const std::filesystem::path& p, const std::vector<uint8_t>& data) {
    WriteFitBytes(p, data.data(), data.size());
}

// Last two bytes of the uncompressed FIT file (its CRC, little-endian), 0 on error.
// Compressed files are remembered by (path, size, mtime), so repeated directory
// scans decompress each file only once per process.
uint16_t FitContentChecksum(const std::filesystem::path& p);

// In-memory 7z archive with one entry, LZMA at the highest level (or PPMd when that
// is smaller). Throws std::runtime_error.
std::vector<uint8_t> Compress7z(const std::string& entryName, const uint8_t* data, size_t size,
                                int64_t mtime = 0);

// The first "*.fit" entry of an in-memory 7z archive (the only regular file if none is
// named *.fit). Throws std::runtime_error.
std::vector<uint8_t> Extract7z(const uint8_t* data, size_t size);

struct CompressResult {
    bool ok = false;
    std::filesystem::path output;   // the new x.fit.7z
    uintmax_t originalSize = 0;
    uintmax_t compressedSize = 0;
    std::string message;            // error, or a short summary
};

// Compresses x.fit into x.fit.7z next to it, checks the archive by extracting it,
// then removes x.fit. Keeps the modification time. Never overwrites: fails if
// x.fit.7z already exists. The .meta sidecar stays as it is (it is still valid).
CompressResult CompressFitFile(const std::filesystem::path& fitPath);

// Uncompressed *.fit files under `dir` (recursively when asked), sorted by path.
// Hidden files and directories are skipped.
std::vector<std::filesystem::path> FindUncompressedFits(const std::filesystem::path& dir,
                                                        bool recursive = true);

} // namespace darauble::core
