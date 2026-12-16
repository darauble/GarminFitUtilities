// Tests for the Garmin Connect Personal API download (src/connect) and the
// shared FIT naming in core (src/core/FitNaming).
//
// No network: the API client runs against a scripted mock IHttpClient. FIT files
// are synthesized with the project's FIT writer; ZIPs are built with libzip.
// Everything happens below a fresh directory in the OS temp dir.
//
// Run: ./test-connect   (prints "ALL PASSED")

#include "FitArchive.hpp"
#include "DownloadPlanner.hpp"
#include "DownloadSession.hpp"
#include "HttpClient.hpp"
#include "PersonalApiClient.hpp"
#include "ZipExtract.hpp"

#include "FitNaming.hpp"
#include "MetadataCache.hpp"

#include "binary-builder.hpp"
#include "binary-writer.hpp"

#include <zip.h>

#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace darauble;
using namespace darauble::connect;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            std::cerr << "FAIL: " << #cond << " (line " << __LINE__ << ")\n";  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

#define CHECK_EQ(a, b)                                                         \
    do {                                                                       \
        ++g_checks;                                                            \
        auto _va = (a);                                                        \
        auto _vb = (b);                                                        \
        if (!(_va == _vb)) {                                                   \
            std::cerr << "FAIL: " << #a << " == " << #b << " -> [" << _va      \
                      << "] != [" << _vb << "] (line " << __LINE__ << ")\n";   \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

// ---------------------------------------------------------------- helpers

static fs::path g_root;

static fs::path freshDir(const std::string& name) {
    fs::path p = g_root / name;
    fs::remove_all(p);
    fs::create_directories(p);
    return p;
}

static std::string readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static void writeAll(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}

// Unix time for a UTC date (tests run with TZ=UTC).
static std::time_t utc(int y, int mo, int d, int h, int mi, int s) {
    std::tm tm{};
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
    tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s;
    return timegm(&tm);
}

// Minimal activity FIT: file_id + session + activity. `calories` varies the
// content (and so the CRC) without changing time_created.
class TinyActivity : public BinaryBuilder {
public:
    TinyActivity(BinaryWriter& w, std::time_t created, int calories, int fileType)
        : BinaryBuilder(w), m_created(created), m_cal(calories), m_type(fileType) {}
    void createMessages() override {
        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("product", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("serial_number", FIT_BASE_TYPE_UINT32Z)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
        definitionMessage("session", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("total_calories", FIT_BASE_TYPE_UINT16);
        definitionMessage("activity", 2)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("num_sessions", FIT_BASE_TYPE_UINT16);

        const uint64_t t0 = static_cast<uint64_t>(m_created);
        newDataMessage("file_id")
            .setField("type", static_cast<uint64_t>(m_type))
            .setField("manufacturer", static_cast<uint64_t>(1))
            .setField("product", static_cast<uint64_t>(4575))
            .setField("serial_number", static_cast<uint64_t>(12345))
            .setField("time_created", t0);
        newDataMessage("session")
            .setField("timestamp", t0 + 600)
            .setField("start_time", t0)
            .setField("total_elapsed_time", static_cast<uint64_t>(600000))
            .setField("total_timer_time", static_cast<uint64_t>(600000))
            .setField("total_distance", static_cast<uint64_t>(200000))
            .setField("sport", static_cast<uint64_t>(1))
            .setField("sub_sport", static_cast<uint64_t>(0))
            .setField("total_calories", static_cast<uint64_t>(m_cal));
        newDataMessage("activity")
            .setField("timestamp", t0 + 600)
            .setField("total_timer_time", static_cast<uint64_t>(600000))
            .setField("num_sessions", static_cast<uint64_t>(1));
    }
private:
    std::time_t m_created;
    int m_cal;
    int m_type;
};

// Writes a tiny FIT to `path`, silencing the writer's debug output.
static void makeFit(const fs::path& path, std::time_t created, int calories = 100,
                    int fileType = 4) {
    std::streambuf* saved = std::cout.rdbuf();
    std::ostringstream sink;
    std::cout.rdbuf(sink.rdbuf());
    {
        BinaryWriter w;
        TinyActivity b(w, created, calories, fileType);
        b.build();
        w.save(path);
    }
    std::cout.rdbuf(saved);
}

static std::string fitBytes(std::time_t created, int calories = 100, int fileType = 4) {
    fs::path tmp = g_root / "fitbytes.tmp";
    makeFit(tmp, created, calories, fileType);
    std::string s = readAll(tmp);
    fs::remove(tmp);
    return s;
}

// In-memory ZIP with the given entries.
static std::string makeZip(const std::vector<std::pair<std::string, std::string>>& entries) {
    fs::path zp = g_root / "tmp.zip";
    fs::remove(zp);
    int err = 0;
    zip_t* z = zip_open(zp.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    std::vector<std::string> keep;  // buffers must outlive zip_close
    keep.reserve(entries.size());
    for (const auto& [name, data] : entries) {
        keep.push_back(data);
        zip_source_t* src = zip_source_buffer(z, keep.back().data(), keep.back().size(), 0);
        zip_file_add(z, name.c_str(), src, ZIP_FL_OVERWRITE);
    }
    zip_close(z);
    std::string s = readAll(zp);
    fs::remove(zp);
    return s;
}

// Snapshot of a directory: name -> (size, content hash-ish = whole content).
static std::map<std::string, std::string> snapshot(const fs::path& dir) {
    std::map<std::string, std::string> m;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.is_regular_file()) m[e.path().filename().string()] = readAll(e.path());
    }
    return m;
}

// ---------------------------------------------------------------- mock HTTP

struct MockHttp : IHttpClient {
    struct Call { std::string method, url; HttpHeaders headers; };
    std::vector<Call> calls;
    // Responders are tried in order; the first whose prefix matches the URL
    // path (after the base URL) and that still has responses wins.
    std::map<std::string, std::deque<HttpResponse>> scripted;
    std::function<HttpResponse(const std::string&)> fallback;

    static std::string pathOf(const std::string& url) {
        auto p = url.find("://");
        p = url.find('/', p == std::string::npos ? 0 : p + 3);
        return p == std::string::npos ? "/" : url.substr(p);
    }
    HttpResponse respond(const std::string& url) {
        std::string path = pathOf(url);
        std::string best;
        for (auto& [prefix, q] : scripted) {
            if (!q.empty() && path.rfind(prefix, 0) == 0 && prefix.size() > best.size()) best = prefix;
        }
        if (!best.empty()) {
            HttpResponse r = scripted[best].front();
            if (scripted[best].size() > 1) scripted[best].pop_front();  // last one repeats
            return r;
        }
        if (fallback) return fallback(path);
        HttpResponse r; r.status = 404; r.body = "not scripted"; return r;
    }
    HttpResponse Get(const std::string& url, const HttpHeaders& h) override {
        calls.push_back({"GET", url, h});
        return respond(url);
    }
    HttpResponse Post(const std::string& url, const HttpHeaders& h, const std::string&) override {
        calls.push_back({"POST", url, h});
        return respond(url);
    }
    int count(const std::string& method, const std::string& pathPrefix) const {
        int n = 0;
        for (const auto& c : calls) {
            if (c.method == method && pathOf(c.url).rfind(pathPrefix, 0) == 0) ++n;
        }
        return n;
    }
};

static HttpResponse ok(const std::string& body, const std::string& ct = "application/json") {
    HttpResponse r; r.status = 200; r.body = body; r.contentType = ct; return r;
}
static HttpResponse status(long s, const std::string& body = "") {
    HttpResponse r; r.status = s; r.body = body; return r;
}

static const char* kTokenPath = "/personalapitoken-service/personal-api/personal-api-key/token";
static const char* kListPath = "/activitylist-service/activities/search/activities";
static const char* kDownloadPath = "/download-service/files/activity/";
static const std::string kKey = "SECRET-API-KEY-1234567890";
static const std::string kToken = "eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiJ4In0.c2ln";

static std::string activityJson(int64_t id, const std::string& name, const std::string& startLocal,
                                bool manual = false) {
    std::ostringstream o;
    o << "{\"activityId\":" << id << ",\"activityName\":\"" << name << "\","
      << "\"startTimeLocal\":\"" << startLocal << "\",\"startTimeGMT\":\"" << startLocal << "\","
      << "\"activityType\":{\"typeKey\":\"running\"},\"manualActivity\":" << (manual ? "true" : "false")
      << ",\"isParent\":false}";
    return o.str();
}

static std::string listJson(const std::vector<std::string>& items) {
    std::string s = "[";
    for (size_t i = 0; i < items.size(); ++i) { if (i) s += ","; s += items[i]; }
    return s + "]";
}

static std::string queryParam(const std::string& url, const std::string& name) {
    auto q = url.find('?');
    if (q == std::string::npos) return "";
    std::string qs = url.substr(q + 1);
    std::istringstream in(qs);
    std::string kv;
    while (std::getline(in, kv, '&')) {
        auto eq = kv.find('=');
        if (kv.substr(0, eq) == name) return eq == std::string::npos ? "" : kv.substr(eq + 1);
    }
    return "";
}

static bool hasHeader(const HttpHeaders& h, const std::string& line) {
    for (const auto& x : h) if (x == line) return true;
    return false;
}

// ---------------------------------------------------------------- tests

static void test_naming() {
    std::time_t t = utc(2026, 11, 4, 6, 11, 24);
    CHECK_EQ(core::DateBaseName(t), std::string("2026-11-04-06-11-24"));
    CHECK_EQ(core::DateFileName(t), std::string("2026-11-04-06-11-24.fit"));
    CHECK_EQ(core::DateFileName(t, 1), std::string("2026-11-04-06-11-24-01.fit"));
    CHECK_EQ(core::DateFileName(t, 12), std::string("2026-11-04-06-11-24-12.fit"));

    fs::path d = freshDir("naming");
    makeFit(d / "x.fit", t);
    auto id = core::ReadFitFileId((d / "x.fit").string());
    CHECK(id.found);
    CHECK_EQ(int(id.type), 4);
    CHECK_EQ(id.created, t);

    writeAll(d / "garbage.fit", "not a fit file at all");
    CHECK(!core::ReadFitFileId((d / "garbage.fit").string()).found);
    CHECK(!core::ReadFitFileId((d / "missing.fit").string()).found);
}

static void test_rename_to_date() {
    fs::path d = freshDir("rename");
    std::time_t t = utc(2026, 10, 1, 7, 0, 5);
    makeFit(d / "ABC123.fit", t);
    writeAll(d / "ABC123.meta", "name=x\n");
    auto r = core::RenameFitToDate((d / "ABC123.fit").string());
    CHECK(r.status == core::RenameStatus::Renamed);
    CHECK(fs::exists(d / "2026-10-01-07-00-05.fit"));
    CHECK(fs::exists(d / "2026-10-01-07-00-05.meta"));
    CHECK(!fs::exists(d / "ABC123.fit"));
    CHECK(!fs::exists(d / "ABC123.meta"));

    // Already named.
    r = core::RenameFitToDate((d / "2026-10-01-07-00-05.fit").string());
    CHECK(r.status == core::RenameStatus::AlreadyNamed);

    // Target exists (different file, same timestamp) -> never overwritten.
    makeFit(d / "DUP.fit", t, 222);
    std::string before = readAll(d / "2026-10-01-07-00-05.fit");
    r = core::RenameFitToDate((d / "DUP.fit").string());
    CHECK(r.status == core::RenameStatus::TargetExists);
    CHECK(fs::exists(d / "DUP.fit"));
    CHECK_EQ(readAll(d / "2026-10-01-07-00-05.fit"), before);

    // Not an activity.
    makeFit(d / "SETTINGS.fit", t + 1, 100, 2);
    r = core::RenameFitToDate((d / "SETTINGS.fit").string());
    CHECK(r.status == core::RenameStatus::NotActivity);
    CHECK(fs::exists(d / "SETTINGS.fit"));

    // No file id.
    writeAll(d / "BAD.fit", "xx");
    CHECK(core::RenameFitToDate((d / "BAD.fit").string()).status == core::RenameStatus::NoFileId);
}

static void test_zip_extract() {
    std::string fit = fitBytes(utc(2026, 11, 1, 8, 0, 0));
    std::string zip = makeZip({{"25061242867_ACTIVITY.fit", fit}});
    std::string out, name, err;
    CHECK(ExtractFitFromZip(zip, out, name, err));
    CHECK_EQ(name, std::string("25061242867_ACTIVITY.fit"));
    CHECK(out == fit);

    // Upper-case extension, not first entry.
    zip = makeZip({{"readme.txt", "hi"}, {"X.FIT", fit}});
    CHECK(ExtractFitFromZip(zip, out, name, err));
    CHECK_EQ(name, std::string("X.FIT"));

    // No FIT inside -> error names the entries.
    zip = makeZip({{"track.gpx", "<gpx/>"}});
    CHECK(!ExtractFitFromZip(zip, out, name, err));
    CHECK(err.find("track.gpx") != std::string::npos);

    // Not a ZIP at all.
    CHECK(!ExtractFitFromZip("definitely not a zip", out, name, err));
    CHECK(!err.empty());
}

static void test_planner() {
    fs::path d = freshDir("planner");
    std::time_t a = utc(2026, 11, 2, 6, 0, 0), b = utc(2026, 11, 9, 18, 30, 0);
    makeFit(d / "2026-11-02-06-00-00.fit", a);
    makeFit(d / "renamed-by-hand.fit", b);       // any name counts
    makeFit(d / "upper.FIT", a - 86400 * 5);
    writeAll(d / "notes.txt", "x");
    writeAll(d / "broken.fit", "zz");             // unreadable -> ignored
    makeFit(d / ".hidden.fit", b + 1000);         // hidden/partial -> ignored
    fs::create_directories(d / "sub");
    makeFit(d / "sub" / "deeper.fit", b + 99999); // one level only

    auto locals = ScanLocalFits(d.string());
    CHECK_EQ(locals.size(), size_t(3));
    CHECK_EQ(NewestCreated(locals), b);
    CHECK_EQ(NewestCreated({}), std::time_t(0));

    const LocalFit* la = nullptr;
    for (const auto& l : locals) if (l.created == a) la = &l;
    CHECK(la != nullptr);
    if (la) {
        CHECK_EQ(la->size, uintmax_t(fs::file_size(d / "2026-11-02-06-00-00.fit")));
        CHECK_EQ(la->crc, core::MetadataCache::GetFitChecksum((d / "2026-11-02-06-00-00.fit").string()));

        auto c = Classify(a, la->size, la->crc, locals);
        CHECK(c.match == Match::Identical);
        CHECK_EQ(fs::path(c.identicalPath).filename().string(), std::string("2026-11-02-06-00-00.fit"));

        c = Classify(a, la->size, uint16_t(la->crc ^ 0x5555), locals);
        CHECK(c.match == Match::Conflict);
        CHECK_EQ(c.conflicting.size(), size_t(1));

        c = Classify(a, la->size + 1, la->crc, locals);
        CHECK(c.match == Match::Conflict);

        CHECK(Classify(a + 1, la->size, la->crc, locals).match == Match::New);
    }

    // Free names: base taken by .fit; -01 taken by a lone .meta; -02 reserved.
    CHECK_EQ(NextFreeName(d.string(), a), std::string("2026-11-02-06-00-00-01.fit"));
    writeAll(d / "2026-11-02-06-00-00-01.meta", "name=orphan\n");
    CHECK_EQ(NextFreeName(d.string(), a, {"2026-11-02-06-00-00-02.fit"}),
             std::string("2026-11-02-06-00-00-03.fit"));
    CHECK_EQ(NextFreeName(d.string(), utc(2026, 11, 3, 0, 0, 0)), std::string("2026-11-03-00-00-00.fit"));

    // Compressed files (*.fit.7z) count like plain ones: the content size and CRC are
    // compared, and a name is taken when only its .fit.7z exists.
    fs::path dz = freshDir("planner-7z");
    std::time_t c = utc(2026, 11, 20, 7, 0, 0);
    makeFit(dz / "2026-11-20-07-00-00.fit", c, 321);
    const std::string plain = readAll(dz / "2026-11-20-07-00-00.fit");
    CHECK(core::CompressFitFile(dz / "2026-11-20-07-00-00.fit").ok);
    auto zlocals = ScanLocalFits(dz.string());
    CHECK_EQ(zlocals.size(), size_t(1));
    if (!zlocals.empty()) {
        CHECK_EQ(zlocals[0].size, uintmax_t(plain.size()));
        auto zc = Classify(c, plain.size(),
                           uint16_t(uint8_t(plain[plain.size() - 2]) | (uint8_t(plain[plain.size() - 1]) << 8)),
                           zlocals);
        CHECK(zc.match == Match::Identical);
    }
    CHECK_EQ(NextFreeName(dz.string(), c), std::string("2026-11-20-07-00-00-01.fit"));
}

static void test_date_range() {
    auto r = ComputeDateRange(2026, 11, DownloadMode::FullMonth, 0);
    CHECK_EQ(r.first, std::string("2026-11-01"));
    CHECK_EQ(r.second, std::string("2026-11-30"));
    r = ComputeDateRange(2028, 2, DownloadMode::FullMonth, 0);   // leap year
    CHECK_EQ(r.second, std::string("2028-02-29"));
    r = ComputeDateRange(2026, 12, DownloadMode::FullMonth, 0);
    CHECK_EQ(r.second, std::string("2026-12-31"));

    // OnlyNewer: starts on the newest local file's (local) date.
    r = ComputeDateRange(2026, 11, DownloadMode::OnlyNewer, utc(2026, 11, 9, 18, 30, 0));
    CHECK_EQ(r.first, std::string("2026-11-09"));
    CHECK_EQ(r.second, std::string("2026-11-30"));
    // Newest local before the month -> whole month.
    r = ComputeDateRange(2026, 11, DownloadMode::OnlyNewer, utc(2026, 10, 30, 1, 0, 0));
    CHECK_EQ(r.first, std::string("2026-11-01"));
    // Empty dir -> whole month.
    r = ComputeDateRange(2026, 11, DownloadMode::OnlyNewer, 0);
    CHECK_EQ(r.first, std::string("2026-11-01"));
    // Newest local after the month -> nothing to do.
    r = ComputeDateRange(2026, 10, DownloadMode::OnlyNewer, utc(2026, 11, 2, 0, 0, 0));
    CHECK(r.first.empty() && r.second.empty());
    // FullMonth ignores newestLocal.
    r = ComputeDateRange(2026, 10, DownloadMode::FullMonth, utc(2026, 11, 2, 0, 0, 0));
    CHECK_EQ(r.first, std::string("2026-10-01"));
}

static void test_api_client() {
    // Token exchange: ApiKey header, raw text token (whitespace trimmed).
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok(kToken + "\n", "text/plain")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::string err;
        CHECK(api.Authenticate(err));
        CHECK(api.IsAuthenticated());
        CHECK_EQ(http.calls.size(), size_t(1));
        CHECK_EQ(http.calls[0].method, std::string("POST"));
        CHECK(hasHeader(http.calls[0].headers, "Authorization: ApiKey " + kKey));
    }
    // JSON token form is accepted too.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok("{\"access_token\":\"" + kToken + "\",\"expires_in\":86400}")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::string err;
        CHECK(api.Authenticate(err));
        http.scripted[kListPath] = {ok("[]")};
        std::vector<RemoteActivity> acts;
        CHECK(api.ListActivities("2026-11-01", "2026-11-30", acts, err));
        CHECK(hasHeader(http.calls.back().headers, "Authorization: Bearer " + kToken));
    }
    // Bad key: 401 on token -> readable error, key not leaked.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {status(401, "invalid key " + kKey)};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::string err;
        CHECK(!api.Authenticate(err));
        CHECK(err.find("401") != std::string::npos);
        CHECK(err.find(kKey) == std::string::npos);
    }
    // Transport failure.
    {
        MockHttp http;
        HttpResponse r; r.status = 0; r.error = "Could not resolve host";
        http.scripted[kTokenPath] = {r};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::string err;
        CHECK(!api.Authenticate(err));
        CHECK(err.find("Could not resolve host") != std::string::npos);
    }
    // Pagination: 99 + 3 activities -> two pages; date params passed through.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok(kToken, "text/plain")};
        std::vector<std::string> page1, page2;
        for (int i = 0; i < 99; ++i) page1.push_back(activityJson(1000 + i, "A" + std::to_string(i), "2026-11-01 06:00:00"));
        for (int i = 0; i < 3; ++i) page2.push_back(activityJson(2000 + i, "B" + std::to_string(i), "2026-11-02 06:00:00"));
        http.fallback = [&](const std::string& path) -> HttpResponse {
            if (path.rfind(kListPath, 0) == 0) {
                std::string start = queryParam(path, "start");
                return ok(start == "0" ? listJson(page1) : (start == "99" ? listJson(page2) : "[]"));
            }
            return status(404);
        };
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::vector<RemoteActivity> acts;
        std::string err;
        CHECK(api.ListActivities("2026-11-01", "2026-11-30", acts, err));
        CHECK_EQ(acts.size(), size_t(102));
        CHECK_EQ(http.count("GET", kListPath), 2);
        CHECK_EQ(http.count("POST", kTokenPath), 1);  // authenticates lazily, once
        const auto& c = http.calls[1];
        CHECK_EQ(queryParam(c.url, "startDate"), std::string("2026-11-01"));
        CHECK_EQ(queryParam(c.url, "endDate"), std::string("2026-11-30"));
        CHECK_EQ(queryParam(c.url, "limit"), std::string("99"));
        CHECK(acts.size() > 101 && acts[101].id == 2002);
        CHECK_EQ(acts[0].name, std::string("A0"));
        CHECK_EQ(acts[0].startTimeLocal, std::string("2026-11-01 06:00:00"));
    }
    // Parsing: UTF-8 names, manual flag, missing fields tolerated.
    {
        std::vector<RemoteActivity> acts;
        std::string err;
        CHECK(PersonalApiClient::ParseActivityList(
            "[{\"activityId\":25061242867,\"activityName\":\"J\\u0117ga \xF0\x9F\x96\xBC\","
            "\"startTimeLocal\":\"2026-11-13 05:45:43\",\"manualActivity\":true}]", acts, err));
        CHECK_EQ(acts.size(), size_t(1));
        CHECK_EQ(acts[0].id, int64_t(25061242867));
        CHECK_EQ(acts[0].name, std::string("J\xC4\x97ga \xF0\x9F\x96\xBC"));
        CHECK(acts[0].manual);
        CHECK(!PersonalApiClient::ParseActivityList("{oops", acts, err));
        CHECK(!PersonalApiClient::ParseActivityList("{\"error\":1}", acts, err));
    }
    // 401 on a data call -> re-authenticate once and retry.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok(kToken, "text/plain")};
        http.scripted[kListPath] = {status(401), ok("[]")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::vector<RemoteActivity> acts;
        std::string err;
        CHECK(api.ListActivities("2026-11-01", "2026-11-30", acts, err));
        CHECK_EQ(http.count("POST", kTokenPath), 2);
        CHECK_EQ(http.count("GET", kListPath), 2);
    }
    // 429 -> waits Retry-After (capped) and retries once; persistent 429 -> error.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok(kToken, "text/plain")};
        HttpResponse r429 = status(429); r429.retryAfterSeconds = 7;
        http.scripted[kListPath] = {r429, ok("[]")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::vector<int> slept;
        api.SetSleepFunction([&](int ms) { slept.push_back(ms); });
        std::vector<RemoteActivity> acts;
        std::string err;
        CHECK(api.ListActivities("2026-11-01", "2026-11-30", acts, err));
        CHECK(!slept.empty() && slept.back() == 7000);

        http.scripted[kListPath] = {r429};
        slept.clear();
        CHECK(!api.ListActivities("2026-11-01", "2026-11-30", acts, err));
        CHECK(err.find("429") != std::string::npos);
        CHECK(err.find("rate") != std::string::npos || err.find("Too many") != std::string::npos);
    }
    // Download: bytes returned as-is; 404 -> error with id.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {ok(kToken, "text/plain")};
        http.scripted[std::string(kDownloadPath) + "42"] = {ok("ZIPDATA", "application/x-zip-compressed")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        std::string bytes, err;
        CHECK(api.DownloadOriginal(42, bytes, err));
        CHECK_EQ(bytes, std::string("ZIPDATA"));
        CHECK(!api.DownloadOriginal(43, bytes, err));
        CHECK(err.find("404") != std::string::npos);
        CHECK(err.find(kToken) == std::string::npos);
    }
}

// Scripted "Garmin": activities with FIT payloads served as ZIPs.
struct FakeGarmin {
    MockHttp http;
    std::vector<std::string> items;
    std::map<int64_t, std::string> zips;
    void add(int64_t id, const std::string& name, std::time_t created, int cal = 100,
             bool manual = false) {
        char buf[32];
        std::tm tm = *std::localtime(&created);
        std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
        items.push_back(activityJson(id, name, buf, manual));
        if (!manual) zips[id] = makeZip({{std::to_string(id) + "_ACTIVITY.fit", fitBytes(created, cal)}});
    }
    void addRaw(int64_t id, const std::string& name, const std::string& zip) {
        items.push_back(activityJson(id, name, "2026-11-20 10:00:00"));
        zips[id] = zip;
    }
    FakeGarmin() {
        http.scripted[kTokenPath] = {ok(kToken, "text/plain")};
        http.fallback = [this](const std::string& path) -> HttpResponse {
            if (path.rfind(kListPath, 0) == 0) {
                return ok(queryParam(path, "start") == "0" ? listJson(items) : "[]");
            }
            if (path.rfind(kDownloadPath, 0) == 0) {
                int64_t id = std::stoll(path.substr(std::string(kDownloadPath).size()));
                auto it = zips.find(id);
                if (it == zips.end()) return status(404, "no such activity");
                return ok(it->second, "application/x-zip-compressed");
            }
            return status(404);
        };
    }
};

static void test_session_full_month() {
    fs::path d = freshDir("session-full");
    fs::path tmpRoot = freshDir("session-full-tmp");
    std::time_t tSame = utc(2026, 11, 4, 6, 11, 24);
    std::time_t tConf = utc(2026, 11, 5, 7, 0, 0);
    std::time_t tNew = utc(2026, 11, 6, 8, 0, 0);
    std::time_t tTaken = utc(2026, 11, 7, 9, 0, 0);

    // Local state.
    makeFit(d / "2026-11-04-06-11-24.fit", tSame, 100);
    writeAll(d / "2026-11-04-06-11-24.meta", "# user meta\nname=My own name\n");
    makeFit(d / "2026-11-05-07-00-00.fit", tConf, 100);   // local edit -> differs
    writeAll(d / "2026-11-05-07-00-00.meta", "name=Local conflict\nflags=race\n");
    writeAll(d / "2026-11-07-09-00-00.meta", "name=orphan sidecar\n");  // name taken
    auto before = snapshot(d);

    FakeGarmin g;
    g.add(1, "Same", tSame, 100);
    g.add(2, "Conflicting", tConf, 999);
    g.add(3, "Brand new \xC4\x97", tNew, 100);
    g.add(4, "Taken name", tTaken, 100);
    g.add(5, "Manual entry", tNew + 3600, 0, /*manual=*/true);
    g.addRaw(6, "GPX upload", makeZip({{"6.gpx", "<gpx/>"}}));
    g.add(7, "Gone", tNew + 7200);
    g.zips.erase(7);  // 404 on download

    PersonalApiClient api(g.http, kKey, "https://example.test");
    api.SetRequestDelayMs(0);
    DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());

    std::string err;
    int progressCalls = 0;
    CHECK(s.Prepare([&](const std::string&, int, int) { ++progressCalls; return true; }, err));
    CHECK(progressCalls > 0);
    CHECK_EQ(s.StartDate(), std::string("2026-11-01"));
    CHECK_EQ(s.EndDate(), std::string("2026-11-30"));
    CHECK(fs::path(s.TempDir()).parent_path() == tmpRoot);

    // Prepare never touches the target directory.
    CHECK(snapshot(d) == before);
    CHECK_EQ(g.http.count("GET", kDownloadPath), 6);  // manual entry not requested

    std::map<int64_t, ItemState> st;
    for (const auto& it : s.Items()) st[it.remote.id] = it.state;
    CHECK(st[1] == ItemState::Identical);
    CHECK(st[2] == ItemState::Conflict);
    CHECK(st[3] == ItemState::New);
    CHECK(st[4] == ItemState::New);
    CHECK(st[5] == ItemState::SkippedNoFile);
    CHECK(st[6] == ItemState::SkippedNoFile);
    CHECK(st[7] == ItemState::Error);
    CHECK_EQ(s.Conflicts().size(), size_t(1));

    // Default conflict choice is the safe one.
    CHECK(s.Conflicts()[0]->choice == ConflictChoice::KeepExisting);

    s.Commit(nullptr);

    // Existing files untouched (conflict kept), new ones added.
    for (const auto& [name, content] : before) {
        CHECK(fs::exists(d / name));
        CHECK(readAll(d / name) == content);
    }
    CHECK(fs::exists(d / "2026-11-06-08-00-00.fit"));
    CHECK(fs::exists(d / "2026-11-06-08-00-00.meta"));
    // Orphan .meta occupies the base name -> suffix.
    CHECK(fs::exists(d / "2026-11-07-09-00-00-01.fit"));
    CHECK(fs::exists(d / "2026-11-07-09-00-00-01.meta"));
    CHECK_EQ(readAll(d / "2026-11-07-09-00-00.meta"), std::string("name=orphan sidecar\n"));

    // .meta: Garmin name, valid checksum.
    auto meta = core::MetadataCache::ReadMetaValues((d / "2026-11-06-08-00-00.fit").string());
    CHECK_EQ(meta["name"], std::string("Brand new \xC4\x97"));
    CHECK(core::MetadataCache::IsCacheValid((d / "2026-11-06-08-00-00.fit").string()));

    // Nothing left behind: no .part files, temp dir removed by destructor later.
    for (const auto& e : fs::directory_iterator(d)) {
        CHECK(e.path().filename().string()[0] != '.');
    }

    std::string sum = s.Summary();
    CHECK(sum.find("Gone") != std::string::npos);        // errors reported by name
    CHECK(sum.find("404") != std::string::npos);
    CHECK(sum.find("GPX upload") != std::string::npos);
    CHECK(sum.find(kKey) == std::string::npos);
    CHECK(sum.find(kToken) == std::string::npos);
}

static void test_session_temp_cleanup() {
    fs::path d = freshDir("session-clean");
    fs::path tmpRoot = freshDir("session-clean-tmp");
    std::string tempDir;
    {
        FakeGarmin g;
        g.add(1, "One", utc(2026, 11, 6, 8, 0, 0));
        PersonalApiClient api(g.http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
        std::string err;
        CHECK(s.Prepare(nullptr, err));
        tempDir = s.TempDir();
        CHECK(fs::exists(tempDir));
        // No commit: dropping the session must leave the target untouched.
    }
    CHECK(!fs::exists(tempDir));
    CHECK(fs::is_empty(d));
}

static void test_session_conflict_choices() {
    std::time_t t1 = utc(2026, 11, 10, 6, 0, 0), t2 = utc(2026, 11, 11, 6, 0, 0);
    fs::path d = freshDir("session-choices");
    fs::path tmpRoot = freshDir("session-choices-tmp");
    makeFit(d / "2026-11-10-06-00-00.fit", t1, 100);
    writeAll(d / "2026-11-10-06-00-00.meta", "name=Old\nflags=race|favorite\n");
    makeFit(d / "hand-named.fit", t2, 100);
    writeAll(d / "hand-named.meta", "name=Hand\n");
    std::string oldHand = readAll(d / "hand-named.fit");

    FakeGarmin g;
    g.add(1, "Replaced from Connect", t1, 555);
    g.add(2, "Duplicate from Connect", t2, 777);
    PersonalApiClient api(g.http, kKey, "https://example.test");
    api.SetRequestDelayMs(0);
    DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
    std::string err;
    CHECK(s.Prepare(nullptr, err));
    CHECK_EQ(s.Conflicts().size(), size_t(2));
    for (auto* c : s.Conflicts()) {
        c->choice = c->remote.id == 1 ? ConflictChoice::ReplaceExisting : ConflictChoice::AddDuplicate;
    }
    s.Commit(nullptr);

    // Replace: FIT replaced in place, .meta rewritten with Garmin name, flags kept.
    std::string downloaded1 = fitBytes(t1, 555);
    CHECK(readAll(d / "2026-11-10-06-00-00.fit") == downloaded1);
    auto m1 = core::MetadataCache::ReadMetaValues((d / "2026-11-10-06-00-00.fit").string());
    CHECK_EQ(m1["name"], std::string("Replaced from Connect"));
    CHECK_EQ(m1["flags"], std::string("race|favorite"));
    CHECK(core::MetadataCache::IsCacheValid((d / "2026-11-10-06-00-00.fit").string()));

    // Duplicate: the hand-named original stays, the download gets the date name
    // (free here), i.e. "-XX" only when the date name is taken.
    CHECK(readAll(d / "hand-named.fit") == oldHand);
    CHECK_EQ(readAll(d / "hand-named.meta"), std::string("name=Hand\n"));
    CHECK(fs::exists(d / "2026-11-11-06-00-00.fit"));
    auto m2 = core::MetadataCache::ReadMetaValues((d / "2026-11-11-06-00-00.fit").string());
    CHECK_EQ(m2["name"], std::string("Duplicate from Connect"));

    // Second run of the same month: everything is identical now (or the kept dup).
    DownloadSession s2(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
    CHECK(s2.Prepare(nullptr, err));
    for (const auto& it : s2.Items()) CHECK(it.state == ItemState::Identical);
}

static void test_session_duplicate_suffix() {
    std::time_t t = utc(2026, 11, 4, 6, 11, 24);
    fs::path d = freshDir("session-dup");
    fs::path tmpRoot = freshDir("session-dup-tmp");
    makeFit(d / "2026-11-04-06-11-24.fit", t, 100);

    FakeGarmin g;
    g.add(1, "Other version", t, 300);
    PersonalApiClient api(g.http, kKey, "https://example.test");
    api.SetRequestDelayMs(0);
    DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
    std::string err;
    CHECK(s.Prepare(nullptr, err));
    CHECK_EQ(s.Conflicts().size(), size_t(1));
    s.Conflicts()[0]->choice = ConflictChoice::AddDuplicate;
    s.Commit(nullptr);
    CHECK(fs::exists(d / "2026-11-04-06-11-24-01.fit"));
    CHECK(fs::exists(d / "2026-11-04-06-11-24-01.meta"));
    CHECK(!fs::exists(d / "2026-11-04-06-11-24.meta"));  // original sidecar not created
    CHECK_EQ(s.Items()[0].installedPath, (d / "2026-11-04-06-11-24-01.fit").string());
}

static void test_session_only_newer() {
    fs::path d = freshDir("session-newer");
    fs::path tmpRoot = freshDir("session-newer-tmp");
    std::time_t newest = utc(2026, 11, 9, 18, 30, 0);
    makeFit(d / "2026-11-09-18-30-00.fit", newest);
    makeFit(d / "2026-11-02-06-00-00.fit", utc(2026, 11, 2, 6, 0, 0));
    fs::create_directories(d / "sub");
    makeFit(d / "sub" / "x.fit", utc(2026, 11, 20, 0, 0, 0));  // ignored: one level only

    FakeGarmin g;
    g.add(1, "Same day earlier", utc(2026, 11, 9, 6, 0, 0));
    g.add(2, "The newest local", newest);
    g.add(3, "Later that day", utc(2026, 11, 9, 20, 0, 0));
    g.add(4, "Next week", utc(2026, 11, 16, 7, 0, 0));
    PersonalApiClient api(g.http, kKey, "https://example.test");
    api.SetRequestDelayMs(0);
    DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::OnlyNewer}, tmpRoot.string());
    std::string err;
    CHECK(s.Prepare(nullptr, err));
    CHECK_EQ(s.NewestLocal(), newest);
    CHECK_EQ(s.StartDate(), std::string("2026-11-09"));
    // List request uses the computed range.
    bool sawList = false;
    for (const auto& c : g.http.calls) {
        if (MockHttp::pathOf(c.url).rfind(kListPath, 0) == 0) {
            sawList = true;
            CHECK_EQ(queryParam(c.url, "startDate"), std::string("2026-11-09"));
            CHECK_EQ(queryParam(c.url, "endDate"), std::string("2026-11-30"));
        }
    }
    CHECK(sawList);

    std::map<int64_t, ItemState> st;
    for (const auto& it : s.Items()) st[it.remote.id] = it.state;
    CHECK(st[1] == ItemState::SkippedOlder);
    CHECK(st[2] == ItemState::SkippedOlder);
    CHECK(st[3] == ItemState::New);
    CHECK(st[4] == ItemState::New);
    s.Commit(nullptr);
    CHECK(fs::exists(d / "2026-11-09-20-00-00.fit"));
    CHECK(fs::exists(d / "2026-11-16-07-00-00.fit"));
    CHECK(!fs::exists(d / "2026-11-09-06-00-00.fit"));

    // Month entirely older than newest local -> nothing requested at all.
    MockHttp quiet;
    quiet.scripted[kTokenPath] = {ok(kToken, "text/plain")};
    PersonalApiClient api2(quiet, kKey, "https://example.test");
    api2.SetRequestDelayMs(0);
    DownloadSession s2(api2, {d.string(), 2026, 10, DownloadMode::OnlyNewer}, tmpRoot.string());
    CHECK(s2.Prepare(nullptr, err));
    CHECK(s2.Items().empty());
    CHECK_EQ(quiet.count("GET", kListPath), 0);
}

static void test_session_errors_and_cancel() {
    fs::path d = freshDir("session-err");
    fs::path tmpRoot = freshDir("session-err-tmp");
    // Auth failure -> Prepare fails with a message; nothing written.
    {
        MockHttp http;
        http.scripted[kTokenPath] = {status(403, "forbidden")};
        PersonalApiClient api(http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
        std::string err;
        CHECK(!s.Prepare(nullptr, err));
        CHECK(err.find("403") != std::string::npos);
    }
    // Target dir missing -> error before any network call.
    {
        MockHttp http;
        PersonalApiClient api(http, kKey, "https://example.test");
        DownloadSession s(api, {(d / "nope").string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
        std::string err;
        CHECK(!s.Prepare(nullptr, err));
        CHECK(http.calls.empty());
    }
    // Cancel from progress -> Prepare false, nothing installed.
    {
        FakeGarmin g;
        g.add(1, "A", utc(2026, 11, 6, 8, 0, 0));
        g.add(2, "B", utc(2026, 11, 7, 8, 0, 0));
        PersonalApiClient api(g.http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        DownloadSession s(api, {d.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
        std::string err;
        int n = 0;
        CHECK(!s.Prepare([&](const std::string&, int, int) { return ++n < 2; }, err));
        CHECK(err.find("ancel") != std::string::npos);
        CHECK(fs::is_empty(d));
    }
    // A file that appears at the target name between Prepare and Commit is not overwritten.
    {
        fs::path d2 = freshDir("session-race");
        FakeGarmin g;
        std::time_t t = utc(2026, 11, 6, 8, 0, 0);
        g.add(1, "Race", t);
        PersonalApiClient api(g.http, kKey, "https://example.test");
        api.SetRequestDelayMs(0);
        DownloadSession s(api, {d2.string(), 2026, 11, DownloadMode::FullMonth}, tmpRoot.string());
        std::string err;
        CHECK(s.Prepare(nullptr, err));
        writeAll(d2 / "2026-11-06-08-00-00.fit", "someone else");
        s.Commit(nullptr);
        CHECK_EQ(readAll(d2 / "2026-11-06-08-00-00.fit"), std::string("someone else"));
        // Installed under the next free name instead, or reported - never clobbered.
        CHECK(s.Items()[0].installed ? fs::exists(s.Items()[0].installedPath) : !s.Items()[0].commitMessage.empty());
    }
}

int main() {
    setenv("TZ", "UTC", 1);
    tzset();
    g_root = fs::temp_directory_path() / ("garmin-connect-test-" + std::to_string(::getpid()));
    fs::remove_all(g_root);
    fs::create_directories(g_root);

    // Parsers print debug traces to std::cout; keep the test output readable.
    std::ostringstream quiet;
    std::streambuf* savedCout = std::cout.rdbuf(quiet.rdbuf());

    test_naming();
    test_rename_to_date();
    test_zip_extract();
    test_planner();
    test_date_range();
    test_api_client();
    test_session_full_month();
    test_session_temp_cleanup();
    test_session_conflict_choices();
    test_session_duplicate_suffix();
    test_session_only_newer();
    test_session_errors_and_cancel();

    std::cout.rdbuf(savedCout);
    fs::remove_all(g_root);
    std::cout << g_checks << " checks, " << g_failures << " failed\n";
    if (g_failures == 0) {
        std::cout << "test-connect: ALL PASSED\n";
        return 0;
    }
    std::cerr << "test-connect: " << g_failures << " FAILURE(S)\n";
    return 1;
}
