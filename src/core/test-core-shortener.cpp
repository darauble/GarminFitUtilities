// Wx-free tests for core::ActivityShortener and the BinaryMapper fixes it relies on.
//
//   ./test-core-shortener [<activity.fit>]
//
// Time parsing and BinaryMapper tests always run. The activity tests run on the given
// file (default: tmp/2026-11-18-07-44-52.fit, the activity with a forgotten timer that was
// shortened to 33:58) and are skipped if it is missing. The output is checked with the
// Garmin FIT SDK decoder (independent of our parser).

#include "ActivityShortener.hpp"
#include "binary-mapper.hpp"

#include <fit_decode.hpp>
#include <fit_mesg_listener.hpp>
#include <fit_session_mesg.hpp>
#include <fit_lap_mesg.hpp>
#include <fit_record_mesg.hpp>
#include <fit_event_mesg.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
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

// Everything we want to know about a FIT file, decoded by the SDK.
struct Decoded {
    bool ok {false};
    int sessions {0};
    double elapsed {0}, timer {0}, distance {0};
    uint32_t numLaps {0};
    uint32_t startTime {0};
    uint32_t sessionTs {0};
    int laps {0};
    std::vector<uint32_t> lapIndexes;
    std::vector<double> lapElapsed;
    int records {0};
    uint32_t firstRecordTs {0}, lastRecordTs {0};
    double firstRecordDist {0}, lastRecordDist {0};
    double maxRecordSpeed {0};
    std::vector<std::pair<uint32_t, int>> timerEvents;   // timestamp, event type
    std::vector<uint32_t> deviceInfoTs;
    uint32_t maxTs {0};                                  // the latest timestamp of any message
    int messages {0};
};

class Listener : public fit::MesgListener {
public:
    Decoded d;

    void OnMesg(fit::Mesg& mesg) override {
        d.messages++;

        uint32_t ts = mesg.GetFieldUINT32Value(253);

        if (ts != FIT_UINT32_INVALID && ts > d.maxTs) d.maxTs = ts;

        switch (mesg.GetNum()) {
            case FIT_MESG_NUM_SESSION: {
                fit::SessionMesg s(mesg);
                d.sessions++;
                d.elapsed = s.GetTotalElapsedTime();
                d.timer = s.GetTotalTimerTime();
                d.distance = s.GetTotalDistance();
                d.numLaps = s.GetNumLaps();
                d.startTime = s.GetStartTime();
                d.sessionTs = s.GetTimestamp();
                break;
            }
            case FIT_MESG_NUM_LAP: {
                fit::LapMesg l(mesg);
                d.laps++;
                d.lapIndexes.push_back(l.GetMessageIndex());
                d.lapElapsed.push_back(l.GetTotalElapsedTime());
                break;
            }
            case FIT_MESG_NUM_RECORD: {
                fit::RecordMesg r(mesg);
                if (d.records == 0) {
                    d.firstRecordTs = r.GetTimestamp();
                    d.firstRecordDist = r.GetDistance();
                }
                d.records++;
                d.lastRecordTs = r.GetTimestamp();
                d.lastRecordDist = r.GetDistance();
                d.maxRecordSpeed = std::max<double>(d.maxRecordSpeed, r.GetEnhancedSpeed());
                break;
            }
            case FIT_MESG_NUM_EVENT: {
                fit::EventMesg e(mesg);
                if (e.GetEvent() == FIT_EVENT_TIMER) d.timerEvents.push_back({e.GetTimestamp(), static_cast<int>(e.GetEventType())});
                break;
            }
            case FIT_MESG_NUM_DEVICE_INFO:
                d.deviceInfoTs.push_back(ts);
                break;
            default:
                break;
        }
    }
};

static Decoded decodeFile(const fs::path& path) {
    Listener listener;
    fit::Decode decode;

    {
        std::fstream file(path, std::ios::in | std::ios::binary);
        listener.d.ok = decode.CheckIntegrity(file);
    }

    std::fstream file(path, std::ios::in | std::ios::binary);

    try {
        decode.Read(file, listener);
    } catch (const std::exception& e) {
        std::cerr << "SDK decode error: " << e.what() << std::endl;
        listener.d.ok = false;
    }

    return listener.d;
}

static void testTime() {
    double s;

    CHECK(ActivityShortener::parseTime("33:58", s) && s == 2038);
    CHECK(ActivityShortener::parseTime("0:00", s) && s == 0);
    CHECK(ActivityShortener::parseTime("1:02:03", s) && s == 3723);
    CHECK(ActivityShortener::parseTime("2038", s) && s == 2038);
    CHECK(ActivityShortener::parseTime("35:00.76", s) && std::fabs(s - 2100.76) < 1e-9);
    CHECK(ActivityShortener::parseTime(" 5 : 07 ", s) && s == 307);
    CHECK(!ActivityShortener::parseTime("", s));
    CHECK(!ActivityShortener::parseTime("abc", s));
    CHECK(!ActivityShortener::parseTime("1:2:3:4", s));
    CHECK(!ActivityShortener::parseTime("5:75", s));
    CHECK(!ActivityShortener::parseTime("-5", s));
    CHECK(!ActivityShortener::parseTime("1.2.3", s));
    CHECK(!ActivityShortener::parseTime("5:", s));

    CHECK(ActivityShortener::formatTime(2038) == "33:58");
    CHECK(ActivityShortener::formatTime(0) == "0:00");
    CHECK(ActivityShortener::formatTime(3723) == "1:02:03");
    CHECK(ActivityShortener::formatTime(2100.756, true) == "35:00.76");
}

// BinaryMapper: the readers must advance the offset by the size they read and
// must not sign-extend.
static void testMapperReaders() {
    const uint8_t bytes[16] = {0x01, 0x02, 0x03, 0xF4, 0x85, 0x96, 0xA7, 0xB8,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    BinaryMapper mapper(bytes, sizeof(bytes));
    uint64_t off = 0;

    CHECK(mapper.readU32(off, 0) == 0xF4030201u);
    CHECK(off == 4);

    off = 0;
    CHECK(mapper.readU32(off, 1) == 0x010203F4u);

    off = 0;
    CHECK(mapper.readU64(off, 0) == 0xB8A79685F4030201ull);
    CHECK(off == 8);

    off = 0;
    CHECK(mapper.readU64(off, 1) == 0x010203F48596A7B8ull);
}

static void testActivity(const fs::path& sample) {
    ActivityShortener shortener(sample);
    const ShortenInfo& info = shortener.info();

    CHECK_NEAR(info.duration, 2100.756, 1e-6);
    CHECK(info.hasGps);
    CHECK(info.hasSpeed);
    CHECK(info.samples.size() == 662);
    CHECK(info.laps.size() == 7);

    Decoded original = decodeFile(sample);
    CHECK(original.ok);

    // Invalid requests.
    CHECK_THROWS(shortener.run({}));
    CHECK_THROWS(shortener.run({std::nullopt, 3000.0}));            // end is after the end: nothing to cut
    CHECK_THROWS(shortener.run({-1.0, std::nullopt}));
    CHECK_THROWS(shortener.run({2000.0, 1000.0}));
    CHECK_THROWS(shortener.run({5000.0, std::nullopt}));
    CHECK_THROWS(shortener.run({std::nullopt, 0.0}));

    fs::path tmp = fs::temp_directory_path() / "test-core-shortener-end.fit";

    // ---- Cut the end: 33:58 ----
    ShortenStats st = shortener.run({std::nullopt, 2038.0}, tmp);

    CHECK(st.recordsOld == 662 && st.recordsNew == 628);
    CHECK(st.lapsOld == 7 && st.lapsNew == 6);
    CHECK_NEAR(st.elapsed, 2038.0, 1e-9);
    CHECK_NEAR(st.distance, 2612.16, 0.005);
    CHECK_NEAR(st.maxSpeed, 1.819, 0.0005);

    Decoded d = decodeFile(tmp);
    CHECK(d.ok);
    CHECK(d.sessions == 1);
    CHECK_NEAR(d.elapsed, 2038.0, 1e-9);
    CHECK_NEAR(d.timer, 2038.0, 1e-9);
    CHECK_NEAR(d.distance, 2612.16, 0.005);
    CHECK(d.numLaps == 6);
    CHECK(d.laps == 6);
    CHECK(d.lapIndexes == (std::vector<uint32_t>{0, 1, 2, 3, 4, 5}));
    CHECK_NEAR(d.lapElapsed[5], 97.0, 1e-9);
    CHECK(d.records == 628);
    CHECK(d.startTime == original.startTime);
    CHECK(d.lastRecordTs == original.startTime + 2038);
    CHECK_NEAR(d.lastRecordDist, d.distance, 0.005);
    CHECK(d.maxTs <= original.startTime + 2038);                      // nothing after the new end
    CHECK(d.timerEvents.size() == 2);
    CHECK(d.timerEvents.back().first == original.startTime + 2038);   // the stop event at the new end
    CHECK(d.timerEvents.back().second == original.timerEvents.back().second);
    CHECK(d.deviceInfoTs.size() == 14);
    CHECK(d.deviceInfoTs.back() == original.startTime + 2038);        // the last device_info block fits
    CHECK(d.deviceInfoTs[0] == original.startTime);                   // the first block untouched
    CHECK(d.messages < original.messages);
    CHECK(fs::file_size(tmp) == st.bytesNew);

    // The result can itself be shortened again (a second pass).
    {
        ActivityShortener again(tmp);
        CHECK_NEAR(again.info().duration, 2038.0, 1e-9);
        ShortenStats st2 = again.run({std::nullopt, 1000.0});
        CHECK_NEAR(st2.elapsed, 1000.0, 1e-9);
    }

    // ---- Cut the beginning: 5:00 ----
    st = shortener.run({300.0, std::nullopt}, tmp);
    d = decodeFile(tmp);
    CHECK(d.ok);
    CHECK_NEAR(d.elapsed, 2100.756 - 300.0, 0.0005);
    CHECK(d.startTime == original.startTime + 300);
    CHECK(d.firstRecordTs >= original.startTime + 300);
    CHECK(d.firstRecordTs <= original.startTime + 305);
    CHECK(d.firstRecordDist < 30.0);                                  // the distance restarts
    CHECK_NEAR(d.lastRecordDist, d.distance, 0.5);
    {
        double distAt300 = 0;
        for (const auto& smp : info.samples) if (smp.t <= 300.0) distAt300 = smp.distance;
        CHECK_NEAR(d.distance, 3073.4 - distAt300, 0.005);
    }
    CHECK(d.laps == 6);                                               // the first lap ended at 4:54
    CHECK(d.lapIndexes == (std::vector<uint32_t>{0, 1, 2, 3, 4, 5}));
    CHECK(d.timerEvents.front().first == original.startTime + 300);
    CHECK(d.deviceInfoTs.front() == original.startTime + 300);
    CHECK(d.lastRecordTs == original.lastRecordTs);                   // the end is not touched
    CHECK(d.deviceInfoTs.back() == original.deviceInfoTs.back());

    // ---- Both ----
    st = shortener.run({120.0, 2038.0}, tmp);
    d = decodeFile(tmp);
    CHECK(d.ok);
    CHECK_NEAR(d.elapsed, 1918.0, 1e-9);
    CHECK(d.startTime == original.startTime + 120);
    CHECK(d.lastRecordTs == original.startTime + 2038);
    CHECK(d.maxTs <= original.startTime + 2038);
    CHECK(d.laps == 6);
    CHECK_NEAR(d.lapElapsed[0], 294.101 - 120.0, 0.002);

    fs::remove(tmp);
}

int main(int argc, char* argv[]) {
    testTime();
    testMapperReaders();

    fs::path sample = argc > 1 ? fs::path(argv[1]) : fs::path("../tmp/2026-11-18-07-44-52.fit");

    if (fs::exists(sample)) {
        testActivity(sample);
    } else {
        std::cout << "SKIP activity tests: " << sample << " not found" << std::endl;
    }

    std::cout << g_checks << " checks, " << g_failures << " failed" << std::endl;
    std::cout << (g_failures == 0 ? "ALL PASSED" : "FAILED") << std::endl;
    return g_failures == 0 ? 0 : 1;
}
