// Wx-free tests for compressed FIT files (*.fit.7z, compression/FitArchive) and the
// code paths that must treat them like plain *.fit files.
//
//   ./test-core-compress
//
// FIT files are synthesized in a temporary directory (no user data). If the 7-Zip
// command line tool is installed (7z), the archives are also checked with it.

#include "FitArchive.hpp"
#include "FitNaming.hpp"
#include "MetadataCache.hpp"
#include "ActivityDisplayBuilder.hpp"

#include "binary-mapper.hpp"
#include "directory-scanner.hpp"
#include "session-scanner.hpp"

#include <fit_decode.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace darauble;
namespace fs = std::filesystem;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond << std::endl; } } while (0)

#define CHECK_THROWS(expr) do { ++g_checks; bool _t = false; try { expr; } catch (const std::exception&) { _t = true; } \
    if (!_t) { ++g_failures; std::cerr << "FAIL line " << __LINE__ << ": no exception from " #expr << std::endl; } } while (0)

// Synthesized FIT activity (test-core-compress-fit.cpp: the writers' headers clash
// with binary-mapper.hpp, so they live in their own translation unit).
std::vector<uint8_t> makeFitBytes(uint64_t t0);

static void writeFile(const fs::path& p, const std::vector<uint8_t>& b) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

static std::vector<uint8_t> readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The Garmin SDK decoder accepts the bytes as a valid FIT file.
static bool sdkValid(const std::vector<uint8_t>& bytes) {
    std::istringstream in(std::string(bytes.begin(), bytes.end()));
    fit::Decode decode;
    return decode.CheckIntegrity(in);
}

static bool quietScan(const fs::path& p, core::ActivityDisplayData& out) {
    std::streambuf* saved = std::cout.rdbuf();
    std::ostringstream sink;
    std::cout.rdbuf(sink.rdbuf());
    bool ok = false;
    try {
        BinaryMapper mapper(p);
        SessionScanner scanner(p.string(), mapper, SessionScanMode::LIST);
        scanner.scan();
        if (scanner.hasData()) {
            core::ActivityDisplayBuilder::PopulateFromScan(out, scanner.getData());
            ok = true;
        }
    } catch (const std::exception&) {
    }
    std::cout.rdbuf(saved);
    return ok;
}

static void testPaths() {
    using namespace core;
    CHECK(IsCompressedFitPath("a/b/x.fit.7z"));
    CHECK(IsCompressedFitPath("X.FIT.7Z"));
    CHECK(!IsCompressedFitPath("x.fit"));
    CHECK(!IsCompressedFitPath("x.7z"));
    CHECK(IsFitPath("x.fit") && IsFitPath("x.FIT") && IsFitPath("x.fit.7z"));
    CHECK(!IsFitPath("x.gpx") && !IsFitPath("x.7z") && !IsFitPath("fit"));
    CHECK(UncompressedFitPath("d/x.fit.7z") == fs::path("d/x.fit"));
    CHECK(UncompressedFitPath("d/x.fit") == fs::path("d/x.fit"));
    CHECK(CompressedFitPath("d/x.fit") == fs::path("d/x.fit.7z"));
    CHECK(CompressedFitPath("d/x.fit.7z") == fs::path("d/x.fit.7z"));
    CHECK(FitStem("d/2026-10-01-06-55-58.fit.7z") == "2026-10-01-06-55-58");
    CHECK(FitStem("d/a.b.fit") == "a.b");
    CHECK(FitExtensionOf("x.fit.7z") == ".fit.7z" && FitExtensionOf("x.fit") == ".fit");

    CHECK(MetadataCache::GetMetaFilePath("/d/x.fit") == "/d/x.meta");
    CHECK(MetadataCache::GetMetaFilePath("/d/x.fit.7z") == "/d/x.meta");
}

static void testArchiveInMemory() {
    using namespace core;
    std::vector<uint8_t> data(200000);
    std::mt19937 rng(42);
    for (size_t i = 0; i < data.size(); i++) data[i] = static_cast<uint8_t>(i % 97 == 0 ? rng() : i % 13);
    std::vector<uint8_t> a = Compress7z("x.fit", data.data(), data.size(), 1700000000);
    CHECK(a.size() > 6 && a[0] == '7' && a[1] == 'z' && a[2] == 0xBC && a[3] == 0xAF);
    CHECK(a.size() < data.size() / 4);
    CHECK(Extract7z(a.data(), a.size()) == data);

    // Incompressible data still round-trips.
    std::vector<uint8_t> noise(5000);
    for (auto& b : noise) b = static_cast<uint8_t>(rng());
    std::vector<uint8_t> n = Compress7z("noise.fit", noise.data(), noise.size());
    CHECK(Extract7z(n.data(), n.size()) == noise);

    // Garbage is rejected.
    std::vector<uint8_t> junk = {'n', 'o', 't', ' ', 'a', 'n', ' ', 'a', 'r', 'c', 'h', 'i', 'v', 'e'};
    CHECK_THROWS(Extract7z(junk.data(), junk.size()));
}

static void testCompressFile(const fs::path& dir) {
    using namespace core;
    const std::vector<uint8_t> original = makeFitBytes(1764000000ULL);
    CHECK(sdkValid(original));

    const fs::path fit = dir / "2025-11-24-17-00-00.fit";
    writeFile(fit, original);
    // An old modification time, which the archive must keep.
    struct timespec times[2] = {{1700000000, 0}, {1700000000, 0}};
    ::utimensat(AT_FDCWD, fit.c_str(), times, 0);

    // .meta for the plain file, with a user name and flags.
    ActivityDisplayData data;
    CHECK(quietScan(fit, data));
    data.name = "Evening walk";
    data.flags = {"race"};
    CHECK(MetadataCache::SaveToCache(fit.string(), data, false));
    CHECK(MetadataCache::IsCacheValid(fit.string()));
    const uint16_t crcPlain = MetadataCache::GetFitChecksum(fit.string());

    CompressResult r = CompressFitFile(fit);
    CHECK(r.ok);
    const fs::path z = dir / "2025-11-24-17-00-00.fit.7z";
    CHECK(r.output == z);
    CHECK(fs::exists(z));
    CHECK(!fs::exists(fit));
    CHECK(r.originalSize == original.size());
    CHECK(r.compressedSize == fs::file_size(z));
    CHECK(r.compressedSize < original.size() / 2);
    struct stat st {};
    CHECK(::stat(z.c_str(), &st) == 0 && st.st_mtime == 1700000000);
    // No part files left behind.
    int entries = 0;
    for (const auto& e : fs::directory_iterator(dir)) { (void)e; ++entries; }
    CHECK(entries == 2);  // x.fit.7z + x.meta

    // Reading is transparent.
    CHECK(ReadFitBytes(z) == original);
    BinaryMapper mapper(z);
    CHECK(mapper.size() == original.size());
    CHECK(std::equal(original.begin(), original.end(), mapper.data().get()));

    // The .meta stays valid: same sidecar, same content checksum, name and flags kept.
    CHECK(MetadataCache::GetFitChecksum(z.string()) == crcPlain);
    CHECK(MetadataCache::GetFitChecksum(z.string()) == crcPlain);  // memoized path
    CHECK(MetadataCache::IsCacheValid(z.string()));
    ActivityDisplayData loaded;
    CHECK(MetadataCache::LoadFromCache(z.string(), loaded));
    CHECK(loaded.name == "Evening walk");
    CHECK(loaded.HasFlag("race"));

    ActivityDisplayData scanned;
    CHECK(quietScan(z, scanned));
    CHECK(scanned.sportName == data.sportName && scanned.distance == data.distance &&
          scanned.timestamp == data.timestamp);

    // Refusals.
    CHECK(!CompressFitFile(z).ok);                      // already compressed
    CHECK(!CompressFitFile(dir / "missing.fit").ok);    // no such file
    writeFile(fit, original);                            // x.fit next to x.fit.7z
    CompressResult again = CompressFitFile(fit);
    CHECK(!again.ok);
    CHECK(fs::exists(fit) && readFile(z).size() == r.compressedSize);  // nothing overwritten
    fs::remove(fit);

    // Interoperability with 7-Zip itself, when installed.
    if (std::system("command -v 7z >/dev/null 2>&1") == 0) {
        std::string cmd = "7z t -bso0 -bse0 '" + z.string() + "'";
        CHECK(std::system(cmd.c_str()) == 0);
        fs::path out = dir / "x7";
        cmd = "7z e -bso0 -bse0 -o'" + out.string() + "' '" + z.string() + "'";
        CHECK(std::system(cmd.c_str()) == 0);
        CHECK(readFile(out / "2025-11-24-17-00-00.fit") == original);
        fs::remove_all(out);
        // And the other way round: an archive made by 7z is read.
        fs::path plain = dir / "by7z.fit";
        writeFile(plain, original);
        cmd = "cd '" + dir.string() + "' && 7z a -bso0 -bse0 -mx9 by7z.fit.7z by7z.fit";
        CHECK(std::system(cmd.c_str()) == 0);
        CHECK(ReadFitBytes(dir / "by7z.fit.7z") == original);
        fs::remove(plain);
        fs::remove(dir / "by7z.fit.7z");
    } else {
        std::cout << "  (7z not installed: interoperability checks skipped)" << std::endl;
    }
}

// .meta of a .fit.7z: compressed_size/compressed_mtime let IsCacheValid skip the
// decompression; a changed archive falls back to the checksum.
static void testCompressedStamp(const fs::path& dir) {
    using namespace core;
    const std::vector<uint8_t> original = makeFitBytes(1764100000ULL);
    const fs::path fit = dir / "stamp.fit";
    writeFile(fit, original);
    struct timespec times[2] = {{1700000000, 0}, {1700000000, 0}};
    ::utimensat(AT_FDCWD, fit.c_str(), times, 0);

    ActivityDisplayData data;
    CHECK(quietScan(fit, data));
    data.name = "Stamped";
    CHECK(MetadataCache::SaveToCache(fit.string(), data, false));
    const fs::path meta = MetadataCache::GetMetaFilePath(fit.string());
    auto values = MetadataCache::ReadMetaValues(fit.string());
    CHECK(values.count("compressed_size") == 0 && values.count("compressed_mtime") == 0);

    CompressResult r = CompressFitFile(fit);
    CHECK(r.ok);
    const fs::path z = r.output;
    CHECK(MetadataCache::StampCompressed(z.string()));
    values = MetadataCache::ReadMetaValues(z.string());
    CHECK(values["compressed_size"] == std::to_string(fs::file_size(z)));
    CHECK(values["compressed_mtime"] == "1700000000");
    CHECK(values["name"] == "Stamped");
    const std::string checksum = values["checksum"];
    CHECK(checksum == std::to_string(MetadataCache::GetFitChecksum(z.string())));

    auto readText = [](const fs::path& p) {
        std::vector<uint8_t> b = readFile(p);
        return std::string(b.begin(), b.end());
    };
    auto writeText = [](const fs::path& p, const std::string& t) {
        writeFile(p, std::vector<uint8_t>(t.begin(), t.end()));
    };
    auto withChecksum = [&](const std::string& text, const std::string& value) {
        size_t a = text.find("\nchecksum=") + 1;
        size_t b = text.find('\n', a);
        return text.substr(0, a) + "checksum=" + value + text.substr(b);
    };
    const std::string stamped = readText(meta);

    // Matching stamps: the checksum is not consulted (a wrong one still passes).
    writeText(meta, withChecksum(stamped, "1"));
    CHECK(MetadataCache::IsCacheValid(z.string()));

    // A changed archive (new mtime) falls back to the checksum.
    struct timespec later[2] = {{1700000100, 0}, {1700000100, 0}};
    ::utimensat(AT_FDCWD, z.c_str(), later, 0);
    CHECK(!MetadataCache::IsCacheValid(z.string()));
    CHECK(!MetadataCache::IsCacheValid(z.string(), true));
    CHECK(readText(meta) == withChecksum(stamped, "1"));  // invalid: nothing written

    // Correct checksum, outdated stamps: valid; read-only callers do not write.
    writeText(meta, stamped);
    CHECK(MetadataCache::IsCacheValid(z.string()));
    CHECK(readText(meta) == stamped);
    // A scan (stampCompressed) refreshes the stamps and keeps everything else.
    CHECK(MetadataCache::IsCacheValid(z.string(), true));
    values = MetadataCache::ReadMetaValues(z.string());
    CHECK(values["compressed_mtime"] == "1700000100");
    CHECK(values["name"] == "Stamped" && values["checksum"] == checksum);
    writeText(meta, withChecksum(readText(meta), "1"));
    CHECK(MetadataCache::IsCacheValid(z.string()));  // now via the stamps again

    // A .meta without stamps (compressed before they existed) gets them on a scan.
    writeText(meta, stamped.substr(0, stamped.find("compressed_")));
    CHECK(MetadataCache::IsCacheValid(z.string()));
    CHECK(MetadataCache::ReadMetaValues(z.string()).count("compressed_size") == 0);
    CHECK(MetadataCache::IsCacheValid(z.string(), true));
    CHECK(MetadataCache::ReadMetaValues(z.string())["compressed_mtime"] == "1700000100");

    // SaveToCache on a .fit.7z writes them too; a plain .fit never gets them.
    fs::remove(meta);
    CHECK(MetadataCache::SaveToCache(z.string(), data, false));
    values = MetadataCache::ReadMetaValues(z.string());
    CHECK(values["compressed_size"] == std::to_string(fs::file_size(z)));
    CHECK(values["compressed_mtime"] == "1700000100");
    CHECK(!MetadataCache::StampCompressed(fit.string()));

    fs::remove(z);
    fs::remove(meta);
}

static void testWriteCompressed(const fs::path& dir) {
    using namespace core;
    const std::vector<uint8_t> original = makeFitBytes(1764100000ULL);

    // WriteFitBytes compresses for a .fit.7z name.
    fs::path z = dir / "written.fit.7z";
    WriteFitBytes(z, original);
    std::vector<uint8_t> raw = readFile(z);
    CHECK(raw.size() > 2 && raw[0] == '7' && raw[1] == 'z');
    CHECK(ReadFitBytes(z) == original);

    // BinaryMapper::save: plain and compressed outputs from a compressed input.
    BinaryMapper m(z);
    m.save(dir / "saved.fit");
    m.save(dir / "saved.fit.7z");
    CHECK(readFile(dir / "saved.fit") == original);
    CHECK(ReadFitBytes(dir / "saved.fit.7z") == original);
    CHECK(sdkValid(ReadFitBytes(dir / "saved.fit.7z")));

    // A .fit.7z that is not an archive fails with a clear error.
    writeFile(dir / "broken.fit.7z", original);
    CHECK_THROWS(BinaryMapper(dir / "broken.fit.7z"));
    CHECK(MetadataCache::GetFitChecksum((dir / "broken.fit.7z").string()) == 0);
    CHECK(!MetadataCache::IsCacheValid((dir / "broken.fit.7z").string()));
    fs::remove(dir / "broken.fit.7z");

    for (const char* f : {"written.fit.7z", "saved.fit", "saved.fit.7z"}) fs::remove(dir / f);
}

static void testRenameAndScans(const fs::path& dir) {
    using namespace core;
    const fs::path sub = dir / "rename";
    fs::create_directories(sub / ".hidden");
    const std::vector<uint8_t> original = makeFitBytes(1764200000ULL);

    // Rename a compressed file to its date name: keeps .fit.7z and moves x.meta.
    WriteFitBytes(sub / "upload.fit.7z", original);
    {
        std::ofstream meta(sub / "upload.meta");
        meta << "# test\n\nname=Kept\n";
    }
    RenameResult rr = RenameFitToDate((sub / "upload.fit.7z").string());
    CHECK(rr.status == RenameStatus::Renamed);
    const fs::path expected = sub / (DateBaseName(1764200000) + ".fit.7z");
    CHECK(rr.newPath == expected.string());
    CHECK(fs::exists(expected));
    CHECK(fs::exists(sub / (DateBaseName(1764200000) + ".meta")));
    CHECK(!fs::exists(sub / "upload.meta"));
    CHECK(ReadFitFileId(expected.string()).found);

    // FindUncompressedFits: plain *.fit only, hidden files/dirs skipped, recursive.
    writeFile(sub / "a.fit", original);
    writeFile(sub / ".hidden.fit", original);
    writeFile(sub / ".hidden" / "b.fit", original);
    fs::create_directories(sub / "deeper");
    writeFile(sub / "deeper" / "c.FIT", original);
    auto found = FindUncompressedFits(sub, true);
    CHECK(found.size() == 2);
    CHECK(found.size() == 2 && found[0] == sub / "a.fit" && found[1] == sub / "deeper" / "c.FIT");
    CHECK(FindUncompressedFits(sub, false).size() == 1);

    // DirectoryScanner (garmin-edit): file name suffix filters.
    struct Collect : IFileHandler {
        std::vector<fs::path> files;
        void handle(const fs::path& p) override { files.push_back(p); }
    } collect;
    DirectoryScanner scanner(collect, {".fit", ".fit.7z"});
    scanner.scan(sub);
    // a.fit, .hidden.fit, .hidden/b.fit, deeper/c.FIT and the renamed .fit.7z.
    CHECK(collect.files.size() == 5);
    Collect onlyFit;
    DirectoryScanner fitOnly(onlyFit, {".fit"});
    fitOnly.scan(expected);
    CHECK(onlyFit.files.empty());
    fs::remove_all(sub);
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    std::string tmpl = (fs::temp_directory_path() / "test-core-compress-XXXXXX").string();
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (!mkdtemp(buf.data())) {
        std::cerr << "Cannot create a temporary directory" << std::endl;
        return 1;
    }
    const fs::path dir(buf.data());

    testPaths();
    testArchiveInMemory();
    testCompressFile(dir);
    testCompressedStamp(dir);
    testWriteCompressed(dir);
    testRenameAndScans(dir);

    fs::remove_all(dir);

    if (g_failures) {
        std::cerr << g_failures << " of " << g_checks << " checks FAILED" << std::endl;
        return 1;
    }
    std::cout << "ALL PASSED (" << g_checks << " checks)" << std::endl;
    return 0;
}
