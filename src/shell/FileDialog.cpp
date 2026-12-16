#include "Dialogs.hpp"
#include "FitArchive.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>

#include <ncurses.h>

#include "core/SettingsManager.hpp"

namespace fs = std::filesystem;

namespace garmin_shell {
namespace dialogs {

namespace {

// MC-style browsing dialog shared by SaveFileDialog and ChooseDirectoryDialog.
//
//   ┌─ Title ──────────────────────────────┐
//   │ Dir:  /current/dir                   │
//   │ ┌──────────────────────────────────┐ │
//   │ │ [..]                             │ │
//   │ │ [subdir]                         │ │
//   │ │  file.gpx          (dimmed)      │ │
//   │ └──────────────────────────────────┘ │
//   │ Name: ________________________       │
//   │        [ Save ]   [ Cancel ]         │
//   │ hint line                            │
//   └──────────────────────────────────────┘
class FileBrowser {
public:
    enum class Mode { SaveFile, OpenFile, ChooseDir };

    FileBrowser(Mode mode, std::string title, const std::string& startDir,
                std::string defaultName)
        : m_mode(mode), m_title(std::move(title)), m_defaultName(std::move(defaultName)) {
        m_dir = normalize(startDir.empty() ? fs::current_path() : fs::path(startDir));
        // Walk up until an existing directory is found.
        std::error_code ec;
        while (!fs::is_directory(m_dir, ec) && m_dir.has_parent_path() && m_dir != m_dir.parent_path()) {
            m_dir = m_dir.parent_path();
        }
        if (!fs::is_directory(m_dir, ec)) m_dir = fs::current_path();

        if (m_mode == Mode::SaveFile) {
            m_field = m_defaultName;
            m_ext = lower(fs::path(m_defaultName).extension().string());
            m_focus = Focus::Field;
        } else if (m_mode == Mode::OpenFile) {
            // `defaultName` holds the extension of the files to list (".gpx").
            m_ext = lower(m_defaultName);
            m_defaultName.clear();
        }
        m_cursor = m_field.size();
        Reload();
    }

    // Returns the chosen path, or "" on cancel.
    std::string Run();

private:
    enum class Focus { List, Field, Buttons };
    enum class Kind { Select, Parent, Dir, File };
    struct Entry { Kind kind; std::string name; };

    static std::string lower(std::string s) {
        for (auto& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }

    static fs::path normalize(const fs::path& p) {
        std::error_code ec;
        fs::path abs = fs::absolute(p, ec);
        if (ec) abs = p;
        fs::path n = abs.lexically_normal();
        // Strip a trailing separator ("/a/b/" -> "/a/b"), but keep root "/".
        if (n.has_relative_path() && n.filename().empty()) n = n.parent_path();
        return n;
    }

    // Expand "~" and resolve relative to the current directory.
    fs::path resolve(const std::string& input) const {
        std::string s = input;
        if (!s.empty() && s[0] == '~' && (s.size() == 1 || s[1] == '/')) {
            const char* home = std::getenv("HOME");
            if (home) s = std::string(home) + s.substr(1);
        }
        fs::path p(s);
        if (p.is_relative()) p = m_dir / p;
        return normalize(p);
    }

    void Reload(const std::string& selectName = "");
    void ChangeDir(const fs::path& dir, const std::string& selectName = "");
    void Layout();
    void Draw();
    void DrawList();
    void DrawField();
    void DrawButtons();

    // Actions; each returns true when the dialog should close.
    bool ActivateEntry();
    bool Accept();
    void GoUp();
    void MakeDir();
    bool HandleMouse();
    void HandleFieldKey(int ch);
    void Redraw() { touchwin(m_win); Draw(); }
    const char* okLabel() const {
        return m_mode == Mode::SaveFile ? "[ Save ]" : m_mode == Mode::OpenFile ? "[ Open ]" : "[ Select ]";
    }

    Mode m_mode;
    std::string m_title;
    std::string m_defaultName;
    std::string m_ext;       // lowercase extension of files to show (save/open mode)
    fs::path m_dir;
    std::vector<Entry> m_entries;
    std::string m_error;     // directory read error, shown in the list
    bool m_showHidden = false;

    int m_sel = 0, m_top = 0;
    Focus m_focus = Focus::List;
    int m_button = 0;        // 0 = OK (Save/Select), 1 = Cancel
    std::string m_field;
    size_t m_cursor = 0;

    std::string m_result;

    WINDOW* m_win = nullptr;
    int m_h = 0, m_w = 0;
    int m_listY = 0, m_listH = 0;      // list interior rows
    int m_fieldY = 0, m_fieldX = 0, m_fieldW = 0;
    int m_btnY = 0;
    int m_btnX[2] = {0, 0};
    int m_btnW[2] = {0, 0};
};

void FileBrowser::Reload(const std::string& selectName) {
    m_entries.clear();
    m_error.clear();

    if (m_mode == Mode::ChooseDir) m_entries.push_back({Kind::Select, "."});
    if (m_dir.has_relative_path()) m_entries.push_back({Kind::Parent, ".."});

    std::vector<std::string> dirs, files;
    std::error_code ec;
    fs::directory_iterator it(m_dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        m_error = ec.message();
    } else {
        for (; it != fs::directory_iterator(); it.increment(ec)) {
            if (ec) break;
            std::string name = it->path().filename().string();
            if (!m_showHidden && !name.empty() && name[0] == '.') continue;
            std::error_code e2;
            if (it->is_directory(e2)) {
                dirs.push_back(name);
            } else if (m_mode != Mode::ChooseDir && it->is_regular_file(e2)) {
                // FIT files are listed together with compressed ones (.fit / .fit.7z).
                const bool fitFamily = (m_ext == ".fit" || m_ext == ".7z") &&
                                       darauble::core::IsFitPath(it->path());
                if (m_ext.empty() || fitFamily || lower(it->path().extension().string()) == m_ext) {
                    files.push_back(name);
                }
            }
        }
    }
    auto ci = [](const std::string& a, const std::string& b) {
        std::string la = lower(a), lb = lower(b);
        return la != lb ? la < lb : a < b;
    };
    std::sort(dirs.begin(), dirs.end(), ci);
    std::sort(files.begin(), files.end(), ci);
    for (auto& d : dirs) m_entries.push_back({Kind::Dir, d});
    for (auto& f : files) m_entries.push_back({Kind::File, f});

    m_sel = 0;
    m_top = 0;
    if (!selectName.empty()) {
        for (size_t i = 0; i < m_entries.size(); ++i) {
            if (m_entries[i].kind == Kind::Dir && m_entries[i].name == selectName) {
                m_sel = (int)i;
                break;
            }
        }
    }
}

void FileBrowser::ChangeDir(const fs::path& dir, const std::string& selectName) {
    m_dir = normalize(dir);
    Reload(selectName);
}

void FileBrowser::GoUp() {
    if (!m_dir.has_relative_path()) return;
    std::string from = m_dir.filename().string();
    ChangeDir(m_dir.parent_path(), from);
}

void FileBrowser::Layout() {
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);
    m_w = std::min(std::max(60, scrW * 3 / 4), scrW - 2);
    m_h = std::min(std::max(16, scrH * 3 / 4), scrH - 2);

    // Rows: border, Dir, list box (top border + rows + bottom border),
    // field, buttons, hint, border.
    m_listY = 3;
    m_listH = m_h - 9;
    if (m_listH < 1) m_listH = 1;
    m_fieldY = m_listY + m_listH + 1;
    m_fieldX = 8;
    m_fieldW = m_w - m_fieldX - 2;
    m_btnY = m_fieldY + 1;

    const char* ok = okLabel();
    m_btnW[0] = (int)strlen(ok);
    m_btnW[1] = 10; // "[ Cancel ]"
    int total = m_btnW[0] + 3 + m_btnW[1];
    m_btnX[0] = std::max(2, (m_w - total) / 2);
    m_btnX[1] = m_btnX[0] + m_btnW[0] + 3;

    int y = (scrH - m_h) / 2, x = (scrW - m_w) / 2;
    if (m_win) delwin(m_win);
    m_win = newwin(m_h, m_w, std::max(0, y), std::max(0, x));
    keypad(m_win, TRUE);
}

// Count display columns of a UTF-8 string (one column per code point).
static int u8cols(const std::string& s) {
    int n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

// Byte length of the first `cols` code points of `s`.
static size_t u8prefix(const std::string& s, int cols) {
    size_t i = 0;
    int n = 0;
    while (i < s.size()) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) {
            if (n == cols) break;
            ++n;
        }
        ++i;
    }
    return i;
}

// Bytes to skip so that only the last `cols` code points of `s` remain.
static size_t u8tail(const std::string& s, int cols) {
    int total = u8cols(s);
    return total <= cols ? 0 : u8prefix(s, total - cols);
}

void FileBrowser::DrawList() {
    int innerX = 3, innerW = m_w - 6;

    // Box around the list.
    int bx = 1, by = m_listY - 1, bw = m_w - 2, bh = m_listH + 2;
    mvwaddch(m_win, by, bx, ACS_ULCORNER);
    mvwhline(m_win, by, bx + 1, ACS_HLINE, bw - 2);
    mvwaddch(m_win, by, bx + bw - 1, ACS_URCORNER);
    mvwvline(m_win, by + 1, bx, ACS_VLINE, bh - 2);
    mvwvline(m_win, by + 1, bx + bw - 1, ACS_VLINE, bh - 2);
    mvwaddch(m_win, by + bh - 1, bx, ACS_LLCORNER);
    mvwhline(m_win, by + bh - 1, bx + 1, ACS_HLINE, bw - 2);
    mvwaddch(m_win, by + bh - 1, bx + bw - 1, ACS_LRCORNER);

    if (!m_entries.empty()) {
        m_sel = std::clamp(m_sel, 0, (int)m_entries.size() - 1);
        if (m_sel < m_top) m_top = m_sel;
        if (m_sel >= m_top + m_listH) m_top = m_sel - m_listH + 1;
    }

    for (int i = 0; i < m_listH; ++i) {
        int idx = m_top + i;
        int y = m_listY + i;
        mvwhline(m_win, y, bx + 1, ' ', bw - 2);
        if (idx >= (int)m_entries.size()) {
            if (idx == (int)m_entries.size() && !m_error.empty()) {
                wattron(m_win, A_DIM);
                mvwaddnstr(m_win, y, innerX, ("(" + m_error + ")").c_str(), innerW);
                wattroff(m_win, A_DIM);
            }
            continue;
        }
        const Entry& e = m_entries[idx];
        std::string label;
        attr_t attr = A_NORMAL;
        switch (e.kind) {
            case Kind::Select: label = "[.]  <select this directory>"; attr = A_BOLD; break;
            case Kind::Parent: label = "[..]"; attr = A_BOLD; break;
            case Kind::Dir:    label = "[" + e.name + "]"; attr = A_BOLD; break;
            case Kind::File:   label = " " + e.name; attr = (m_mode == Mode::OpenFile) ? A_NORMAL : A_DIM; break;
        }
        if (idx == m_sel) {
            attr = (m_focus == Focus::List) ? A_REVERSE : (A_UNDERLINE | attr);
            if (m_focus == Focus::List) mvwchgat(m_win, y, bx + 1, bw - 2, A_REVERSE, 0, nullptr);
        }
        wattron(m_win, attr);
        mvwaddnstr(m_win, y, innerX, label.c_str(), (int)u8prefix(label, innerW));
        wattroff(m_win, attr);
    }

    // Scroll indicators on the list frame.
    if (m_top > 0) mvwaddch(m_win, by, bx + bw - 3, ACS_UARROW);
    if (m_top + m_listH < (int)m_entries.size()) mvwaddch(m_win, by + bh - 1, bx + bw - 3, ACS_DARROW);
}

void FileBrowser::DrawField() {
    const char* label = (m_mode == Mode::ChooseDir) ? "Go to:" : "Name:";
    mvwaddstr(m_win, m_fieldY, 2, label);

    // Horizontal scroll so the cursor stays visible.
    std::string before = m_field.substr(0, m_cursor);
    int curCol = u8cols(before);
    int startCol = std::max(0, curCol - (m_fieldW - 1));
    size_t startByte = u8prefix(m_field, startCol);
    std::string view = m_field.substr(startByte);
    view = view.substr(0, u8prefix(view, m_fieldW));

    attr_t attr = (m_focus == Focus::Field) ? A_UNDERLINE | A_BOLD : A_UNDERLINE;
    wattron(m_win, attr);
    mvwhline(m_win, m_fieldY, m_fieldX, ' ', m_fieldW);
    mvwaddstr(m_win, m_fieldY, m_fieldX, view.c_str());
    wattroff(m_win, attr);
}

void FileBrowser::DrawButtons() {
    const char* labels[2] = {okLabel(), "[ Cancel ]"};
    for (int i = 0; i < 2; ++i) {
        bool hl = (m_focus == Focus::Buttons && m_button == i);
        if (hl) wattron(m_win, A_REVERSE);
        mvwaddstr(m_win, m_btnY, m_btnX[i], labels[i]);
        if (hl) wattroff(m_win, A_REVERSE);
    }
}

void FileBrowser::Draw() {
    werase(m_win);
    box(m_win, 0, 0);
    if (!m_title.empty()) mvwprintw(m_win, 0, 2, " %s ", m_title.c_str());

    // Current directory (left-truncated with "..." when too long).
    std::string dir = m_dir.string();
    int avail = m_w - 9;
    if (u8cols(dir) > avail) dir = "..." + dir.substr(u8tail(dir, avail - 3));
    mvwaddstr(m_win, 1, 2, "Dir:");
    wattron(m_win, A_BOLD);
    mvwaddstr(m_win, 1, 7, dir.c_str());
    wattroff(m_win, A_BOLD);

    DrawList();
    DrawField();
    DrawButtons();

    std::string hint = "TAB Focus  Enter Open  BkSp Up  F7 NewDir  F8 Hidden" +
                       std::string(m_showHidden ? "(on)" : "") + "  ESC Cancel";
    wattron(m_win, A_DIM);
    mvwaddnstr(m_win, m_h - 2, 2, hint.c_str(), m_w - 4);
    wattroff(m_win, A_DIM);

    if (m_focus == Focus::Field) {
        std::string before = m_field.substr(0, m_cursor);
        int curCol = u8cols(before);
        int startCol = std::max(0, curCol - (m_fieldW - 1));
        curs_set(1);
        wmove(m_win, m_fieldY, m_fieldX + curCol - startCol);
    } else {
        curs_set(0);
    }
    wrefresh(m_win);
}

bool FileBrowser::ActivateEntry() {
    if (m_entries.empty()) return false;
    const Entry& e = m_entries[m_sel];
    switch (e.kind) {
        case Kind::Select:
            m_result = m_dir.string();
            return true;
        case Kind::Parent:
            GoUp();
            return false;
        case Kind::Dir:
            ChangeDir(m_dir / e.name);
            return false;
        case Kind::File:
            if (m_mode == Mode::OpenFile) {
                m_result = (m_dir / e.name).string();
                return true;
            }
            m_field = e.name;
            m_cursor = m_field.size();
            m_focus = Focus::Field;
            return false;
    }
    return false;
}

bool FileBrowser::Accept() {
    if (m_mode == Mode::ChooseDir) {
        if (m_field.empty()) {
            m_result = m_dir.string();
            return true;
        }
        fs::path p = resolve(m_field);
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            ChangeDir(p);
            m_field.clear();
            m_cursor = 0;
            m_focus = Focus::List;
        } else {
            MessageBox("Error", "Not a directory:\n" + p.string());
            Redraw();
        }
        return false;
    }

    if (m_mode == Mode::OpenFile) {
        if (m_field.empty()) {
            // [ Open ] with nothing typed: the highlighted entry.
            if (!m_entries.empty()) return ActivateEntry();
            m_focus = Focus::Field;
            return false;
        }
        fs::path p = resolve(m_field);
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            ChangeDir(p);
            m_field.clear();
            m_cursor = 0;
            m_focus = Focus::List;
            return false;
        }
        if (!fs::is_regular_file(p, ec)) {
            MessageBox("Error", "File not found:\n" + p.string());
            Redraw();
            return false;
        }
        m_result = p.string();
        return true;
    }

    // Save mode.
    if (m_field.empty()) {
        m_focus = Focus::Field;
        return false;
    }
    fs::path p = resolve(m_field);
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        // Typing a directory into the name field navigates there.
        ChangeDir(p);
        m_field = m_defaultName;
        m_cursor = m_field.size();
        return false;
    }
    if (!fs::is_directory(p.parent_path(), ec)) {
        MessageBox("Error", "Directory does not exist:\n" + p.parent_path().string());
        Redraw();
        return false;
    }
    if (fs::exists(p, ec)) {
        bool ok = Confirm("Overwrite?", "File already exists:\n" + p.string() + "\n\nOverwrite it?");
        Redraw();
        if (!ok) return false;
    }
    m_result = p.string();
    return true;
}

void FileBrowser::MakeDir() {
    std::string name;
    if (!InputBox("New Directory", "Create directory in " + m_dir.string() + ":", name) || name.empty()) {
        Redraw();
        return;
    }
    fs::path p = resolve(name);
    std::error_code ec;
    fs::create_directories(p, ec);
    if (ec) {
        MessageBox("Error", "Cannot create directory:\n" + p.string() + "\n" + ec.message());
    } else if (p.parent_path() == m_dir) {
        Reload(p.filename().string());
        m_focus = Focus::List;
    } else {
        ChangeDir(p);
        m_focus = Focus::List;
    }
    Redraw();
}

bool FileBrowser::HandleMouse() {
    MEVENT ev;
    if (getmouse(&ev) != OK) return false;
    bool click = ev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED);
    bool dbl = ev.bstate & BUTTON1_DOUBLE_CLICKED;
#ifdef BUTTON5_PRESSED
    if (ev.bstate & BUTTON4_PRESSED) { m_sel = std::max(0, m_sel - 3); return false; }
    if (ev.bstate & BUTTON5_PRESSED) { m_sel = std::min((int)m_entries.size() - 1, m_sel + 3); return false; }
#endif
    if (!click) return false;
    int y = ev.y, x = ev.x;
    if (!wmouse_trafo(m_win, &y, &x, FALSE)) return false;

    if (y >= m_listY && y < m_listY + m_listH && x > 1 && x < m_w - 2) {
        int idx = m_top + (y - m_listY);
        if (idx < (int)m_entries.size()) {
            bool wasSel = (idx == m_sel && m_focus == Focus::List);
            m_sel = idx;
            m_focus = Focus::List;
            if (dbl || (wasSel && (ev.bstate & BUTTON1_CLICKED))) return ActivateEntry();
        }
    } else if (y == m_fieldY && x >= m_fieldX) {
        m_focus = Focus::Field;
        m_cursor = m_field.size();
    } else if (y == m_btnY) {
        for (int i = 0; i < 2; ++i) {
            if (x >= m_btnX[i] && x < m_btnX[i] + m_btnW[i]) {
                if (i == 1) { m_result.clear(); return true; }
                return Accept();
            }
        }
    }
    return false;
}

void FileBrowser::HandleFieldKey(int ch) {
    if (ch == KEY_LEFT) {
        while (m_cursor > 0) {
            --m_cursor;
            if (((unsigned char)m_field[m_cursor] & 0xC0) != 0x80) break;
        }
    } else if (ch == KEY_RIGHT) {
        while (m_cursor < m_field.size()) {
            ++m_cursor;
            if (m_cursor == m_field.size() || ((unsigned char)m_field[m_cursor] & 0xC0) != 0x80) break;
        }
    } else if (ch == KEY_HOME) {
        m_cursor = 0;
    } else if (ch == KEY_END) {
        m_cursor = m_field.size();
    } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
        size_t end = m_cursor;
        while (m_cursor > 0) {
            --m_cursor;
            if (((unsigned char)m_field[m_cursor] & 0xC0) != 0x80) break;
        }
        m_field.erase(m_cursor, end - m_cursor);
    } else if (ch == KEY_DC) {
        size_t end = m_cursor;
        while (end < m_field.size()) {
            ++end;
            if (end == m_field.size() || ((unsigned char)m_field[end] & 0xC0) != 0x80) break;
        }
        m_field.erase(m_cursor, end - m_cursor);
    } else if (ch == 21) { // Ctrl-U: clear
        m_field.clear();
        m_cursor = 0;
    } else if (ch >= 32 && ch < 256) {
        m_field.insert(m_field.begin() + m_cursor, (char)ch);
        ++m_cursor;
    }
}

std::string FileBrowser::Run() {
    Layout();
    const Focus order[] = {Focus::List, Focus::Field, Focus::Buttons};
    const int nOrder = 3;

    bool done = false;
    while (!done) {
        Draw();
        int ch = wgetch(m_win);

        if (ch == 27) { m_result.clear(); break; }
        if (ch == KEY_RESIZE) { Layout(); touchwin(stdscr); refresh(); continue; }
        if (ch == KEY_MOUSE) { done = HandleMouse(); continue; }
        if (ch == KEY_F(7)) { MakeDir(); continue; }
        if (ch == KEY_F(8)) {
            m_showHidden = !m_showHidden;
            std::string keep = (!m_entries.empty() && m_entries[m_sel].kind == Kind::Dir)
                                   ? m_entries[m_sel].name : "";
            Reload(keep);
            continue;
        }
        if (ch == '\t' || ch == KEY_BTAB) {
            int i = (int)(std::find(order, order + nOrder, m_focus) - order);
            m_focus = order[(ch == '\t' ? i + 1 : i - 1 + nOrder) % nOrder];
            if (m_focus == Focus::Field) m_cursor = m_field.size();
            continue;
        }
        bool enter = (ch == '\n' || ch == '\r' || ch == KEY_ENTER);

        switch (m_focus) {
            case Focus::List: {
                int n = (int)m_entries.size();
                if (enter) done = ActivateEntry();
                else if (ch == KEY_UP) { if (m_sel > 0) --m_sel; }
                else if (ch == KEY_DOWN) { if (m_sel < n - 1) ++m_sel; }
                else if (ch == KEY_PPAGE) m_sel = std::max(0, m_sel - m_listH);
                else if (ch == KEY_NPAGE) m_sel = std::max(0, std::min(n - 1, m_sel + m_listH));
                else if (ch == KEY_HOME) m_sel = 0;
                else if (ch == KEY_END) m_sel = std::max(0, n - 1);
                else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8 || ch == KEY_LEFT) GoUp();
                else if (ch == KEY_RIGHT) {
                    if (n && m_entries[m_sel].kind == Kind::Dir) ActivateEntry();
                } else if (ch > 32 && ch < 256) {
                    // Quick search: jump to the next entry starting with the typed char.
                    char c = (char)std::tolower(ch);
                    for (int k = 1; k <= n; ++k) {
                        int idx = (m_sel + k) % n;
                        const auto& nm = m_entries[idx].name;
                        if (!nm.empty() && std::tolower((unsigned char)nm[0]) == c) { m_sel = idx; break; }
                    }
                }
                break;
            }
            case Focus::Field:
                if (enter) done = Accept();
                else if (ch == KEY_UP || ch == KEY_DOWN) m_focus = Focus::List;
                else HandleFieldKey(ch);
                break;
            case Focus::Buttons:
                if (ch == KEY_LEFT || ch == KEY_RIGHT) m_button = 1 - m_button;
                else if (enter || ch == ' ') {
                    if (m_button == 1) { m_result.clear(); done = true; }
                    else done = Accept();
                }
                break;
        }
    }

    curs_set(0);
    delwin(m_win);
    m_win = nullptr;
    touchwin(stdscr);
    refresh();
    return m_result;
}

} // namespace

std::string SaveFileDialog(const std::string& title,
                           const std::string& settingsDirKey,
                           const std::string& defaultFilename,
                           const std::string& fallbackDir) {
    auto& settings = darauble::core::SettingsManager::Instance();
    std::string dir = settings.GetString(settingsDirKey, "");
    if (dir.empty() || !fs::is_directory(dir)) {
        dir = fallbackDir;
    }

    FileBrowser browser(FileBrowser::Mode::SaveFile, title, dir, defaultFilename);
    std::string chosen = browser.Run();
    if (chosen.empty()) return "";

    // Remember the directory of the chosen path.
    std::string chosenDir = fs::path(chosen).parent_path().string();
    if (!chosenDir.empty() && chosenDir != dir) {
        settings.SetString(settingsDirKey, chosenDir);
    }
    return chosen;
}

std::string OpenFileDialog(const std::string& title,
                           const std::string& settingsDirKey,
                           const std::string& extension,
                           const std::string& fallbackDir) {
    auto& settings = darauble::core::SettingsManager::Instance();
    std::string dir = settings.GetString(settingsDirKey, "");
    if (dir.empty() || !fs::is_directory(dir)) {
        dir = fallbackDir;
    }

    FileBrowser browser(FileBrowser::Mode::OpenFile, title, dir, extension);
    std::string chosen = browser.Run();
    if (chosen.empty()) return "";

    std::string chosenDir = fs::path(chosen).parent_path().string();
    if (!chosenDir.empty() && chosenDir != dir) {
        settings.SetString(settingsDirKey, chosenDir);
    }
    return chosen;
}

std::string ChooseDirectoryDialog(const std::string& title, const std::string& startDir) {
    FileBrowser browser(FileBrowser::Mode::ChooseDir, title, startDir, "");
    return browser.Run();
}

} // namespace dialogs
} // namespace garmin_shell
