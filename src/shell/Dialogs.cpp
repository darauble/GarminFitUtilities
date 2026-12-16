#include "Dialogs.hpp"

#include <algorithm>
#include <filesystem>

#include <ncurses.h>


namespace fs = std::filesystem;

namespace garmin_shell {
namespace dialogs {

static std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == '\n') { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

// Create a centered window of the given size.
static WINDOW* centerWin(int h, int w) {
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);
    if (w > scrW - 2) w = scrW - 2;
    if (h > scrH - 2) h = scrH - 2;
    int y = (scrH - h) / 2;
    int x = (scrW - w) / 2;
    if (y < 0) y = 0;
    if (x < 0) x = 0;
    WINDOW* win = newwin(h, w, y, x);
    keypad(win, TRUE);
    return win;
}

void MessageBox(const std::string& title, const std::string& text) {
    auto lines = splitLines(text);
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);

    size_t maxLen = title.size() + 4;
    for (auto& l : lines) maxLen = std::max(maxLen, l.size());
    int w = static_cast<int>(std::min<size_t>(maxLen + 4, scrW - 2));
    int h = static_cast<int>(std::min<size_t>(lines.size() + 4, scrH - 2));

    WINDOW* win = centerWin(h, w);
    box(win, 0, 0);
    if (!title.empty()) {
        mvwprintw(win, 0, 2, " %s ", title.c_str());
    }
    for (size_t i = 0; i < lines.size() && (int)i < h - 3; ++i) {
        mvwaddnstr(win, 1 + (int)i, 2, lines[i].c_str(), w - 4);
    }
    mvwprintw(win, h - 2, 2, "[ OK ]  (Enter/ESC)");
    wrefresh(win);

    int ch;
    while ((ch = wgetch(win)) != '\n' && ch != '\r' && ch != KEY_ENTER && ch != 27 && ch != ' ') {}
    delwin(win);
    touchwin(stdscr);
    refresh();
}

bool Confirm(const std::string& title, const std::string& text) {
    auto lines = splitLines(text);
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);

    size_t maxLen = title.size() + 4;
    for (auto& l : lines) maxLen = std::max(maxLen, l.size());
    int w = static_cast<int>(std::min<size_t>(std::max(maxLen + 4, size_t(30)), scrW - 2));
    int h = static_cast<int>(std::min<size_t>(lines.size() + 4, scrH - 2));

    WINDOW* win = centerWin(h, w);
    box(win, 0, 0);
    if (!title.empty()) mvwprintw(win, 0, 2, " %s ", title.c_str());
    for (size_t i = 0; i < lines.size() && (int)i < h - 3; ++i) {
        mvwaddnstr(win, 1 + (int)i, 2, lines[i].c_str(), w - 4);
    }
    mvwprintw(win, h - 2, 2, "Y = Yes    N/ESC = No");
    wrefresh(win);

    bool result = false;
    int ch;
    while (true) {
        ch = wgetch(win);
        if (ch == 'y' || ch == 'Y') { result = true; break; }
        if (ch == 'n' || ch == 'N' || ch == 27) { result = false; break; }
    }
    delwin(win);
    touchwin(stdscr);
    refresh();
    return result;
}

bool InputBox(const std::string& title, const std::string& prompt, std::string& value) {
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);

    int w = std::min(std::max((int)prompt.size() + 6, 50), scrW - 2);
    int h = 6;
    WINDOW* win = centerWin(h, w);
    box(win, 0, 0);
    if (!title.empty()) mvwprintw(win, 0, 2, " %s ", title.c_str());
    mvwaddnstr(win, 1, 2, prompt.c_str(), w - 4);
    mvwprintw(win, h - 2, 2, "Enter = OK   ESC = Cancel   Ctrl-U = Clear");

    std::string buf = value;
    size_t cursor = buf.size();
    int fieldY = 3, fieldX = 2, fieldW = w - 4;

    keypad(win, TRUE);
    curs_set(1);

    bool accepted = false;
    while (true) {
        // Render field with a simple horizontal scroll.
        std::string view = buf;
        size_t start = 0;
        if ((int)cursor > fieldW - 1) start = cursor - (fieldW - 1);
        view = buf.substr(start, fieldW);
        mvwhline(win, fieldY, fieldX, ' ', fieldW);
        mvwaddnstr(win, fieldY, fieldX, view.c_str(), fieldW);
        wmove(win, fieldY, fieldX + (int)(cursor - start));
        wrefresh(win);

        int ch = wgetch(win);
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) { accepted = true; break; }
        if (ch == 27) { accepted = false; break; }
        if (ch == KEY_LEFT) { if (cursor > 0) cursor--; }
        else if (ch == KEY_RIGHT) { if (cursor < buf.size()) cursor++; }
        else if (ch == KEY_HOME) { cursor = 0; }
        else if (ch == KEY_END) { cursor = buf.size(); }
        else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (cursor > 0) { buf.erase(cursor - 1, 1); cursor--; }
        }
        else if (ch == KEY_DC) {
            if (cursor < buf.size()) buf.erase(cursor, 1);
        }
        else if (ch == 21) { // Ctrl-U: clear
            buf.clear();
            cursor = 0;
        }
        else if (ch >= 32 && ch < 256) {
            buf.insert(buf.begin() + cursor, (char)ch);
            cursor++;
        }
    }

    curs_set(0);
    delwin(win);
    touchwin(stdscr);
    refresh();

    if (accepted) value = buf;
    return accepted;
}

ProgressBox::ProgressBox(const std::string& title, int width, bool cancellable)
    : m_title(title), m_cancellable(cancellable) {
    m_win = centerWin(6, width);
    nodelay(m_win, TRUE);
    Update("", 0, 0);
}

ProgressBox::~ProgressBox() {
    if (m_win) {
        delwin(m_win);
        touchwin(stdscr);
        refresh();
    }
}

bool ProgressBox::Update(const std::string& message, int done, int total) {
    int h, w;
    getmaxyx(m_win, h, w);
    werase(m_win);
    box(m_win, 0, 0);
    mvwprintw(m_win, 0, 2, " %s ", m_title.c_str());
    mvwaddnstr(m_win, 1, 2, message.c_str(), w - 4);
    const int barW = w - 4;
    if (total > 0) {
        int filled = static_cast<int>((long long)barW * done / total);
        mvwhline(m_win, 2, 2, ACS_CKBOARD, filled);
        mvwhline(m_win, 2, 2 + filled, ' ' | A_UNDERLINE, barW - filled);
        std::string cnt = std::to_string(done) + " / " + std::to_string(total);
        mvwaddnstr(m_win, 3, 2, cnt.c_str(), barW);
    }
    if (m_cancellable) {
        mvwaddnstr(m_win, h - 2, 2, m_cancelled ? "Cancelling..." : "ESC = Cancel", barW);
    }
    wrefresh(m_win);
    int ch;
    while ((ch = wgetch(m_win)) != ERR) {
        if (ch == 27 && m_cancellable) m_cancelled = true;
    }
    return !m_cancelled;
}

bool InputBoxWrapped(const std::string& title, const std::string& prompt, std::string& value,
                     int lines) {
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);

    lines = std::max(1, std::min(lines, scrH - 7));
    int w = std::min(std::max((int)prompt.size() + 6, 72), scrW - 2);
    int h = lines + 5;
    WINDOW* win = centerWin(h, w);
    box(win, 0, 0);
    if (!title.empty()) mvwprintw(win, 0, 2, " %s ", title.c_str());
    mvwaddnstr(win, 1, 2, prompt.c_str(), w - 4);
    mvwprintw(win, h - 2, 2, "Enter = OK   ESC = Cancel   Ctrl-U = Clear");

    std::string buf = value;
    size_t cursor = buf.size();
    const int fieldY = 2, fieldX = 2, fieldW = std::max(1, w - 4);
    int topRow = 0;  // first wrapped row shown

    keypad(win, TRUE);
    curs_set(1);

    bool accepted = false;
    while (true) {
        int curRow = (int)(cursor / fieldW);
        if (curRow < topRow) topRow = curRow;
        if (curRow >= topRow + lines) topRow = curRow - lines + 1;

        wattron(win, A_UNDERLINE);
        for (int r = 0; r < lines; ++r) {
            mvwhline(win, fieldY + r, fieldX, ' ', fieldW);
            size_t off = (size_t)(topRow + r) * fieldW;
            if (off < buf.size()) {
                mvwaddnstr(win, fieldY + r, fieldX, buf.c_str() + off, fieldW);
            }
        }
        wattroff(win, A_UNDERLINE);
        mvwprintw(win, h - 2, w - 12, "%5zu chr", buf.size());
        wmove(win, fieldY + curRow - topRow, fieldX + (int)(cursor % fieldW));
        wrefresh(win);

        int ch = wgetch(win);
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) { accepted = true; break; }
        if (ch == 27) { accepted = false; break; }
        if (ch == KEY_LEFT) { if (cursor > 0) cursor--; }
        else if (ch == KEY_RIGHT) { if (cursor < buf.size()) cursor++; }
        else if (ch == KEY_UP) { if (cursor >= (size_t)fieldW) cursor -= fieldW; }
        else if (ch == KEY_DOWN) { cursor = std::min(buf.size(), cursor + fieldW); }
        else if (ch == KEY_HOME) { cursor = 0; }
        else if (ch == KEY_END) { cursor = buf.size(); }
        else if (ch == 21) { buf.clear(); cursor = 0; topRow = 0; }  // Ctrl-U
        else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (cursor > 0) { buf.erase(cursor - 1, 1); cursor--; }
        }
        else if (ch == KEY_DC) {
            if (cursor < buf.size()) buf.erase(cursor, 1);
        }
        else if (ch >= 32 && ch < 256) {
            buf.insert(buf.begin() + cursor, (char)ch);
            cursor++;
        }
    }

    curs_set(0);
    delwin(win);
    touchwin(stdscr);
    refresh();

    if (accepted) value = buf;
    return accepted;
}

int ChooseFromList(const std::string& title, const std::vector<std::string>& items, int initial,
                   const std::string& hint, const std::vector<int>& extraKeys, int* pressedKey) {
    if (pressedKey) *pressedKey = 0;
    if (items.empty()) return -1;
    const std::string hintText = hint.empty() ? "Enter = Select   ESC = Cancel" : hint;
    int scrH, scrW;
    getmaxyx(stdscr, scrH, scrW);

    size_t maxLen = std::max(title.size(), hintText.size());
    for (auto& s : items) maxLen = std::max(maxLen, s.size());
    int w = std::min((int)maxLen + 6, scrW - 2);
    int h = std::min((int)items.size() + 4, scrH - 2);
    int listH = h - 3;

    WINDOW* win = centerWin(h, w);
    keypad(win, TRUE);

    int sel = std::clamp(initial, 0, (int)items.size() - 1);
    int top = 0;

    while (true) {
        werase(win);
        box(win, 0, 0);
        if (!title.empty()) mvwprintw(win, 0, 2, " %s ", title.c_str());
        if (sel < top) top = sel;
        if (sel >= top + listH) top = sel - listH + 1;
        for (int i = 0; i < listH && top + i < (int)items.size(); ++i) {
            int idx = top + i;
            if (idx == sel) wattron(win, A_REVERSE);
            mvwhline(win, 1 + i, 1, ' ', w - 2);
            mvwaddnstr(win, 1 + i, 2, items[idx].c_str(), w - 4);
            if (idx == sel) wattroff(win, A_REVERSE);
        }
        mvwaddnstr(win, h - 2, 2, hintText.c_str(), w - 4);
        wrefresh(win);

        int ch = wgetch(win);
        if (ch == 27) { sel = -1; break; }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) break;
        if (std::find(extraKeys.begin(), extraKeys.end(), ch) != extraKeys.end()) {
            if (pressedKey) *pressedKey = ch;
            break;
        }
        if (ch == KEY_UP) { if (sel > 0) sel--; }
        else if (ch == KEY_DOWN) { if (sel < (int)items.size() - 1) sel++; }
        else if (ch == KEY_NPAGE) { sel = std::min((int)items.size() - 1, sel + listH); }
        else if (ch == KEY_PPAGE) { sel = std::max(0, sel - listH); }
        else if (ch == KEY_HOME) { sel = 0; }
        else if (ch == KEY_END) { sel = (int)items.size() - 1; }
    }

    delwin(win);
    touchwin(stdscr);
    refresh();
    return sel;
}

} // namespace dialogs
} // namespace garmin_shell
