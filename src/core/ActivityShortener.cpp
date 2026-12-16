#include "ActivityShortener.hpp"
#include "FitArchive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

#include <fit_crc.hpp>

namespace darauble {

namespace {

constexpr uint16_t MESG_FILE_ID = 0;
constexpr uint16_t MESG_SESSION = 18;
constexpr uint16_t MESG_LAP = 19;
constexpr uint16_t MESG_RECORD = 20;
constexpr uint16_t MESG_EVENT = 21;
constexpr uint16_t MESG_DEVICE_INFO = 23;
constexpr uint16_t MESG_ACTIVITY = 34;
constexpr uint16_t MESG_TIME_IN_ZONE = 216;

constexpr uint8_t F_TIMESTAMP = 253;
constexpr uint8_t F_MESSAGE_INDEX = 254;

constexpr uint32_t U32_INVALID = 0xFFFFFFFFu;
constexpr int32_t S32_INVALID = 0x7FFFFFFF;
constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
constexpr size_t NPOS = static_cast<size_t>(-1);

constexpr double SEMICIRCLE_TO_DEG = 180.0 / 2147483648.0;

// Message numbers that carry the activity summary (never treated as "series").
bool isStructural(uint16_t num) {
    return num == MESG_FILE_ID || num == MESG_SESSION || num == MESG_LAP
        || num == MESG_ACTIVITY || num == MESG_TIME_IN_ZONE;
}

bool isTimerStop(uint32_t eventType) {
    // stop, stop_all, stop_disable, stop_disable_all
    return eventType == 1 || eventType == 4 || eventType == 8 || eventType == 9;
}

struct Msg {
    const FitDataMessage* dm {nullptr};
    const FitDefinitionMessage* def {nullptr};
    uint16_t num {0};
    bool hasTs {false};
    uint32_t ts {0};
};

struct Item {
    bool isDef;
    size_t idx;      // index in definitions() or in dataMessages()
};

struct Ref {
    uint64_t off {0};
    uint8_t size {0};
    bool ok {false};
};

struct Rec {
    double t;
    uint32_t ts;
    uint32_t speed {U32_INVALID};   // m/s * 1000
    uint32_t dist {U32_INVALID};    // cm
    int32_t lat {S32_INVALID};
    int32_t lon {S32_INVALID};
    uint32_t hr {0xFF};
    uint32_t alt {U32_INVALID};     // (m + 500) * 5
};

// Values calculated from the records of a time span.
struct Span {
    size_t count {0};
    bool hasPos {false};
    int32_t startLat {0}, startLon {0}, endLat {0}, endLon {0};
    int32_t necLat {0}, necLon {0}, swcLat {0}, swcLon {0};
    bool hasSpeed {false};
    uint32_t maxSpeed {0};
    bool hasHr {false};
    uint32_t avgHr {0}, maxHr {0}, minHr {0};
    bool hasAlt {false};
    uint32_t avgAlt {0}, maxAlt {0}, minAlt {0};
    bool hasDist {false};
    uint32_t distance {0};          // cm
};

// Summary field numbers, differ between session and lap.
struct StatFields {
    uint8_t startTime, elapsed, timer, distance;
    uint8_t startLat, startLon, endLat, endLon;
    uint8_t necLat, necLon, swcLat, swcLon;
    uint8_t avgSpeed, maxSpeed, enhAvgSpeed, enhMaxSpeed;
    uint8_t avgHr, maxHr, minHr;
    uint8_t avgAlt, maxAlt, minAlt, enhAvgAlt, enhMaxAlt, enhMinAlt;
};

constexpr StatFields SESSION_FIELDS {
    2, 7, 8, 9,
    3, 4, 38, 39,
    29, 30, 31, 32,
    14, 15, 124, 125,
    16, 17, 64,
    49, 50, 71, 126, 128, 127
};

constexpr StatFields LAP_FIELDS {
    2, 7, 8, 9,
    3, 4, 5, 6,
    27, 28, 29, 30,
    13, 14, 110, 111,
    15, 16, 63,
    42, 43, 62, 112, 114, 113
};

struct LapMsg {
    size_t msg;              // index in the data messages
    double start, end;       // seconds from the activity start
    double elapsed;          // seconds
    uint32_t index;          // message_index
};

} // namespace

struct ActivityShortener::Impl {
    std::vector<uint8_t> original;
    std::unique_ptr<BinaryMapper> om;
    std::vector<Msg> msgs;
    std::vector<Item> items;
    std::vector<Rec> recs;
    std::vector<LapMsg> laps;
    std::vector<std::pair<double, double>> pauses;   // seconds from the start
    std::set<uint16_t> seriesTypes;

    size_t sessionMsg {NPOS};
    size_t activityMsg {NPOS};
    size_t firstRec {NPOS};
    size_t finalStop {NPOS};
    size_t bodyEnd {0};
    uint32_t S {0};              // activity start timestamp
    uint32_t origEndTs {0};
    double sessionElapsed {0.0}; // s
    bool hasDistance {false};

    ShortenInfo info;
    std::vector<uint8_t> output;

    void analyze();
    ShortenStats run(const ShortenRange& range, const std::optional<std::filesystem::path>& out);

    Ref ref(const Msg& m, uint8_t field) const {
        for (const auto& f : m.def->fields) {
            if (!f.developer && f.fieldNumber == field) {
                return {m.dm->offset + f.offset, f.size, true};
            }
        }
        return {};
    }

    bool getU(const Msg& m, uint8_t field, uint32_t& value) const {
        Ref r = ref(m, field);
        if (!r.ok) return false;
        uint64_t off = r.off;
        uint8_t arch = m.def->architecture;
        switch (r.size) {
            case 1: value = om->read(off); return value != 0xFF;
            case 2: value = om->readU16(off, arch); return value != 0xFFFF;
            case 4: value = om->readU32(off, arch); return value != U32_INVALID;
            default: return false;
        }
    }

    bool getS32(const Msg& m, uint8_t field, int32_t& value) const {
        Ref r = ref(m, field);
        if (!r.ok || r.size != 4) return false;
        uint64_t off = r.off;
        value = om->readS32(off, m.def->architecture);
        return value != S32_INVALID;
    }

    static bool putU(BinaryMapper& w, const Ref& r, uint8_t arch, uint64_t value) {
        if (!r.ok) return false;
        uint64_t off = r.off;
        switch (r.size) {
            case 1: w.write(off, static_cast<uint8_t>(std::min<uint64_t>(value, 0xFE))); return true;
            case 2: w.write(off, static_cast<uint16_t>(std::min<uint64_t>(value, 0xFFFE)), arch); return true;
            case 4: w.write(off, static_cast<uint32_t>(std::min<uint64_t>(value, 0xFFFFFFFEull)), arch); return true;
            default: return false;
        }
    }

    // Patch a field only when it exists and holds a valid value in the original.
    bool patchU(BinaryMapper& w, const Msg& m, uint8_t field, uint64_t value) const {
        uint32_t current;
        if (!getU(m, field, current)) return false;
        return putU(w, ref(m, field), m.def->architecture, value);
    }

    bool patchS32(BinaryMapper& w, const Msg& m, uint8_t field, int32_t value) const {
        int32_t current;
        if (!getS32(m, field, current)) return false;
        uint64_t off = ref(m, field).off;
        w.write(off, value, m.def->architecture);
        return true;
    }

    double pauseOverlap(double a, double b) const {
        double total = 0.0;
        for (const auto& p : pauses) {
            double lo = std::max(a, p.first), hi = std::min(b, p.second);
            if (hi > lo) total += hi - lo;
        }
        return total;
    }

    // Distance (cm) at a moment: the last record at or before it.
    uint32_t distAt(double t) const {
        uint32_t result = 0;
        for (const auto& r : recs) {
            if (r.t > t) break;
            if (r.dist != U32_INVALID) result = r.dist;
        }
        return result;
    }

    Span compute(double a, double b) const {
        Span s;
        double hrSum = 0, hrW = 0, altSum = 0, altW = 0;

        for (size_t i = 0; i < recs.size(); i++) {
            const Rec& r = recs[i];
            if (r.t < a || r.t > b) continue;
            s.count++;

            double w = 1.0;
            if (i + 1 < recs.size()) {
                w = std::min(std::min(recs[i + 1].t, b) - r.t, 30.0);
                if (w <= 0) w = 1.0;
            }

            if (r.lat != S32_INVALID && r.lon != S32_INVALID) {
                if (!s.hasPos) {
                    s.hasPos = true;
                    s.startLat = s.necLat = s.swcLat = r.lat;
                    s.startLon = s.necLon = s.swcLon = r.lon;
                }
                s.endLat = r.lat;
                s.endLon = r.lon;
                s.necLat = std::max(s.necLat, r.lat);
                s.necLon = std::max(s.necLon, r.lon);
                s.swcLat = std::min(s.swcLat, r.lat);
                s.swcLon = std::min(s.swcLon, r.lon);
            }

            if (r.speed != U32_INVALID) {
                s.hasSpeed = true;
                s.maxSpeed = std::max(s.maxSpeed, r.speed);
            }

            if (r.hr != 0xFF && r.hr != 0) {
                if (!s.hasHr) {
                    s.hasHr = true;
                    s.maxHr = s.minHr = r.hr;
                }
                s.maxHr = std::max(s.maxHr, r.hr);
                s.minHr = std::min(s.minHr, r.hr);
                hrSum += r.hr * w;
                hrW += w;
            }

            if (r.alt != U32_INVALID) {
                if (!s.hasAlt) {
                    s.hasAlt = true;
                    s.maxAlt = s.minAlt = r.alt;
                }
                s.maxAlt = std::max(s.maxAlt, r.alt);
                s.minAlt = std::min(s.minAlt, r.alt);
                altSum += static_cast<double>(r.alt) * w;
                altW += w;
            }
        }

        if (hrW > 0) s.avgHr = static_cast<uint32_t>(std::lround(hrSum / hrW));
        if (altW > 0) s.avgAlt = static_cast<uint32_t>(std::lround(altSum / altW));

        if (hasDistance) {
            s.hasDist = true;
            uint32_t d1 = distAt(b), d0 = (a > 0) ? distAt(a) : 0;
            s.distance = d1 > d0 ? d1 - d0 : 0;
        }

        return s;
    }

    // Write the recalculated statistics into a session or lap message.
    // `elapsed`, `timer` in seconds.
    void patchStats(BinaryMapper& w, const Msg& m, const StatFields& f, const Span& s,
                    double elapsed, double timer, bool patchStart, uint32_t newStartTs) const {
        if (patchStart) {
            patchU(w, m, f.startTime, newStartTs);
        }

        patchU(w, m, f.elapsed, std::llround(elapsed * 1000.0));
        patchU(w, m, f.timer, std::llround(timer * 1000.0));

        if (s.hasDist) {
            patchU(w, m, f.distance, s.distance);
        }

        if (s.hasPos) {
            patchS32(w, m, f.startLat, s.startLat);
            patchS32(w, m, f.startLon, s.startLon);
            patchS32(w, m, f.endLat, s.endLat);
            patchS32(w, m, f.endLon, s.endLon);
            patchS32(w, m, f.necLat, s.necLat);
            patchS32(w, m, f.necLon, s.necLon);
            patchS32(w, m, f.swcLat, s.swcLat);
            patchS32(w, m, f.swcLon, s.swcLon);
        }

        if (s.hasSpeed) {
            // Average speed is distance over timer time, as the watch does.
            if (s.hasDist && timer > 0) {
                uint64_t avg = std::llround((s.distance / 100.0) / timer * 1000.0);
                patchU(w, m, f.avgSpeed, avg);
                patchU(w, m, f.enhAvgSpeed, avg);
            }
            patchU(w, m, f.maxSpeed, s.maxSpeed);
            patchU(w, m, f.enhMaxSpeed, s.maxSpeed);
        }

        if (s.hasHr) {
            patchU(w, m, f.avgHr, s.avgHr);
            patchU(w, m, f.maxHr, s.maxHr);
            patchU(w, m, f.minHr, s.minHr);
        }

        if (s.hasAlt) {
            patchU(w, m, f.avgAlt, s.avgAlt);
            patchU(w, m, f.maxAlt, s.maxAlt);
            patchU(w, m, f.minAlt, s.minAlt);
            patchU(w, m, f.enhAvgAlt, s.avgAlt);
            patchU(w, m, f.enhMaxAlt, s.maxAlt);
            patchU(w, m, f.enhMinAlt, s.minAlt);
        }
    }
};

ActivityShortener::ActivityShortener(const std::filesystem::path& file) :
    impl {std::make_unique<Impl>()}
{
    impl->original = core::ReadFitBytes(file);  // .fit or .fit.7z

    impl->om = std::make_unique<BinaryMapper>(impl->original.data(), impl->original.size());
    impl->analyze();
}

ActivityShortener::~ActivityShortener() = default;

const ShortenInfo& ActivityShortener::info() const {
    return impl->info;
}

const std::vector<uint8_t>& ActivityShortener::output() const {
    return impl->output;
}

ShortenStats ActivityShortener::run(const ShortenRange& range, const std::optional<std::filesystem::path>& out) {
    return impl->run(range, out);
}

void ActivityShortener::Impl::analyze() {
    if (original.size() < 14) {
        throw std::runtime_error("Not a FIT file (too short)");
    }

    om->parse();

    if (!om->isParsed()) {
        throw std::runtime_error("Failed to parse the FIT file");
    }

    const auto& defs = om->definitions();
    const auto& data = om->dataMessages();

    // Items in file order (definitions and data messages are stored separately).
    {
        size_t d = 0, m = 0;

        while (d < defs.size() || m < data.size()) {
            bool takeDef = m >= data.size() || (d < defs.size() && defs[d].offset < data[m].offset);

            if (takeDef) {
                items.push_back({true, d++});
            } else {
                items.push_back({false, m++});
            }
        }
    }

    msgs.reserve(data.size());

    for (const auto& dm : data) {
        if (dm.compressedTime > 0) {
            throw std::runtime_error("Files with compressed timestamp headers are not supported");
        }

        Msg m;
        m.dm = &dm;
        m.def = &defs[dm.definitionIndex];
        m.num = m.def->globalMessageNumber;

        uint32_t ts;
        Ref r = ref(m, F_TIMESTAMP);

        if (r.ok && r.size == 4 && getU(m, F_TIMESTAMP, ts)) {
            m.hasTs = true;
            m.ts = ts;
        }

        msgs.push_back(m);
    }

    // Single session only.
    size_t sessions = 0;

    for (size_t i = 0; i < msgs.size(); i++) {
        if (msgs[i].num == MESG_SESSION) {
            sessions++;
            sessionMsg = i;
        } else if (msgs[i].num == MESG_ACTIVITY && activityMsg == NPOS) {
            activityMsg = i;
        } else if (msgs[i].num == MESG_RECORD && firstRec == NPOS) {
            firstRec = i;
        }
    }

    if (sessions != 1) {
        throw std::runtime_error(sessions == 0 ? "The file has no session message"
            : "Activities with several sessions (multisport) are not supported");
    }

    if (firstRec == NPOS) {
        throw std::runtime_error("The file has no record messages");
    }

    // Start of the activity.
    uint32_t v;

    if (getU(msgs[sessionMsg], SESSION_FIELDS.startTime, v)) {
        S = v;
    } else if (msgs[firstRec].hasTs) {
        S = msgs[firstRec].ts;
    } else {
        throw std::runtime_error("Cannot determine the activity start time");
    }

    // Final timer stop event; everything from there on is the "tail" of the file.
    for (size_t i = firstRec; i < msgs.size(); i++) {
        const Msg& m = msgs[i];

        if (m.num == MESG_EVENT) {
            uint32_t event, type;

            if (getU(m, 0, event) && event == 0 && getU(m, 1, type) && isTimerStop(type)) {
                finalStop = i;
            }
        }
    }

    bodyEnd = finalStop != NPOS ? finalStop : msgs.size();

    // Records.
    uint32_t lastRecTs = S;

    for (size_t i = 0; i < msgs.size(); i++) {
        const Msg& m = msgs[i];

        if (m.num != MESG_RECORD || !m.hasTs) continue;

        Rec r;
        r.ts = m.ts;
        r.t = static_cast<double>(static_cast<int64_t>(m.ts) - static_cast<int64_t>(S));

        uint32_t u;
        int32_t s;

        if (getU(m, 73, u)) r.speed = u;
        else if (getU(m, 6, u)) r.speed = u;

        if (getU(m, 5, u)) r.dist = u;
        if (getS32(m, 0, s)) r.lat = s;
        if (getS32(m, 1, s)) r.lon = s;
        if (getU(m, 3, u)) r.hr = u;

        if (getU(m, 78, u)) r.alt = u;
        else if (getU(m, 2, u)) r.alt = u;

        if (r.dist != U32_INVALID) hasDistance = true;

        recs.push_back(r);
        lastRecTs = std::max(lastRecTs, m.ts);
    }

    std::stable_sort(recs.begin(), recs.end(), [](const Rec& a, const Rec& b) { return a.ts < b.ts; });

    origEndTs = finalStop != NPOS && msgs[finalStop].hasTs ? std::max(msgs[finalStop].ts, lastRecTs) : lastRecTs;

    // Pauses from the timer events.
    {
        std::optional<double> stopAt;

        for (const auto& m : msgs) {
            if (m.num != MESG_EVENT || !m.hasTs) continue;

            uint32_t event, type;

            if (!getU(m, 0, event) || event != 0 || !getU(m, 1, type)) continue;

            double t = static_cast<double>(static_cast<int64_t>(m.ts) - static_cast<int64_t>(S));

            if (isTimerStop(type)) {
                stopAt = t;
            } else if (type == 0 && stopAt) {
                if (t > *stopAt) pauses.push_back({*stopAt, t});
                stopAt.reset();
            }
        }
    }

    // Duration.
    if (getU(msgs[sessionMsg], SESSION_FIELDS.elapsed, v)) {
        sessionElapsed = v / 1000.0;
    } else {
        sessionElapsed = static_cast<double>(origEndTs - S);
    }

    // Laps.
    {
        uint32_t order = 0;

        for (size_t i = 0; i < msgs.size(); i++) {
            const Msg& m = msgs[i];

            if (m.num != MESG_LAP) continue;

            LapMsg lap;
            lap.msg = i;
            uint32_t startTs, elapsed, index;

            if (!getU(m, LAP_FIELDS.elapsed, elapsed)) {
                throw std::runtime_error("A lap message has no elapsed time");
            }

            lap.elapsed = elapsed / 1000.0;

            if (getU(m, LAP_FIELDS.startTime, startTs)) {
                lap.start = static_cast<double>(static_cast<int64_t>(startTs) - static_cast<int64_t>(S));
            } else if (m.hasTs) {
                lap.start = static_cast<double>(static_cast<int64_t>(m.ts) - static_cast<int64_t>(S)) - lap.elapsed;
            } else {
                throw std::runtime_error("A lap message has no start time");
            }

            lap.end = lap.start + lap.elapsed;
            lap.index = getU(m, F_MESSAGE_INDEX, index) ? index : order;
            order++;
            laps.push_back(lap);
        }
    }

    // Message types that repeat during the activity ("series"). They are cut by time
    // (when they have a timestamp) or by position in the stream (when they have not).
    {
        std::map<uint16_t, size_t> counts;

        for (size_t i = firstRec; i < bodyEnd; i++) {
            counts[msgs[i].num]++;
        }

        for (const auto& [num, count] : counts) {
            if (count >= 3 && !isStructural(num) && num != MESG_EVENT && num != MESG_DEVICE_INFO) {
                seriesTypes.insert(num);
            }
        }
    }

    // Info for the editor.
    info.startTimestamp = S;
    info.duration = sessionElapsed;

    for (const auto& r : recs) {
        ShortenSample s;
        s.t = r.t;
        s.speed = r.speed != U32_INVALID ? r.speed / 1000.0 : NaN;
        s.distance = r.dist != U32_INVALID ? r.dist / 100.0 : NaN;

        if (r.lat != S32_INVALID && r.lon != S32_INVALID) {
            s.lat = r.lat * SEMICIRCLE_TO_DEG;
            s.lon = r.lon * SEMICIRCLE_TO_DEG;
            info.hasGps = true;
        } else {
            s.lat = s.lon = NaN;
        }

        if (r.speed != U32_INVALID) info.hasSpeed = true;

        info.samples.push_back(s);
    }

    for (const auto& lap : laps) {
        info.laps.push_back({lap.start, lap.end});
    }
}

ShortenStats ActivityShortener::Impl::run(const ShortenRange& range, const std::optional<std::filesystem::path>& out) {
    // ---- Validate the request ------------------------------------------------------------
    double ws = 0.0;

    if (range.start) {
        if (!std::isfinite(*range.start) || *range.start < 0) {
            throw std::runtime_error("The start time must not be negative");
        }
        ws = std::round(*range.start);
    }

    if (ws >= std::floor(sessionElapsed)) {
        throw std::runtime_error("The start time is not within the activity");
    }

    bool startCut = ws > 0;
    bool endCut = false;
    double we = sessionElapsed;

    if (range.end) {
        if (!std::isfinite(*range.end) || *range.end <= 0) {
            throw std::runtime_error("The end time must be positive");
        }

        if (*range.end < sessionElapsed) {
            endCut = true;
            we = std::round(*range.end);
        }
    }

    if (endCut && we <= ws) {
        throw std::runtime_error("The end time must be after the start time");
    }

    if (!startCut && !endCut) {
        throw std::runtime_error("Nothing to cut: the start is 0 and the end is not before the end of the activity");
    }

    const uint32_t tStart = S + static_cast<uint32_t>(ws);
    const uint32_t tEnd = endCut ? S + static_cast<uint32_t>(we) : origEndTs;
    const double windowEnd = we;

    // The window must contain records.
    size_t windowRecords = 0;

    for (const auto& r : recs) {
        if (r.t >= ws && r.t <= (endCut ? we : 1e18)) windowRecords++;
    }

    if (windowRecords == 0) {
        throw std::runtime_error("No records in the selected range");
    }

    // ---- Work on a copy -------------------------------------------------------------------
    BinaryMapper work(original.data(), original.size());
    const size_t n = msgs.size();
    std::vector<bool> keep(n, true);
    std::vector<std::optional<uint32_t>> newTs(n);

    auto mapTs = [&](uint32_t old) -> uint32_t {
        if (endCut && old > tEnd) return tEnd;
        if (startCut && old >= S && old < tStart) return tStart;
        return old;
    };

    // Positions in the stream where the series are cut.
    size_t idxLo = firstRec, idxHi = bodyEnd;

    if (startCut) {
        idxLo = bodyEnd;
        for (size_t i = firstRec; i < bodyEnd; i++) {
            if (seriesTypes.count(msgs[i].num) && msgs[i].hasTs && msgs[i].ts >= tStart) {
                idxLo = i;
                break;
            }
        }
    }

    if (endCut) {
        for (size_t i = idxLo; i < bodyEnd; i++) {
            if (seriesTypes.count(msgs[i].num) && msgs[i].hasTs && msgs[i].ts > tEnd) {
                idxHi = i;
                break;
            }
        }
    }

    for (size_t i = 0; i < n; i++) {
        const Msg& m = msgs[i];
        bool series = seriesTypes.count(m.num) > 0;
        bool timed = series || m.num == MESG_EVENT || m.num == MESG_DEVICE_INFO;

        if (i < firstRec) {
            // The header part (settings, first device_info block, ...) always stays.
        } else if (i < bodyEnd) {
            if (!isStructural(m.num) && timed) {
                bool inWindow = i >= idxLo && i < idxHi;
                if (m.hasTs) inWindow = inWindow && m.ts >= tStart && m.ts <= tEnd;
                keep[i] = inWindow;
            }
        } else if (endCut) {
            // The tail after the final stop event: only the stop event and the last device_info block stay.
            if (i == finalStop) {
                newTs[i] = tEnd;
            } else if (m.num == MESG_DEVICE_INFO) {
                newTs[i] = tEnd;
            } else if (!isStructural(m.num) && (timed || series)) {
                keep[i] = false;
            }
        }

        if (keep[i] && !newTs[i] && m.hasTs) {
            uint32_t mapped = mapTs(m.ts);
            if (mapped != m.ts) newTs[i] = mapped;
        }
    }

    // ---- Laps -----------------------------------------------------------------------------
    std::map<uint32_t, uint32_t> lapRemap;   // old message_index -> new
    size_t lapsKept = 0;
    std::vector<size_t> keptLapPos;           // positions in `laps`

    for (size_t k = 0; k < laps.size(); k++) {
        const LapMsg& lap = laps[k];
        double ls = std::max(lap.start, ws), le = std::min(lap.end, windowEnd);
        bool lapKept = (le - ls) > 0.5 && lap.start < windowEnd && lap.end > ws;

        keep[lap.msg] = lapKept;

        if (lapKept) {
            lapRemap[lap.index] = static_cast<uint32_t>(lapsKept++);
            keptLapPos.push_back(k);
        }
    }

    if (lapsKept == 0 && !laps.empty()) {
        throw std::runtime_error("No laps remain in the selected range");
    }

    for (size_t i = 0; i < n; i++) {
        const Msg& m = msgs[i];

        if (m.num == MESG_TIME_IN_ZONE) {
            uint32_t refMesg, refIndex;

            if (getU(m, 0, refMesg) && refMesg == MESG_LAP && getU(m, 1, refIndex)) {
                auto it = lapRemap.find(refIndex);

                if (it == lapRemap.end()) {
                    keep[i] = false;
                } else if (it->second != refIndex) {
                    patchU(work, m, 1, it->second);
                }
            }
        }
    }

    // ---- Patch the kept messages ----------------------------------------------------------
    const uint32_t baseDist = startCut ? distAt(ws) : 0;

    // Records: rebase the distance if the beginning was cut.
    if (startCut && hasDistance) {
        for (size_t i = 0; i < n; i++) {
            const Msg& m = msgs[i];

            if (!keep[i] || m.num != MESG_RECORD) continue;

            uint32_t d;

            if (getU(m, 5, d)) {
                patchU(work, m, 5, d > baseDist ? d - baseDist : 0);
            }
        }
    }

    // Timestamps.
    for (size_t i = 0; i < n; i++) {
        if (keep[i] && newTs[i]) {
            patchU(work, msgs[i], F_TIMESTAMP, *newTs[i]);
        }
    }

    // Laps.
    for (size_t pos = 0; pos < keptLapPos.size(); pos++) {
        const LapMsg& lap = laps[keptLapPos[pos]];
        const Msg& m = msgs[lap.msg];
        double ls = std::max(lap.start, ws), le = std::min(lap.end, windowEnd);

        if (lapRemap[lap.index] != lap.index) {
            patchU(work, m, F_MESSAGE_INDEX, lapRemap[lap.index]);
        }

        bool startChanged = std::fabs(ls - lap.start) > 1e-6;
        bool endChanged = std::fabs(le - lap.end) > 1e-6;

        if (startChanged || endChanged) {
            Span s = compute(ls, le);
            patchStats(work, m, LAP_FIELDS, s, le - ls, (le - ls) - pauseOverlap(ls, le),
                       startChanged, S + static_cast<uint32_t>(ls));

            // The last lap now ends the session.
            if (endChanged && pos + 1 == keptLapPos.size()) {
                patchU(work, m, 24, 7);   // lap_trigger = session_end
            }
        }
    }

    // Session.
    ShortenStats stats;
    Span whole = compute(ws, endCut ? we : 1e18);
    double newElapsed = windowEnd - ws;
    double newTimer = newElapsed - pauseOverlap(ws, windowEnd);

    {
        const Msg& m = msgs[sessionMsg];
        Span s = whole;

        if (s.hasDist) {
            uint32_t d1 = distAt(endCut ? we : 1e18);
            s.distance = d1 > baseDist ? d1 - baseDist : 0;
        }

        patchStats(work, m, SESSION_FIELDS, s, newElapsed, newTimer, startCut, tStart);

        if (laps.size() != lapsKept) {
            patchU(work, m, 26, lapsKept);   // num_laps
        }

        stats.maxSpeed = s.hasSpeed ? s.maxSpeed / 1000.0 : NaN;
        stats.distance = s.hasDist ? s.distance / 100.0 : NaN;

        if (activityMsg != NPOS) {
            const Msg& a = msgs[activityMsg];

            patchU(work, a, 0, std::llround(newTimer * 1000.0));   // total_timer_time

            if (newTs[activityMsg]) {
                uint32_t localTs;

                if (getU(a, 5, localTs)) {
                    int64_t shifted = static_cast<int64_t>(localTs) + (static_cast<int64_t>(*newTs[activityMsg]) - static_cast<int64_t>(a.ts));
                    patchU(work, a, 5, static_cast<uint64_t>(shifted));
                }
            }
        }
    }

    // ---- Assemble the file ----------------------------------------------------------------
    const auto& defs = om->definitions();
    const auto& data = om->dataMessages();
    const uint8_t* bytes = work.data().get();
    const uint8_t headerSize = original[0];

    std::vector<uint8_t> result(bytes, bytes + headerSize);
    size_t current[16];
    std::fill(std::begin(current), std::end(current), NPOS);
    size_t messagesNew = 0;
    size_t recordsNew = 0;

    for (const auto& item : items) {
        if (item.isDef) continue;

        if (!keep[item.idx]) continue;

        const FitDataMessage& dm = data[item.idx];
        const FitDefinitionMessage& d = defs[dm.definitionIndex];
        uint8_t local = d.localMessageNumber & 0x0F;

        if (current[local] != dm.definitionIndex) {
            result.insert(result.end(), bytes + d.offset, bytes + d.offset + d.byteSize);
            current[local] = dm.definitionIndex;
        }

        result.insert(result.end(), bytes + dm.offset, bytes + dm.offset + dm.byteSize);
        messagesNew++;

        if (msgs[item.idx].num == MESG_RECORD) recordsNew++;
    }

    uint32_t dataSize = static_cast<uint32_t>(result.size() - headerSize);

    for (int i = 0; i < 4; i++) {
        result[4 + i] = static_cast<uint8_t>((dataSize >> (8 * i)) & 0xFF);
    }

    if (headerSize >= 14 && (result[12] != 0 || result[13] != 0)) {
        uint16_t hcrc = 0;

        for (int i = 0; i < 12; i++) {
            hcrc = fit::CRC::Get16(hcrc, result[i]);
        }

        result[12] = static_cast<uint8_t>(hcrc & 0xFF);
        result[13] = static_cast<uint8_t>(hcrc >> 8);
    }

    uint16_t crc = 0;

    for (uint8_t b : result) {
        crc = fit::CRC::Get16(crc, b);
    }

    result.push_back(static_cast<uint8_t>(crc & 0xFF));
    result.push_back(static_cast<uint8_t>(crc >> 8));

    if (out) {
        core::WriteFitBytes(*out, result);  // compressed for a ".fit.7z" name
    }

    output = std::move(result);

    stats.startSec = ws;
    stats.endSec = windowEnd;
    stats.elapsed = newElapsed;
    stats.timer = newTimer;
    stats.lapsOld = laps.size();
    stats.lapsNew = lapsKept;
    stats.recordsOld = recs.size();
    stats.recordsNew = recordsNew;
    stats.messagesOld = n;
    stats.messagesNew = messagesNew;
    stats.bytesOld = original.size();
    stats.bytesNew = output.size();
    stats.notes.push_back("Not recomputed (kept as in the original): calories, steps (total cycles), ascent/descent, "
                          "time in zones, cadence and power averages, training load and effect");

    return stats;
}

bool ActivityShortener::parseTime(const std::string& text, double& seconds) {
    std::vector<std::string> parts;
    std::string current;

    for (char c : text) {
        if (c == ':') {
            parts.push_back(current);
            current.clear();
        } else if (c == ' ') {
            continue;
        } else {
            current += c;
        }
    }

    parts.push_back(current);

    if (parts.size() > 3) return false;

    double total = 0.0;

    for (size_t i = 0; i < parts.size(); i++) {
        const std::string& p = parts[i];
        bool last = i + 1 == parts.size();

        if (p.empty()) return false;

        for (char c : p) {
            if (!(c >= '0' && c <= '9') && !(last && c == '.')) return false;
        }

        if (std::count(p.begin(), p.end(), '.') > 1 || p == ".") return false;

        double value = std::strtod(p.c_str(), nullptr);

        if (parts.size() > 1 && !(i == 0) && value >= 60.0) return false;

        total = total * 60.0 + value;
    }

    seconds = total;
    return true;
}

std::string ActivityShortener::formatTime(double seconds, bool withFraction) {
    if (!(seconds >= 0)) seconds = 0;

    double rounded = withFraction ? std::round(seconds * 100.0) / 100.0 : std::round(seconds);
    long whole = static_cast<long>(rounded);
    double frac = rounded - static_cast<double>(whole);
    long h = whole / 3600, m = (whole % 3600) / 60, s = whole % 60;
    char buf[64];

    if (h > 0) {
        std::snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", h, m, s);
    } else {
        std::snprintf(buf, sizeof(buf), "%ld:%02ld", m, s);
    }

    std::string result = buf;

    if (withFraction) {
        char f[16];
        std::snprintf(f, sizeof(f), "%.2f", frac);
        result += f + 1;   // ".xx"
    }

    return result;
}

} // namespace darauble
