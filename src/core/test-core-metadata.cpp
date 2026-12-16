// Wx-free tests for core::MetadataCache (.meta sidecar).
//
// Verifies:
//   1. Checksum extraction = last 2 bytes little-endian.
//   2. Save -> Load round-trip preserves all fields (incl. flags list).
//   3. On-disk format matches the wx version byte-for-byte: header comments,
//      fixed key order, key=value, Unix newlines. This is the wx<->STL
//      connectivity guarantee for the cache: a .meta this code writes is
//      readable by the (wx) GUI and vice-versa because the format is identical.
//   4. preserveName=true keeps the user-edited name and flags while refreshing
//      the rest (mirrors GUI rescan behaviour).

#include "MetadataCache.hpp"
#include "ActivityDisplayData.hpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

using darauble::core::ActivityDisplayData;
using darauble::core::MetadataCache;

static int g_failures = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAIL: " << #cond << " (line " << __LINE__ << ")\n";  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

#define CHECK_EQ(a, b)                                                         \
    do {                                                                       \
        auto _va = (a);                                                        \
        auto _vb = (b);                                                        \
        if (!(_va == _vb)) {                                                   \
            std::cerr << "FAIL: " << #a << " == " << #b << " -> [" << _va      \
                      << "] != [" << _vb << "] (line " << __LINE__ << ")\n";   \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

static std::string readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Create a fake "FIT" file whose last two bytes encode a known CRC (LE).
static void writeFakeFit(const std::string& path, uint16_t crc) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    const char filler[] = {'F', 'I', 'T', 0x00, 0x10, 0x20};
    f.write(filler, sizeof(filler));
    uint8_t lo = static_cast<uint8_t>(crc & 0xFF);
    uint8_t hi = static_cast<uint8_t>((crc >> 8) & 0xFF);
    f.write(reinterpret_cast<char*>(&lo), 1);
    f.write(reinterpret_cast<char*>(&hi), 1);
}

static ActivityDisplayData makeSample() {
    ActivityDisplayData d;
    d.date = "2025-03-24 06:09";
    d.name = "Rytinis bėgimas";  // UTF-8 with Lithuanian chars
    d.sportIcon = "\xEF\x83\x80";  // arbitrary UTF-8 icon char
    d.sportName = "RUNNING";
    d.duration = "45:32";
    d.distance = "8.50 km";
    d.speedPace = "5:21 /km";
    d.heartRate = "145";
    d.laps = "4";
    d.impactLoad = "12.30 km";
    d.ascent = "120 m";
    d.descent = "118 m";
    d.met = "8.3";
    d.timestamp = 1234567890;
    d.sport = 1;
    d.subSport = 0;
    d.productId = 3498;
    d.productName = "Rey (3498)";
    d.flags = {"IGNORED", "FAVORITE"};
    return d;
}

static void test_checksum() {
    std::string fit = "/tmp/garmin-shell-test-meta.fit";
    writeFakeFit(fit, 0xBEEF);
    CHECK_EQ(MetadataCache::GetFitChecksum(fit), static_cast<uint16_t>(0xBEEF));
    std::remove(fit.c_str());
}

static void test_roundtrip_and_format() {
    std::string fit = "/tmp/garmin-shell-test-rt.fit";
    std::string meta = "/tmp/garmin-shell-test-rt.meta";
    std::remove(meta.c_str());
    writeFakeFit(fit, 0x1234);

    ActivityDisplayData in = makeSample();
    CHECK(MetadataCache::SaveToCache(fit, in, false));

    // Format checks.
    std::string content = readAll(meta);
    CHECK(content.rfind("# Garmin FIT Activity Metadata Cache\n", 0) == 0);
    CHECK(content.find("# This file is auto-generated but human-editable\n") != std::string::npos);
    CHECK(content.find("checksum=4660\n") != std::string::npos);  // 0x1234 = 4660
    CHECK(content.find("name=Rytinis bėgimas\n") != std::string::npos);
    CHECK(content.find("flags=IGNORED,FAVORITE\n") != std::string::npos);
    CHECK(content.find('\r') == std::string::npos);  // Unix newlines only

    // Fixed key order: checksum before flags before name before sport_name...
    size_t pChecksum = content.find("checksum=");
    size_t pFlags = content.find("flags=");
    size_t pName = content.find("name=");
    size_t pSportName = content.find("sport_name=");
    size_t pProductName = content.find("product_name=");
    CHECK(pChecksum < pFlags);
    CHECK(pFlags < pName);
    CHECK(pName < pSportName);
    CHECK(pSportName < pProductName);

    // Validity and round-trip load.
    CHECK(MetadataCache::IsCacheValid(fit));
    ActivityDisplayData out;
    CHECK(MetadataCache::LoadFromCache(fit, out));
    CHECK_EQ(out.name, in.name);
    CHECK_EQ(out.sportName, in.sportName);
    CHECK_EQ(out.duration, in.duration);
    CHECK_EQ(out.distance, in.distance);
    CHECK_EQ(out.speedPace, in.speedPace);
    CHECK_EQ(out.heartRate, in.heartRate);
    CHECK_EQ(out.met, in.met);
    CHECK_EQ(out.date, in.date);
    CHECK_EQ(out.productName, in.productName);
    CHECK_EQ((int)out.sport, (int)in.sport);
    CHECK_EQ((int)out.subSport, (int)in.subSport);
    CHECK_EQ((int)out.productId, (int)in.productId);
    CHECK_EQ((long)out.timestamp, (long)in.timestamp);
    CHECK_EQ(out.flags.size(), size_t(2));
    if (out.flags.size() == 2) {
        CHECK_EQ(out.flags[0], std::string("IGNORED"));
        CHECK_EQ(out.flags[1], std::string("FAVORITE"));
    }

    std::remove(fit.c_str());
    std::remove(meta.c_str());
}

// A .meta file written by the wx GUI (same format) must be readable here.
static void test_reads_wx_written_meta() {
    std::string fit = "/tmp/garmin-shell-test-wx.fit";
    std::string meta = "/tmp/garmin-shell-test-wx.meta";
    writeFakeFit(fit, 0x00FF);  // checksum 255

    {
        std::ofstream f(meta, std::ios::binary | std::ios::trunc);
        f << "# Garmin FIT Activity Metadata Cache\n";
        f << "# This file is auto-generated but human-editable\n";
        f << "\n";
        f << "checksum=255\n";
        f << "flags=IGNORED\n";
        f << "name=Vakarinis pasivaikščiojimas\n";
        f << "sport_name=WALKING\n";
        f << "sport=11\n";
        f << "sub_sport=0\n";
        f << "timestamp=1110291631\n";
        f << "date=2025-03-01 07:36\n";
        f << "duration=1:02:03\n";
        f << "distance=5.20 km\n";
        f << "product_id=3498\n";
        f << "product_name=Rey (3498)\n";
    }

    CHECK(MetadataCache::IsCacheValid(fit));
    ActivityDisplayData out;
    CHECK(MetadataCache::LoadFromCache(fit, out));
    CHECK_EQ(out.name, std::string("Vakarinis pasivaikščiojimas"));
    CHECK_EQ(out.sportName, std::string("WALKING"));
    CHECK_EQ((int)out.sport, 11);
    CHECK_EQ((long)out.timestamp, 1110291631L);
    CHECK_EQ(out.distance, std::string("5.20 km"));
    CHECK_EQ((int)out.productId, 3498);
    CHECK_EQ(out.flags.size(), size_t(1));

    std::remove(fit.c_str());
    std::remove(meta.c_str());
}

static void test_preserve_name_and_flags() {
    std::string fit = "/tmp/garmin-shell-test-pres.fit";
    std::string meta = "/tmp/garmin-shell-test-pres.meta";
    std::remove(meta.c_str());
    writeFakeFit(fit, 0x2222);

    // Initial save with a user name and flags.
    ActivityDisplayData first = makeSample();
    first.name = "My Custom Name";
    first.flags = {"IGNORED"};
    CHECK(MetadataCache::SaveToCache(fit, first, false));

    // Rescan produces fresh data with a DIFFERENT (auto) name and no flags,
    // saved with preserveName=true.
    ActivityDisplayData fresh = makeSample();
    fresh.name = "Auto Generated Name";
    fresh.flags.clear();
    fresh.distance = "9.99 km";  // changed metric should be written
    CHECK(MetadataCache::SaveToCache(fit, fresh, true));

    ActivityDisplayData out;
    CHECK(MetadataCache::LoadFromCache(fit, out));
    CHECK_EQ(out.name, std::string("My Custom Name"));  // preserved
    CHECK_EQ(out.flags.size(), size_t(1));               // preserved
    if (!out.flags.empty()) CHECK_EQ(out.flags[0], std::string("IGNORED"));
    CHECK_EQ(out.distance, std::string("9.99 km"));      // refreshed

    std::remove(fit.c_str());
    std::remove(meta.c_str());
}

int main() {
    test_checksum();
    test_roundtrip_and_format();
    test_reads_wx_written_meta();
    test_preserve_name_and_flags();

    if (g_failures == 0) {
        std::cout << "test-core-metadata: ALL PASSED\n";
        return 0;
    }
    std::cerr << "test-core-metadata: " << g_failures << " FAILURE(S)\n";
    return 1;
}
