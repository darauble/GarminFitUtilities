#pragma once

#include "DownloadPlanner.hpp"
#include "PersonalApiClient.hpp"

#include <functional>
#include <string>
#include <vector>

namespace darauble::connect {

struct DownloadRequest {
    std::string targetDir;    // files go directly here (one level)
    int year = 0;
    int month = 0;            // 1..12
    DownloadMode mode = DownloadMode::OnlyNewer;
};

enum class ItemState {
    New,           // will be installed under a free date name
    Identical,     // same timestamp + size + CRC exists locally -> skipped
    Conflict,      // same timestamp, different content -> user decides
    SkippedOlder,  // OnlyNewer: not newer than the newest local file
    SkippedNoFile, // manual activity / no FIT in the archive / not an activity FIT
    Error,         // download or extraction failed
};

enum class ConflictChoice { KeepExisting, ReplaceExisting, AddDuplicate };

struct DownloadItem {
    RemoteActivity remote;
    ItemState state = ItemState::Error;
    std::string tempFitPath;      // extracted FIT in the session temp dir
    std::time_t created = 0;
    uintmax_t size = 0;
    uint16_t crc = 0;
    std::string identicalPath;
    std::vector<std::string> conflicting;
    std::string message;          // skip/error reason

    ConflictChoice choice = ConflictChoice::KeepExisting;  // for Conflict items

    // Commit results
    bool installed = false;
    std::string installedPath;
    std::string commitMessage;    // error/warning during commit
};

// msg, done, total; return false to cancel.
using ProgressFn = std::function<bool(const std::string& msg, int done, int total)>;

/**
 * Two-phase download:
 *   Prepare(): authenticate, list, download + extract every candidate into a
 *              private temp dir (OS temp), classify against the target dir.
 *              Nothing in the target dir is touched.
 *   Commit():  installs New items and resolved Conflicts. Each FIT + .meta is
 *              first completed in the temp dir, then moved in at the very end
 *              (staged ".part" copy + no-clobber rename; replacement only for
 *              ConflictChoice::ReplaceExisting).
 * The temp dir is removed in the destructor.
 */
class DownloadSession {
public:
    DownloadSession(PersonalApiClient& api, DownloadRequest request,
                    std::string tempRoot = "");
    ~DownloadSession();
    DownloadSession(const DownloadSession&) = delete;
    DownloadSession& operator=(const DownloadSession&) = delete;

    bool Prepare(const ProgressFn& progress, std::string& error);
    void Commit(const ProgressFn& progress);

    std::vector<DownloadItem>& Items() { return m_items; }
    const std::vector<DownloadItem>& Items() const { return m_items; }
    std::vector<DownloadItem*> Conflicts();

    const std::string& StartDate() const { return m_startDate; }
    const std::string& EndDate() const { return m_endDate; }
    std::time_t NewestLocal() const { return m_newestLocal; }
    const std::string& TempDir() const { return m_tempDir; }

    // Multi-line, human-readable report of Prepare + Commit.
    std::string Summary() const;

private:
    bool Install(DownloadItem& item, const std::string& destPath, bool replace,
                 const std::vector<std::string>& preservedFlags);

    PersonalApiClient& m_api;
    DownloadRequest m_req;
    std::string m_tempRoot;
    std::string m_tempDir;
    std::string m_startDate, m_endDate;
    std::time_t m_newestLocal = 0;
    std::vector<DownloadItem> m_items;
    std::vector<std::string> m_errors;   // session-level (non-item) messages
    bool m_committed = false;
};

const char* ItemStateName(ItemState s);

} // namespace darauble::connect
