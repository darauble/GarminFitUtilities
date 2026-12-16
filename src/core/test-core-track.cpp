// Wx-free tests for core::TrackReplacer (garmin-edit replace gpx, the GUI and TUI
// "Replace Track" editors) and the geo helpers behind --move.
//
//   ./test-core-track
//
// The FIT and GPX files are synthesized in a temporary directory (no user data). The
// output is checked with the Garmin FIT SDK decoder (independent of our parser).

#include "TrackReplacer.hpp"

#include "binary-builder.hpp"
#include "binary-writer.hpp"

#include <fit_decode.hpp>
#include <fit_lap_mesg.hpp>
#include <fit_mesg_listener.hpp>
#include <fit_record_mesg.hpp>
#include <fit_session_mesg.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace darauble;
namespace fs = std::filesystem;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond << std::endl; } } while (0)

#define CHECK_NEAR(a, b, eps) do { ++g_checks; double _a = (a), _b = (b); \
    if (!(std::fabs(_a - _b) <= (eps))) { ++g_failures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #a " = " << _a << ", expected " << _b << std::endl; } } while (0)

#define CHECK_THROWS(expr) do { ++g_checks; bool _t = false; try { expr; } catch (const std::exception&) { _t = true; } \
    if (!_t) { ++g_failures; std::cerr << "FAIL line " << __LINE__ << ": no exception from " #expr << std::endl; } } while (0)

constexpr double R = 6371000.0;
constexpr double PI = 3.14159265358979323846;
constexpr double SEMI = 180.0 / 2147483648.0;   // degrees per semicircle

// A point `east`, `north` meters from `origin` (local flat approximation, fine for < 1 km).
static GeoPoint offset(const GeoPoint& origin, double east, double north) {
    return {origin.lat + north / R * 180.0 / PI,
            origin.lon + east / (R * std::cos(origin.lat * PI / 180.0)) * 180.0 / PI};
}

// A 100 m square walked counter-clockwise at 5 m/s, one record per second.
static std::vector<GeoPoint> squareTrack(const GeoPoint& origin) {
    std::vector<GeoPoint> pts;
    for (int i = 0; i < 80; i++) {
        double s = i * 5.0;   // meters along the square
        double e, n;
        if (s < 100) { e = s; n = 0; }
        else if (s < 200) { e = 100; n = s - 100; }
        else if (s < 300) { e = 300 - s; n = 100; }
        else { e = 0; n = 400 - s; }
        pts.push_back(offset(origin, e, n));
    }
    return pts;
}

// file_id, 2 laps, 80 records with positions and distances, a session with a bounding box.
class SquareActivity : public BinaryBuilder {
public:
    SquareActivity(BinaryWriter& w, std::vector<GeoPoint> pts) : BinaryBuilder(w), m_pts(std::move(pts)) {}

    void createMessages() override {
        auto semis = [](double deg) { return static_cast<int64_t>(std::llround(deg / SEMI)); };

        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
        definitionMessage("record", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("distance", FIT_BASE_TYPE_UINT32);
        definitionMessage("lap", 2)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32);
        definitionMessage("session", 3)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("start_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("end_position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("nec_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("nec_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("swc_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("swc_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32);

        const uint64_t t0 = 1764000000ULL;
        const size_t n = m_pts.size();

        newDataMessage("file_id")
            .setField("type", static_cast<uint64_t>(4))
            .setField("manufacturer", static_cast<uint64_t>(1))
            .setField("time_created", t0);

        for (size_t i = 0; i < n; i++) {
            newDataMessage("record")
                .setField("timestamp", t0 + i)
                .setField("position_lat", semis(m_pts[i].lat))
                .setField("position_long", semis(m_pts[i].lon))
                .setField("distance", static_cast<uint64_t>(i * 500));   // 5 m per second, cm
        }

        for (int lap = 0; lap < 2; lap++) {
            size_t a = lap * n / 2, b = (lap + 1) * n / 2 - 1;
            newDataMessage("lap")
                .setField("timestamp", t0 + b)
                .setField("start_time", t0 + a)
                .setField("start_position_lat", semis(m_pts[a].lat))
                .setField("start_position_long", semis(m_pts[a].lon))
                .setField("end_position_lat", semis(m_pts[b].lat))
                .setField("end_position_long", semis(m_pts[b].lon))
                .setField("total_elapsed_time", static_cast<uint64_t>((b - a) * 1000));
        }

        newDataMessage("session")
            .setField("timestamp", t0 + n - 1)
            .setField("start_time", t0)
            .setField("start_position_lat", semis(m_pts.front().lat))
            .setField("start_position_long", semis(m_pts.front().lon))
            .setField("end_position_lat", semis(m_pts.back().lat))
            .setField("end_position_long", semis(m_pts.back().lon))
            .setField("nec_lat", semis(m_pts.front().lat + 0.001))
            .setField("nec_long", semis(m_pts.front().lon + 0.003))
            .setField("swc_lat", semis(m_pts.front().lat))
            .setField("swc_long", semis(m_pts.front().lon))
            .setField("total_elapsed_time", static_cast<uint64_t>((n - 1) * 1000))
            .setField("total_distance", static_cast<uint64_t>((n - 1) * 500));
    }

private:
    std::vector<GeoPoint> m_pts;
};

static void makeFit(const fs::path& path, const std::vector<GeoPoint>& pts) {
    std::streambuf* saved = std::cout.rdbuf();
    std::ostringstream sink;
    std::cout.rdbuf(sink.rdbuf());
    {
        BinaryWriter w;
        SquareActivity b(w, pts);
        b.build();
        w.save(path);
    }
    std::cout.rdbuf(saved);
}

static void makeGpx(const fs::path& path, const std::vector<GeoPoint>& pts) {
    std::ofstream out(path);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"test\">\n<trk><trkseg>\n";
    out.precision(10);
    for (const auto& p : pts) out << "<trkpt lat=\"" << p.lat << "\" lon=\"" << p.lon << "\"></trkpt>\n";
    out << "</trkseg></trk>\n</gpx>\n";
}

struct Decoded {
    bool ok {false};
    std::vector<GeoPoint> records;
    std::vector<double> recordDist;
    std::vector<GeoPoint> lapStart, lapEnd;
    GeoPoint start, end, nec, swc;
};

class Listener : public fit::MesgListener {
public:
    Decoded d;

    static GeoPoint pos(fit::Mesg& m, int latField, int lonField) {
        int32_t a = m.GetFieldSINT32Value(latField), b = m.GetFieldSINT32Value(lonField);
        if (a == FIT_SINT32_INVALID || b == FIT_SINT32_INVALID) return {};
        return {a * SEMI, b * SEMI};
    }

    void OnMesg(fit::Mesg& mesg) override {
        switch (mesg.GetNum()) {
            case FIT_MESG_NUM_RECORD:
                d.records.push_back(pos(mesg, 0, 1));
                d.recordDist.push_back(fit::RecordMesg(mesg).GetDistance());
                break;
            case FIT_MESG_NUM_LAP:
                d.lapStart.push_back(pos(mesg, 3, 4));
                d.lapEnd.push_back(pos(mesg, 5, 6));
                break;
            case FIT_MESG_NUM_SESSION:
                d.start = pos(mesg, 3, 4);
                d.end = pos(mesg, 38, 39);
                d.nec = pos(mesg, 29, 30);
                d.swc = pos(mesg, 31, 32);
                break;
            default:
                break;
        }
    }
};

static Decoded decode(const fs::path& path) {
    Listener l;
    std::fstream file(path, std::ios::in | std::ios::binary);
    fit::Decode decoder;

    if (!file || !decoder.CheckIntegrity(file)) return l.d;

    file.clear();
    file.seekg(0);

    try {
        decoder.Read(file, l);
        l.d.ok = true;
    } catch (const std::exception& e) {
        std::cerr << "decode: " << e.what() << std::endl;
    }

    return l.d;
}

// ---------------------------------------------------------------- tests

static void testParse() {
    GeoPoint p;
    CHECK(geo::parseLatLon("54.6872, 25.2797", p) && p.lat == 54.6872 && p.lon == 25.2797);
    CHECK(geo::parseLatLon("54.6872,25.2797", p) && p.lat == 54.6872 && p.lon == 25.2797);
    CHECK(geo::parseLatLon("  54.6872   25.2797 ", p) && p.lat == 54.6872 && p.lon == 25.2797);
    CHECK(geo::parseLatLon("54,6872 25,2797", p) && p.lat == 54.6872 && p.lon == 25.2797);
    CHECK(geo::parseLatLon("54.6872;25.2797", p) && p.lat == 54.6872 && p.lon == 25.2797);
    CHECK(geo::parseLatLon("-33.9249, 18.4241", p) && p.lat == -33.9249 && p.lon == 18.4241);
    CHECK(geo::parseLatLon("33.9249S 18.4241E", p) && p.lat == -33.9249 && p.lon == 18.4241);
    CHECK(geo::parseLatLon("40.7N, 74.0W", p) && p.lat == 40.7 && p.lon == -74.0);
    CHECK(geo::parseLatLon("0 0", p) && p.lat == 0 && p.lon == 0);
    CHECK(!geo::parseLatLon("91 0", p));
    CHECK(!geo::parseLatLon("0 181", p));
    CHECK(!geo::parseLatLon("25E 54N", p));
    CHECK(!geo::parseLatLon("54.68", p));
    CHECK(!geo::parseLatLon("54.68 25.27 3", p));
    CHECK(!geo::parseLatLon("abc def", p));
    CHECK(!geo::parseLatLon("", p));
    CHECK(!geo::parseLatLon("54,68,25,27", p));

    double v;
    CHECK(geo::parseCoordinate("-5", true, v) && v == -5);
    CHECK(geo::parseCoordinate("5S", true, v) && v == -5);
    CHECK(!geo::parseCoordinate("5E", true, v));
    CHECK(!geo::parseCoordinate("-5S", true, v));
    CHECK(geo::formatLatLon({54.5, -1.25}, 3) == "54.500, -1.250");
}

// The move is an isometry of the sphere that keeps north up at the start.
static void checkMove(const std::vector<GeoPoint>& track, const GeoPoint& to) {
    geo::SphereMove move(track.front(), to);
    std::vector<GeoPoint> moved;
    for (const auto& p : track) moved.push_back(move.apply(p));

    CHECK_NEAR(moved.front().lat, to.lat, 1e-9);
    CHECK_NEAR(std::remainder(moved.front().lon - to.lon, 360.0), 0.0, 1e-9);

    // All pairwise distances are kept (the shape and the size).
    double worst = 0;
    for (size_t i = 0; i < track.size(); i += 3) {
        for (size_t j = i + 1; j < track.size(); j += 5) {
            worst = std::max(worst, std::fabs(geo::distance(track[i], track[j]) - geo::distance(moved[i], moved[j])));
        }
    }
    CHECK_NEAR(worst, 0.0, 1e-4);

    // The direction from the start is kept relative to north.
    for (size_t i : {1, 20, 39, 60}) {
        double b0 = geo::bearing(track.front(), track[i]), b1 = geo::bearing(moved.front(), moved[i]);
        CHECK_NEAR(std::remainder(b0 - b1, 360.0), 0.0, 1e-5);
    }
}

static void testGeometry() {
    const GeoPoint north {68.4, 17.4};   // Narvik
    auto square = squareTrack(north);

    checkMove(square, {0.0, 0.0});
    checkMove(square, {54.6872, 25.2797});
    checkMove(square, {-33.9249, 18.4241});
    checkMove(square, {89.99, 0.0});          // next to the pole
    checkMove(square, {10.0, 179.9999});      // across the date line
    checkMove(square, north);                 // identity

    geo::SphereMove identity(north, north);
    GeoPoint same = identity.apply(square[33]);
    CHECK_NEAR(same.lat, square[33].lat, 1e-12);
    CHECK_NEAR(same.lon, square[33].lon, 1e-12);

    // The naive shift (adding the lat/lon difference) stretches the square east-west:
    // its 100 m sides become ~2.7 times longer at the equator.
    double dLat = -north.lat, dLon = -north.lon;
    GeoPoint a {square[0].lat + dLat, square[0].lon + dLon}, b {square[19].lat + dLat, square[19].lon + dLon};
    double naive = geo::distance(a, b);
    double kept = geo::distance(square[0], square[19]);
    CHECK(naive > 2.5 * kept);

    CHECK_NEAR(geo::distance({0, 0}, {0, 1}), 111194.9, 0.1);
    CHECK_NEAR(geo::bearing({0, 0}, {1, 0}), 0.0, 1e-9);
    CHECK_NEAR(geo::bearing({0, 0}, {0, 1}), 90.0, 1e-9);
}

static void testMoveOwnTrack(const fs::path& dir) {
    const GeoPoint north {68.4, 17.4};
    auto square = squareTrack(north);
    fs::path fit = dir / "square.fit", out = dir / "moved.fit";
    makeFit(fit, square);

    TrackReplacer r(fit);
    CHECK(r.recordCount() == 80);
    CHECK(r.track().size() == 80);
    CHECK_NEAR(r.distance(), 395.0, 1e-9);
    CHECK_NEAR(r.start().lat, square[0].lat, 1e-6);

    // Nothing to do.
    CHECK_THROWS(r.run(nullptr, TrackReplaceOptions {}));

    TrackReplaceOptions o;
    o.moveTo = GeoPoint {0.5, 10.0};
    TrackReplaceStats s = r.run(nullptr, o, out);

    CHECK(s.records == 80);
    CHECK(s.sessions == 1);
    CHECK(s.laps == 2);
    CHECK(r.resultTrack().size() == 80);

    Decoded d = decode(out);
    CHECK(d.ok);
    CHECK(d.records.size() == 80);

    if (d.records.size() == 80) {
        CHECK_NEAR(d.records[0].lat, 0.5, 2 * SEMI);
        CHECK_NEAR(d.records[0].lon, 10.0, 2 * SEMI);

        // Each step is still 5 m, the corners are still right angles.
        double worst = 0;
        for (size_t i = 1; i < 80; i++) {
            worst = std::max(worst, std::fabs(geo::distance(d.records[i - 1], d.records[i])
                                              - geo::distance(square[i - 1], square[i])));
        }
        CHECK_NEAR(worst, 0.0, 0.02);   // semicircle rounding, ~1 cm
        CHECK_NEAR(geo::distance(d.records[0], d.records[40]), geo::distance(square[0], square[40]), 0.02);
        CHECK_NEAR(geo::bearing(d.records[0], d.records[10]), 90.0, 0.01);   // still east first
        CHECK_NEAR(geo::bearing(d.records[20], d.records[30]), 0.0, 0.01);   // then north

        // Distances in the records are untouched.
        CHECK_NEAR(d.recordDist[79], 395.0, 1e-9);

        // Session and laps follow the records.
        CHECK_NEAR(d.start.lat, d.records[0].lat, 1e-9);
        CHECK_NEAR(d.end.lon, d.records[79].lon, 1e-9);
        double maxLat = -90, minLat = 90, maxLon = -180, minLon = 180;
        for (const auto& p : d.records) {
            maxLat = std::max(maxLat, p.lat); minLat = std::min(minLat, p.lat);
            maxLon = std::max(maxLon, p.lon); minLon = std::min(minLon, p.lon);
        }
        CHECK_NEAR(d.nec.lat, maxLat, 1e-9);
        CHECK_NEAR(d.nec.lon, maxLon, 1e-9);
        CHECK_NEAR(d.swc.lat, minLat, 1e-9);
        CHECK_NEAR(d.swc.lon, minLon, 1e-9);
        CHECK(d.lapStart.size() == 2);
        if (d.lapStart.size() == 2) {
            CHECK_NEAR(d.lapStart[1].lat, d.records[40].lat, 1e-9);
            CHECK_NEAR(d.lapEnd[0].lon, d.records[39].lon, 1e-9);
            CHECK_NEAR(d.lapEnd[1].lat, d.records[79].lat, 1e-9);
        }
    }

    // Dry run gives the same bytes.
    std::vector<uint8_t> written = r.output();
    r.run(nullptr, o);
    CHECK(r.output() == written);

    // Session only: only the session start/end move.
    TrackReplaceOptions so;
    so.sessionOnly = true;
    so.moveTo = GeoPoint {0.5, 10.0};
    s = r.run(nullptr, so, out);
    d = decode(out);
    CHECK(d.ok && s.records == 0 && s.laps == 0 && s.sessions == 1);
    if (d.records.size() == 80) {
        CHECK_NEAR(d.records[5].lat, square[5].lat, 2 * SEMI);
        CHECK_NEAR(d.start.lat, 0.5, 2 * SEMI);
        CHECK_NEAR(d.start.lon, 10.0, 2 * SEMI);
        CHECK_NEAR(geo::distance(d.start, d.end), geo::distance(square.front(), square.back()), 0.02);
    }
}

static void testGpx(const fs::path& dir) {
    const GeoPoint home {54.6872, 25.2797};
    auto square = squareTrack({68.4, 17.4});
    fs::path fit = dir / "square.fit", gpxFile = dir / "line.gpx", out = dir / "gpx.fit";
    makeFit(fit, square);

    // 1 km straight to the north, 4 points 250 m apart... but the activity is 395 m.
    std::vector<GeoPoint> line;
    for (int i = 0; i <= 4; i++) line.push_back(offset(home, 0, i * 250.0));
    makeGpx(gpxFile, line);

    auto gpx = TrackReplacer::readGpx(gpxFile);
    CHECK(gpx.size() == 5);
    CHECK_NEAR(TrackReplacer::trackLength(gpx), 1000.0, 0.5);

    TrackReplacer r(fit);

    // Advanced: every record lies on the line at its own distance.
    TrackReplaceOptions adv;
    adv.advanced = true;
    TrackReplaceStats s = r.run(&gpx, adv, out);
    Decoded d = decode(out);
    CHECK(d.ok && s.records == 80 && s.sessions == 1 && s.laps == 2);
    CHECK(!s.notes.empty());   // the GPX is longer than the activity

    if (d.records.size() == 80) {
        double worst = 0;
        for (size_t i = 0; i < 80; i++) {
            worst = std::max(worst, std::fabs(geo::distance(gpx[0], d.records[i]) - i * 5.0));
        }
        CHECK_NEAR(worst, 0.0, 0.05);
        CHECK_NEAR(d.start.lat, gpx[0].lat, 2 * SEMI);
        CHECK_NEAR(d.end.lat, d.records[79].lat, 1e-9);
    }

    // Simple: each record gets the GPX point at or after its distance.
    s = r.run(&gpx, TrackReplaceOptions {}, out);
    d = decode(out);
    CHECK(d.ok && s.records == 80);
    if (d.records.size() == 80) {
        CHECK_NEAR(d.records[0].lat, gpx[0].lat, 2 * SEMI);     // 0 m -> point 0
        CHECK_NEAR(d.records[1].lat, gpx[1].lat, 2 * SEMI);     // 5 m -> point 1 (250 m)
        CHECK_NEAR(d.records[49].lat, gpx[1].lat, 2 * SEMI);    // 245 m -> point 1
        CHECK_NEAR(d.records[51].lat, gpx[2].lat, 2 * SEMI);    // 255 m -> point 2
    }

    // GPX moved to the far north: the line keeps its length and stays north-pointing.
    TrackReplaceOptions mv;
    mv.advanced = true;
    mv.moveTo = GeoPoint {78.22, 15.65};   // Longyearbyen
    s = r.run(&gpx, mv, out);
    d = decode(out);
    CHECK(d.ok);
    CHECK_NEAR(r.sourceTrack().front().lat, 78.22, 1e-12);
    CHECK_NEAR(TrackReplacer::trackLength(r.sourceTrack()), 1000.0, 0.5);
    CHECK_NEAR(std::remainder(geo::bearing(r.sourceTrack().front(), r.sourceTrack().back()), 360.0), 0.0, 1e-6);
    if (d.records.size() == 80) {
        CHECK_NEAR(d.records[0].lat, 78.22, 2 * SEMI);
        CHECK_NEAR(geo::distance(d.records[0], d.records[79]), 395.0, 0.05);
    }

    // Session only: records untouched, the session ends are the GPX ends.
    TrackReplaceOptions so;
    so.sessionOnly = true;
    s = r.run(&gpx, so, out);
    d = decode(out);
    CHECK(d.ok && s.records == 0);
    if (d.records.size() == 80) {
        CHECK_NEAR(d.records[10].lat, square[10].lat, 2 * SEMI);
        CHECK_NEAR(d.start.lat, gpx.front().lat, 2 * SEMI);
        CHECK_NEAR(d.end.lat, gpx.back().lat, 2 * SEMI);
    }

    // Errors.
    std::vector<GeoPoint> one {home};
    CHECK_THROWS(r.run(&one, adv));
    makeGpx(dir / "one.gpx", one);
    CHECK_THROWS(TrackReplacer::readGpx(dir / "one.gpx"));
    CHECK_THROWS(TrackReplacer::readGpx(dir / "missing.gpx"));
    CHECK_THROWS(TrackReplacer(dir / "missing.fit"));
}

int main() {
    const char* tmp = std::getenv("TMPDIR");
    std::string pattern = std::string(tmp && *tmp ? tmp : "/tmp") + "/test-core-track-XXXXXX";
    std::vector<char> buf(pattern.begin(), pattern.end());
    buf.push_back('\0');

    if (!mkdtemp(buf.data())) {
        std::cerr << "Cannot create a temporary directory" << std::endl;
        return 1;
    }

    fs::path dir(buf.data());

    testParse();
    testGeometry();
    testMoveOwnTrack(dir);
    testGpx(dir);

    std::error_code ec;
    fs::remove_all(dir, ec);

    if (g_failures) {
        std::cerr << g_failures << " of " << g_checks << " checks FAILED" << std::endl;
        return 1;
    }

    std::cout << "ALL PASSED (" << g_checks << " checks)" << std::endl;
    return 0;
}
