#include "FitArchive.hpp"
#include "DownloadSession.hpp"

#include "ActivityDisplayBuilder.hpp"
#include "FitNaming.hpp"
#include "MetadataCache.hpp"
#include "ZipExtract.hpp"

#include "binary-mapper.hpp"
#include "session-scanner.hpp"

#include <fit_profile.hpp>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>
#include <unistd.h>

#if __has_include(<linux/fs.h>)
#include <fcntl.h>
#include <linux/fs.h>
#endif

namespace fs = std::filesystem;

namespace darauble::connect {

namespace {

bool writeFile(const fs::path& p, const std::string& data) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(f);
}

std::string timeStr(std::time_t t) {
    if (t <= 0) return "-";
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

std::vector<std::string> splitFlags(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, ',')) {
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
}

enum class MoveResult { Ok, Exists, Failed };

// Atomic rename that fails with EEXIST instead of replacing (Linux renameat2,
// falling back to link+unlink on filesystems without RENAME_NOREPLACE).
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
    // Last resort (no hard links, e.g. FAT): check + rename.
    std::error_code ec;
    if (fs::exists(to, ec)) return MoveResult::Exists;
    fs::rename(from, to, ec);
    if (ec) {
        error = ec.message();
        return MoveResult::Failed;
    }
    return MoveResult::Ok;
}

// Copies `staged` next to `dest` as a hidden ".part" file (same filesystem),
// then renames it into place: replacing only when `replace` is true.
MoveResult moveIn(const fs::path& staged, const fs::path& dest, bool replace, std::string& error) {
    fs::path part = dest.parent_path() /
                    ("." + dest.filename().string() + ".part-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::copy_file(staged, part, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        error = "cannot write " + part.string() + ": " + ec.message();
        fs::remove(part, ec);
        return MoveResult::Failed;
    }
    MoveResult r;
    if (replace) {
        fs::rename(part, dest, ec);
        if (ec) {
            error = ec.message();
            r = MoveResult::Failed;
        } else {
            r = MoveResult::Ok;
        }
    } else {
        r = renameNoReplace(part, dest, error);
    }
    if (r != MoveResult::Ok) fs::remove(part, ec);
    return r;
}

} // namespace

const char* ItemStateName(ItemState s) {
    switch (s) {
        case ItemState::New: return "new";
        case ItemState::Identical: return "already present";
        case ItemState::Conflict: return "conflict";
        case ItemState::SkippedOlder: return "not newer";
        case ItemState::SkippedNoFile: return "skipped";
        case ItemState::Error: return "error";
    }
    return "?";
}

DownloadSession::DownloadSession(PersonalApiClient& api, DownloadRequest request, std::string tempRoot)
    : m_api(api), m_req(std::move(request)), m_tempRoot(std::move(tempRoot)) {}

DownloadSession::~DownloadSession() {
    if (!m_tempDir.empty()) {
        std::error_code ec;
        fs::remove_all(m_tempDir, ec);
    }
}

std::vector<DownloadItem*> DownloadSession::Conflicts() {
    std::vector<DownloadItem*> out;
    for (auto& it : m_items) {
        if (it.state == ItemState::Conflict) out.push_back(&it);
    }
    return out;
}

bool DownloadSession::Prepare(const ProgressFn& progress, std::string& error) {
    auto report = [&](const std::string& msg, int done, int total) {
        return !progress || progress(msg, done, total);
    };
    m_items.clear();
    m_errors.clear();

    std::error_code ec;
    if (!fs::is_directory(m_req.targetDir, ec)) {
        error = "Target directory does not exist: " + m_req.targetDir;
        return false;
    }
    if (m_req.month < 1 || m_req.month > 12 || m_req.year < 1990 || m_req.year > 2200) {
        error = "Invalid month.";
        return false;
    }

    // Private temp dir (OS temp unless overridden).
    if (m_tempDir.empty()) {
        fs::path root = m_tempRoot.empty() ? fs::temp_directory_path(ec) : fs::path(m_tempRoot);
        std::string tmpl = (root / "garmin-download-XXXXXX").string();
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        if (!::mkdtemp(buf.data())) {
            error = "Cannot create a temporary directory in " + root.string() + ": " + std::strerror(errno);
            return false;
        }
        m_tempDir = buf.data();
    }

    if (!report("Scanning local files...", 0, 0)) { error = "Cancelled."; return false; }
    const std::vector<LocalFit> locals = ScanLocalFits(m_req.targetDir);
    m_newestLocal = NewestCreated(locals);

    auto range = ComputeDateRange(m_req.year, m_req.month, m_req.mode, m_newestLocal);
    m_startDate = range.first;
    m_endDate = range.second;
    if (m_startDate.empty()) {
        return true;  // the whole month is older than the newest local file
    }

    if (!report("Listing activities " + m_startDate + " .. " + m_endDate + "...", 0, 0)) {
        error = "Cancelled.";
        return false;
    }
    std::vector<RemoteActivity> remote;
    if (!m_api.ListActivities(m_startDate, m_endDate, remote, error)) {
        return false;
    }

    const int total = static_cast<int>(remote.size());
    for (int i = 0; i < total; ++i) {
        const RemoteActivity& ra = remote[i];
        if (!report("Downloading " + ra.startTimeLocal + "  " + ra.name, i, total)) {
            error = "Cancelled.";
            return false;
        }
        DownloadItem item;
        item.remote = ra;

        if (ra.manual) {
            item.state = ItemState::SkippedNoFile;
            item.message = "manual activity, no file";
            m_items.push_back(std::move(item));
            continue;
        }

        std::string zip, err;
        if (!m_api.DownloadOriginal(ra.id, zip, err)) {
            item.state = ItemState::Error;
            item.message = err;
            m_items.push_back(std::move(item));
            continue;
        }
        std::string fit, entry;
        if (!ExtractFitFromZip(zip, fit, entry, err)) {
            item.state = err.rfind("no FIT", 0) == 0 ? ItemState::SkippedNoFile : ItemState::Error;
            item.message = err;
            m_items.push_back(std::move(item));
            continue;
        }
        fs::path tmpFit = fs::path(m_tempDir) / (std::to_string(ra.id) + ".fit");
        if (!writeFile(tmpFit, fit)) {
            item.state = ItemState::Error;
            item.message = "cannot write temporary file " + tmpFit.string();
            m_items.push_back(std::move(item));
            continue;
        }
        item.tempFitPath = tmpFit.string();

        core::FitFileId id = core::ReadFitFileId(item.tempFitPath);
        if (!id.found) {
            item.state = ItemState::SkippedNoFile;
            item.message = "FIT file has no file_id/time_created";
            m_items.push_back(std::move(item));
            continue;
        }
        if (id.type != FIT_FILE_ACTIVITY) {
            item.state = ItemState::SkippedNoFile;
            item.message = "not an activity FIT file (type " + std::to_string(int(id.type)) + ")";
            m_items.push_back(std::move(item));
            continue;
        }
        item.created = id.created;
        item.size = fit.size();
        item.crc = core::MetadataCache::GetFitChecksum(item.tempFitPath);

        if (m_req.mode == DownloadMode::OnlyNewer && m_newestLocal > 0 && item.created <= m_newestLocal) {
            item.state = ItemState::SkippedOlder;
            item.message = "not newer than " + timeStr(m_newestLocal);
            m_items.push_back(std::move(item));
            continue;
        }

        Classification c = Classify(item.created, item.size, item.crc, locals);
        switch (c.match) {
            case Match::New: item.state = ItemState::New; break;
            case Match::Identical:
                item.state = ItemState::Identical;
                item.identicalPath = c.identicalPath;
                break;
            case Match::Conflict:
                item.state = ItemState::Conflict;
                item.conflicting = c.conflicting;
                break;
        }
        m_items.push_back(std::move(item));
    }
    report("Downloaded.", total, total);
    return true;
}

bool DownloadSession::Install(DownloadItem& item, const std::string& destPath, bool replace,
                              const std::vector<std::string>& preservedFlags) {
    const fs::path dest(destPath);
    const fs::path stageDir = fs::path(m_tempDir) / ("stage-" + std::to_string(item.remote.id));
    std::error_code ec;
    fs::remove_all(stageDir, ec);
    fs::create_directories(stageDir, ec);
    if (ec) {
        item.commitMessage = "cannot create staging directory: " + ec.message();
        return false;
    }

    // 1. Complete everything in the temp dir: FIT under its final name + .meta.
    const fs::path stagedFit = stageDir / dest.filename();
    if (core::IsCompressedFitPath(dest)) {
        // Replacing a compressed file: keep it compressed.
        try {
            core::WriteFitBytes(stagedFit, core::ReadFitBytes(item.tempFitPath));
        } catch (const std::exception& e) {
            item.commitMessage = std::string("cannot stage file: ") + e.what();
            return false;
        }
    } else {
        fs::copy_file(item.tempFitPath, stagedFit, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            item.commitMessage = "cannot stage file: " + ec.message();
            return false;
        }
    }
    bool haveMeta = false;
    try {
        BinaryMapper mapper(stagedFit.string());
        SessionScanner scanner(stagedFit.string(), mapper, SessionScanMode::LIST);
        scanner.scan();
        if (scanner.hasData()) {
            core::ActivityDisplayData data;
            core::ActivityDisplayBuilder::PopulateFromScan(data, scanner.getData());
            if (!item.remote.name.empty()) data.name = item.remote.name;
            data.flags = preservedFlags;
            data.fullPath = destPath;
            haveMeta = core::MetadataCache::SaveToCache(stagedFit.string(), data, false);
        }
    } catch (const std::exception&) {
        haveMeta = false;
    }
    const fs::path stagedMeta = core::MetadataCache::GetMetaFilePath(stagedFit.string());

    // 2. Move in at the very end: FIT first, then its .meta.
    std::string err;
    MoveResult r = moveIn(stagedFit, dest, replace, err);
    if (r == MoveResult::Exists) {
        item.commitMessage = dest.filename().string() + " appeared meanwhile";
        return false;
    }
    if (r == MoveResult::Failed) {
        item.commitMessage = "cannot install " + dest.string() + ": " + err;
        return false;
    }
    item.installed = true;
    item.installedPath = dest.string();

    const fs::path destMeta = core::MetadataCache::GetMetaFilePath(dest.string());
    if (!haveMeta) {
        item.commitMessage = "installed, but no .meta created (no session data)";
    } else {
        r = moveIn(stagedMeta, destMeta, replace, err);
        if (r == MoveResult::Exists) {
            item.commitMessage = "installed; existing " + destMeta.filename().string() + " left untouched";
        } else if (r == MoveResult::Failed) {
            item.commitMessage = "installed, but .meta failed: " + err;
        }
    }
    fs::remove_all(stageDir, ec);
    return true;
}

void DownloadSession::Commit(const ProgressFn& progress) {
    std::set<std::string> reserved;
    const int total = static_cast<int>(m_items.size());
    int i = 0;
    for (auto& item : m_items) {
        ++i;
        const bool isNew = item.state == ItemState::New;
        const bool isConflict = item.state == ItemState::Conflict;
        if (!isNew && !isConflict) continue;
        if (progress) progress("Saving " + item.remote.name, i, total);

        if (isConflict && item.choice == ConflictChoice::KeepExisting) {
            item.commitMessage = "kept existing file";
            continue;
        }
        if (isConflict && item.choice == ConflictChoice::ReplaceExisting && !item.conflicting.empty()) {
            const std::string dest = item.conflicting.front();
            auto old = core::MetadataCache::ReadMetaValues(dest);
            auto f = old.find("flags");
            Install(item, dest, true, f != old.end() ? splitFlags(f->second) : std::vector<std::string>{});
            continue;
        }
        // New, or AddDuplicate: first free date name; retry if one appears meanwhile.
        for (int attempt = 0; attempt < 5; ++attempt) {
            std::string name = NextFreeName(m_req.targetDir, item.created, reserved);
            if (name.empty()) {
                item.commitMessage = "no free file name";
                break;
            }
            reserved.insert(name);
            item.commitMessage.clear();
            if (Install(item, (fs::path(m_req.targetDir) / name).string(), false, {})) break;
            if (item.commitMessage.find("appeared meanwhile") == std::string::npos) break;
        }
    }
    m_committed = true;
}

std::string DownloadSession::Summary() const {
    std::ostringstream o;
    if (m_startDate.empty()) {
        o << "Nothing to download: the newest local activity (" << timeStr(m_newestLocal)
          << ") is after this month.\n";
        return o.str();
    }
    o << "Period: " << m_startDate << " .. " << m_endDate;
    if (m_req.mode == DownloadMode::OnlyNewer && m_newestLocal > 0) o << " (newer than " << timeStr(m_newestLocal) << ")";
    o << "\nActivities in Garmin Connect: " << m_items.size() << "\n";

    int counts[6] = {0};
    int installed = 0;
    for (const auto& it : m_items) {
        counts[static_cast<int>(it.state)]++;
        if (it.installed) installed++;
    }
    if (m_committed) o << "Saved: " << installed << "\n";
    else o << "New: " << counts[int(ItemState::New)] << "\n";
    if (counts[int(ItemState::Identical)]) o << "Already present: " << counts[int(ItemState::Identical)] << "\n";
    if (counts[int(ItemState::SkippedOlder)]) o << "Not newer: " << counts[int(ItemState::SkippedOlder)] << "\n";
    if (counts[int(ItemState::Conflict)]) o << "Conflicts: " << counts[int(ItemState::Conflict)] << "\n";
    if (counts[int(ItemState::SkippedNoFile)]) o << "Skipped: " << counts[int(ItemState::SkippedNoFile)] << "\n";
    if (counts[int(ItemState::Error)]) o << "Errors: " << counts[int(ItemState::Error)] << "\n";

    bool header = false;
    auto line = [&](const DownloadItem& it, const std::string& what) {
        if (!header) { o << "\n"; header = true; }
        o << "  " << it.remote.startTimeLocal << "  " << it.remote.name << ": " << what << "\n";
    };
    for (const auto& it : m_items) {
        if (it.installed) {
            line(it, "saved as " + fs::path(it.installedPath).filename().string() +
                         (it.commitMessage.empty() ? "" : " (" + it.commitMessage + ")"));
        } else if (it.state == ItemState::Conflict) {
            line(it, "conflict with " + fs::path(it.conflicting.front()).filename().string() + ", " +
                         (it.commitMessage.empty() ? "unresolved" : it.commitMessage));
        } else if (it.state == ItemState::New && !it.commitMessage.empty()) {
            line(it, "NOT saved: " + it.commitMessage);
        } else if (it.state == ItemState::SkippedNoFile || it.state == ItemState::Error) {
            line(it, std::string(it.state == ItemState::Error ? "ERROR: " : "skipped: ") + it.message);
        }
    }
    for (const auto& e : m_errors) o << e << "\n";
    return o.str();
}

} // namespace darauble::connect
