#include "FitArchive.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <tuple>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace darauble::core {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

bool endsWithCI(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() &&
           lower(s.substr(s.size() - suffix.size())) == suffix;
}

std::vector<uint8_t> readRaw(const fs::path& p) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("Error: Cannot open file " + p.string());
    }
    std::streamsize size = in.tellg();
    if (size < 0) {
        throw std::runtime_error("Error: Failed to read file " + p.string());
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0, std::ios::beg);
    if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        throw std::runtime_error("Error: Failed to read file " + p.string());
    }
    return bytes;
}

void writeRaw(const fs::path& p, const uint8_t* data, size_t size) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Error: Cannot create file " + p.string());
    }
    if (size > 0) {
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    out.close();
    if (!out) {
        throw std::runtime_error("Error: Failed to write file " + p.string());
    }
}

// --- libarchive writer into a std::vector -----------------------------------

struct ArchiveWriteDeleter {
    void operator()(struct archive* a) const { archive_write_free(a); }
};
struct ArchiveReadDeleter {
    void operator()(struct archive* a) const { archive_read_free(a); }
};
struct EntryDeleter {
    void operator()(struct archive_entry* e) const { archive_entry_free(e); }
};

la_ssize_t writeToVector(struct archive*, void* clientData, const void* buffer, size_t length) {
    auto* out = static_cast<std::vector<uint8_t>*>(clientData);
    const auto* b = static_cast<const uint8_t*>(buffer);
    out->insert(out->end(), b, b + length);
    return static_cast<la_ssize_t>(length);
}

std::string archiveError(struct archive* a, const char* what) {
    const char* e = archive_error_string(a);
    return std::string("7z ") + what + ": " + (e ? e : "unknown error");
}

std::vector<uint8_t> compressWith(const char* method, const std::string& entryName,
                                  const uint8_t* data, size_t size, int64_t mtime) {
    std::unique_ptr<struct archive, ArchiveWriteDeleter> a(archive_write_new());
    if (!a) throw std::runtime_error("7z: out of memory");
    struct archive* ar = a.get();

    if (archive_write_set_format_7zip(ar) != ARCHIVE_OK ||
        archive_write_set_format_option(ar, "7zip", "compression", method) != ARCHIVE_OK ||
        archive_write_set_format_option(ar, "7zip", "compression-level", "9") != ARCHIVE_OK) {
        throw std::runtime_error(archiveError(ar, "setup"));
    }
    archive_write_set_bytes_per_block(ar, 0);  // no block padding

    std::vector<uint8_t> out;
    if (archive_write_open(ar, &out, nullptr, writeToVector, nullptr) != ARCHIVE_OK) {
        throw std::runtime_error(archiveError(ar, "open"));
    }

    std::unique_ptr<struct archive_entry, EntryDeleter> e(archive_entry_new());
    archive_entry_set_pathname(e.get(), entryName.c_str());
    archive_entry_set_filetype(e.get(), AE_IFREG);
    archive_entry_set_perm(e.get(), 0644);
    archive_entry_set_size(e.get(), static_cast<la_int64_t>(size));
    if (mtime > 0) archive_entry_set_mtime(e.get(), static_cast<time_t>(mtime), 0);

    if (archive_write_header(ar, e.get()) != ARCHIVE_OK) {
        throw std::runtime_error(archiveError(ar, "header"));
    }
    size_t done = 0;
    while (done < size) {
        la_ssize_t n = archive_write_data(ar, data + done, size - done);
        if (n <= 0) throw std::runtime_error(archiveError(ar, "write"));
        done += static_cast<size_t>(n);
    }
    if (archive_write_close(ar) != ARCHIVE_OK) {
        throw std::runtime_error(archiveError(ar, "close"));
    }
    return out;
}

// --- no-replace rename (same as DownloadSession) -----------------------------

enum class MoveResult { Ok, Exists, Failed };

MoveResult renameNoReplace(const fs::path& from, const fs::path& to, std::string& error) {
#if defined(RENAME_NOREPLACE)
    if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) {
        return MoveResult::Ok;
    }
    if (errno == EEXIST) return MoveResult::Exists;
    if (errno != EINVAL && errno != ENOSYS && errno != ENOTSUP) {
        error = std::strerror(errno);
        return MoveResult::Failed;
    }
#endif
    if (::link(from.c_str(), to.c_str()) == 0) {
        ::unlink(from.c_str());
        return MoveResult::Ok;
    }
    if (errno == EEXIST) return MoveResult::Exists;
    // No hard links (e.g. FAT): check + rename.
    std::error_code ec;
    if (fs::exists(to, ec)) return MoveResult::Exists;
    fs::rename(from, to, ec);
    if (ec) {
        error = ec.message();
        return MoveResult::Failed;
    }
    return MoveResult::Ok;
}

int64_t unixMtime(const fs::path& p) {
    struct stat st {};
    if (::stat(p.c_str(), &st) != 0) return 0;
    return static_cast<int64_t>(st.st_mtime);
}

std::string humanSize(uintmax_t n) {
    char buf[32];
    if (n >= 1024 * 1024) std::snprintf(buf, sizeof buf, "%.1f MiB", n / (1024.0 * 1024.0));
    else if (n >= 1024) std::snprintf(buf, sizeof buf, "%.1f KiB", n / 1024.0);
    else std::snprintf(buf, sizeof buf, "%ju B", n);
    return buf;
}

} // namespace

bool IsCompressedFitPath(const fs::path& p) {
    return endsWithCI(p.filename().string(), kCompressedFitExtension);
}

bool IsFitPath(const fs::path& p) {
    const std::string name = p.filename().string();
    return endsWithCI(name, kFitExtension) || endsWithCI(name, kCompressedFitExtension);
}

fs::path UncompressedFitPath(const fs::path& p) {
    if (!IsCompressedFitPath(p)) return p;
    fs::path r = p;
    r.replace_extension();  // drops ".7z"
    return r;
}

fs::path CompressedFitPath(const fs::path& p) {
    if (IsCompressedFitPath(p)) return p;
    fs::path r = p;
    r += ".7z";
    return r;
}

std::string FitStem(const fs::path& p) {
    std::string name = p.filename().string();
    if (endsWithCI(name, kCompressedFitExtension)) {
        return name.substr(0, name.size() - std::strlen(kCompressedFitExtension));
    }
    if (endsWithCI(name, kFitExtension)) {
        return name.substr(0, name.size() - std::strlen(kFitExtension));
    }
    return p.stem().string();
}

std::string FitExtensionOf(const fs::path& p) {
    return IsCompressedFitPath(p) ? kCompressedFitExtension : kFitExtension;
}

std::vector<uint8_t> Compress7z(const std::string& entryName, const uint8_t* data, size_t size,
                                int64_t mtime) {
    // LZMA wins on FIT data (measured: PPMd is 10-30% larger), but PPMd is cheap to
    // try on these small files and occasionally wins on text-like content.
    std::vector<uint8_t> best = compressWith("lzma1", entryName, data, size, mtime);
    try {
        std::vector<uint8_t> ppmd = compressWith("ppmd", entryName, data, size, mtime);
        if (ppmd.size() < best.size()) best.swap(ppmd);
    } catch (const std::exception&) {
        // keep LZMA
    }
    return best;
}

std::vector<uint8_t> Extract7z(const uint8_t* data, size_t size) {
    std::unique_ptr<struct archive, ArchiveReadDeleter> a(archive_read_new());
    if (!a) throw std::runtime_error("7z: out of memory");
    struct archive* ar = a.get();
    archive_read_support_format_7zip(ar);
    if (archive_read_open_memory(ar, data, size) != ARCHIVE_OK) {
        throw std::runtime_error(archiveError(ar, "open"));
    }

    auto readEntry = [ar](struct archive_entry* e) {
        std::vector<uint8_t> out;
        if (archive_entry_size_is_set(e) && archive_entry_size(e) > 0) {
            out.reserve(static_cast<size_t>(archive_entry_size(e)));
        }
        uint8_t buf[65536];
        for (;;) {
            la_ssize_t n = archive_read_data(ar, buf, sizeof buf);
            if (n == 0) break;
            if (n < 0) throw std::runtime_error(archiveError(ar, "read"));
            out.insert(out.end(), buf, buf + n);
        }
        return out;
    };

    struct archive_entry* e = nullptr;
    int regularFiles = 0;
    std::vector<uint8_t> onlyFile;
    int r;
    while ((r = archive_read_next_header(ar, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        if (archive_entry_filetype(e) != AE_IFREG) continue;
        const char* name = archive_entry_pathname(e);
        if (name && endsWithCI(name, kFitExtension)) {
            return readEntry(e);
        }
        if (++regularFiles == 1) onlyFile = readEntry(e);
    }
    if (r != ARCHIVE_EOF) {
        throw std::runtime_error(archiveError(ar, "read"));
    }
    if (regularFiles == 1) return onlyFile;
    throw std::runtime_error("7z: no FIT file in the archive");
}

std::vector<uint8_t> ReadFitBytes(const fs::path& p) {
    std::vector<uint8_t> raw = readRaw(p);
    if (!IsCompressedFitPath(p)) return raw;
    try {
        return Extract7z(raw.data(), raw.size());
    } catch (const std::exception& e) {
        throw std::runtime_error("Error: Cannot decompress " + p.string() + " (" + e.what() + ")");
    }
}

void WriteFitBytes(const fs::path& p, const uint8_t* data, size_t size) {
    if (!IsCompressedFitPath(p)) {
        writeRaw(p, data, size);
        return;
    }
    const std::string entry = UncompressedFitPath(p).filename().string();
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch()).count();
    std::vector<uint8_t> archive = Compress7z(entry, data, size, now);
    writeRaw(p, archive.data(), archive.size());
}

namespace {

// Uncompressed CRCs of .fit.7z files by (absolute path, size, mtime).
using ChecksumKey = std::tuple<std::string, off_t, time_t, long>;
std::mutex checksumMutex;
std::map<ChecksumKey, uint16_t> checksumMemo;

bool checksumKey(const fs::path& p, ChecksumKey& key) {
    struct stat st {};
    if (::stat(p.c_str(), &st) != 0) return false;
    key = ChecksumKey{fs::absolute(p).string(), st.st_size, st.st_mtim.tv_sec, st.st_mtim.tv_nsec};
    return true;
}

uint16_t lastTwo(const std::vector<uint8_t>& b) {
    if (b.size() < 2) return 0;
    return static_cast<uint16_t>(b[b.size() - 2]) | (static_cast<uint16_t>(b[b.size() - 1]) << 8);
}

}  // namespace

uint16_t FitContentChecksum(const fs::path& p) {
    if (!IsCompressedFitPath(p)) {
        std::ifstream file(p, std::ios::binary | std::ios::ate);
        if (!file.is_open()) return 0;
        std::streamsize size = file.tellg();
        if (size < 2) return 0;
        file.seekg(size - 2, std::ios::beg);
        uint8_t lo = 0, hi = 0;
        file.read(reinterpret_cast<char*>(&lo), 1);
        file.read(reinterpret_cast<char*>(&hi), 1);
        if (!file) return 0;
        return static_cast<uint16_t>(lo) | (static_cast<uint16_t>(hi) << 8);
    }

    ChecksumKey key;
    if (!checksumKey(p, key)) return 0;
    {
        std::lock_guard<std::mutex> lock(checksumMutex);
        auto it = checksumMemo.find(key);
        if (it != checksumMemo.end()) return it->second;
    }
    uint16_t crc = 0;
    try {
        crc = lastTwo(ReadFitBytes(p));
    } catch (const std::exception&) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(checksumMutex);
    checksumMemo[key] = crc;
    return crc;
}

CompressResult CompressFitFile(const fs::path& fitPath) {
    CompressResult r;
    std::error_code ec;

    if (IsCompressedFitPath(fitPath)) {
        r.message = fitPath.filename().string() + " is already compressed.";
        return r;
    }
    if (!endsWithCI(fitPath.filename().string(), kFitExtension)) {
        r.message = fitPath.string() + " is not a .fit file.";
        return r;
    }
    if (!fs::is_regular_file(fitPath, ec)) {
        r.message = "No such file: " + fitPath.string();
        return r;
    }
    const fs::path target = CompressedFitPath(fitPath);
    r.output = target;
    if (fs::exists(target, ec)) {
        r.message = target.filename().string() + " already exists.";
        return r;
    }

    std::vector<uint8_t> original;
    try {
        original = readRaw(fitPath);
    } catch (const std::exception& e) {
        r.message = e.what();
        return r;
    }
    r.originalSize = original.size();
    const int64_t mtime = unixMtime(fitPath);

    std::vector<uint8_t> archive;
    try {
        archive = Compress7z(fitPath.filename().string(), original.data(), original.size(), mtime);
        // Verify before anything touches the disk.
        if (Extract7z(archive.data(), archive.size()) != original) {
            r.message = "Verification failed: the archive does not match " + fitPath.filename().string();
            return r;
        }
    } catch (const std::exception& e) {
        r.message = std::string("Compression failed: ") + e.what();
        return r;
    }
    r.compressedSize = archive.size();

    // Write a hidden part file next to the target, read it back, then move it in.
    const fs::path part = target.parent_path() /
                          ("." + target.filename().string() + ".part-" + std::to_string(::getpid()));
    try {
        writeRaw(part, archive.data(), archive.size());
        std::vector<uint8_t> back = readRaw(part);
        if (back != archive || Extract7z(back.data(), back.size()) != original) {
            throw std::runtime_error("the written archive does not match");
        }
    } catch (const std::exception& e) {
        fs::remove(part, ec);
        r.message = std::string("Cannot write ") + target.string() + ": " + e.what();
        return r;
    }
    if (mtime > 0) {
        struct timespec times[2];
        times[0].tv_sec = mtime; times[0].tv_nsec = 0;
        times[1].tv_sec = mtime; times[1].tv_nsec = 0;
        ::utimensat(AT_FDCWD, part.c_str(), times, 0);
    }

    std::string err;
    MoveResult m = renameNoReplace(part, target, err);
    if (m != MoveResult::Ok) {
        fs::remove(part, ec);
        r.message = m == MoveResult::Exists ? target.filename().string() + " already exists."
                                            : "Cannot create " + target.string() + ": " + err;
        return r;
    }

    // The content is known: remember its CRC so the next cache check needs no decompression.
    {
        ChecksumKey key;
        if (checksumKey(target, key)) {
            std::lock_guard<std::mutex> lock(checksumMutex);
            checksumMemo[key] = lastTwo(original);
        }
    }

    if (!fs::remove(fitPath, ec) || ec) {
        r.ok = true;  // the archive is complete and verified
        r.message = "Compressed, but " + fitPath.filename().string() + " could not be removed: " +
                    (ec ? ec.message() : std::string("unknown error"));
        return r;
    }

    r.ok = true;
    char pct[16];
    std::snprintf(pct, sizeof pct, "%.0f%%",
                  r.originalSize ? 100.0 * r.compressedSize / r.originalSize : 0.0);
    r.message = fitPath.filename().string() + ": " + humanSize(r.originalSize) + " -> " +
                humanSize(r.compressedSize) + " (" + pct + ")";
    return r;
}

std::vector<fs::path> FindUncompressedFits(const fs::path& dir, bool recursive) {
    std::vector<fs::path> out;
    std::error_code ec;
    auto consider = [&out](const fs::directory_entry& entry) {
        std::error_code e2;
        const std::string name = entry.path().filename().string();
        if (name.empty() || name[0] == '.') return;
        if (!entry.is_regular_file(e2)) return;
        if (IsFitPath(entry.path()) && !IsCompressedFitPath(entry.path())) out.push_back(entry.path());
    };
    if (recursive) {
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            std::error_code e2;
            if (!name.empty() && name[0] == '.' && it->is_directory(e2)) {
                it.disable_recursion_pending();
                continue;
            }
            consider(*it);
        }
    } else {
        for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            consider(*it);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace darauble::core
