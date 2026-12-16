#include "TrackReplacer.hpp"
#include "FitArchive.hpp"

#include "binary-mapper.hpp"
#include "gpx-trkpt.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace darauble {

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double DEG = PI / 180.0;
constexpr double EARTH_RADIUS = 6371000.0;   // same as coordinates::EARTH_RADIUS

constexpr uint16_t MESG_SESSION = 18;
constexpr uint16_t MESG_LAP = 19;
constexpr uint16_t MESG_RECORD = 20;

constexpr uint8_t F_TIMESTAMP = 253;
constexpr uint8_t F_START_TIME = 2;
constexpr uint8_t F_ELAPSED = 7;

constexpr uint8_t REC_LAT = 0, REC_LON = 1, REC_DISTANCE = 5;

// Position fields of the summary messages.
struct PosFields {
    uint8_t startLat, startLon, endLat, endLon, necLat, necLon, swcLat, swcLon;
};

constexpr PosFields SESSION_POS {3, 4, 38, 39, 29, 30, 31, 32};
constexpr PosFields LAP_POS {3, 4, 5, 6, 27, 28, 29, 30};

constexpr int32_t S32_INVALID = 0x7FFFFFFF;
constexpr uint32_t U32_INVALID = 0xFFFFFFFF;

struct Ref {
    uint64_t off {0};
    uint8_t size {0};
    bool ok {false};
};

int32_t toSemicircles(double degrees) {
    double v = std::llround(degrees * (2147483648.0 / 180.0));
    v = std::clamp(v, -2147483647.0, 2147483646.0);
    return static_cast<int32_t>(v);
}

double fromSemicircles(int32_t s) {
    return s * (180.0 / 2147483648.0);
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string km(double meters) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f km", meters / 1000.0);
    return b;
}

void unitVector(const GeoPoint& p, double v[3]) {
    double la = p.lat * DEG, lo = p.lon * DEG;
    v[0] = std::cos(la) * std::cos(lo);
    v[1] = std::cos(la) * std::sin(lo);
    v[2] = std::sin(la);
}

// Local east, north, up unit vectors as the columns of m.
void localFrame(const GeoPoint& p, double m[3][3]) {
    double la = p.lat * DEG, lo = p.lon * DEG;
    double sla = std::sin(la), cla = std::cos(la), slo = std::sin(lo), clo = std::cos(lo);

    // east
    m[0][0] = -slo;        m[1][0] = clo;         m[2][0] = 0.0;
    // north
    m[0][1] = -sla * clo;  m[1][1] = -sla * slo;  m[2][1] = cla;
    // up
    m[0][2] = cla * clo;   m[1][2] = cla * slo;   m[2][2] = sla;
}

// Point at `fraction` of the way along the great circle from a to b.
GeoPoint interpolate(const GeoPoint& a, const GeoPoint& b, double fraction) {
    double va[3], vb[3];
    unitVector(a, va);
    unitVector(b, vb);

    double dot = std::clamp(va[0] * vb[0] + va[1] * vb[1] + va[2] * vb[2], -1.0, 1.0);
    double omega = std::acos(dot);

    if (omega < 1e-12) return a;

    double sa = std::sin((1 - fraction) * omega) / std::sin(omega);
    double sb = std::sin(fraction * omega) / std::sin(omega);
    double v[3] = {sa * va[0] + sb * vb[0], sa * va[1] + sb * vb[1], sa * va[2] + sb * vb[2]};

    return {std::atan2(v[2], std::hypot(v[0], v[1])) / DEG, std::atan2(v[1], v[0]) / DEG};
}

} // namespace

// ---------------------------------------------------------------- geo

namespace geo {

SphereMove::SphereMove(const GeoPoint& from, const GeoPoint& to) {
    // r = Frame(to) * Frame(from)^T: from's east/north/up go to to's east/north/up.
    double a[3][3], b[3][3];
    localFrame(from, a);
    localFrame(to, b);

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            double s = 0.0;
            for (int k = 0; k < 3; k++) s += b[i][k] * a[j][k];
            r[i][j] = s;
        }
    }
}

GeoPoint SphereMove::apply(const GeoPoint& p) const {
    if (!p.valid()) return p;

    double v[3], w[3];
    unitVector(p, v);

    for (int i = 0; i < 3; i++) {
        w[i] = r[i][0] * v[0] + r[i][1] * v[1] + r[i][2] * v[2];
    }

    return {std::atan2(w[2], std::hypot(w[0], w[1])) / DEG, std::atan2(w[1], w[0]) / DEG};
}

double distance(const GeoPoint& a, const GeoPoint& b) {
    double la1 = a.lat * DEG, la2 = b.lat * DEG;
    double dla = la2 - la1, dlo = (b.lon - a.lon) * DEG;
    double h = std::pow(std::sin(dla / 2), 2) + std::cos(la1) * std::cos(la2) * std::pow(std::sin(dlo / 2), 2);
    return 2 * EARTH_RADIUS * std::atan2(std::sqrt(h), std::sqrt(std::max(0.0, 1 - h)));
}

double bearing(const GeoPoint& a, const GeoPoint& b) {
    double la1 = a.lat * DEG, la2 = b.lat * DEG, dlo = (b.lon - a.lon) * DEG;
    double x = std::cos(la2) * std::sin(dlo);
    double y = std::cos(la1) * std::sin(la2) - std::sin(la1) * std::cos(la2) * std::cos(dlo);
    double deg = std::atan2(x, y) / DEG;
    return deg < 0 ? deg + 360.0 : deg;
}

bool parseCoordinate(const std::string& input, bool latitude, double& value) {
    std::string text = trim(input);

    if (text.empty()) return false;

    int sign = 1;
    char last = static_cast<char>(std::toupper(static_cast<unsigned char>(text.back())));

    if (last == 'N' || last == 'S' || last == 'E' || last == 'W') {
        if (latitude != (last == 'N' || last == 'S')) return false;
        if (last == 'S' || last == 'W') sign = -1;
        text = trim(text.substr(0, text.size() - 1));
        if (!text.empty() && text[0] == '-') return false;   // "-5S" is ambiguous
    }

    std::replace(text.begin(), text.end(), ',', '.');

    if (text.empty()) return false;

    try {
        size_t used = 0;
        double v = std::stod(text, &used);
        if (used != text.size() || !std::isfinite(v)) return false;
        v *= sign;
        if (latitude ? std::fabs(v) > 90.0 : std::fabs(v) > 180.0) return false;
        value = v;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseLatLon(const std::string& input, GeoPoint& point) {
    std::string text = trim(input);
    std::vector<std::string> parts;

    // Separators, by preference: ';', whitespace (with optional commas around), a single ','.
    auto split = [&](char sep) {
        parts.clear();
        std::stringstream ss(text);
        std::string part;
        while (std::getline(ss, part, sep)) parts.push_back(trim(part));
    };

    if (text.find(';') != std::string::npos) {
        split(';');
    } else {
        // Whitespace: "54.68, 25.27", "54.68 25.27", "54,68 25,27".
        std::stringstream ss(text);
        std::string part;
        parts.clear();
        while (ss >> part) {
            if (part == ",") continue;
            parts.push_back(part);
        }

        if (parts.size() == 2) {
            // A trailing/leading comma is the separator, not a decimal comma.
            if (!parts[0].empty() && parts[0].back() == ',') parts[0].pop_back();
            if (!parts[1].empty() && parts[1].front() == ',') parts[1].erase(0, 1);
        } else if (parts.size() == 1 && std::count(text.begin(), text.end(), ',') == 1) {
            split(',');
        }
    }

    if (parts.size() != 2) return false;

    GeoPoint p;

    if (!parseCoordinate(parts[0], true, p.lat) || !parseCoordinate(parts[1], false, p.lon)) {
        return false;
    }

    point = p;
    return true;
}

std::string formatLatLon(const GeoPoint& point, int decimals) {
    if (!point.valid()) return "-";

    char b[64];
    std::snprintf(b, sizeof(b), "%.*f, %.*f", decimals, point.lat, decimals, point.lon);
    return b;
}

} // namespace geo

// ---------------------------------------------------------------- TrackReplacer

struct TrackReplacer::Impl {
    struct Rec {
        Ref lat, lon;
        GeoPoint pos;
        double distance {NAN};   // m
        uint32_t ts {0};
        bool hasTs {false};
        uint8_t arch {0};
    };

    struct Summary {
        bool session {false};
        Ref fields[8];           // in PosFields order
        uint8_t arch {0};
        bool hasWindow {false};
        uint32_t start {0};
        double elapsed {0.0};    // s
        GeoPoint startPos, endPos;
    };

    std::vector<uint8_t> original;
    std::unique_ptr<BinaryMapper> mapper;
    std::vector<Rec> recs;
    std::vector<Summary> summaries;
    std::vector<GeoPoint> track;
    double fitDistance {NAN};

    std::vector<GeoPoint> result;
    std::vector<GeoPoint> source;
    std::vector<uint8_t> output;

    static Ref ref(const FitDefinitionMessage& d, const FitDataMessage& m, uint8_t field) {
        for (const auto& f : d.fields) {
            if (!f.developer && f.fieldNumber == field) {
                return {m.offset + f.offset, f.size, true};
            }
        }
        return {};
    }

    bool readU32(const Ref& r, uint8_t arch, uint32_t& value) {
        if (!r.ok || r.size != 4) return false;
        uint64_t off = r.off;
        value = mapper->readU32(off, arch);
        return value != U32_INVALID;
    }

    bool readS32(const Ref& r, uint8_t arch, int32_t& value) {
        if (!r.ok || r.size != 4) return false;
        uint64_t off = r.off;
        value = mapper->readS32(off, arch);
        return value != S32_INVALID;
    }

    GeoPoint readPos(const Ref& lat, const Ref& lon, uint8_t arch) {
        int32_t a, b;
        if (readS32(lat, arch, a) && readS32(lon, arch, b)) {
            return {fromSemicircles(a), fromSemicircles(b)};
        }
        return {};
    }

    static void writePos(BinaryMapper& w, const Ref& r, uint8_t arch, double degrees) {
        if (!r.ok || r.size != 4) return;
        uint64_t off = r.off;
        w.write(off, toSemicircles(degrees), arch);
    }

    void analyze();
};

void TrackReplacer::Impl::analyze() {
    if (original.size() < 14) {
        throw std::runtime_error("Not a FIT file (too short)");
    }

    mapper->parse();

    if (!mapper->isParsed()) {
        throw std::runtime_error("Failed to parse the FIT file");
    }

    const auto& defs = mapper->definitions();
    uint32_t lastTs = 0;
    bool haveTs = false;

    for (const auto& m : mapper->dataMessages()) {
        const auto& d = defs[m.definitionIndex];
        uint32_t ts;

        if (readU32(ref(d, m, F_TIMESTAMP), d.architecture, ts)) {
            lastTs = ts;
            haveTs = true;
        }

        if (d.globalMessageNumber == MESG_RECORD) {
            Rec r;
            r.lat = ref(d, m, REC_LAT);
            r.lon = ref(d, m, REC_LON);
            r.arch = d.architecture;

            if (!r.lat.ok && !r.lon.ok) continue;

            r.pos = readPos(r.lat, r.lon, d.architecture);
            r.ts = lastTs;
            r.hasTs = haveTs;

            uint32_t dist;
            if (readU32(ref(d, m, REC_DISTANCE), d.architecture, dist)) {
                r.distance = dist / 100.0;
                fitDistance = r.distance;
            }

            if (r.pos.valid()) track.push_back(r.pos);

            recs.push_back(r);
        } else if (d.globalMessageNumber == MESG_SESSION || d.globalMessageNumber == MESG_LAP) {
            Summary s;
            s.session = d.globalMessageNumber == MESG_SESSION;
            s.arch = d.architecture;

            const PosFields& f = s.session ? SESSION_POS : LAP_POS;
            const uint8_t numbers[8] = {f.startLat, f.startLon, f.endLat, f.endLon, f.necLat, f.necLon, f.swcLat, f.swcLon};

            for (int i = 0; i < 8; i++) s.fields[i] = ref(d, m, numbers[i]);

            uint32_t start, elapsed;
            if (readU32(ref(d, m, F_START_TIME), d.architecture, start)
                && readU32(ref(d, m, F_ELAPSED), d.architecture, elapsed)) {
                s.hasWindow = true;
                s.start = start;
                s.elapsed = elapsed / 1000.0;
            }

            s.startPos = readPos(s.fields[0], s.fields[1], s.arch);
            s.endPos = readPos(s.fields[2], s.fields[3], s.arch);

            summaries.push_back(s);
        }
    }
}

TrackReplacer::TrackReplacer(const std::filesystem::path& file) :
    impl {std::make_unique<Impl>()}
{
    impl->original = core::ReadFitBytes(file);  // .fit or .fit.7z

    impl->mapper = std::make_unique<BinaryMapper>(impl->original.data(), impl->original.size());
    impl->analyze();
    impl->result = impl->track;
}

TrackReplacer::~TrackReplacer() = default;

const std::vector<GeoPoint>& TrackReplacer::track() const { return impl->track; }
size_t TrackReplacer::recordCount() const { return impl->recs.size(); }
double TrackReplacer::distance() const { return impl->fitDistance; }
const std::vector<GeoPoint>& TrackReplacer::resultTrack() const { return impl->result; }
const std::vector<GeoPoint>& TrackReplacer::sourceTrack() const { return impl->source; }
const std::vector<uint8_t>& TrackReplacer::output() const { return impl->output; }

GeoPoint TrackReplacer::start() const {
    for (const auto& s : impl->summaries) {
        if (s.session && s.startPos.valid()) return s.startPos;
    }
    return impl->track.empty() ? GeoPoint {} : impl->track.front();
}

std::vector<GeoPoint> TrackReplacer::readGpx(const std::filesystem::path& file) {
    std::error_code ec;

    if (!std::filesystem::is_regular_file(file, ec)) {
        throw std::runtime_error("Cannot open GPX file " + file.string());
    }

    std::vector<GeoPoint> points;

    for (const auto& p : parsers::ReadTrackpoints(file, false)) {
        GeoPoint g {p.lat, p.lon};
        if (std::fabs(g.lat) <= 90.0 && std::fabs(g.lon) <= 180.0) points.push_back(g);
    }

    if (points.size() < 2) {
        throw std::runtime_error("The GPX file has " + std::to_string(points.size())
            + " track point(s), at least two are needed");
    }

    return points;
}

double TrackReplacer::trackLength(const std::vector<GeoPoint>& points) {
    double total = 0.0;
    for (size_t i = 1; i < points.size(); i++) total += geo::distance(points[i - 1], points[i]);
    return total;
}

TrackReplaceStats TrackReplacer::run(const std::vector<GeoPoint>* gpx, const TrackReplaceOptions& options,
                                     const std::optional<std::filesystem::path>& out) {
    Impl& I = *impl;
    TrackReplaceStats stats;
    const bool own = gpx == nullptr;

    // ---- The source track.
    std::vector<GeoPoint> source;

    if (own) {
        if (!options.moveTo) {
            throw std::runtime_error("Nothing to do: choose a GPX file or a point to move the track to");
        }

        if (options.sessionOnly) {
            GeoPoint a = start(), b;
            for (const auto& s : I.summaries) {
                if (s.session && s.endPos.valid()) { b = s.endPos; break; }
            }
            if (!b.valid() && !I.track.empty()) b = I.track.back();
            if (!a.valid() || !b.valid()) throw std::runtime_error("The session has no start and end positions to move");
            source = {a, b};
        } else {
            source = I.track;
        }

        if (source.empty()) throw std::runtime_error("The activity has no GPS track to move");
    } else {
        if (gpx->size() < 2) throw std::runtime_error("The GPX track needs at least two points");
        source = *gpx;
    }

    if (options.moveTo) {
        if (!options.moveTo->valid() || std::fabs(options.moveTo->lat) > 90.0 || std::fabs(options.moveTo->lon) > 180.0) {
            throw std::runtime_error("Invalid point to move to");
        }

        geo::SphereMove move(source.front(), *options.moveTo);
        for (auto& p : source) p = move.apply(p);
        source.front() = *options.moveTo;   // exact, no rounding noise
    }

    if (!own && !options.sessionOnly && I.recs.empty()) {
        throw std::runtime_error("The activity records have no position fields to write the track to");
    }

    stats.sourcePoints = source.size();
    stats.sourceDistance = trackLength(source);
    stats.fitDistance = I.fitDistance;

    BinaryMapper work(I.original.data(), I.original.size());
    std::vector<GeoPoint> newPos(I.recs.size());

    if (options.sessionOnly) {
        for (size_t i = 0; i < I.recs.size(); i++) newPos[i] = I.recs[i].pos;
    } else if (own) {
        geo::SphereMove move(I.track.front(), *options.moveTo);

        for (size_t i = 0; i < I.recs.size(); i++) {
            newPos[i] = move.apply(I.recs[i].pos);
        }
    } else {
        // Cumulative distance along the source track.
        std::vector<double> cum(source.size(), 0.0);
        for (size_t i = 1; i < source.size(); i++) cum[i] = cum[i - 1] + geo::distance(source[i - 1], source[i]);
        const double total = cum.back();

        bool haveDistance = !std::isnan(I.fitDistance);
        uint32_t t0 = I.recs.front().ts, t1 = I.recs.back().ts;
        bool byTime = !haveDistance && I.recs.front().hasTs && t1 > t0;

        if (!haveDistance) {
            stats.notes.push_back(std::string("The records have no distance: the track is spread along them by ")
                + (byTime ? "time" : "record count"));
        }

        double d = 0.0;
        size_t seg = 0;   // simple mode: the current point; advanced: the current segment end

        for (size_t i = 0; i < I.recs.size(); i++) {
            const auto& r = I.recs[i];

            if (haveDistance) {
                if (!std::isnan(r.distance)) d = r.distance;
            } else if (byTime) {
                d = (r.ts - t0) / static_cast<double>(t1 - t0) * total;
            } else {
                d = I.recs.size() > 1 ? i / static_cast<double>(I.recs.size() - 1) * total : 0.0;
            }

            if (!options.advanced) {
                // Each record gets the first GPX point at or after its distance.
                while (seg < source.size() - 1 && d > cum[seg]) seg++;
                newPos[i] = source[seg];
            } else if (d <= 0.0) {
                newPos[i] = source.front();
            } else if (d >= total) {
                newPos[i] = source.back();
            } else {
                // Interpolate on the segment that contains d.
                auto it = std::upper_bound(cum.begin(), cum.end(), d);
                size_t k = std::clamp<size_t>(static_cast<size_t>(it - cum.begin()), 1, source.size() - 1);
                double len = cum[k] - cum[k - 1];
                double f = len > 0 ? (d - cum[k - 1]) / len : 0.0;
                newPos[i] = interpolate(source[k - 1], source[k], f);
            }
        }

        if (haveDistance && total > 0) {
            if (I.fitDistance > total * 1.02 + 10) {
                stats.notes.push_back("The GPX track (" + km(total) + ") is shorter than the activity ("
                    + km(I.fitDistance) + "): the records past its end stay at its last point");
            } else if (total > I.fitDistance * 1.02 + 10) {
                stats.notes.push_back("The GPX track (" + km(total) + ") is longer than the activity ("
                    + km(I.fitDistance) + "): its end is not used");
            }
        }
    }

    // ---- Records.
    if (!options.sessionOnly) {
        for (size_t i = 0; i < I.recs.size(); i++) {
            const auto& r = I.recs[i];
            if (!newPos[i].valid()) continue;

            Impl::writePos(work, r.lat, r.arch, newPos[i].lat);
            Impl::writePos(work, r.lon, r.arch, newPos[i].lon);
            stats.records++;
        }
    }

    // ---- Sessions and laps.
    for (const auto& s : I.summaries) {
        GeoPoint a, b, nec, swc;

        if (options.sessionOnly) {
            if (!s.session) continue;
            a = source.front();
            b = source.back();
        } else {
            double minLat = 1e9, maxLat = -1e9, minLon = 1e9, maxLon = -1e9;

            for (size_t i = 0; i < I.recs.size(); i++) {
                const auto& p = newPos[i];
                if (!p.valid()) continue;

                if (s.hasWindow && I.recs[i].hasTs) {
                    double t = static_cast<double>(I.recs[i].ts) - s.start;
                    if (t < 0 || t > s.elapsed + 0.5) continue;
                }

                if (!a.valid()) a = p;
                b = p;
                minLat = std::min(minLat, p.lat);
                maxLat = std::max(maxLat, p.lat);
                minLon = std::min(minLon, p.lon);
                maxLon = std::max(maxLon, p.lon);
            }

            if (a.valid()) {
                nec = {maxLat, maxLon};
                swc = {minLat, minLon};
            }
        }

        if (!a.valid()) continue;

        Impl::writePos(work, s.fields[0], s.arch, a.lat);
        Impl::writePos(work, s.fields[1], s.arch, a.lon);
        Impl::writePos(work, s.fields[2], s.arch, b.lat);
        Impl::writePos(work, s.fields[3], s.arch, b.lon);

        if (nec.valid()) {
            Impl::writePos(work, s.fields[4], s.arch, nec.lat);
            Impl::writePos(work, s.fields[5], s.arch, nec.lon);
            Impl::writePos(work, s.fields[6], s.arch, swc.lat);
            Impl::writePos(work, s.fields[7], s.arch, swc.lon);
        }

        if (s.session) {
            if (stats.sessions == 0) {
                stats.start = a;
                stats.end = b;
            }
            stats.sessions++;
        } else {
            stats.laps++;
        }
    }

    if (stats.sessions == 0) {
        stats.notes.push_back("The activity has no session with a time window covering the records: no session was updated");
    }

    work.writeCRC();

    const uint8_t* bytes = work.data().get();
    std::vector<uint8_t> bytesOut(bytes, bytes + work.size());

    if (out) {
        core::WriteFitBytes(*out, bytesOut);  // compressed for a ".fit.7z" name
    }

    I.output = std::move(bytesOut);
    I.source = std::move(source);
    I.result.clear();

    for (const auto& p : newPos) {
        if (p.valid()) I.result.push_back(p);
    }

    return stats;
}

} // namespace darauble
