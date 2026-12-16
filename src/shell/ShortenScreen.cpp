#include "ShortenScreen.hpp"
#include "FitArchive.hpp"

#include "ActivityShortener.hpp"
#include "Dialogs.hpp"

#include <ncurses.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>

namespace fs = std::filesystem;
using darauble::ActivityShortener;
using darauble::ShortenRange;
using darauble::ShortenStats;

namespace garmin_shell {

namespace {

constexpr short CP_KEPT = 31;
constexpr short CP_MARK = 32;
constexpr short CP_ERR = 33;
constexpr short CP_DIM = 34;

const char* const BLOCKS[9] = {" ", "\u2581", "\u2582", "\u2583", "\u2584", "\u2585", "\u2586", "\u2587", "\u2588"};

struct State {
    std::unique_ptr<ActivityShortener> shortener;
    double start = 0;
    double end = 0;          // == duration: the end is not cut
    int active = 1;          // 0 = start, 1 = end
    std::optional<ShortenStats> stats;
    std::string error;
    std::string message;
};

void recalc(State& st) {
    st.stats.reset();
    st.error.clear();

    const double duration = st.shortener->info().duration;
    ShortenRange range;

    if (st.start > 0) range.start = st.start;
    if (st.end < duration) range.end = st.end;

    if (!range.start && !range.end) return;   // no change

    try {
        st.stats = st.shortener->run(range);
    } catch (const std::exception& e) {
        st.error = e.what();
    }
}

std::string pad(const std::string& s, size_t width) {
    return s.size() >= width ? s : s + std::string(width - s.size(), ' ');
}

std::string describeLaps(const State& st) {
    const auto& laps = st.shortener->info().laps;
    std::string shortened, removed;

    for (size_t i = 0; i < laps.size(); i++) {
        double ls = std::max(laps[i].start, st.start), le = std::min(laps[i].end, st.end);

        if (le - ls <= 0.5) {
            removed += (removed.empty() ? "" : ", ") + std::to_string(i + 1);
        } else if (std::fabs(ls - laps[i].start) > 1e-6 || std::fabs(le - laps[i].end) > 1e-6) {
            shortened += (shortened.empty() ? "" : ", ") + std::to_string(i + 1);
        }
    }

    std::string text;

    if (!shortened.empty()) text += "Shortened laps: " + shortened;
    if (!removed.empty()) text += (text.empty() ? "" : "   ") + std::string("Removed laps: ") + removed;

    return text;
}

// The graph: one column of the plot shows the fastest sample of its time slice.
void drawGraph(const State& st, int top, int rows, int left, int width) {
    const auto& info = st.shortener->info();
    const double duration = info.duration;

    if (width < 10 || rows < 3) return;

    std::vector<double> value(width, 0.0);
    double maxKmh = 0;

    for (const auto& s : info.samples) {
        if (std::isnan(s.speed)) continue;
        int col = std::clamp(static_cast<int>(s.t / duration * width), 0, width - 1);
        value[col] = std::max(value[col], s.speed * 3.6);
        maxKmh = std::max(maxKmh, s.speed * 3.6);
    }

    if (!info.hasSpeed) {
        mvaddstr(top + rows / 2, left, "No speed data in this activity");
        return;
    }

    // A "nice" top of the scale.
    double yMax = 1;
    {
        double magnitude = std::pow(10.0, std::floor(std::log10(std::max(maxKmh * 1.05, 1.0))));
        double scaled = std::max(maxKmh * 1.05, 1.0) / magnitude;
        yMax = (scaled <= 1 ? 1 : scaled <= 2 ? 2 : scaled <= 5 ? 5 : 10) * magnitude;
    }

    auto colOf = [&](double t) { return std::clamp(static_cast<int>(std::lround(t / duration * (width - 1))), 0, width - 1); };
    int startCol = colOf(st.start), endCol = colOf(st.end);

    // Y axis labels.
    for (int i = 0; i <= 2; i++) {
        int row = top + (rows - 1) * (2 - i) / 2;
        char label[16];
        std::snprintf(label, sizeof(label), "%5.0f", yMax * i / 2.0);
        mvaddstr(row, left - 6, label);
    }

    for (int c = 0; c < width; c++) {
        bool kept = c >= startCol && c <= endCol;
        int eighths = static_cast<int>(std::lround(value[c] / yMax * rows * 8));
        bool marker = (c == startCol && st.start > 0) || (c == endCol && st.end < duration);

        for (int r = 0; r < rows; r++) {
            int rowFromBottom = rows - 1 - r;
            int cell = std::clamp(eighths - rowFromBottom * 8, 0, 8);
            const char* ch = BLOCKS[cell];
            int attr;

            if (marker && cell < 8) {
                // The new start/end: a dotted vertical line.
                ch = (r % 2 == 0) ? "\u2506" : "\u250A";
                attr = COLOR_PAIR(CP_MARK) | A_BOLD;
            } else if (!kept) {
                if (cell == 0) ch = "\u2591";   // light shade: the removed area
                attr = COLOR_PAIR(CP_DIM) | A_DIM;
            } else {
                attr = COLOR_PAIR(CP_KEPT);
            }

            attron(attr);
            mvaddstr(top + r, left + c, ch);
            attroff(attr);
        }
    }

    // Time axis.
    mvhline(top + rows, left, ACS_HLINE, width);
    int ticks = std::max(2, width / 12);
    int lastEnd = -1;

    for (int i = 0; i <= ticks; i++) {
        double t = duration * i / ticks;
        std::string label = ActivityShortener::formatTime(t);
        int col = left + colOf(t) - static_cast<int>(label.size()) / 2;
        col = std::clamp(col, left, left + width - static_cast<int>(label.size()));

        if (col <= lastEnd) continue;

        mvaddstr(top + rows + 1, col, label.c_str());
        lastEnd = col + static_cast<int>(label.size());
    }

    // Marker labels above the plot.
    attron(COLOR_PAIR(CP_MARK) | A_BOLD);

    if (st.start > 0) {
        std::string label = ActivityShortener::formatTime(st.start);
        int col = std::clamp(left + startCol - static_cast<int>(label.size()), left, left + width - static_cast<int>(label.size()));
        mvaddstr(top - 1, col, label.c_str());
    }

    if (st.end < duration) {
        std::string label = ActivityShortener::formatTime(st.end);
        int col = left + endCol + 1;
        if (col + static_cast<int>(label.size()) > left + width) col = left + endCol - static_cast<int>(label.size());
        mvaddstr(top - 1, col, label.c_str());
    }

    attroff(COLOR_PAIR(CP_MARK) | A_BOLD);
}

void draw(const State& st, const std::string& name) {
    erase();

    int h, w;
    getmaxyx(stdscr, h, w);
    const auto& info = st.shortener->info();
    const double duration = info.duration;
    bool noCut = st.start <= 0 && st.end >= duration;

    attron(A_BOLD);
    mvaddnstr(0, 1, ("Shorten Activity: " + name).c_str(), w - 2);
    attroff(A_BOLD);

    // Entries.
    auto field = [&](int x, const char* label, const std::string& text, bool active) {
        mvaddstr(2, x, label);
        if (active) attron(A_REVERSE | A_BOLD);
        mvaddstr(2, x + static_cast<int>(std::string(label).size()) + 1, (" " + pad(text, 10) + " ").c_str());
        if (active) attroff(A_REVERSE | A_BOLD);
    };

    field(1, "Start", ActivityShortener::formatTime(st.start), st.active == 0);
    field(24, "End", st.end >= duration ? ActivityShortener::formatTime(duration, true) : ActivityShortener::formatTime(st.end), st.active == 1);

    if (!noCut && st.stats) {
        std::string cut = "Cut: " + ActivityShortener::formatTime(duration - st.stats->elapsed, true);
        mvaddnstr(2, 46, cut.c_str(), std::max(0, w - 47));
    } else if (noCut) {
        mvaddstr(2, 46, "No change");
    }

    // Graph. The height follows the terminal size.
    int rows = std::clamp(h - 19, 4, 12);
    int left = 8, width = w - left - 2;

    mvaddstr(4, 1, "Speed, km/h");
    drawGraph(st, 6, rows, left, width);

    // Before / after.
    int y = 6 + rows + 3;

    mvaddstr(y, 1, pad("", 12).c_str());
    attron(A_BOLD);
    mvaddstr(y, 14, "Before");
    mvaddstr(y, 30, "After");
    attroff(A_BOLD);

    auto km = [](double m) {
        char b[32];
        if (std::isnan(m)) return std::string("-");
        std::snprintf(b, sizeof(b), "%.2f km", m / 1000.0);
        return std::string(b);
    };
    auto kmh = [](double mps) {
        char b[32];
        if (std::isnan(mps)) return std::string("-");
        std::snprintf(b, sizeof(b), "%.1f km/h", mps * 3.6);
        return std::string(b);
    };

    double maxSpeed = 0;
    for (const auto& s : info.samples) if (!std::isnan(s.speed)) maxSpeed = std::max(maxSpeed, s.speed);
    double distance = info.samples.empty() ? NAN : info.samples.back().distance;

    const ShortenStats* ss = st.stats ? &*st.stats : nullptr;

    struct Row { const char* name; std::string before, after; };
    std::vector<Row> table = {
        {"Length", ActivityShortener::formatTime(duration, true),
            ss ? ActivityShortener::formatTime(ss->elapsed, ss->endSec == duration) : (st.error.empty() ? ActivityShortener::formatTime(duration, true) : "-")},
        {"Distance", km(distance), ss ? km(ss->distance) : (st.error.empty() ? km(distance) : "-")},
        {"Laps", std::to_string(info.laps.size()), ss ? std::to_string(ss->lapsNew) : (st.error.empty() ? std::to_string(info.laps.size()) : "-")},
        {"Records", std::to_string(info.samples.size()), ss ? std::to_string(ss->recordsNew) : (st.error.empty() ? std::to_string(info.samples.size()) : "-")},
        {"Max speed", info.hasSpeed ? kmh(maxSpeed) : "-", ss ? (info.hasSpeed ? kmh(ss->maxSpeed) : "-") : (st.error.empty() ? (info.hasSpeed ? kmh(maxSpeed) : "-") : "-")},
    };

    for (size_t i = 0; i < table.size() && y + 1 + static_cast<int>(i) < h - 4; i++) {
        int row = y + 1 + static_cast<int>(i);
        mvaddstr(row, 1, table[i].name);
        mvaddstr(row, 14, table[i].before.c_str());
        attron(A_BOLD);
        mvaddstr(row, 30, table[i].after.c_str());
        attroff(A_BOLD);
    }

    int noteRow = y + 1 + static_cast<int>(table.size());

    if (noteRow < h - 3) {
        if (!st.error.empty()) {
            attron(COLOR_PAIR(CP_ERR) | A_BOLD);
            mvaddnstr(noteRow, 1, st.error.c_str(), w - 2);
            attroff(COLOR_PAIR(CP_ERR) | A_BOLD);
        } else if (ss) {
            mvaddnstr(noteRow, 1, describeLaps(st).c_str(), w - 2);
        }
    }

    if (noteRow + 1 < h - 2 && ss && !ss->notes.empty()) {
        attron(A_DIM);
        mvaddnstr(noteRow + 1, 1, ss->notes.front().c_str(), w - 2);
        attroff(A_DIM);
    }

    if (!st.message.empty() && h > 2) {
        mvaddnstr(h - 2, 1, st.message.c_str(), w - 2);
    }

    // Key hints.
    attron(COLOR_PAIR(CP_KEPT) | A_REVERSE);
    mvhline(h - 1, 0, ' ', w);
    mvaddnstr(h - 1, 1, "Tab Start/End  \u2190\u2192 \u00B11s  PgUp/PgDn \u00B110s  Home/End min/max  Enter type time  r Reset  s Save As  Esc Close", w - 2);
    attroff(COLOR_PAIR(CP_KEPT) | A_REVERSE);

    refresh();
}

bool askTime(const std::string& title, double current, double& out) {
    std::string text;

    if (!dialogs::InputBox(title, "Time from the beginning, [H:]MM:SS (now " + ActivityShortener::formatTime(current) + "):", text)) {
        return false;
    }

    if (!ActivityShortener::parseTime(text, out)) {
        dialogs::MessageBox("Shorten Activity", "Invalid time, use [H:]MM:SS or seconds.");
        return false;
    }

    return true;
}

} // namespace

std::string RunShortenScreen(const std::string& fitPath) {
    State st;

    try {
        st.shortener = std::make_unique<ActivityShortener>(fitPath);
    } catch (const std::exception& e) {
        dialogs::MessageBox("Shorten Activity", std::string("This activity cannot be shortened:\n") + e.what());
        return "";
    }

    if (has_colors()) {
        init_pair(CP_KEPT, COLOR_CYAN, -1);
        init_pair(CP_MARK, COLOR_RED, -1);
        init_pair(CP_ERR, COLOR_RED, -1);
        init_pair(CP_DIM, COLOR_WHITE, -1);
    }

    const double duration = st.shortener->info().duration;
    const std::string name = fs::path(fitPath).filename().string();
    std::string saved;

    st.end = duration;
    keypad(stdscr, TRUE);

    while (true) {
        draw(st, name);

        int ch = getch();
        double& value = st.active == 0 ? st.start : st.end;
        double step = 0;
        bool changed = false;

        switch (ch) {
            case 27: case 'q': case KEY_F(10):
                return saved;

            case '\t': case KEY_UP: case KEY_DOWN:
                st.active = 1 - st.active;
                break;

            case KEY_LEFT: step = -1; break;
            case KEY_RIGHT: step = 1; break;
            case KEY_PPAGE: case '[': step = -10; break;
            case KEY_NPAGE: case ']': step = 10; break;

            case KEY_HOME:   // the smallest value of the active marker
                value = st.active == 0 ? 0.0 : std::min(std::floor(st.start) + 1, duration);
                changed = true;
                break;

            case KEY_END:    // the largest value of the active marker
                value = st.active == 1 ? duration : std::max(0.0, std::floor(st.end) - 1);
                changed = true;
                break;

            case '\n': case '\r': case KEY_ENTER: case 't': {
                double typed;
                if (askTime(st.active == 0 ? "New start" : "New end", value, typed)) {
                    value = typed;
                    changed = true;
                }
                break;
            }

            case 'r':
                st.start = 0;
                st.end = duration;
                changed = true;
                break;

            case 's': case 'S': case KEY_F(2): {
                if (!st.stats) {
                    st.message = st.error.empty() ? "Nothing to save: move the start or the end first." : st.error;
                    break;
                }

                std::string defName = darauble::core::FitStem(fitPath) + "-shorter" +
                                      darauble::core::FitExtensionOf(fitPath);
                std::string fallback = fs::path(fitPath).parent_path().string();
                std::string outPath = dialogs::SaveFileDialog("Save shortened FIT as", "/last_directory/fit_save", defName, fallback);

                if (outPath.empty()) break;

                std::error_code ec;

                if (fs::exists(outPath, ec) && fs::equivalent(outPath, fitPath, ec)) {
                    dialogs::MessageBox("Shorten Activity", "The shortened activity cannot replace the original.\nChoose another name.");
                    break;
                }

                ShortenRange range;
                if (st.start > 0) range.start = st.start;
                if (st.end < duration) range.end = st.end;

                try {
                    ShortenStats stats = st.shortener->run(range, fs::path(outPath));
                    saved = outPath;
                    dialogs::MessageBox("Shorten Activity", "Saved " + outPath + "\nLength " +
                        ActivityShortener::formatTime(stats.elapsed, stats.endSec == duration) + ", " +
                        std::to_string(stats.recordsNew) + " records, " + std::to_string(stats.lapsNew) + " laps.");
                    st.message = "Saved " + outPath;
                } catch (const std::exception& e) {
                    dialogs::MessageBox("Shorten Activity", std::string("Cannot save: ") + e.what());
                }
                break;
            }

            default:
                break;
        }

        if (step != 0) {
            if (st.active == 0) {
                st.start = std::clamp(std::round(st.start + step), 0.0, std::max(0.0, std::floor(st.end) - 1));
            } else {
                double base = st.end >= duration ? std::floor(duration) : std::round(st.end);
                double target = base + step;
                st.end = target >= duration ? duration : std::max(target, std::floor(st.start) + 1);
            }
            changed = true;
        }

        if (changed) {
            // Keep the entries consistent.
            st.start = std::clamp(st.start, 0.0, duration);
            st.end = std::clamp(st.end, 0.0, duration);
            st.message.clear();
            recalc(st);
        }
    }
}

} // namespace garmin_shell
