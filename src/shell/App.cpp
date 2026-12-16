#include "garmin-version.hpp"
#include "App.hpp"
#include "Dialogs.hpp"
#include "core/DetailsBuilder.hpp"
#include "EditorOps.hpp"
#include "ShortenScreen.hpp"
#include "TrackScreen.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <clocale>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <streambuf>

#include <ncurses.h>

#include <sstream>
#include <ctime>
#include "core/SettingsManager.hpp"
#include "DownloadSession.hpp"
#include "HttpClient.hpp"
#include "core/MetadataCache.hpp"
#include "FitArchive.hpp"
#include "core/ActivityDisplayBuilder.hpp"
#include "core/FavoriteProducts.hpp"
#include "sports.hpp"

namespace fs = std::filesystem;

namespace garmin_shell {

// ---- color pair ids ----
enum {
    CP_DEFAULT = 0,
    CP_BAR = 1,      // top header / bottom bar
    CP_FKEY = 2,     // F-key label
    CP_SELECT = 3,   // active selection
    CP_TITLE = 4,    // pane titles
    // Measures in the details view (Health Snapshot), the mockup's colors.
    CP_M_HR = 40,
    CP_M_HRV = 41,
    CP_M_SPO2 = 42,
    CP_M_STRESS = 43,
    CP_M_RESP = 44,
};

// Color pair of a DetailsSection::measure, CP_TITLE for none.
static short MeasurePair(const std::string& measure) {
    if (measure == "hr") return CP_M_HR;
    if (measure == "hrv") return CP_M_HRV;
    if (measure == "spo2") return CP_M_SPO2;
    if (measure == "stress") return CP_M_STRESS;
    if (measure == "resp") return CP_M_RESP;
    return CP_TITLE;
}

// One eighth-block character per time slice (the slice average), scaled to the
// series' own min..max. NaN values are skipped; an empty slice is a space.
static std::string Sparkline(const std::vector<double>& values, int width) {
    static const char* kBlocks[] = {"\u2581", "\u2582", "\u2583", "\u2584",
                                    "\u2585", "\u2586", "\u2587", "\u2588"};
    if (values.empty() || width <= 0) return "";
    width = std::min<int>(width, static_cast<int>(values.size()));

    std::vector<double> slice(width, NAN);
    for (int c = 0; c < width; ++c) {
        size_t from = values.size() * c / width, to = values.size() * (c + 1) / width;
        double sum = 0;
        int n = 0;
        for (size_t i = from; i < to; ++i) {
            if (!std::isnan(values[i])) { sum += values[i]; ++n; }
        }
        if (n > 0) slice[c] = sum / n;
    }

    double lo = INFINITY, hi = -INFINITY;
    for (double v : slice) {
        if (!std::isnan(v)) { lo = std::min(lo, v); hi = std::max(hi, v); }
    }
    std::string out;
    for (double v : slice) {
        if (std::isnan(v)) { out += ' '; continue; }
        int k = hi > lo ? static_cast<int>(std::lround((v - lo) / (hi - lo) * 7)) : 3;
        out += kBlocks[std::clamp(k, 0, 7)];
    }
    return out;
}

App::App(const std::string& startDir) : m_currentDir(startDir) {}

App::~App() { EndCurses(); }

void App::InitCurses() {
    setlocale(LC_ALL, "");
    // ncursesw only needs LC_CTYPE (UTF-8). Keep numeric formatting in the C locale:
    // the shared formatters use snprintf("%.2f"), and under e.g. lt_LT they would emit
    // "8,50 km" into the .meta cache, which the GUI (and everything else) parses as C.
    setlocale(LC_NUMERIC, "C");

    // The shared parsers/scanners emit chatty debug output via std::cout/std::cerr
    // (e.g. "BinaryScanner::scan: ...", MET calculation traces) which would corrupt
    // the full-screen display. Silence the C++ stream buffers only.
    //
    // IMPORTANT: do NOT redirect the underlying stdout/stderr file descriptors --
    // ncurses draws to the stdout fd, so stealing it leaves the screen blank.
    // Swapping just the std::cout/std::cerr rdbuf keeps ncurses output intact.
    m_savedCout = std::cout.rdbuf(&m_nullSink);
    m_savedCerr = std::cerr.rdbuf(&m_nullSink);

    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    nonl();

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(CP_BAR, COLOR_WHITE, COLOR_BLUE);
        init_pair(CP_FKEY, COLOR_BLACK, COLOR_CYAN);
        init_pair(CP_SELECT, COLOR_BLACK, COLOR_CYAN);
        init_pair(CP_TITLE, COLOR_YELLOW, -1);
        init_pair(CP_M_HR, COLOR_RED, -1);
        init_pair(CP_M_HRV, COLOR_MAGENTA, -1);
        init_pair(CP_M_SPO2, COLOR_BLUE, -1);
        init_pair(CP_M_STRESS, COLOR_YELLOW, -1);
        init_pair(CP_M_RESP, COLOR_CYAN, -1);
    }

    // Enable mouse if the terminal supports it.
    mmask_t mask = ALL_MOUSE_EVENTS | REPORT_MOUSE_POSITION;
    mmask_t old = 0;
    mousemask(mask, &old);
    m_mouseEnabled = (mask != 0);
    // Shorten ESC delay so ESC feels responsive.
    set_escdelay(25);

    getmaxyx(stdscr, m_screenH, m_screenW);
}

void App::EndCurses() {
    if (!isendwin()) {
        endwin();
    }
    // Restore the C++ stream buffers.
    if (m_savedCout) {
        std::cout.rdbuf(m_savedCout);
        m_savedCout = nullptr;
    }
    if (m_savedCerr) {
        std::cerr.rdbuf(m_savedCerr);
        m_savedCerr = nullptr;
    }
}

const ScannedActivity* App::SelectedActivity() const {
    if (m_listSel >= 0 && m_listSel < (int)m_filtered.size()) {
        return m_filtered[m_listSel];
    }
    return nullptr;
}

void App::LoadDirectory(const std::string& dir) {
    m_currentDir = dir;
    m_status = "Scanning " + dir + " ...";
    Draw();
    m_activities = ScanWithProgress(dir);
    RebuildTree();
    m_treeSel = 0;
    m_treeTop = 0;
    m_listSel = 0;
    m_listTop = 0;
    ApplyFilter();
    m_status = std::to_string(m_activities.size()) + " activities in " + dir;

    // Persist as last-used directory (also saved again on exit).
    darauble::core::SettingsManager::Instance().SetLastDirectory(dir);
}

std::vector<ScannedActivity> App::ScanWithProgress(const std::string& dir) {
    // Checking or rebuilding the .meta of every file is slow on a first run or a
    // new folder: show a progress box, but only if the scan is still running
    // after a short delay. No Cancel: a partial scan would show a partial list.
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto lastUpdate = start;
    std::unique_ptr<dialogs::ProgressBox> box;
    return ActivityScanner::Scan(dir, [&](size_t done, size_t total, const std::string& name) {
        const auto now = Clock::now();
        if (!box) {
            if (now - start < std::chrono::milliseconds(500)) return;
            box = std::make_unique<dialogs::ProgressBox>("Loading activities", 70, false);
        } else if (now - lastUpdate < std::chrono::milliseconds(50)) {
            return;
        }
        lastUpdate = now;
        box->Update("Checking metadata: " + name, (int)done, (int)total);
    });
}

void App::RebuildTree() {
    m_tree.Rebuild(m_activities, m_treeMode);
    if (m_treeSel >= (int)m_tree.Nodes().size()) m_treeSel = 0;
}

void App::ApplyFilter() {
    m_filtered.clear();
    const auto& nodes = m_tree.Nodes();
    if (nodes.empty()) return;
    int sel = std::clamp(m_treeSel, 0, (int)nodes.size() - 1);
    const TreeNode& node = nodes[sel];
    for (const auto& a : m_activities) {
        if (TreeModel::Matches(a, node)) {
            m_filtered.push_back(&a);
        }
    }
    if (m_listSel >= (int)m_filtered.size()) {
        m_listSel = m_filtered.empty() ? 0 : (int)m_filtered.size() - 1;
    }
}

void App::RescanFile(const std::string& fullPath) {
    // Lazy-invalidation mirror: force a fresh scan+cache of this one file, then
    // reload it into m_activities so the list reflects post-edit state.
    darauble::core::ActivityDisplayData fresh;
    if (ActivityScanner::ScanOne(fullPath, fresh)) {
        // Preserve user name via the cache save/reload path.
        // (ScanOne does not touch cache; do the same dance as the scanner.)
    }
    // Simplest correct approach: full rescan of the directory.
    m_activities = ScanWithProgress(m_currentDir);
    RebuildTree();
    ApplyFilter();
}

// ---------------------------------------------------------------- drawing ----

void App::DrawHeader() {
    attron(COLOR_PAIR(CP_BAR));
    mvhline(0, 0, ' ', m_screenW);
    std::string title = " garmin-shell  ";
    std::string dir = m_currentDir;
    int avail = m_screenW - (int)title.size() - 2;
    if ((int)dir.size() > avail && avail > 3) {
        dir = "..." + dir.substr(dir.size() - (avail - 3));
    }
    mvaddnstr(0, 0, title.c_str(), m_screenW);
    mvaddnstr(0, (int)title.size(), dir.c_str(), avail);
    attroff(COLOR_PAIR(CP_BAR));
}

void App::DrawSelector(int x, int y, int w) {
    bool active = (m_focus == Focus::Selector);
    if (active) attron(A_REVERSE);
    std::string folder = (m_treeMode == TreeMode::Folder) ? "[Folder]" : " Folder ";
    std::string time = (m_treeMode == TreeMode::Time) ? "[Time]" : " Time ";
    mvhline(y, x, ' ', w);
    mvaddnstr(y, x, (folder + " " + time).c_str(), w);
    if (active) attroff(A_REVERSE);
}

void App::DrawTree(int x, int y, int w, int h) {
    const auto& nodes = m_tree.Nodes();
    m_treeAreaY = y;
    m_treeAreaH = h;

    // Title.
    attron(COLOR_PAIR(CP_TITLE));
    mvaddnstr(y - 1, x, m_treeMode == TreeMode::Folder ? "Folders" : "Time", w);
    attroff(COLOR_PAIR(CP_TITLE));

    if (m_treeSel < m_treeTop) m_treeTop = m_treeSel;
    if (m_treeSel >= m_treeTop + h) m_treeTop = m_treeSel - h + 1;

    for (int i = 0; i < h; ++i) {
        int idx = m_treeTop + i;
        mvhline(y + i, x, ' ', w);
        if (idx >= (int)nodes.size()) continue;
        const TreeNode& n = nodes[idx];
        bool sel = (idx == m_treeSel);
        bool active = (m_focus == Focus::Tree);
        if (sel) attron(active ? COLOR_PAIR(CP_SELECT) | A_BOLD : A_REVERSE);
        std::string indent(n.depth * 2, ' ');
        std::string line = indent + n.label;
        mvaddnstr(y + i, x, line.c_str(), w);
        if (sel) attroff(active ? COLOR_PAIR(CP_SELECT) | A_BOLD : A_REVERSE);
    }
}

void App::DrawList(int x, int y, int w, int h) {
    m_listAreaX = x; m_listAreaY = y; m_listAreaW = w; m_listAreaH = h;

    // Column layout: compressed marker (2 cells + gap), Date (16), Sport (right ~14),
    // Name (rest). The marker column is where the GUI shows it: before the date.
    const int markW = 3;
    const int listX = x;
    x += markW;
    w = std::max(0, w - markW);
    int dateW = 16;
    int sportW = std::min(16, std::max(8, w / 4));
    int nameW = w - dateW - sportW - 2;
    if (nameW < 6) { nameW = std::max(0, w - dateW - 2); sportW = 0; }

    // Header row.
    attron(COLOR_PAIR(CP_TITLE));
    mvhline(y - 1, listX, ' ', w + markW);
    mvaddnstr(y - 1, x, "Date", dateW);
    mvaddnstr(y - 1, x + dateW + 1, "Name", nameW);
    if (sportW > 0) mvaddnstr(y - 1, x + dateW + 1 + nameW + 1, "Sport", sportW);
    attroff(COLOR_PAIR(CP_TITLE));

    if (m_listSel < m_listTop) m_listTop = m_listSel;
    if (m_listSel >= m_listTop + h) m_listTop = m_listSel - h + 1;

    for (int i = 0; i < h; ++i) {
        int idx = m_listTop + i;
        mvhline(y + i, listX, ' ', w + markW);
        if (idx >= (int)m_filtered.size()) continue;
        const auto& d = m_filtered[idx]->data;
        bool sel = (idx == m_listSel);
        bool active = (m_focus == Focus::List);
        if (sel) attron(active ? COLOR_PAIR(CP_SELECT) | A_BOLD : A_REVERSE);
        if (sel) mvhline(y + i, listX, ' ', markW);
        if (darauble::core::IsCompressedFitPath(d.fullPath)) {
            mvaddstr(y + i, listX, darauble::core::kCompressedMarker);
        }
        mvaddnstr(y + i, x, d.date.c_str(), dateW);
        mvaddnstr(y + i, x + dateW + 1, d.name.empty() ? "(unnamed)" : d.name.c_str(), nameW);
        if (sportW > 0)
            mvaddnstr(y + i, x + dateW + 1 + nameW + 1, d.sportName.c_str(), sportW);
        if (sel) attroff(active ? COLOR_PAIR(CP_SELECT) | A_BOLD : A_REVERSE);
    }

    // Scroll indicator.
    if ((int)m_filtered.size() > h) {
        std::string info = std::to_string(m_listSel + 1) + "/" + std::to_string(m_filtered.size());
        attron(COLOR_PAIR(CP_TITLE));
        mvaddnstr(y - 1, listX + markW + w - (int)info.size(), info.c_str(), (int)info.size());
        attroff(COLOR_PAIR(CP_TITLE));
    }
}

void App::DrawDetails(int x, int y, int w, int h) {
    const ScannedActivity* a = SelectedActivity();
    if (!a) {
        mvaddnstr(y, x, "No activity selected.", w);
        return;
    }

    darauble::core::ActivityDetails det;
    if (!darauble::core::DetailsBuilder::Build(a->data.fullPath, a->data.name, det)) {
        mvaddnstr(y, x, "Failed to read activity details.", w);
        return;
    }

    int row = y;
    attron(COLOR_PAIR(CP_TITLE) | A_BOLD);
    mvaddnstr(row, x, det.header.c_str(), w);
    attroff(COLOR_PAIR(CP_TITLE) | A_BOLD);
    row += 2;

    // Two columns of subpanels to use horizontal space.
    int colW = (w - 2) / 2;
    if (colW < 20) colW = w;  // stack if narrow
    bool twoCol = (colW < w);

    int leftRow = row, rightRow = row;
    for (size_t si = 0; si < det.sections.size(); ++si) {
        const auto& sec = det.sections[si];
        bool right = twoCol && (si % 2 == 1);
        int cx = right ? x + colW + 2 : x;
        int& cy = right ? rightRow : leftRow;

        if (cy >= y + h) continue;
        short pair = MeasurePair(sec.measure);
        attron(A_BOLD | COLOR_PAIR(pair));
        mvaddnstr(cy, cx, ("== " + sec.title + " ==").c_str(), colW);
        attroff(A_BOLD | COLOR_PAIR(pair));
        cy++;
        for (const auto& kv : sec.rows) {
            if (cy >= y + h) break;
            std::string line = kv.first;
            int pad = 18 - (int)kv.first.size();
            if (pad > 0) line += std::string(pad, ' ');
            line += kv.second;
            mvaddnstr(cy, cx, line.c_str(), colW);
            cy++;
        }
        if (!sec.series.empty() && cy < y + h) {
            std::string spark = Sparkline(sec.series, std::min(colW - 2, 60));
            attron(COLOR_PAIR(pair));
            mvaddstr(cy, cx + 2, spark.c_str());
            attroff(COLOR_PAIR(pair));
            cy++;
        }
        cy++;
    }

    int lastRow = std::max(leftRow, rightRow);
    if (lastRow < y + h) {
        attron(A_DIM);
        mvaddnstr(lastRow + (lastRow < y + h - 1 ? 1 : 0), x, "ESC = back to list", w);
        attroff(A_DIM);
    }
}

void App::DrawFKeyBar() {
    struct FKey { const char* num; const char* label; };
    static const FKey keys[] = {
        {"1", "Help"}, {"2", "Rename"}, {"3", "View"}, {"4", "Edit"},
        {"5", "GPX"}, {"6", "Download"}, {"9", "Menu"}, {"10", "Quit"},
    };
    int y = m_screenH - 1;
    move(y, 0);
    attron(COLOR_PAIR(CP_BAR));
    mvhline(y, 0, ' ', m_screenW);
    attroff(COLOR_PAIR(CP_BAR));

    int x = 0;
    for (const auto& k : keys) {
        std::string num = k.num;
        std::string lbl = k.label;
        attron(COLOR_PAIR(CP_BAR));
        mvaddnstr(y, x, num.c_str(), (int)num.size());
        x += (int)num.size();
        attroff(COLOR_PAIR(CP_BAR));
        attron(COLOR_PAIR(CP_FKEY));
        mvaddnstr(y, x, lbl.c_str(), (int)lbl.size());
        x += (int)lbl.size();
        attroff(COLOR_PAIR(CP_FKEY));
        mvaddch(y, x, ' ');
        x += 1;
        if (x >= m_screenW) break;
    }
}

void App::Draw() {
    erase();
    getmaxyx(stdscr, m_screenH, m_screenW);

    if (m_screenH < 6 || m_screenW < 30) {
        mvaddnstr(0, 0, "Terminal too small.", m_screenW);
        refresh();
        return;
    }

    m_leftPaneW = std::clamp(m_screenW / 3, 18, 40);

    DrawHeader();

    int contentTop = 2;              // row 0 header, row 1 selector/titles
    // Last content row: m_screenH-1 is the F-key bar, m_screenH-2 the status line.
    int contentBottom = m_screenH - 3;
    int contentH = contentBottom - contentTop + 1;

    // Left pane: selector (row 1) + tree title (contentTop-? ) + tree.
    DrawSelector(0, 1, m_leftPaneW);
    // vertical divider
    for (int r = 1; r <= contentBottom; ++r) {
        mvaddch(r, m_leftPaneW, ACS_VLINE);
    }
    int treeTitleRow = contentTop;
    int treeBodyY = treeTitleRow + 1;
    int treeBodyH = contentBottom - treeBodyY + 1;
    DrawTree(0, treeBodyY, m_leftPaneW, treeBodyH);

    // Right pane.
    int rx = m_leftPaneW + 2;
    int rw = m_screenW - rx;
    int rTitleRow = contentTop;
    int rBodyY = rTitleRow + 1;
    int rBodyH = contentBottom - rBodyY + 1;

    if (m_rightView == RightView::Details) {
        DrawDetails(rx, rBodyY, rw, rBodyH);
    } else {
        DrawList(rx, rBodyY, rw, rBodyH);
    }

    // Status line just above the F-key bar.
    attron(A_DIM);
    mvhline(m_screenH - 2, 0, ' ', 0);
    mvaddnstr(m_screenH - 2, 0, m_status.c_str(), m_screenW);
    attroff(A_DIM);

    DrawFKeyBar();
    (void)contentH;
    refresh();
}

// ----------------------------------------------------------------- input -----

void App::HandleFKeyBarClick(int mx) {
    // Layout must match DrawFKeyBar order/widths.
    struct Seg { int start, end; char action; };
    static const struct { const char* num; const char* label; char action; } keys[] = {
        {"1", "Help", '1'}, {"2", "Rename", '2'}, {"3", "View", '3'}, {"4", "Edit", '4'},
        {"5", "GPX", '5'}, {"6", "Download", '6'}, {"9", "Menu", '9'}, {"10", "Quit", '0'},
    };
    int x = 0;
    for (const auto& k : keys) {
        int seg = (int)std::string(k.num).size() + (int)std::string(k.label).size();
        if (mx >= x && mx < x + seg) {
            switch (k.action) {
                case '1': ActHelp(); break;
                case '2': ActRename(); break;
                case '3': ActShowDetails(); break;
                case '4': ActEditors(); break;
                case '5': ActExportGpx(); break;
                case '6': ActDownload(); break;
                case '9': ActMenu(); break;
                case '0': m_running = false; break;
            }
            return;
        }
        x += seg + 1;
    }
}

void App::HandleMouse() {
    MEVENT ev;
    if (getmouse(&ev) != OK) return;

    // Click on the F-key bar.
    if (ev.y == m_screenH - 1 && (ev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED))) {
        HandleFKeyBarClick(ev.x);
        return;
    }

    // Click within tree.
    if (ev.x < m_leftPaneW && ev.y >= m_treeAreaY && ev.y < m_treeAreaY + m_treeAreaH) {
        int idx = m_treeTop + (ev.y - m_treeAreaY);
        if (idx >= 0 && idx < (int)m_tree.Nodes().size()) {
            m_focus = Focus::Tree;
            m_treeSel = idx;
            ApplyFilter();
        }
        return;
    }

    // Click within list (only in list view).
    if (m_rightView == RightView::List &&
        ev.x >= m_listAreaX && ev.y >= m_listAreaY && ev.y < m_listAreaY + m_listAreaH) {
        int idx = m_listTop + (ev.y - m_listAreaY);
        if (idx >= 0 && idx < (int)m_filtered.size()) {
            m_focus = Focus::List;
            bool wasSelected = (idx == m_listSel);
            m_listSel = idx;
            if (ev.bstate & (BUTTON3_PRESSED | BUTTON3_CLICKED)) {
                ActContextMenu();
                return;
            }
            // Double-click opens details.
            if ((ev.bstate & BUTTON1_DOUBLE_CLICKED) || (wasSelected && (ev.bstate & BUTTON1_CLICKED))) {
                ActShowDetails();
            }
        }
        return;
    }
}

void App::HandleKey(int ch) {
    // Details view: ESC returns to list; most keys ignored.
    if (m_rightView == RightView::Details) {
        if (ch == 27 || ch == KEY_F(3)) {
            m_rightView = RightView::List;
        } else if (ch == KEY_F(10) || ch == 'q') {
            m_running = false;
        } else if (ch == KEY_F(9)) {
            ActMenu();
        } else if (ch == KEY_F(2)) {
            ActRename();
        } else if (ch == KEY_F(4)) {
            ActEditors();
        } else if (ch == KEY_F(5)) {
            ActExportGpx();
        } else if (ch == KEY_F(6)) {
            ActDownload();
        }
        return;
    }

    switch (ch) {
        case '\t':
            // Cycle focus: Selector -> Tree -> List -> Selector.
            m_focus = (m_focus == Focus::Selector) ? Focus::Tree
                    : (m_focus == Focus::Tree)     ? Focus::List
                                                   : Focus::Selector;
            break;

        case KEY_F(1): ActHelp(); break;
        case KEY_F(2): ActRename(); break;
        case KEY_F(3): ActShowDetails(); break;
        case KEY_F(4): ActEditors(); break;
        case KEY_F(5): ActExportGpx(); break;
        case KEY_F(6): ActDownload(); break;
        case KEY_F(9): ActMenu(); break;
        case KEY_F(10): case 'q': m_running = false; break;
        case KEY_F(22):  // Shift-F10: context menu of the selected activity
            if (m_focus == Focus::List) ActContextMenu();
            break;

        case KEY_UP:
            if (m_focus == Focus::Tree) {
                if (m_treeSel > 0) { m_treeSel--; ApplyFilter(); }
            } else if (m_focus == Focus::List) {
                if (m_listSel > 0) m_listSel--;
            }
            break;
        case KEY_DOWN:
            if (m_focus == Focus::Tree) {
                if (m_treeSel < (int)m_tree.Nodes().size() - 1) { m_treeSel++; ApplyFilter(); }
            } else if (m_focus == Focus::List) {
                if (m_listSel < (int)m_filtered.size() - 1) m_listSel++;
            }
            break;
        case KEY_NPAGE:
            if (m_focus == Focus::List) {
                m_listSel = std::min((int)m_filtered.size() - 1, m_listSel + std::max(1, m_listAreaH - 1));
                if (m_listSel < 0) m_listSel = 0;
            } else if (m_focus == Focus::Tree) {
                m_treeSel = std::min((int)m_tree.Nodes().size() - 1, m_treeSel + std::max(1, m_treeAreaH - 1));
                ApplyFilter();
            }
            break;
        case KEY_PPAGE:
            if (m_focus == Focus::List) {
                m_listSel = std::max(0, m_listSel - std::max(1, m_listAreaH - 1));
            } else if (m_focus == Focus::Tree) {
                m_treeSel = std::max(0, m_treeSel - std::max(1, m_treeAreaH - 1));
                ApplyFilter();
            }
            break;
        case KEY_HOME:
            if (m_focus == Focus::List) m_listSel = 0;
            else if (m_focus == Focus::Tree) { m_treeSel = 0; ApplyFilter(); }
            break;
        case KEY_END:
            if (m_focus == Focus::List) m_listSel = std::max(0, (int)m_filtered.size() - 1);
            else if (m_focus == Focus::Tree) { m_treeSel = std::max(0, (int)m_tree.Nodes().size() - 1); ApplyFilter(); }
            break;

        case KEY_LEFT: case KEY_RIGHT:
            if (m_focus == Focus::Selector) {
                m_treeMode = (m_treeMode == TreeMode::Folder) ? TreeMode::Time : TreeMode::Folder;
                m_treeSel = 0; m_treeTop = 0;
                RebuildTree();
                ApplyFilter();
            }
            break;

        case ' ':
            if (m_focus == Focus::Selector) {
                m_treeMode = (m_treeMode == TreeMode::Folder) ? TreeMode::Time : TreeMode::Folder;
                m_treeSel = 0; m_treeTop = 0;
                RebuildTree();
                ApplyFilter();
            }
            break;

        case '\n': case '\r': case KEY_ENTER:
            if (m_focus == Focus::Selector) {
                m_treeMode = (m_treeMode == TreeMode::Folder) ? TreeMode::Time : TreeMode::Folder;
                m_treeSel = 0; m_treeTop = 0;
                RebuildTree();
                ApplyFilter();
            } else if (m_focus == Focus::Tree) {
                ApplyFilter();
                m_focus = Focus::List;
            } else if (m_focus == Focus::List) {
                ActShowDetails();
            }
            break;

        default:
            break;
    }
}

// ---------------------------------------------------------------- actions ----

void App::ActOpenDirectory() {
    std::string dir = dialogs::ChooseDirectoryDialog("Open Directory", m_currentDir);
    if (!dir.empty()) {
        LoadDirectory(dir);
    }
}

void App::ActRefresh() {
    LoadDirectory(m_currentDir);
}

void App::ActShowDetails() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) { m_status = "No activity selected."; return; }
    m_detailsFor = a->data.fullPath;
    m_rightView = RightView::Details;
}

void App::ActRename() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) { m_status = "No activity selected."; return; }
    std::string name = a->data.name;
    if (dialogs::InputBox("Rename Activity", "Logical name (metadata only):", name)) {
        auto r = EditorOps::RenameActivity(a->data.fullPath, name);
        if (r.success) {
            RescanFile(a->data.fullPath);
            m_status = "Renamed.";
        } else {
            dialogs::MessageBox("Rename failed", r.message);
        }
    }
}

void App::ActEditors() {
    if (!SelectedActivity()) { m_status = "No activity selected."; return; }
    int choice = dialogs::ChooseFromList("Editor (F4)", {"Product Editor", "Sport Editor", "Shorten Activity",
                                                         "Replace Track (GPX) / Move Track"}, 0);
    if (choice == 0) ProductEditor();
    else if (choice == 1) SportEditor();
    else if (choice == 2) ShortenEditor();
    else if (choice == 3) TrackEditor();
}

// Parse a product ID typed by the user (0..65534; 65535 is the FIT invalid value).
static bool parseProductId(const std::string& text, int& out) {
    try {
        size_t used = 0;
        int v = std::stoi(text, &used);
        if (used != text.size() || v < 0 || v > 65534) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

// Ask for an ID (prefilled) and a name, append to favorites (GUI "Add to
// Favorites"). Returns the new entry's index, or -1 if cancelled/invalid.
static int addFavoriteProduct(std::vector<darauble::core::FavoriteProduct>& favs, int defaultId) {
    std::string idText = std::to_string(defaultId);
    if (!dialogs::InputBox("Add Favorite Product", "Product ID:", idText)) return -1;
    int id = 0;
    if (!parseProductId(idText, id)) {
        dialogs::MessageBox("Error", "Invalid product ID (0-65534).");
        return -1;
    }
    for (const auto& f : favs) {
        if (f.id == id) {
            dialogs::MessageBox("Error", "Product ID " + std::to_string(id) +
                                " already exists in favorites (" + f.name + ").");
            return -1;
        }
    }
    std::string name;
    if (!dialogs::InputBox("Add Favorite Product", "Name for product " + std::to_string(id) + ":", name)) {
        return -1;
    }
    if (name.empty()) {
        dialogs::MessageBox("Error", "Please enter a name for the product.");
        return -1;
    }
    favs.push_back({id, name});
    darauble::core::FavoriteProducts::Save(favs);
    return (int)favs.size() - 1;
}

void App::ProductEditor() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) return;

    uint16_t current = 0;
    if (!EditorOps::ReadCurrentProductId(a->data.fullPath, current)) {
        dialogs::MessageBox("Product Editor", "Unable to read the product ID of this file.");
        return;
    }

    using darauble::core::FavoriteProducts;
    auto favs = FavoriteProducts::Load();

    // Menu: manual entry, add favorite, then the favorites (GUI's list).
    // Enter on a favorite uses its ID; Ins adds, Del removes a favorite.
    const int kFixed = 2;
    int newId = -1;
    int sel = 0;
    for (size_t i = 0; i < favs.size(); ++i) {
        if (favs[i].id != current) { sel = kFixed + (int)i; break; }
    }
    while (newId < 0) {
        std::vector<std::string> items = {"Enter product ID manually...", "Add product to favorites..."};
        for (const auto& f : favs) {
            char idBuf[16];
            std::snprintf(idBuf, sizeof(idBuf), "%5d", f.id);
            items.push_back(std::string(idBuf) + "  " + f.name + (f.id == current ? "  (current)" : ""));
        }
        std::string title = "Product Editor - current: " +
                            darauble::core::ActivityDisplayBuilder::GetProductDisplayString(current);
        int key = 0;
        int c = dialogs::ChooseFromList(title, items, sel,
                                        "Enter Use  Ins Add  Del Remove  ESC Cancel",
                                        {KEY_IC, KEY_DC}, &key);
        if (c < 0) return;
        sel = c;
        int favIdx = c - kFixed;

        if (key == KEY_DC) {
            if (favIdx < 0) continue;
            if (dialogs::Confirm("Remove Favorite", "Remove " + favs[favIdx].name + " (" +
                                 std::to_string(favs[favIdx].id) + ") from favorites?")) {
                favs.erase(favs.begin() + favIdx);
                FavoriteProducts::Save(favs);
                sel = std::min(sel, kFixed + (int)favs.size() - 1);
            }
            continue;
        }
        if (key == KEY_IC || c == 1) {
            int added = addFavoriteProduct(favs, current);
            if (added >= 0) sel = kFixed + added;
            continue;
        }
        if (c == 0) {
            std::string val = std::to_string(current);
            if (!dialogs::InputBox("Product Editor",
                    "Current product ID: " + std::to_string(current) + "\nNew product ID:", val)) {
                continue;
            }
            int id = 0;
            if (!parseProductId(val, id)) {
                dialogs::MessageBox("Error", "Invalid product ID (0-65534).");
                continue;
            }
            newId = id;
        } else {
            newId = favs[favIdx].id;
        }
        if (newId == current) {
            dialogs::MessageBox("Product Editor", "New product ID is the same as current product ID.");
            newId = -1;
        }
    }

    // Save-as dialog with remembered FIT_SAVE directory (mirrors GUI).
    std::string defName = fs::path(a->data.fullPath).filename().string();
    std::string fallback = fs::path(a->data.fullPath).parent_path().string();
    std::string outPath = dialogs::SaveFileDialog("Save modified FIT as",
                                                  "/last_directory/fit_save",
                                                  defName, fallback);
    if (outPath.empty()) return;

    auto r = EditorOps::ReplaceProduct(a->data.fullPath, current, (uint16_t)newId, outPath);
    if (r.success) {
        // Lazy cache invalidation like the GUI: if we overwrote a file inside the
        // current tree, a rescan refreshes it; files saved elsewhere get a .meta
        // when first scanned.
        if (outPath == a->data.fullPath ||
            fs::path(outPath).parent_path().string().rfind(m_currentDir, 0) == 0) {
            RescanFile(a->data.fullPath);
        }
        dialogs::MessageBox("Success", r.message);
    } else {
        dialogs::MessageBox("Product edit failed", r.message);
    }
}

void App::ShortenEditor() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) return;

    std::string saved = RunShortenScreen(a->data.fullPath);

    // A new file inside the opened directory shows up after a rescan.
    if (!saved.empty() && fs::path(saved).parent_path().string().rfind(m_currentDir, 0) == 0) {
        RescanFile(a->data.fullPath);
    }
}

void App::TrackEditor() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) return;

    std::string saved = RunTrackScreen(a->data.fullPath);

    // A new file inside the opened directory shows up after a rescan.
    if (!saved.empty() && fs::path(saved).parent_path().string().rfind(m_currentDir, 0) == 0) {
        RescanFile(a->data.fullPath);
    }
}

void App::SportEditor() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) return;

    uint8_t curSport = 0, curSub = 0;
    EditorOps::ReadCurrentSport(a->data.fullPath, curSport, curSub);

    // Build sport choices from metadata.
    std::vector<std::string> sportLabels;
    std::vector<uint8_t> sportIds;
    for (const auto& kv : darauble::metadata::Sports::sportMetadata) {
        sportLabels.push_back(kv.second.name + " (" + std::to_string(kv.first) + ")");
        sportIds.push_back(kv.first);
    }
    // Sort by name for usability.
    std::vector<int> order(sportLabels.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    std::sort(order.begin(), order.end(),
              [&](int x, int y){ return sportLabels[x] < sportLabels[y]; });
    std::vector<std::string> sortedLabels;
    std::vector<uint8_t> sortedIds;
    for (int i : order) { sortedLabels.push_back(sportLabels[i]); sortedIds.push_back(sportIds[i]); }

    int sportChoice = dialogs::ChooseFromList(
        "Select Sport (current: " + std::to_string(curSport) + ")", sortedLabels, 0);
    if (sportChoice < 0) return;
    uint8_t newSport = sortedIds[sportChoice];

    // Subsport choices allowed for the chosen sport.
    std::vector<std::string> subLabels;
    std::vector<uint8_t> subIds;
    auto allowed = darauble::metadata::Sports::getAllowedSubsports(newSport);
    for (uint8_t sub : allowed) {
        auto it = darauble::metadata::Sports::subSportMetadata.find(sub);
        std::string name = (it != darauble::metadata::Sports::subSportMetadata.end())
                               ? it->second.name : ("subsport " + std::to_string(sub));
        subLabels.push_back(name + " (" + std::to_string(sub) + ")");
        subIds.push_back(sub);
    }
    if (subLabels.empty()) { subLabels.push_back("Generic (0)"); subIds.push_back(0); }

    int subChoice = dialogs::ChooseFromList("Select Subsport", subLabels, 0);
    if (subChoice < 0) return;
    uint8_t newSub = subIds[subChoice];

    if (!dialogs::Confirm("Apply Sport Change",
            "Modify this FIT file in place?\nSport=" + std::to_string(newSport) +
            " SubSport=" + std::to_string(newSub))) {
        return;
    }

    auto r = EditorOps::ReplaceSport(a->data.fullPath, newSport, newSub);
    if (r.success) {
        RescanFile(a->data.fullPath);   // in-place edit + reload, like GUI
        dialogs::MessageBox("Success", r.message);
    } else {
        dialogs::MessageBox("Sport edit failed", r.message);
    }
}

void App::ActExportGpx() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) { m_status = "No activity selected."; return; }

    std::string defName = darauble::core::FitStem(a->data.fullPath) + ".gpx";
    std::string fallback = fs::path(a->data.fullPath).parent_path().string();
    std::string outPath = dialogs::SaveFileDialog("Export to GPX",
                                                  "/last_directory/gpx_export",
                                                  defName, fallback);
    if (outPath.empty()) return;

    auto r = EditorOps::ExportGpx(a->data.fullPath, outPath);
    dialogs::MessageBox(r.success ? "GPX Export" : "GPX Export failed", r.message);
}

std::string App::DownloadTargetDir() const {
    // The folder selected in the Folder tree (one level), else the opened directory.
    if (m_treeMode == TreeMode::Folder) {
        const auto& nodes = m_tree.Nodes();
        if (m_treeSel >= 0 && m_treeSel < (int)nodes.size() && !nodes[m_treeSel].isRoot &&
            !nodes[m_treeSel].relDir.empty()) {
            return (fs::path(m_currentDir) / nodes[m_treeSel].relDir).string();
        }
    }
    return m_currentDir;
}

void App::ActDownload() {
    using namespace darauble::connect;
    const std::string key = darauble::core::SettingsManager::Instance().GetPersonalApiKey();
    if (key.empty()) {
        dialogs::MessageBox("Download from Garmin Connect",
            "No Personal API key set.\n"
            "Create one in Garmin Connect Web (Account Settings > Personal API Key)\n"
            "and enter it in F9 > Tools: Settings > Personal API Key.");
        return;
    }

    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    DownloadRequest req;
    req.targetDir = DownloadTargetDir();
    req.year = tm.tm_year + 1900;
    req.month = tm.tm_mon + 1;
    req.mode = DownloadMode::OnlyNewer;

    auto monthStr = [&]() {
        char b[16];
        std::snprintf(b, sizeof b, "%04d-%02d", req.year, req.month);
        return std::string(b);
    };

    // Options dialog.
    int sel = 3;
    while (true) {
        std::vector<std::string> items = {
            "Folder: " + req.targetDir,
            "Month:  " + monthStr(),
            std::string("Mode:   ") + (req.mode == DownloadMode::OnlyNewer
                                          ? "Only newer than the newest file in the folder"
                                          : "Full month (existing files are never overwritten)"),
            "[ Download ]",
            "[ Cancel ]",
        };
        int c = dialogs::ChooseFromList("Download from Garmin Connect", items, sel,
                                        "Enter = change / start   ESC = cancel");
        if (c < 0 || c == 4) return;
        sel = c;
        if (c == 0) {
            std::string d = dialogs::ChooseDirectoryDialog("Download into folder", req.targetDir);
            if (!d.empty()) req.targetDir = d;
        } else if (c == 1) {
            std::string v = monthStr();
            if (dialogs::InputBox("Month", "Month to download (YYYY-MM, at most one month):", v)) {
                int y = 0, m = 0;
                if (std::sscanf(v.c_str(), "%d-%d", &y, &m) == 2 && m >= 1 && m <= 12 && y >= 1990 && y <= 2200) {
                    req.year = y;
                    req.month = m;
                } else {
                    dialogs::MessageBox("Month", "Invalid month: " + v + "\nUse YYYY-MM, e.g. 2026-11.");
                }
            }
        } else if (c == 2) {
            req.mode = req.mode == DownloadMode::OnlyNewer ? DownloadMode::FullMonth : DownloadMode::OnlyNewer;
        } else if (c == 3) {
            break;
        }
    }

    CurlHttpClient http;
    PersonalApiClient api(http, key);
    DownloadSession session(api, req);
    std::string error;
    bool ok;
    {
        dialogs::ProgressBox box("Garmin Connect - " + monthStr());
        ok = session.Prepare([&](const std::string& msg, int done, int total) {
            return box.Update(msg, done, total);
        }, error);
    }
    if (!ok) {
        dialogs::MessageBox("Download failed", error);
        return;
    }

    // Conflict resolution: same timestamp, different content.
    for (DownloadItem* c : session.Conflicts()) {
        const std::string local = c->conflicting.front();
        std::error_code ec;
        auto localSize = fs::file_size(local, ec);
        std::string dup = NextFreeName(req.targetDir, c->created);
        std::vector<std::string> items = {
            "Keep existing " + fs::path(local).filename().string() + " (" + std::to_string(localSize) + " bytes)",
            "Replace it with the downloaded one (" + std::to_string(c->size) + " bytes)",
            "Keep both: add the download as " + dup,
        };
        int ch = dialogs::ChooseFromList("Conflict: " + c->remote.startTimeLocal + " " + c->remote.name,
                                         items, 0, "Same start time, different content.  ESC = keep existing");
        c->choice = ch == 1 ? ConflictChoice::ReplaceExisting
                  : ch == 2 ? ConflictChoice::AddDuplicate
                            : ConflictChoice::KeepExisting;
    }

    {
        dialogs::ProgressBox box("Saving");
        session.Commit([&](const std::string& msg, int done, int total) {
            box.Update(msg, done, total);
            return true;
        });
    }

    // Reload, keeping the selected folder.
    std::string keepRel;
    if (m_treeMode == TreeMode::Folder && m_treeSel >= 0 && m_treeSel < (int)m_tree.Nodes().size()) {
        keepRel = m_tree.Nodes()[m_treeSel].relDir;
    }
    LoadDirectory(m_currentDir);
    if (!keepRel.empty()) {
        const auto& nodes = m_tree.Nodes();
        for (int i = 0; i < (int)nodes.size(); ++i) {
            if (nodes[i].relDir == keepRel && !nodes[i].isRoot) { m_treeSel = i; ApplyFilter(); break; }
        }
    }

    // Report (scrollable).
    std::vector<std::string> lines;
    std::istringstream in(session.Summary());
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    dialogs::ChooseFromList("Download report", lines, 0, "Enter/ESC = close");
}

void App::ActMenu() {
    std::vector<std::string> items = {
        "File: Open Directory",
        "File: Refresh",
        "File: Export GPX",
        "File: Download from Garmin Connect (F6)",
        "File: Compress",
        "Tools: Settings",
        "Tools: Rebuild Metadata",
        "Tools: Compress...",
        "Help: About",
        "Exit",
    };
    int c = dialogs::ChooseFromList("Menu (F9)", items, 0);
    switch (c) {
        case 0: ActOpenDirectory(); break;
        case 1: ActRefresh(); break;
        case 2: ActExportGpx(); break;
        case 3: ActDownload(); break;
        case 4: ActCompress(); break;
        case 5: ActSettings(); break;
        case 6: ActRebuildMetadata(); break;
        case 7: ActCompressDirectory(); break;
        case 8: ActHelp(); break;
        case 9: m_running = false; break;
        default: break;
    }
}

void App::ActSettings() {
    auto& s = darauble::core::SettingsManager::Instance();

    std::vector<std::string> items = {
        "HR Zone 1-2 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_1", 0)),
        "HR Zone 2-3 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_2", 0)),
        "HR Zone 3-4 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_3", 0)),
        "HR Zone 4-5 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_4", 0)),
        "Week starts on: " + std::string(s.GetWeekStartDay() == 0 ? "Sunday" : "Monday"),
        "Reset folder memory",
        "",  // Personal API key (label set below)
        "Close",
    };
    auto apiKeyLabel = [&s]() {
        std::string k = s.GetPersonalApiKey();
        if (k.empty()) return std::string("Personal API Key: (not set)");
        return "Personal API Key: set, " + std::to_string(k.size()) + " chars, ..." +
               k.substr(k.size() > 4 ? k.size() - 4 : 0);
    };
    items[6] = apiKeyLabel();

    while (true) {
        int c = dialogs::ChooseFromList("Settings (no map; HR zones kept)", items, 0);
        if (c < 0 || c == 7) break;
        if (c >= 0 && c <= 3) {
            std::string key = "hr_zone_threshold_" + std::to_string(c + 1);
            std::string val = std::to_string(s.GetInt(key, 0));
            if (dialogs::InputBox("HR Zone", "Threshold BPM (0 disables):", val)) {
                try { s.SetInt(key, std::stoi(val)); } catch (...) {}
            }
            // Rebuild labels.
            items[0] = "HR Zone 1-2 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_1", 0));
            items[1] = "HR Zone 2-3 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_2", 0));
            items[2] = "HR Zone 3-4 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_3", 0));
            items[3] = "HR Zone 4-5 threshold: " + std::to_string(s.GetInt("hr_zone_threshold_4", 0));
        } else if (c == 4) {
            int day = s.GetWeekStartDay();
            s.SetWeekStartDay(day == 0 ? 1 : 0);
            items[4] = "Week starts on: " + std::string(s.GetWeekStartDay() == 0 ? "Sunday" : "Monday");
        } else if (c == 5) {
            if (dialogs::Confirm("Reset Folder Memory",
                    "Clear all remembered file-dialog directories?")) {
                s.DeleteKey("/last_directory/gpx_export");
                s.DeleteKey("/last_directory/image_browse");
                s.DeleteKey("/last_directory/image_save");
                s.DeleteKey("/last_directory/fit_save");
                s.DeleteKey("/last_directory/osm_file");
                dialogs::MessageBox("Settings", "Folder memory reset.");
            }
        } else if (c == 6) {
            std::string key = s.GetPersonalApiKey();
            if (dialogs::InputBoxWrapped("Personal API Key",
                    "Garmin Connect Personal API key (whitespace ignored, empty = remove):", key, 5)) {
                if (darauble::core::SettingsManager::NormalizeApiKey(key) != s.GetPersonalApiKey()) {
                    s.SetPersonalApiKey(key);
                }
            }
            items[6] = apiKeyLabel();
        }
    }
}

void App::ActRebuildMetadata() {
    if (m_filtered.empty()) { dialogs::MessageBox("Rebuild Metadata", "No activities visible."); return; }
    if (!dialogs::Confirm("Rebuild Metadata",
            "Rebuild .meta for " + std::to_string(m_filtered.size()) +
            " visible activities?\nUser names are preserved.")) {
        return;
    }
    int ok = 0, fail = 0;
    for (const auto* a : m_filtered) {
        darauble::core::ActivityDisplayData fresh;
        if (ActivityScanner::ScanOne(a->data.fullPath, fresh)) {
            if (darauble::core::MetadataCache::SaveToCache(a->data.fullPath, fresh, true)) ok++;
            else fail++;
        } else {
            fail++;
        }
    }
    LoadDirectory(m_currentDir);
    dialogs::MessageBox("Rebuild Complete",
        std::to_string(ok) + " succeeded, " + std::to_string(fail) + " failed.");
}

void App::ReloadKeepingSelection(const std::string& selectFullPath) {
    std::string keepRel;
    bool keepRoot = true;
    if (m_treeSel >= 0 && m_treeSel < (int)m_tree.Nodes().size()) {
        keepRel = m_tree.Nodes()[m_treeSel].relDir;
        keepRoot = m_tree.Nodes()[m_treeSel].isRoot;
    }
    const int oldTreeSel = m_treeSel;

    m_activities = ScanWithProgress(m_currentDir);
    RebuildTree();
    m_treeSel = 0;
    const auto& nodes = m_tree.Nodes();
    if (m_treeMode == TreeMode::Folder && !keepRoot) {
        for (int i = 0; i < (int)nodes.size(); ++i) {
            if (!nodes[i].isRoot && nodes[i].relDir == keepRel) { m_treeSel = i; break; }
        }
    } else if (m_treeMode == TreeMode::Time && oldTreeSel < (int)nodes.size()) {
        m_treeSel = oldTreeSel;  // compressing does not change the time hierarchy
    }
    ApplyFilter();

    if (!selectFullPath.empty()) {
        std::string target = selectFullPath;
        std::error_code ec;
        if (!fs::exists(target, ec)) target = darauble::core::CompressedFitPath(target).string();
        for (int i = 0; i < (int)m_filtered.size(); ++i) {
            if (m_filtered[i]->data.fullPath == target) { m_listSel = i; break; }
        }
    }
    m_status = std::to_string(m_activities.size()) + " activities in " + m_currentDir;
}

void App::ActContextMenu() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) { m_status = "No activity selected."; return; }
    const bool compressed = darauble::core::IsCompressedFitPath(a->data.fullPath);
    std::string title = a->data.name.empty() ? fs::path(a->data.fullPath).filename().string() : a->data.name;
    std::vector<std::string> items = {
        "View details (F3)",
        "Rename (F2)",
        "Edit (F4)",
        "Export to GPX (F5)",
        compressed ? "Compressed (.fit.7z)" : "Compress",
    };
    switch (dialogs::ChooseFromList(title, items, 0)) {
        case 0: ActShowDetails(); break;
        case 1: ActRename(); break;
        case 2: ActEditors(); break;
        case 3: ActExportGpx(); break;
        case 4: ActCompress(); break;
        default: break;
    }
}

void App::ActCompress() {
    const ScannedActivity* a = SelectedActivity();
    if (!a) { m_status = "No activity selected."; return; }
    const std::string path = a->data.fullPath;
    if (darauble::core::IsCompressedFitPath(path)) {
        dialogs::MessageBox("Compress", fs::path(path).filename().string() + " is already compressed.");
        return;
    }
    m_status = "Compressing " + fs::path(path).filename().string() + " ...";
    Draw();
    darauble::core::CompressResult r = darauble::core::CompressFitFile(path);
    if (!r.ok) {
        m_status.clear();
        dialogs::MessageBox("Compress failed", r.message);
        return;
    }
    darauble::core::MetadataCache::StampCompressed(r.output.string());
    ReloadKeepingSelection(path);
    m_status = "Compressed " + r.message;
}

void App::ActCompressDirectory() {
    const std::string dir = DownloadTargetDir();  // the selected folder, else the opened one
    std::vector<fs::path> files = darauble::core::FindUncompressedFits(dir, true);
    if (files.empty()) {
        dialogs::MessageBox("Compress", "There are no uncompressed FIT files in\n" + dir +
                                            "\nor its subfolders.");
        return;
    }
    if (!dialogs::Confirm("Compress",
            "Compress " + std::to_string(files.size()) + " FIT file(s) in\n" + dir +
            "\nand its subfolders?\n\nEach x.fit becomes x.fit.7z (7-Zip, highest compression);\n"
            "the original is removed after the archive is verified.")) {
        return;
    }

    std::string selected;
    if (const ScannedActivity* a = SelectedActivity()) selected = a->data.fullPath;

    int done = 0;
    uintmax_t before = 0, after = 0;
    std::vector<std::string> failures;
    bool cancelled = false;
    {
        dialogs::ProgressBox box("Compressing");
        for (size_t i = 0; i < files.size(); ++i) {
            if (!box.Update(files[i].filename().string(), (int)i, (int)files.size())) {
                cancelled = true;
                break;
            }
            darauble::core::CompressResult r = darauble::core::CompressFitFile(files[i]);
            if (r.ok) {
                darauble::core::MetadataCache::StampCompressed(r.output.string());
                ++done;
                before += r.originalSize;
                after += r.compressedSize;
            } else {
                failures.push_back(r.message);
            }
        }
    }

    if (done > 0) ReloadKeepingSelection(selected);

    std::vector<std::string> lines;
    if (cancelled) lines.push_back("Cancelled.");
    std::string summary = std::to_string(done) + " of " + std::to_string(files.size()) + " file(s) compressed";
    if (done > 0) {
        char buf[96];
        std::snprintf(buf, sizeof buf, ": %.1f KiB -> %.1f KiB (%.0f%%)", before / 1024.0, after / 1024.0,
                      before ? 100.0 * after / before : 0.0);
        summary += buf;
    }
    lines.push_back(summary + ".");
    if (!failures.empty()) {
        lines.push_back("");
        lines.push_back(std::to_string(failures.size()) + " failed:");
        for (const auto& f : failures) lines.push_back("  " + f);
    }
    dialogs::ChooseFromList("Compress", lines, 0, "Enter/ESC = close");
}

void App::ActHelp() {
    dialogs::MessageBox("garmin-shell " GARMIN_FIT_UTILITIES_VERSION_STRING " Help",
        "Navigation:\n"
        "  TAB           switch Selector / Tree / List\n"
        "  Arrows        move; Left/Right or Space on selector toggles Folder/Time\n"
        "  Enter         tree: apply filter; list: open details\n"
        "  PgUp/PgDn     scroll; Home/End jump\n"
        "\n"
        "Function keys:\n"
        "  F1 Help  F2 Rename (metadata only)  F3 View details\n"
        "  F4 Edit (Product / Sport / Shorten / Replace Track)  F5 GPX export\n"
        "  F6 Download a month from Garmin Connect (Personal API)\n"
        "  F9 Menu  F10 Quit\n"
        "  Shift-F10     context menu of the activity (also right-click)\n"
        "\n"
        "\U0001F4DA\uFE0E before the date marks a compressed file (.fit.7z).\n"
        "Compress: F9 > File: Compress, or the context menu; F9 > Tools: Compress...\n"
        "compresses the selected folder and its subfolders.\n"
        "\n"
        "Mouse: click to select, double-click to view, click the bottom bar.\n"
        "ESC returns from the details view to the list.");
}

// ------------------------------------------------------------------ run ------

int App::Run() {
    InitCurses();

    // Initial load.
    LoadDirectory(m_currentDir);

    while (m_running) {
        Draw();
        int ch = getch();
        if (ch == KEY_RESIZE) {
            getmaxyx(stdscr, m_screenH, m_screenW);
            continue;
        }
        if (ch == KEY_MOUSE) {
            HandleMouse();
            continue;
        }
        HandleKey(ch);
    }

    // Save current directory on exit (belt-and-suspenders; also saved on load).
    darauble::core::SettingsManager::Instance().SetLastDirectory(m_currentDir);

    EndCurses();
    return 0;
}

} // namespace garmin_shell
