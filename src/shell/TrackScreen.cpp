#include "TrackScreen.hpp"
#include "FitArchive.hpp"

#include "Dialogs.hpp"
#include "TrackReplacer.hpp"

#include <ncurses.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <vector>

namespace fs = std::filesystem;
using darauble::GeoPoint;
using darauble::TrackReplacer;
using darauble::TrackReplaceOptions;
using darauble::TrackReplaceStats;
namespace geo = darauble::geo;

namespace garmin_shell {

namespace {

constexpr short CP_TRACK = 35;
constexpr short CP_START = 36;
constexpr short CP_END = 37;
constexpr short CP_BACK = 38;
constexpr short CP_ERROR = 39;

struct State {
    std::unique_ptr<TrackReplacer> replacer;
    std::vector<GeoPoint> gpx;
    std::string gpxFile;
    bool advanced = true;          // always on by default, like the GUI
    bool sessionOnly = false;
    std::optional<GeoPoint> moveTo;

    std::optional<TrackReplaceStats> stats;
    std::string error;
    std::string message;
};

std::string km(double meters) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f km", meters / 1000.0);
    return b;
}

TrackReplaceOptions options(const State& st) {
    TrackReplaceOptions o;
    o.sessionOnly = st.sessionOnly;
    o.advanced = st.advanced && !st.sessionOnly;
    o.moveTo = st.moveTo;
    return o;
}

bool hasWork(const State& st) {
    return !st.gpx.empty() || st.moveTo.has_value();
}

void recalc(State& st) {
    st.stats.reset();
    st.error.clear();

    if (!hasWork(st)) return;

    try {
        st.stats = st.replacer->run(st.gpx.empty() ? nullptr : &st.gpx, options(st));
    } catch (const std::exception& e) {
        st.error = e.what();
    }
}

// The start of what is going to be moved.
GeoPoint sourceStart(const State& st) {
    if (!st.gpx.empty()) return st.gpx.front();
    if (st.sessionOnly) return st.replacer->start();
    return st.replacer->track().empty() ? GeoPoint {} : st.replacer->track().front();
}

// A track drawn with Braille dots: each cell has 2 x 4 dots.
class BrailleCanvas {
public:
    BrailleCanvas(int cols, int rows) : m_cols(cols), m_rows(rows), m_main(cols * rows, 0), m_back(cols * rows, 0) {}

    int dotsX() const { return m_cols * 2; }
    int dotsY() const { return m_rows * 4; }

    void line(int x0, int y0, int x1, int y1, bool main) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;

        while (true) {
            set(x0, y0, main);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    void draw(int top, int left) const {
        for (int r = 0; r < m_rows; r++) {
            for (int c = 0; c < m_cols; c++) {
                uint8_t main = m_main[r * m_cols + c], back = m_back[r * m_cols + c];
                if (!main && !back) continue;

                // U+2800 + dots, as UTF-8 (E2 A0..A3 80..BF).
                unsigned code = 0x2800u + (main ? main : back);
                char utf8[4] = {static_cast<char>(0xE0 | (code >> 12)),
                                static_cast<char>(0x80 | ((code >> 6) & 0x3F)),
                                static_cast<char>(0x80 | (code & 0x3F)), 0};
                int attr = main ? COLOR_PAIR(CP_TRACK) | A_BOLD : COLOR_PAIR(CP_BACK) | A_DIM;

                attron(attr);
                mvaddstr(top + r, left + c, utf8);
                attroff(attr);
            }
        }
    }

private:
    void set(int x, int y, bool main) {
        if (x < 0 || y < 0 || x >= dotsX() || y >= dotsY()) return;
        static const uint8_t BITS[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
        (main ? m_main : m_back)[(y / 4) * m_cols + x / 2] |= BITS[y % 4][x % 2];
    }

    int m_cols, m_rows;
    std::vector<uint8_t> m_main, m_back;
};

// A framed box with a track: `main` bold, `background` dim; start and end marked.
void drawTrackBox(int top, int left, int height, int width, const std::string& title,
                  const std::vector<GeoPoint>& main, const std::vector<GeoPoint>& background,
                  const std::string& emptyText) {
    if (height < 5 || width < 12) return;

    // Frame.
    mvaddch(top, left, ACS_ULCORNER);
    mvhline(top, left + 1, ACS_HLINE, width - 2);
    mvaddch(top, left + width - 1, ACS_URCORNER);
    mvvline(top + 1, left, ACS_VLINE, height - 2);
    mvvline(top + 1, left + width - 1, ACS_VLINE, height - 2);
    mvaddch(top + height - 1, left, ACS_LLCORNER);
    mvhline(top + height - 1, left + 1, ACS_HLINE, width - 2);
    mvaddch(top + height - 1, left + width - 1, ACS_LRCORNER);
    attron(A_BOLD);
    mvaddnstr(top, left + 2, (" " + title + " ").c_str(), width - 4);
    attroff(A_BOLD);

    int cols = width - 2, rows = height - 3;   // the last inner row is for the scale bar

    if (main.empty() && background.empty()) {
        attron(A_DIM);
        mvaddnstr(top + 1 + rows / 2, left + 2, emptyText.c_str(), cols - 2);
        attroff(A_DIM);
        return;
    }

    const GeoPoint& ref = !main.empty() ? main.front() : background.front();
    auto lonOf = [&](const GeoPoint& p) { return ref.lon + std::remainder(p.lon - ref.lon, 360.0); };

    double minLat = 1e9, maxLat = -1e9, minLon = 1e9, maxLon = -1e9;

    for (const auto* t : {&main, &background}) {
        for (const auto& p : *t) {
            if (!p.valid()) continue;
            minLat = std::min(minLat, p.lat);
            maxLat = std::max(maxLat, p.lat);
            minLon = std::min(minLon, lonOf(p));
            maxLon = std::max(maxLon, lonOf(p));
        }
    }

    BrailleCanvas canvas(cols, rows);

    // Braille dots are about square (a cell is ~1:2 and holds 2 x 4 dots).
    double kx = std::max(std::cos((minLat + maxLat) / 2.0 * M_PI / 180.0), 1e-3);
    double w = std::max((maxLon - minLon) * kx, 1e-7), h = std::max(maxLat - minLat, 1e-7);
    double scale = std::min((canvas.dotsX() - 3) / w, (canvas.dotsY() - 3) / h);   // dots per degree of latitude
    double offX = (canvas.dotsX() - w * scale) / 2.0, offY = (canvas.dotsY() - h * scale) / 2.0;

    auto dx = [&](const GeoPoint& p) { return static_cast<int>(std::lround(offX + (lonOf(p) - minLon) * kx * scale)); };
    auto dy = [&](const GeoPoint& p) { return static_cast<int>(std::lround(offY + (maxLat - p.lat) * scale)); };

    for (bool isMain : {false, true}) {
        const auto& t = isMain ? main : background;
        const GeoPoint* prev = nullptr;

        for (const auto& p : t) {
            if (!p.valid()) { prev = nullptr; continue; }
            if (prev) canvas.line(dx(*prev), dy(*prev), dx(p), dy(p), isMain);
            else canvas.line(dx(p), dy(p), dx(p), dy(p), isMain);
            prev = &p;
        }
    }

    canvas.draw(top + 1, left + 1);

    // Start and end.
    const auto& markers = !main.empty() ? main : background;
    auto mark = [&](const GeoPoint& p, short pair) {
        attron(COLOR_PAIR(pair) | A_BOLD);
        mvaddstr(top + 1 + dy(p) / 4, left + 1 + dx(p) / 2, "●");
        attroff(COLOR_PAIR(pair) | A_BOLD);
    };
    mark(markers.back(), CP_END);
    mark(markers.front(), CP_START);

    // Scale bar: a nice length close to a quarter of the width.
    double metersPerCol = 2.0 / scale * (M_PI / 180.0) * 6371000.0;
    double target = metersPerCol * cols / 4.0;
    double mag = std::pow(10.0, std::floor(std::log10(std::max(target, 1e-3))));
    double nice = (target / mag >= 5 ? 5 : target / mag >= 2 ? 2 : 1) * mag;
    int len = std::max(1, static_cast<int>(std::lround(nice / metersPerCol)));
    char label[32];
    if (nice >= 1000) std::snprintf(label, sizeof(label), " %g km", nice / 1000.0);
    else std::snprintf(label, sizeof(label), " %g m", nice);

    attron(A_DIM);
    mvaddch(top + height - 2, left + 2, ACS_LTEE);
    mvhline(top + height - 2, left + 3, ACS_HLINE, std::max(0, len - 1));
    mvaddch(top + height - 2, left + 2 + len, ACS_RTEE);
    mvaddnstr(top + height - 2, left + 3 + len, label, std::max(0, cols - len - 3));
    attroff(A_DIM);
}

void draw(const State& st, const std::string& name) {
    erase();

    int h, w;
    getmaxyx(stdscr, h, w);
    const auto& track = st.replacer->track();

    attron(A_BOLD);
    mvaddnstr(0, 1, ("Replace Track: " + name).c_str(), w - 2);
    attroff(A_BOLD);

    // GPX file and options.
    mvaddstr(2, 1, "GPX:");
    if (st.gpxFile.empty()) {
        attron(A_DIM);
        mvaddnstr(2, 6, "(none: the activity's own track, only moving is possible)  g = choose", w - 7);
        attroff(A_DIM);
    } else {
        fs::path gpxPath(st.gpxFile);
        std::string text = gpxPath.filename().string() + "  (" + std::to_string(st.gpx.size()) + " points, "
            + km(TrackReplacer::trackLength(st.gpx)) + ")  in " + gpxPath.parent_path().string();
        mvaddnstr(2, 6, text.c_str(), w - 7);
    }

    auto checkbox = [&](int x, bool on, bool enabled, const std::string& key, const std::string& text) {
        if (!enabled) attron(A_DIM);
        std::string box = std::string(on ? "[x] " : "[ ] ") + text;
        mvaddstr(3, x, box.c_str());
        attron(A_UNDERLINE);
        mvaddstr(3, x + 4 + static_cast<int>(text.find(key)), key.c_str());
        attroff(A_UNDERLINE);
        if (!enabled) attroff(A_DIM);
        return x + static_cast<int>(box.size()) + 3;
    };

    int x = checkbox(1, st.advanced, !st.sessionOnly && !st.gpx.empty(), "A", "Advanced");
    x = checkbox(x, st.sessionOnly, true, "o", "Session only");
    x = checkbox(x, st.moveTo.has_value(), true, "M", "Move start to: ");
    if (st.moveTo) {
        attron(A_BOLD);
        mvaddnstr(3, x - 3, geo::formatLatLon(*st.moveTo).c_str(), std::max(0, w - x + 2));
        attroff(A_BOLD);
    }

    // The two tracks.
    int boxTop = 5;
    int boxH = std::max(6, h - boxTop - 6);
    int boxW = (w - 3) / 2;

    drawTrackBox(boxTop, 1, boxH, boxW, "Current track", track, {},
                 st.replacer->recordCount() == 0 ? "The records have no position fields" : "No GPS positions");

    std::vector<GeoPoint> newMain, newBack;
    std::string newTitle = st.gpx.empty() ? "New track (moved)" : "New track (from the GPX)";
    std::string newEmpty = hasWork(st) ? "" : "Choose a GPX file (g) or move the track (m)";

    if (st.stats) {
        if (st.sessionOnly) {
            if (st.gpx.empty()) newBack = st.replacer->sourceTrack();
            else newMain = st.replacer->sourceTrack();
            newTitle = "Session start and end";
        } else {
            newMain = st.replacer->resultTrack();
            if (!st.gpx.empty()) newBack = st.replacer->sourceTrack();
        }
    }

    drawTrackBox(boxTop, 2 + boxW, boxH, boxW, newTitle, newMain, newBack, newEmpty);

    // Info lines under the boxes.
    int y = boxTop + boxH;

    if (!track.empty()) {
        std::string info = std::to_string(track.size()) + " points, " + km(TrackReplacer::trackLength(track));
        mvaddnstr(y, 2, info.c_str(), boxW - 2);
        mvaddnstr(y + 1, 2, ("Start: " + geo::formatLatLon(track.front())).c_str(), boxW - 2);
    }

    if (st.stats) {
        const auto& s = *st.stats;
        std::string info, start;

        if (st.sessionOnly) {
            info = "Start: " + geo::formatLatLon(s.start);
            start = "End:   " + geo::formatLatLon(s.end);
        } else {
            info = std::to_string(s.records) + " records, " + std::to_string(s.sessions) + " session(s), "
                + std::to_string(s.laps) + " lap(s)";
            start = "Start: " + geo::formatLatLon(st.replacer->resultTrack().empty() ? GeoPoint {} : st.replacer->resultTrack().front());
        }

        mvaddnstr(y, 3 + boxW, info.c_str(), boxW - 2);
        mvaddnstr(y + 1, 3 + boxW, start.c_str(), boxW - 2);
    }

    // Notes, errors, messages.
    int noteRow = y + 2;

    if (!st.error.empty()) {
        attron(COLOR_PAIR(CP_ERROR) | A_BOLD);
        mvaddnstr(noteRow, 1, st.error.c_str(), w - 2);
        attroff(COLOR_PAIR(CP_ERROR) | A_BOLD);
    } else if (st.stats) {
        attron(A_DIM);
        for (size_t i = 0; i < st.stats->notes.size() && noteRow + static_cast<int>(i) < h - 2; i++) {
            mvaddnstr(noteRow + static_cast<int>(i), 1, (st.stats->notes[i] + ".").c_str(), w - 2);
        }
        attroff(A_DIM);
    }

    if (!st.message.empty() && h > 2) {
        mvaddnstr(h - 2, 1, st.message.c_str(), w - 2);
    }

    attron(COLOR_PAIR(CP_TRACK) | A_REVERSE);
    mvhline(h - 1, 0, ' ', w);
    mvaddnstr(h - 1, 1, "g GPX file  x Remove GPX  a Advanced  o Session only  m Move  p Point  r Reset  s Save As  Esc Close", w - 2);
    attroff(COLOR_PAIR(CP_TRACK) | A_REVERSE);

    refresh();
}

// Ask for the point to move to; prefilled with the current target or the start.
bool askPoint(const State& st, GeoPoint& out) {
    GeoPoint current = st.moveTo ? *st.moveTo : sourceStart(st);
    std::string text = current.valid() ? geo::formatLatLon(current) : "";

    while (true) {
        if (!dialogs::InputBox("Move the start to", "Latitude, longitude in decimal degrees (e.g. 54.6872, 25.2797):", text)) {
            return false;
        }

        if (geo::parseLatLon(text, out)) return true;

        dialogs::MessageBox("Replace Track", "Invalid point. Use \"latitude, longitude\", e.g.\n54.6872, 25.2797  or  33.9249S 18.4241E");
    }
}

} // namespace

std::string RunTrackScreen(const std::string& fitPath) {
    State st;

    try {
        st.replacer = std::make_unique<TrackReplacer>(fitPath);
    } catch (const std::exception& e) {
        dialogs::MessageBox("Replace Track", std::string("This activity cannot be edited:\n") + e.what());
        return "";
    }

    if (has_colors()) {
        init_pair(CP_TRACK, COLOR_CYAN, -1);
        init_pair(CP_START, COLOR_GREEN, -1);
        init_pair(CP_END, COLOR_RED, -1);
        init_pair(CP_BACK, COLOR_WHITE, -1);
        init_pair(CP_ERROR, COLOR_RED, -1);
    }

    const std::string name = fs::path(fitPath).filename().string();
    const std::string dir = fs::path(fitPath).parent_path().string();
    std::string saved;

    keypad(stdscr, TRUE);

    while (true) {
        draw(st, name);

        int ch = getch();
        bool changed = false;

        switch (ch) {
            case 27: case 'q': case KEY_F(10):
                return saved;

            case 'g': case 'G': case KEY_F(3): {
                std::string path = dialogs::OpenFileDialog("Choose the GPX track", "/last_directory/gpx_import", ".gpx", dir);
                if (path.empty()) break;

                try {
                    st.gpx = TrackReplacer::readGpx(path);
                    st.gpxFile = path;
                    // A point chosen for the activity's own track does not fit the GPX one.
                    if (st.moveTo) st.moveTo = st.gpx.front();
                    changed = true;
                } catch (const std::exception& e) {
                    dialogs::MessageBox("Replace Track", std::string("Cannot use this GPX file:\n") + e.what());
                }
                break;
            }

            case 'x': case KEY_DC:
                if (!st.gpx.empty()) {
                    st.gpx.clear();
                    st.gpxFile.clear();
                    changed = true;
                }
                break;

            case 'a': case 'A':
                st.advanced = !st.advanced;
                changed = true;
                break;

            case 'o': case 'O':
                st.sessionOnly = !st.sessionOnly;
                changed = true;
                break;

            case 'm': case 'M': {
                if (st.moveTo) {
                    st.moveTo.reset();
                    changed = true;
                } else {
                    GeoPoint p;
                    if (askPoint(st, p)) {
                        st.moveTo = p;
                        changed = true;
                    }
                }
                break;
            }

            case 'p': case 'P': case '\n': case '\r': case KEY_ENTER: {
                GeoPoint p;
                if (askPoint(st, p)) {
                    st.moveTo = p;
                    changed = true;
                }
                break;
            }

            case 'r': case 'R':
                st.gpx.clear();
                st.gpxFile.clear();
                st.advanced = true;
                st.sessionOnly = false;
                st.moveTo.reset();
                changed = true;
                break;

            case 's': case 'S': case KEY_F(2): {
                if (!st.stats) {
                    st.message = st.error.empty() ? "Nothing to save: choose a GPX file or move the track first." : st.error;
                    break;
                }

                std::string defName = darauble::core::FitStem(fitPath) + (st.gpx.empty() ? "-moved" : "-gpx") +
                                      darauble::core::FitExtensionOf(fitPath);
                std::string outPath = dialogs::SaveFileDialog("Save the activity with the new track as", "/last_directory/fit_save", defName, dir);

                if (outPath.empty()) break;

                std::error_code ec;

                if (fs::exists(outPath, ec) && fs::equivalent(outPath, fitPath, ec)) {
                    dialogs::MessageBox("Replace Track", "The edited activity cannot replace the original.\nChoose another name.");
                    break;
                }

                try {
                    TrackReplaceStats stats = st.replacer->run(st.gpx.empty() ? nullptr : &st.gpx, options(st), fs::path(outPath));
                    saved = outPath;
                    dialogs::MessageBox("Replace Track", "Saved " + outPath + "\n" + std::to_string(stats.records)
                        + " records, " + std::to_string(stats.sessions) + " session(s) and "
                        + std::to_string(stats.laps) + " lap(s) updated.");
                    st.message = "Saved " + outPath;
                } catch (const std::exception& e) {
                    dialogs::MessageBox("Replace Track", std::string("Cannot save: ") + e.what());
                }
                break;
            }

            default:
                break;
        }

        if (changed) {
            st.message.clear();
            recalc(st);
        }
    }
}

} // namespace garmin_shell
