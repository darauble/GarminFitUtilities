#pragma once

#include <ostream>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

#include "ActivityScanner.hpp"
#include "TreeModel.hpp"

namespace garmin_shell {

// A streambuf that discards everything written to it (used to silence the
// shared libraries' std::cout/std::cerr debug output while curses is active).
class NullBuffer : public std::streambuf {
public:
    int overflow(int c) override { return c; }
};

/**
 * The garmin-shell TUI application. MC-style two-pane layout:
 *   - Left pane: a hierarchy-mode selector (Folder / Time) on top of a tree.
 *   - Right pane: activity list (Date / Name / Sport), or a details view (F3),
 *     or an editor view (F4).
 *   - Bottom row: MC-style F-key hint bar (also mouse-clickable).
 *
 * Handles dynamic resize (KEY_RESIZE) and mouse events when available.
 */
class App {
public:
    explicit App(const std::string& startDir);
    ~App();

    int Run();

private:
    enum class Focus { Selector, Tree, List };
    enum class RightView { List, Details };

    // --- lifecycle ---
    void InitCurses();
    void EndCurses();

    // --- data ---
    void LoadDirectory(const std::string& dir);
    // ActivityScanner::Scan with a progress box when it takes a while.
    std::vector<ScannedActivity> ScanWithProgress(const std::string& dir);
    void RebuildTree();
    void ApplyFilter();          // recompute m_filtered from tree selection
    void RescanFile(const std::string& fullPath);  // refresh one activity after edit

    // --- drawing ---
    void Draw();
    void DrawSelector(int x, int y, int w);
    void DrawTree(int x, int y, int w, int h);
    void DrawList(int x, int y, int w, int h);
    void DrawDetails(int x, int y, int w, int h);
    void DrawFKeyBar();
    void DrawHeader();

    // --- input ---
    void HandleKey(int ch);
    void HandleMouse();
    void HandleFKeyBarClick(int mx);

    // --- actions ---
    void ActOpenDirectory();
    void ActRefresh();
    void ActShowDetails();
    void ActRename();
    void ActEditors();          // F4: choose Product or Sport editor
    void ProductEditor();
    void SportEditor();
    void ShortenEditor();
    void TrackEditor();         // Replace Track (GPX) / Move Track
    void ActExportGpx();
    void ActDownload();         // F6: Garmin Connect download
    std::string DownloadTargetDir() const;
    void ActMenu();             // F9
    void ActSettings();
    void ActRebuildMetadata();
    void ActHelp();
    void ActContextMenu();      // right-click / Shift-F10 on the list
    void ActCompress();         // compress the selected activity (x.fit -> x.fit.7z)
    void ActCompressDirectory();  // Tools > Compress...: the selected folder, recursively
    // Rescan after files were renamed on disk, keeping the tree node and selecting
    // `selectFullPath` (or its .fit.7z) in the list when given.
    void ReloadKeepingSelection(const std::string& selectFullPath);

    const ScannedActivity* SelectedActivity() const;

    // --- state ---
    std::string m_currentDir;
    std::vector<ScannedActivity> m_activities;   // all scanned
    std::vector<const ScannedActivity*> m_filtered;  // after tree filter

    TreeModel m_tree;
    TreeMode m_treeMode = TreeMode::Folder;

    Focus m_focus = Focus::List;
    RightView m_rightView = RightView::List;

    int m_treeSel = 0;      // selected tree node index
    int m_treeTop = 0;      // scroll offset in tree
    int m_listSel = 0;      // selected list row (index into m_filtered)
    int m_listTop = 0;      // scroll offset in list

    std::string m_detailsFor;   // fullPath the details view is showing

    bool m_running = true;
    bool m_mouseEnabled = false;

    // While curses is active, std::cout/std::cerr are redirected into a null sink
    // so shared-library debug traces don't corrupt the display. The original
    // buffers are restored in EndCurses. (The stdout FILE fd is left untouched so
    // ncurses can still draw.)
    NullBuffer m_nullSink;
    std::streambuf* m_savedCout = nullptr;
    std::streambuf* m_savedCerr = nullptr;

    int m_screenH = 0, m_screenW = 0;
    int m_leftPaneW = 0;

    std::string m_status;

    // Geometry cached from last Draw() for mouse hit-testing.
    int m_listAreaY = 0, m_listAreaH = 0, m_listAreaX = 0, m_listAreaW = 0;
    int m_treeAreaY = 0, m_treeAreaH = 0;
};

} // namespace garmin_shell
