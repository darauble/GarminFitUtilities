/**
 * Standalone tests for garmin-edit command-line parsing and data filtering.
 *
 *   ./test-garmin-edit [<directory with *.fit + *.meta files> [<temp root>]]
 *
 * Parsing tests always run. The activity tests run against the given directory
 * (default: the author's READ-ONLY sample month) and are skipped if it is
 * missing. The directory is never modified; this is asserted by comparing a
 * snapshot (names, sizes, modification times) before and after.
 *
 * Prints "ALL PASSED" and returns 0 on success.
 */
#include "ActivitiesCommand.hpp"
#include "CompressCommand.hpp"
#include "CourseCommand.hpp"
#include "GpxCommand.hpp"
#include "MessageCommand.hpp"
#include "ProductCommand.hpp"
#include "RawCommand.hpp"
#include "ShorterCommand.hpp"
#include "SportCommand.hpp"
#include "TcxCommand.hpp"
#include "TimeStampCommand.hpp"

#include "activities.hpp"
#include "command-args.hpp"
#include "directory-scanner.hpp"
#include "table.hpp"

#include <fit_decode.hpp>
#include <fit_mesg_listener.hpp>
#include <fit_session_mesg.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;
using namespace darauble;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { \
    ++g_checks; \
    if (!(cond)) { \
        ++g_failures; \
        std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << std::endl; \
    } \
} while (0)

#define CHECK_EQ(a, b) do { \
    ++g_checks; \
    auto _va = (a); auto _vb = (b); \
    if (!(_va == _vb)) { \
        ++g_failures; \
        std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b \
                  << " (got '" << _va << "' vs '" << _vb << "')" << std::endl; \
    } \
} while (0)

// "garmin-edit <action> <command> args..." as a mutable argv.
class Argv {
    std::vector<std::string> storage;
    std::vector<char*> pointers;
public:
    Argv(std::initializer_list<std::string> args) : storage {"garmin-edit", "show", "cmd"} {
        storage.insert(storage.end(), args.begin(), args.end());
        for (auto& s : storage) { pointers.push_back(s.data()); }
        pointers.push_back(nullptr);
    }
    int argc() const { return static_cast<int>(storage.size()); }
    char** argv() { return pointers.data(); }
};

template <typename T, typename F>
std::optional<T> parse(F fn, std::initializer_list<std::string> args, std::string* errorOut = nullptr) {
    Argv a(args);
    std::string error;
    auto result = fn(a.argc(), a.argv(), error);
    if (errorOut) { *errorOut = error; }
    return result;
}

// ---------------------------------------------------------------------------
// CommandArgsParser
// ---------------------------------------------------------------------------
static void testCommandArgsParser() {
    auto make = []() {
        CommandArgsParser p;
        p.setAllowPositionals(true);
        p.setPrintErrors(false);
        p.define('v', "verbose", "void switch");
        p.define('n', "number", "int", 5);
        p.define('x', "ratio", "float", 1.5);
        p.define('s', "name", "string", "def");
        p.define('b', "flag", "bool", true);
        return p;
    };

    {
        auto p = make();
        Argv a {"one", "--verbose", "--number", "7", "-s", "abc", "two", "--ratio=2.25"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), 0);
        CHECK(p["verbose"].b());
        CHECK_EQ(p["number"].i(), 7);
        CHECK_EQ(p["ratio"].d(), 2.25);
        CHECK_EQ(p["name"].s(), std::string("abc"));
        CHECK_EQ(p.positionals().size(), size_t(2));
        CHECK_EQ(p.positionals()[0], std::string("one"));
        CHECK_EQ(p.positionals()[1], std::string("two"));
        CHECK(p.isSet("number"));
        CHECK(!p.isSet("flag"));
        CHECK_EQ(p["number"].i(), 7);
    }
    {
        // Defaults stay, "--" ends switches.
        auto p = make();
        Argv a {"--", "--verbose", "-n"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), 0);
        CHECK(!p["verbose"].b());
        CHECK_EQ(p["number"].i(), 5);
        CHECK_EQ(p["name"].s(), std::string("def"));
        CHECK_EQ(p.positionals().size(), size_t(2));
    }
    {
        // Bool "false" really sets false (was a bug: it set true).
        auto p = make();
        Argv a {"--flag", "false"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), 0);
        CHECK(!p["flag"].b());
        auto p2 = make();
        Argv a2 {"--flag=off"};
        CHECK_EQ(p2.parse(a2.argc(), a2.argv(), 3), 0);
        CHECK(!p2["flag"].b());
    }
    {
        auto p = make();
        Argv a {"--unknown"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), -1);
        CHECK(p.error().find("Unknown") != std::string::npos);
    }
    {
        auto p = make();
        Argv a {"--number"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), -1);
        CHECK(p.error().find("Missing") != std::string::npos);
    }
    {
        auto p = make();
        Argv a {"--number", "7x"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), -1);
    }
    {
        auto p = make();
        Argv a {"--verbose=1"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), -1);
    }
    {
        // Legacy mode (garmin-points-visited): positionals are an error.
        CommandArgsParser p;
        p.setPrintErrors(false);
        p.define('h', "help", "help");
        Argv a {"stray"};
        CHECK_EQ(p.parse(a.argc(), a.argv(), 3), -1);
    }
}

// ---------------------------------------------------------------------------
// Command argument parsing
// ---------------------------------------------------------------------------
static void testActivitiesArgs() {
    std::string err;

    auto o = parse<ActivitiesOptions>(parseActivitiesArgs, {"dir"});
    CHECK(o && o->path == "dir" && !o->meta && o->fields.empty());

    o = parse<ActivitiesOptions>(parseActivitiesArgs, {"--meta", "dir"});
    CHECK(o && o->meta && o->path == "dir");

    o = parse<ActivitiesOptions>(parseActivitiesArgs, {"dir", "-m", "-f", "a | b|c"});
    CHECK(o && o->meta);
    CHECK(o && o->fields == std::vector<std::string>({"a", "b", "c"}));

    o = parse<ActivitiesOptions>(parseActivitiesArgs, {"--list-fields"});
    CHECK(o && o->listFields);

    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {}, &err));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"a", "b"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"--fields", "", "dir"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"--fields", "a||b", "dir"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"--list-fields", "dir"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"--bogus", "dir"}));

    o = parse<ActivitiesOptions>(parseActivitiesArgs, {"--details", "dir"});
    CHECK(o && o->details && o->path == "dir" && !o->meta);
    o = parse<ActivitiesOptions>(parseActivitiesArgs, {"x.fit.7z", "-d"});
    CHECK(o && o->details && o->path == "x.fit.7z");
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"-d", "--meta", "dir"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"-d", "-f", "a", "dir"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"-d", "--list-fields"}));
    CHECK(!parse<ActivitiesOptions>(parseActivitiesArgs, {"-d"}));
}

static void testActivityColumns() {
    std::string err;
    ActivitiesOptions o;

    // Plain mode: no extra columns.
    auto cols = resolveActivityColumns(o, err);
    CHECK(cols && cols->empty());

    // --meta: the GUI list columns.
    o.meta = true;
    cols = resolveActivityColumns(o, err);
    CHECK(cols && cols->size() == 8);
    if (cols && cols->size() == 8) {
        CHECK_EQ((*cols)[0].header, std::string("Date"));
        CHECK_EQ((*cols)[0].metaKey, std::string("date"));
        CHECK_EQ((*cols)[7].header, std::string("Device"));
        CHECK_EQ((*cols)[7].metaKey, std::string("product_name"));
    }

    // --meta --fields: alias, direct key, FIT fallback.
    o.fields = {"total_distance", "name", "total_calories", "sport", "sub_sport"};
    cols = resolveActivityColumns(o, err);
    CHECK(cols && cols->size() == 5);
    if (cols && cols->size() == 5) {
        CHECK((*cols)[0].source == ActivityColumn::Source::Meta && (*cols)[0].metaKey == "distance");
        CHECK((*cols)[1].source == ActivityColumn::Source::Meta && (*cols)[1].metaKey == "name");
        CHECK((*cols)[2].source == ActivityColumn::Source::Session && (*cols)[2].fieldNumber == 11);
        CHECK((*cols)[3].source == ActivityColumn::Source::Meta && (*cols)[3].metaKey == "sport_name");
        CHECK((*cols)[4].source == ActivityColumn::Source::Meta && (*cols)[4].metaKey == "sub_sport");
    }

    // --fields without --meta: session only, extension fields with/without "+".
    o.meta = false;
    o.fields = {"total_distance", "impact_load", "+impact_load", "253"};
    cols = resolveActivityColumns(o, err);
    CHECK(cols && cols->size() == 4);
    if (cols && cols->size() == 4) {
        CHECK((*cols)[0].source == ActivityColumn::Source::Session && (*cols)[0].fieldNumber == 9);
        CHECK((*cols)[1].fieldNumber == 221 && (*cols)[2].fieldNumber == 221);
        CHECK((*cols)[3].fieldNumber == 253);
    }

    o.fields = {"name"};
    CHECK(!resolveActivityColumns(o, err));
    CHECK(err.find("requires --meta") != std::string::npos);

    o.fields = {"no_such_field"};
    CHECK(!resolveActivityColumns(o, err));
    CHECK(err.find("Unknown") != std::string::npos);

    o.meta = true;
    CHECK(!resolveActivityColumns(o, err));
}

static void testMessageArgs() {
    std::string err;

    auto o = parse<MessageOptions>(parseMessageArgs, {"--offset", "--raw", "-d", "f.fit"});
    CHECK(o && o->print.offset && o->print.raw && o->print.degrees && o->file == "f.fit");

    o = parse<MessageOptions>(parseMessageArgs, {"--messages", "session", "--fields", "timestamp", "f.fit"});
    CHECK(o && !o->print.offset && o->messages == "session" && o->fields == "timestamp");

    // Old positional forms are rejected.
    CHECK(!parse<MessageOptions>(parseMessageArgs, {"offset", "f.fit"}));
    CHECK(!parse<MessageOptions>(parseMessageArgs, {"session", "timestamp", "f.fit"}));
    CHECK(!parse<MessageOptions>(parseMessageArgs, {}));

    auto m = resolveMessageFilter("file_id|20", err);
    CHECK(m && *m == std::unordered_set<uint16_t>({0, 20}));
    m = resolveMessageFilter("session | record", err);
    CHECK(m && *m == std::unordered_set<uint16_t>({18, 20}));
    m = resolveMessageFilter("*", err);
    CHECK(m && m->empty());
    m = resolveMessageFilter("", err);
    CHECK(m && m->empty());
    CHECK(!resolveMessageFilter("file_id|bogus", err));

    auto f = resolveFieldFilter({18}, "timestamp|start_time", err);
    CHECK(f && *f == std::unordered_set<uint16_t>({253, 2}));
    f = resolveFieldFilter({18}, "9|impact_load", err);
    CHECK(f && *f == std::unordered_set<uint16_t>({9, 221}));
    f = resolveFieldFilter({18, 20}, "*", err);
    CHECK(f && f->empty());
    CHECK(!resolveFieldFilter({18, 20}, "timestamp", err));
    CHECK(!resolveFieldFilter({}, "timestamp", err));
    CHECK(!resolveFieldFilter({18}, "bogus", err));
}

static void testOtherCommandArgs() {
    // compress: one or more plain .fit files
    auto co = parse<CompressOptions>(parseCompressArgs, {"a.fit"});
    CHECK(co && co->files.size() == 1 && co->files[0] == "a.fit");
    co = parse<CompressOptions>(parseCompressArgs, {"a.fit", "dir/B.FIT"});
    CHECK(co && co->files.size() == 2);
    CHECK(!parse<CompressOptions>(parseCompressArgs, {}));
    CHECK(!parse<CompressOptions>(parseCompressArgs, {"a.fit.7z"}));
    CHECK(!parse<CompressOptions>(parseCompressArgs, {"a.gpx"}));
    CHECK(!parse<CompressOptions>(parseCompressArgs, {"--bogus", "a.fit"}));

    // gpx
    auto gs = parse<GpxShowOptions>(parseGpxShowArgs, {"--distance", "a.gpx"});
    CHECK(gs && gs->distance && gs->gpxFile == "a.gpx");
    CHECK(!parse<GpxShowOptions>(parseGpxShowArgs, {"distance", "a.gpx"}));
    CHECK(!parse<GpxShowOptions>(parseGpxShowArgs, {"a.gpx"}));

    auto gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "b.gpx", "c.fit"});
    CHECK(gr && !gr->sessionOnly && !gr->advanced && gr->fitFile == "a.fit" && gr->gpxFile == "b.gpx" && gr->newFitFile == "c.fit");
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--session", "a.fit", "b.gpx", "c.fit"});
    CHECK(gr && gr->sessionOnly);
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "--advanced", "b.gpx", "c.fit"});
    CHECK(gr && gr->advanced);
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--session", "--advanced", "a.fit", "b.gpx", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"session", "a.fit", "b.gpx", "c.fit"}));
    CHECK(gr && !gr->moveTo);

    // --move LAT LON (negative values are values, not switches)
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--advanced", "--move", "-33.92", "18.42", "a.fit", "b.gpx", "c.fit"});
    CHECK(gr && gr->advanced && gr->moveTo && gr->moveTo->lat == -33.92 && gr->moveTo->lon == 18.42
          && gr->fitFile == "a.fit" && gr->gpxFile == "b.gpx" && gr->newFitFile == "c.fit");
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "-m", "-5", "-7", "b.gpx", "c.fit"});
    CHECK(gr && gr->moveTo && gr->moveTo->lat == -5 && gr->moveTo->lon == -7 && gr->gpxFile == "b.gpx");
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move=54.68,25.27", "a.fit", "b.gpx", "c.fit"});
    CHECK(gr && gr->moveTo && gr->moveTo->lat == 54.68 && gr->moveTo->lon == 25.27);
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "33.92S", "18.42E", "a.fit", "b.gpx", "c.fit"});
    CHECK(gr && gr->moveTo && gr->moveTo->lat == -33.92 && gr->moveTo->lon == 18.42);
    // Without a GPX file: move the activity's own track.
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "0", "0", "a.fit", "c.fit"});
    CHECK(gr && gr->moveTo && gr->gpxFile.empty() && gr->fitFile == "a.fit" && gr->newFitFile == "c.fit");
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--session", "--move", "0", "0", "a.fit", "c.fit"});
    CHECK(gr && gr->sessionOnly && gr->gpxFile.empty());
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--advanced", "--move", "0", "0", "a.fit", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "91", "0", "a.fit", "b.gpx", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "0", "181", "a.fit", "b.gpx", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "x", "0", "a.fit", "b.gpx", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "b.gpx", "c.fit", "--move", "0"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "0", "0", "--move", "1", "1", "a.fit", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move=54.68", "a.fit", "b.gpx", "c.fit"}));
    CHECK(!parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"--move", "0", "0", "a.fit", "b.gpx", "c.fit", "d.fit"}));
    // After "--" it is a file name.
    gr = parse<GpxReplaceOptions>(parseGpxReplaceArgs, {"a.fit", "b.gpx", "--", "--move"});
    CHECK(gr && gr->newFitFile == "--move" && !gr->moveTo);

    // product
    auto p = parse<ProductReplaceOptions>(parseProductReplaceArgs, {"--from", "4575", "--to", "3113", "a.fit", "b.fit"});
    CHECK(p && p->from == 4575 && p->to == 3113 && p->file == "a.fit" && p->newFile == "b.fit");
    p = parse<ProductReplaceOptions>(parseProductReplaceArgs, {"-t", "1", "a.fit", "-f", "2", "b.fit"});
    CHECK(p && p->from == 2 && p->to == 1);
    CHECK(!parse<ProductReplaceOptions>(parseProductReplaceArgs, {"4575", "3113", "a.fit", "b.fit"}));
    CHECK(!parse<ProductReplaceOptions>(parseProductReplaceArgs, {"--from", "4575", "a.fit", "b.fit"}));
    CHECK(!parse<ProductReplaceOptions>(parseProductReplaceArgs, {"--from", "70000", "--to", "1", "a.fit", "b.fit"}));
    CHECK(!parse<ProductReplaceOptions>(parseProductReplaceArgs, {"--from", "abc", "--to", "1", "a.fit", "b.fit"}));

    // sport
    auto s = parse<SportReplaceOptions>(parseSportReplaceArgs, {"--sport", "RUNNING", "--sub-sport", "trail", "a.fit", "b.fit"});
    CHECK(s && s->sport == FIT_SPORT_RUNNING && s->subSport && *s->subSport == FIT_SUB_SPORT_TRAIL);
    s = parse<SportReplaceOptions>(parseSportReplaceArgs, {"--sport", "2", "a.fit", "b.fit"});
    CHECK(s && s->sport == FIT_SPORT_CYCLING && !s->subSport);
    CHECK(!parse<SportReplaceOptions>(parseSportReplaceArgs, {"RUNNING", "a.fit", "b.fit"}));
    CHECK(!parse<SportReplaceOptions>(parseSportReplaceArgs, {"--sub-sport", "trail", "a.fit", "b.fit"}));
    CHECK(!parse<SportReplaceOptions>(parseSportReplaceArgs, {"--sport", "no_such_sport", "a.fit", "b.fit"}));

    // shorter
    auto sh = parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"--start", "1:30", "--end", "33:58", "a.fit", "b.fit"});
    CHECK(sh && sh->start && *sh->start == 90 && sh->end && *sh->end == 2038 && sh->inputFile == "a.fit" && sh->outputFile == "b.fit");
    sh = parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"-e", "2038", "a.fit", "b.fit"});
    CHECK(sh && !sh->start && sh->end && *sh->end == 2038);
    sh = parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"-s", "0:05", "a.fit", "b.fit"});
    CHECK(sh && sh->start && *sh->start == 5 && !sh->end);
    CHECK(!parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"a.fit", "b.fit"}));                       // one of --start/--end is mandatory
    CHECK(!parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"--end", "abc", "a.fit", "b.fit"}));
    CHECK(!parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"--start", "10:00", "--end", "5:00", "a.fit", "b.fit"}));
    CHECK(!parse<ShorterReplaceOptions>(parseShorterReplaceArgs, {"--end", "5:00", "a.fit"}));

    // raw
    auto r = parse<RawSetOptions>(parseRawSetArgs, {"--type", "u16", "--offset", "1803", "--value", "300", "a.fit", "b.fit"});
    CHECK(r && r->type == "u16" && r->offset == 1803 && r->value == "300");
    r = parse<RawSetOptions>(parseRawSetArgs, {"-t", "s", "-o", "10", "-v", "Long walk", "a.fit", "b.fit"});
    CHECK(r && r->type == "s" && r->value == "Long walk");
    CHECK(!parse<RawSetOptions>(parseRawSetArgs, {"u16", "1803", "300", "a.fit", "b.fit"}));
    CHECK(!parse<RawSetOptions>(parseRawSetArgs, {"--type", "s8", "--offset", "1", "--value", "1", "a.fit", "b.fit"}));
    CHECK(!parse<RawSetOptions>(parseRawSetArgs, {"--type", "u8", "--offset", "1", "--value", "256", "a.fit", "b.fit"}));
    CHECK(!parse<RawSetOptions>(parseRawSetArgs, {"--type", "u16", "--offset", "-1", "--value", "1", "a.fit", "b.fit"}));
    CHECK(!parse<RawSetOptions>(parseRawSetArgs, {"--type", "u16", "--value", "1", "a.fit", "b.fit"}));

    // timestamp
    auto t = parse<TimeStampSetOptions>(parseTimeStampSetArgs, {"--time", "2026-10-01-06:30:00", "a.fit", "b.fit"});
    CHECK(t && t->time == "2026-10-01-06:30:00" && t->file == "a.fit" && t->newFile == "b.fit");
    CHECK(!parse<TimeStampSetOptions>(parseTimeStampSetArgs, {"2026-10-01-06:30:00", "a.fit", "b.fit"}));
    CHECK(!parse<TimeStampSetOptions>(parseTimeStampSetArgs, {"--time", "2026-10-01 06:30", "a.fit", "b.fit"}));

    // course
    auto c = parse<CourseCommandOptions>(parseCourseArgs, {"--lap", "500", "--speed", "6", "--gpx-timestamp", "r.gpx", "c.fit"});
    CHECK(c && c->course.lapDistanceMeters == 500 && c->course.speedKmh == 6 && c->course.useGpxTimestamps);
    c = parse<CourseCommandOptions>(parseCourseArgs, {"r.gpx", "c.fit"});
    CHECK(c && c->course.lapDistanceMeters == 0 && c->course.speedKmh == 0 && !c->course.useGpxTimestamps
          && c->gpxFile == "r.gpx" && c->fitFile == "c.fit");
    CHECK(!parse<CourseCommandOptions>(parseCourseArgs, {"lap=500", "r.gpx", "c.fit"}));
    CHECK(!parse<CourseCommandOptions>(parseCourseArgs, {"--lap", "-5", "r.gpx", "c.fit"}));
    CHECK(!parse<CourseCommandOptions>(parseCourseArgs, {"--speed", "0", "r.gpx", "c.fit"}));

    // tcx
    auto x = parse<TcxOptions>(parseTcxArgs, {"a.tcx", "b.fit"});
    CHECK(x && !x->sport && !x->subSport);
    x = parse<TcxOptions>(parseTcxArgs, {"--sport", "walking", "a.tcx", "b.fit"});
    CHECK(x && x->sport && *x->sport == FIT_SPORT_WALKING && x->subSport && *x->subSport == 0);
    x = parse<TcxOptions>(parseTcxArgs, {"--sport", "training", "--sub-sport", "yoga", "a.tcx", "b.fit"});
    CHECK(x && *x->sport == FIT_SPORT_TRAINING && *x->subSport == FIT_SUB_SPORT_YOGA);
    CHECK(!parse<TcxOptions>(parseTcxArgs, {"--sub-sport", "yoga", "a.tcx", "b.fit"}));
    CHECK(!parse<TcxOptions>(parseTcxArgs, {"--sport", "nonsense", "a.tcx", "b.fit"}));
    CHECK(!parse<TcxOptions>(parseTcxArgs, {"walking", "a.tcx", "b.fit"}));
}

// ---------------------------------------------------------------------------
// Activities on real data
// ---------------------------------------------------------------------------

// Independent .meta reader (key=value, '#' comments).
static std::map<std::string, std::string> readMeta(const fs::path& metaPath) {
    std::map<std::string, std::string> values;
    std::ifstream file(metaPath);
    std::string line;

    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') { continue; }
        size_t eq = line.find('=');
        if (eq == std::string::npos) { continue; }
        values[line.substr(0, eq)] = line.substr(eq + 1);
    }

    return values;
}

static uint16_t fitChecksum(const fs::path& fitPath) {
    std::ifstream file(fitPath, std::ios::binary);
    file.seekg(-2, std::ios::end);
    unsigned char b[2] {0, 0};
    file.read(reinterpret_cast<char*>(b), 2);
    return static_cast<uint16_t>(b[0] | (b[1] << 8));
}

static bool metaIsValid(const fs::path& fitPath, const std::map<std::string, std::string>& meta) {
    auto it = meta.find("checksum");
    return it != meta.end() && it->second == std::to_string(fitChecksum(fitPath));
}

// First session message decoded by the Garmin FIT SDK (independent of our parsers).
class FirstSessionListener : public fit::MesgListener {
public:
    std::optional<fit::SessionMesg> session;
    void OnMesg(fit::Mesg& mesg) override {
        if (!session && mesg.GetNum() == FIT_MESG_NUM_SESSION) {
            session.emplace(mesg);
        }
    }
};

static std::optional<fit::SessionMesg> sdkSession(const fs::path& fitPath) {
    std::fstream file(fitPath, std::ios::in | std::ios::binary);
    fit::Decode decode;
    FirstSessionListener listener;

    try {
        decode.Read(file, listener);
    } catch (const std::exception&) {
        // Use what was decoded so far.
    }

    return listener.session;
}

using Snapshot = std::map<std::string, std::pair<uintmax_t, long long>>;

static Snapshot snapshot(const fs::path& dir) {
    Snapshot result;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        auto mtime = entry.last_write_time().time_since_epoch().count();
        result[entry.path().string()] = {entry.is_regular_file() ? entry.file_size() : 0, static_cast<long long>(mtime)};
    }
    return result;
}

static const std::unordered_map<std::string, std::string>* findRow(containers::Table& table, const std::string& fileName) {
    for (const auto& row : table.getData()) {
        if (row.at(ActivitiesCommand::HEAD_FILE_NAME) == fileName) { return &row; }
    }
    return nullptr;
}

static std::string orNoValue(const std::string& value) {
    return value.empty() ? ActivitiesCommand::NO_VALUE : value;
}

static bool sameNumber(const std::string& shown, double expected) {
    try {
        return std::fabs(std::stod(shown) - expected) < 0.01;
    } catch (...) {
        return false;
    }
}

static void testActivitiesOnData(const fs::path& dir, const fs::path& tempRoot) {
    std::vector<fs::path> fitFiles;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".fit") {
            fitFiles.push_back(entry.path());
        }
    }
    CHECK(!fitFiles.empty());

    const Snapshot before = snapshot(dir);

    // Default mode (unchanged ActivityHandler path): 3 columns, one row per file.
    {
        containers::Table table {{ActivityScanner::HEAD_FILE_NAME, ActivityScanner::HEAD_ACTIVITY_NAME, ActivityScanner::HEAD_SPORT}};
        ActivityHandler handler {table};
        DirectoryScanner scanner {handler, {".fit"}};
        scanner.scan(dir);
        CHECK_EQ(table.getHeader().size(), size_t(3));
        CHECK_EQ(table.getData().size(), fitFiles.size());
    }

    // --meta: the list columns, equal to the .meta contents.
    {
        ActivitiesOptions o;
        o.path = dir.string();
        o.meta = true;
        auto table = buildActivitiesTable(o);

        CHECK(table.getHeader() == std::vector<std::string>({"File Name", "Date", "Name", "Sport", "Duration",
                                                              "Work", "Result", "Avg HR", "Device"}));
        CHECK_EQ(table.getData().size(), fitFiles.size());

        const std::vector<std::pair<std::string, std::string>> columns {
            {"Date", "date"}, {"Name", "name"}, {"Sport", "sport_name"}, {"Duration", "duration"},
            {"Work", "distance"}, {"Result", "speed_pace"}, {"Avg HR", "heart_rate"}, {"Device", "product_name"},
        };

        int compared = 0;
        for (const auto& fit : fitFiles) {
            auto meta = readMeta(fs::path(fit).replace_extension(".meta"));
            const auto* row = findRow(table, fit.filename().string());
            CHECK(row != nullptr);
            if (!row || !metaIsValid(fit, meta)) { continue; }

            for (const auto& [header, key] : columns) {
                CHECK_EQ(row->at(header), orNoValue(meta[key]));
            }
            ++compared;
        }
        CHECK(compared > 0);
        std::cout << "  --meta: compared " << compared << "/" << fitFiles.size() << " rows with valid .meta" << std::endl;

        if (const auto* row = findRow(table, "2026-10-01-04-52-44.fit")) {
            CHECK_EQ(row->at("Name"), std::string("Lengvabėgis"));
            CHECK_EQ(row->at("Work"), std::string("10,01 km"));
            CHECK_EQ(row->at("Device"), std::string("Enduro 3 (4575)"));
        }
    }

    // --fields: exact header order; values equal the Garmin SDK decode.
    {
        ActivitiesOptions o;
        o.path = dir.string();
        o.fields = {"total_distance", "avg_heart_rate", "num_laps", "total_calories"};
        auto table = buildActivitiesTable(o);

        CHECK(table.getHeader() == std::vector<std::string>({"File Name", "total_distance", "avg_heart_rate",
                                                              "num_laps", "total_calories"}));
        CHECK_EQ(table.getData().size(), fitFiles.size());

        int compared = 0;
        for (const auto& fit : fitFiles) {
            const auto* row = findRow(table, fit.filename().string());
            auto session = sdkSession(fit);
            CHECK(row != nullptr);
            if (!row || !session) { continue; }

            if (session->IsTotalDistanceValid()) {
                CHECK(sameNumber(row->at("total_distance"), session->GetTotalDistance()));
            } else {
                CHECK_EQ(row->at("total_distance"), ActivitiesCommand::NO_VALUE);
            }

            if (session->IsAvgHeartRateValid()) {
                CHECK(sameNumber(row->at("avg_heart_rate"), session->GetAvgHeartRate()));
            } else {
                CHECK_EQ(row->at("avg_heart_rate"), ActivitiesCommand::NO_VALUE);
            }

            if (session->IsNumLapsValid()) {
                CHECK(sameNumber(row->at("num_laps"), session->GetNumLaps()));
            } else {
                CHECK_EQ(row->at("num_laps"), ActivitiesCommand::NO_VALUE);
            }

            if (session->IsTotalCaloriesValid()) {
                CHECK(sameNumber(row->at("total_calories"), session->GetTotalCalories()));
            } else {
                CHECK_EQ(row->at("total_calories"), ActivitiesCommand::NO_VALUE);
            }
            ++compared;
        }
        CHECK(compared > 0);
        std::cout << "  --fields: compared " << compared << "/" << fitFiles.size() << " rows with the FIT SDK decode" << std::endl;
    }

    // --meta --fields: matching fields from .meta, the rest from the FIT file.
    {
        ActivitiesOptions o;
        o.path = dir.string();
        o.meta = true;
        o.fields = {"avg_heart_rate", "name", "total_calories", "met"};
        auto table = buildActivitiesTable(o);

        CHECK(table.getHeader() == std::vector<std::string>({"File Name", "avg_heart_rate", "name",
                                                              "total_calories", "met"}));

        int compared = 0;
        for (const auto& fit : fitFiles) {
            auto meta = readMeta(fs::path(fit).replace_extension(".meta"));
            const auto* row = findRow(table, fit.filename().string());
            auto session = sdkSession(fit);
            CHECK(row != nullptr);
            if (!row || !session || !metaIsValid(fit, meta)) { continue; }

            CHECK_EQ(row->at("avg_heart_rate"), orNoValue(meta["heart_rate"]));
            CHECK_EQ(row->at("name"), orNoValue(meta["name"]));
            CHECK_EQ(row->at("met"), orNoValue(meta["met"]));

            if (session->IsTotalCaloriesValid()) {
                CHECK(sameNumber(row->at("total_calories"), session->GetTotalCalories()));
            }
            ++compared;
        }
        CHECK(compared > 0);
    }

    // Bad field names are rejected before scanning.
    {
        ActivitiesOptions o;
        o.path = dir.string();
        o.fields = {"no_such_field"};
        bool threw = false;
        try { buildActivitiesTable(o); } catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw);
    }

    // The READ-ONLY directory is untouched (no .meta written or updated).
    CHECK(snapshot(dir) == before);

    // Missing / stale .meta: values are computed from the FIT file, nothing is written.
    fs::path source;
    std::map<std::string, std::string> sourceMeta;
    for (const auto& fit : fitFiles) {
        auto meta = readMeta(fs::path(fit).replace_extension(".meta"));
        if (metaIsValid(fit, meta)) { source = fit; sourceMeta = meta; break; }
    }

    if (source.empty()) {
        std::cout << "  (no valid .meta found, stale-meta tests skipped)" << std::endl;
        return;
    }

    fs::path temp = tempRoot / ("test-garmin-edit-" + std::to_string(::getpid()));
    fs::remove_all(temp);
    fs::create_directories(temp / "missing");
    fs::create_directories(temp / "stale");

    fs::copy_file(source, temp / "missing" / "a.fit");
    fs::copy_file(source, temp / "stale" / "a.fit");
    {
        std::ofstream stale(temp / "stale" / "a.meta");
        stale << "# stale\n\nchecksum=1\nflags=ignored\nname=Custom name\ndistance=999 km\n";
    }
    const Snapshot tempBefore = snapshot(temp);

    ActivitiesOptions o;
    o.meta = true;
    o.fields = {"name", "flags", "total_distance", "duration", "sport", "total_calories"};

    o.path = (temp / "missing").string();
    auto missing = buildActivitiesTable(o);
    CHECK_EQ(missing.getData().size(), size_t(1));
    if (missing.getData().size() == 1) {
        const auto& row = missing.getData()[0];
        CHECK_EQ(row.at("total_distance"), orNoValue(sourceMeta["distance"]));
        CHECK_EQ(row.at("duration"), orNoValue(sourceMeta["duration"]));
        CHECK_EQ(row.at("sport"), orNoValue(sourceMeta["sport_name"]));
        CHECK(row.at("total_calories") != ActivitiesCommand::NO_VALUE);
    }
    CHECK(!fs::exists(temp / "missing" / "a.meta"));

    o.path = (temp / "stale").string();
    auto stale = buildActivitiesTable(o);
    CHECK_EQ(stale.getData().size(), size_t(1));
    if (stale.getData().size() == 1) {
        const auto& row = stale.getData()[0];
        CHECK_EQ(row.at("name"), std::string("Custom name"));       // user-edited, kept
        CHECK_EQ(row.at("flags"), std::string("ignored"));          // user-edited, kept
        CHECK_EQ(row.at("total_distance"), orNoValue(sourceMeta["distance"]));  // recomputed, not "999 km"
    }

    CHECK(snapshot(temp) == tempBefore);
    fs::remove_all(temp);
}

int main(int argc, char* argv[]) {
    // Real activities (read only; the tests work on copies): the first argument or $GFU_SAMPLES.
    const char* samples = std::getenv("GFU_SAMPLES");
    fs::path dataDir = argc > 1 ? fs::path(argv[1]) : fs::path(samples ? samples : "");
    fs::path tempRoot = argc > 2 ? fs::path(argv[2]) : fs::temp_directory_path();

    auto section = [](const char* name, auto fn) {
        std::cout << name << std::endl;
        fn();
    };

    section("CommandArgsParser", testCommandArgsParser);
    section("show activities arguments", testActivitiesArgs);
    section("show activities columns", testActivityColumns);
    section("show message arguments and filters", testMessageArgs);
    section("other commands' arguments", testOtherCommandArgs);

    if (fs::is_directory(dataDir)) {
        section("show activities on data", [&]() {
            std::cout << "  data: " << dataDir.string() << std::endl;
            testActivitiesOnData(dataDir, tempRoot);
        });
    } else {
        std::cout << "SKIPPED activity data tests, no directory: " << dataDir.string() << std::endl;
    }

    std::cout << g_checks << " checks, " << g_failures << " failed" << std::endl;

    if (g_failures == 0) {
        std::cout << "ALL PASSED" << std::endl;
        return 0;
    }

    return 1;
}
