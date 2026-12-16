#include "DownloadPlanner.hpp"

#include "FitArchive.hpp"
#include "FitNaming.hpp"
#include "MetadataCache.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace darauble::connect {

namespace {


bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && isLeap(y) ? 29 : d[m - 1];
}

std::string ymd(int y, int m, int d) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
    return buf;
}

} // namespace

std::vector<LocalFit> ScanLocalFits(const std::string& dir) {
    std::vector<LocalFit> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        std::string fname = p.filename().string();
        if (fname.empty() || fname[0] == '.') continue;
        if (!core::IsFitPath(p)) continue;  // .fit or .fit.7z
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        core::FitFileId id = core::ReadFitFileId(p.string());
        if (!id.found) continue;
        LocalFit lf;
        lf.path = p.string();
        lf.created = id.created;
        if (core::IsCompressedFitPath(p)) {
            // Compare the content: size and CRC of the uncompressed FIT.
            try {
                std::vector<uint8_t> bytes = core::ReadFitBytes(p);
                lf.size = bytes.size();
                lf.crc = bytes.size() >= 2 ? static_cast<uint16_t>(bytes[bytes.size() - 2] |
                                                                   (bytes[bytes.size() - 1] << 8))
                                           : 0;
            } catch (const std::exception&) {
                continue;
            }
        } else {
            lf.size = fs::file_size(p, e2);
            lf.crc = core::MetadataCache::GetFitChecksum(p.string());
        }
        out.push_back(std::move(lf));
    }
    return out;
}

std::time_t NewestCreated(const std::vector<LocalFit>& locals) {
    std::time_t t = 0;
    for (const auto& l : locals) t = std::max(t, l.created);
    return t;
}

std::pair<std::string, std::string> ComputeDateRange(int year, int month, DownloadMode mode,
                                                     std::time_t newestLocal) {
    std::string first = ymd(year, month, 1);
    std::string last = ymd(year, month, daysInMonth(year, month));
    if (mode == DownloadMode::OnlyNewer && newestLocal > 0) {
        std::tm tm{};
        localtime_r(&newestLocal, &tm);
        std::string newest = ymd(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
        if (newest > last) return {"", ""};
        if (newest > first) first = newest;
    }
    return {first, last};
}

Classification Classify(std::time_t created, uintmax_t size, uint16_t crc,
                        const std::vector<LocalFit>& locals) {
    Classification c;
    for (const auto& l : locals) {
        if (l.created != created) continue;
        if (l.size == size && l.crc == crc) {
            c.match = Match::Identical;
            c.identicalPath = l.path;
            c.conflicting.clear();
            return c;
        }
        c.conflicting.push_back(l.path);
    }
    c.match = c.conflicting.empty() ? Match::New : Match::Conflict;
    return c;
}

std::string NextFreeName(const std::string& dir, std::time_t created,
                         const std::set<std::string>& reserved) {
    for (int n = 0; n < 100; ++n) {
        std::string name = core::DateFileName(created, n);
        if (reserved.count(name)) continue;
        fs::path fit = fs::path(dir) / name;
        fs::path meta = fit;
        meta.replace_extension(".meta");
        fs::path meta2 = fit;
        meta2 += ".meta";
        std::error_code ec;
        if (fs::exists(fit, ec) || fs::exists(core::CompressedFitPath(fit), ec) ||
            fs::exists(meta, ec) || fs::exists(meta2, ec)) continue;
        return name;
    }
    return "";
}

} // namespace darauble::connect
