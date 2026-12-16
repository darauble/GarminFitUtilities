// Wx-free tests for the Health Snapshot (sport 60) details: HealthSnapshotScanner,
// core::DetailsBuilder (garmin-shell F3, garmin-edit show activities --details) and the
// Pulse Ox / stress / respiration values of RecordDataScanner (the GUI graphs).
//
//   ./test-core-snapshot
//
// The FIT files are synthesized in a temporary directory (no user data), modelled on an
// Enduro 3 snapshot: 121 one-second records, the session summary fields, Pulse Ox
// invalid (255) for the first seconds while the sensor settles.

#include "DetailsBuilder.hpp"

#include "binary-mapper.hpp"
#include "health-snapshot-scanner.hpp"
#include "record-data-scanner.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

using namespace darauble;
namespace fs = std::filesystem;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond << std::endl; } } while (0)

#define CHECK_NEAR(a, b, eps) do { ++g_checks; double _a = (a), _b = (b); \
    if (!(std::fabs(_a - _b) <= (eps))) { ++g_failures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #a " = " << _a << ", expected " << _b << std::endl; } } while (0)

constexpr uint64_t T0 = 1766411799ULL;  // 2025-12-22 15:56:39 local (EET)
constexpr int N = 121;

// test-core-snapshot-fit.cpp (binary-writer.hpp and binary-mapper.hpp cannot share a file).
uint64_t hrAt(int i);
uint64_t stressAt(int i);
uint64_t respAt(int i);
void makeSnapshotFit(const fs::path& path, uint64_t sport);

static const core::DetailsSection* findSection(const core::ActivityDetails& d, const std::string& title) {
    for (const auto& s : d.sections) {
        if (s.title == title) return &s;
    }
    return nullptr;
}

static std::string rowValue(const core::DetailsSection* s, const std::string& label) {
    if (!s) return "<no section>";
    for (const auto& kv : s->rows) {
        if (kv.first == label) return kv.second;
    }
    return "<no row>";
}

// Silences the parsers' debug output.
struct Quiet {
    std::ostringstream sink;
    std::streambuf* out = std::cout.rdbuf(sink.rdbuf());
    std::streambuf* err = std::cerr.rdbuf(sink.rdbuf());
    ~Quiet() { std::cout.rdbuf(out); std::cerr.rdbuf(err); }
};

static void testStressLevels() {
    CHECK(StressLevelName(0) == "Rest");
    CHECK(StressLevelName(25) == "Rest");
    CHECK(StressLevelName(26) == "Low");
    CHECK(StressLevelName(50) == "Low");
    CHECK(StressLevelName(51) == "Medium");
    CHECK(StressLevelName(75) == "Medium");
    CHECK(StressLevelName(76) == "High");
    CHECK(StressLevelName(100) == "High");
    CHECK(StressLevelName(NAN).empty());
}

static void testScanner(const fs::path& fit) {
    HealthSnapshotData d;
    bool snapshot;
    {
        Quiet q;
        BinaryMapper mapper(fit);
        HealthSnapshotScanner scanner(mapper);
        scanner.scan();
        snapshot = scanner.isSnapshot();
        d = scanner.getData();
    }
    CHECK(snapshot);
    CHECK(d.startTime == static_cast<time_t>(T0));
    CHECK_NEAR(d.duration, 120.12, 1e-6);
    CHECK(d.samples.size() == static_cast<size_t>(N));
    CHECK_NEAR(d.samples.back().seconds, 120, 1e-9);

    // Session values win; the minimum heart rate and stress come from the records.
    CHECK_NEAR(d.heartRate.avg, 70, 1e-9);
    CHECK_NEAR(d.heartRate.max, 82, 1e-9);
    double minHr = 1e9, minStress = 1e9;
    for (int i = 0; i < N; i++) {
        minHr = std::min(minHr, static_cast<double>(hrAt(i)));
        minStress = std::min(minStress, static_cast<double>(stressAt(i)));
    }
    CHECK_NEAR(d.heartRate.min, minHr, 1e-9);
    CHECK_NEAR(d.stress.avg, 32, 1e-9);
    CHECK_NEAR(d.stress.max, 38, 1e-9);
    CHECK_NEAR(d.stress.min, minStress, 1e-9);
    CHECK_NEAR(d.spo2.avg, 100, 1e-9);
    CHECK_NEAR(d.spo2.min, 95, 1e-9);
    CHECK_NEAR(d.spo2.max, 100, 1e-9);
    CHECK_NEAR(d.respiration.avg, 16.75, 1e-9);
    CHECK_NEAR(d.respiration.min, 16, 1e-9);
    CHECK_NEAR(d.respiration.max, 17, 1e-9);
    CHECK_NEAR(d.rmssd, 46, 1e-9);
    CHECK_NEAR(d.sdrr, 75, 1e-9);

    // Series: Pulse Ox is NaN while invalid, the scales are applied.
    CHECK(std::isnan(d.samples[0].spo2));
    CHECK(std::isnan(d.samples[5].spo2));
    CHECK_NEAR(d.samples[6].spo2, 95, 1e-9);
    CHECK_NEAR(d.samples[60].stress, static_cast<double>(stressAt(60)), 1e-9);
    CHECK_NEAR(d.samples[60].respiration, static_cast<double>(respAt(60)), 1e-9);
    CHECK(d.hasSeries(&HealthSnapshotSample::spo2));
    CHECK(d.series(&HealthSnapshotSample::heartRate).size() == static_cast<size_t>(N));
}

static void testDetails(const fs::path& fit) {
    core::ActivityDetails det;
    bool ok;
    {
        Quiet q;
        ok = core::DetailsBuilder::Build(fit.string(), "Health Snapshot", det);
    }
    CHECK(ok);
    CHECK(det.header.find("Health Snapshot") != std::string::npos);
    CHECK(det.header.find("2:00 measurement") != std::string::npos);

    std::vector<std::string> titles;
    for (const auto& s : det.sections) titles.push_back(s.title);
    CHECK(titles == std::vector<std::string>({"Heart Rate", "HRV", "Pulse Ox", "Stress", "Respiration", "Devices"}));

    const auto* hr = findSection(det, "Heart Rate");
    CHECK(rowValue(hr, "Average:") == "70 bpm");
    CHECK(hr && hr->measure == "hr" && hr->series.size() == static_cast<size_t>(N));
    const auto* hrv = findSection(det, "HRV");
    CHECK(rowValue(hrv, "RMSSD:") == "46 ms");
    CHECK(rowValue(hrv, "SDRR:") == "75 ms");
    CHECK(hrv && hrv->series.empty());
    CHECK(rowValue(findSection(det, "Pulse Ox"), "Range:") == "95-100 %");
    CHECK(rowValue(findSection(det, "Stress"), "Average:") == "32 (Low)");
    CHECK(rowValue(findSection(det, "Respiration"), "Average:") == "16.8 brpm");
    CHECK(rowValue(findSection(det, "Respiration"), "Range:") == "16-17 brpm");

    std::string text = core::DetailsBuilder::FormatText(det);
    CHECK(text.find("== Pulse Ox ==") != std::string::npos);
    CHECK(text.find("RMSSD:") != std::string::npos);
    CHECK(text.find("Aerobic TE") == std::string::npos);
}

static void testNotSnapshot(const fs::path& fit) {
    bool snapshot;
    core::ActivityDetails det;
    bool ok;
    {
        Quiet q;
        BinaryMapper mapper(fit);
        HealthSnapshotScanner scanner(mapper);
        scanner.scan();
        snapshot = scanner.isSnapshot();
        ok = core::DetailsBuilder::Build(fit.string(), "Run", det);
    }
    CHECK(!snapshot);
    CHECK(ok);
    std::vector<std::string> titles;
    for (const auto& s : det.sections) titles.push_back(s.title);
    CHECK(titles == std::vector<std::string>({"Activity", "Training Details", "Other Metrics", "Devices"}));
    // Respiration from enhanced_avg_respiration_rate (uint16, scale 100): 16.75 -> 17.
    CHECK(rowValue(findSection(det, "Training Details"), "Avg Respiration:") == "17 brpm");
}

static void testRecordPoints(const fs::path& fit) {
    TimeSeriesData data;
    {
        Quiet q;
        BinaryMapper mapper(fit);
        RecordDataScanner scanner(mapper);
        scanner.scan();
        data = scanner.getData();
    }
    CHECK(data.points.size() == static_cast<size_t>(N));
    if (data.points.size() == static_cast<size_t>(N)) {
        CHECK(std::isnan(data.points[0].spo2));
        CHECK_NEAR(data.points[10].spo2, 100, 1e-9);
        CHECK_NEAR(data.points[30].stress, static_cast<double>(stressAt(30)), 1e-9);
        CHECK_NEAR(data.points[30].respiration, static_cast<double>(respAt(30)), 1e-9);
        CHECK(data.points[30].heartRate == hrAt(30));
    }
}

int main() {
    fs::path dir = fs::temp_directory_path() / ("test-core-snapshot-" + std::to_string(::getpid()));
    fs::create_directories(dir);

    const fs::path snap = dir / "snapshot.fit";
    const fs::path snap7z = dir / "snapshot2.fit.7z";
    const fs::path run = dir / "run.fit";
    makeSnapshotFit(snap, 60);
    makeSnapshotFit(snap7z, 60);
    makeSnapshotFit(run, 1);

    testStressLevels();
    testScanner(snap);
    testScanner(snap7z);
    testDetails(snap);
    testDetails(snap7z);
    testNotSnapshot(run);
    testRecordPoints(snap);

    fs::remove_all(dir);

    if (g_failures) {
        std::cerr << "test-core-snapshot: " << g_failures << " of " << g_checks << " checks FAILED" << std::endl;
        return 1;
    }
    std::cout << "test-core-snapshot: ALL PASSED (" << g_checks << " checks)" << std::endl;
    return 0;
}
