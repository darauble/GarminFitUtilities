#pragma once

#include <wx/wx.h>
#include <wx/progdlg.h>
#include <wx/stopwatch.h>

#include <memory>

/**
 * Progress for a directory (re)load: the activity scans check or rebuild the .meta
 * of every FIT file, which is slow when many caches are missing or stale (first run,
 * a new folder, archives compressed before the compressed_size/mtime stamps).
 *
 * Create one on the stack around the load. It counts the FIT files the scans will
 * visit (same rules: non-hidden files and folders, .fit / .fit.7z) and makes itself
 * the active progress; the scans call the static Step() per file, which is a no-op
 * when no ScanProgress is active (e.g. folder clicks). The dialog only appears when
 * the load is still running after a short delay, so fast loads show nothing. It has
 * no Cancel button: a half-scanned directory would show an incomplete list.
 */
class ScanProgress {
public:
    // `passes`: how many scans will Step() over every file (tree in Time mode + list = 2).
    ScanProgress(wxWindow* parent, const wxString& rootDir, int passes);
    ~ScanProgress();
    ScanProgress(const ScanProgress&) = delete;
    ScanProgress& operator=(const ScanProgress&) = delete;

    // One file visited by the active scan (no-op when none is active).
    static void Step(const wxString& fileName);

    // Number of FIT files the scans visit under `dir` (recursive, non-hidden).
    static int CountFitFiles(const wxString& dir);

private:
    void DoStep(const wxString& fileName);

    wxWindow* m_parent;
    int m_total;
    int m_done = 0;
    wxStopWatch m_watch;
    long m_lastUpdate = 0;
    std::unique_ptr<wxProgressDialog> m_dialog;
    ScanProgress* m_previous;

    static ScanProgress* s_active;
};
