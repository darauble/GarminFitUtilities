// Wx-free tests for core::IniFile / core::SettingsManager.
//
// Verifies:
//   1. INI round-trip (write then read yields identical values).
//   2. Unknown-key / unknown-section preservation across a load/save cycle
//      (so the GUI's FavoriteProducts etc. survive a TUI write).
//   3. wxConfig on-disk-format compatibility: a file laid out exactly like the
//      live ~/.garmin-disconnect (root keys before sections, [Group/Sub] headers)
//      parses to the expected values -> proves the STL side reads what wx wrote.
//   4. wxConfig path semantics: "/last_directory/gpx_export" maps to section
//      [last_directory] key gpx_export, matching what the GUI produces.
//   5. FavoriteProducts reads the GUI-written list, writes it back in the same
//      layout, and drops stale ProductN entries when the list shrinks.

#include "FavoriteProducts.hpp"
#include "IniFile.hpp"
#include "SettingsManager.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using darauble::core::FavoriteProducts;
using darauble::core::IniFile;
using darauble::core::SettingsManager;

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
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s;
}

static std::string tmpPath(const char* name) {
    return std::string("/tmp/garmin-shell-test-") + name;
}

// A byte-exact excerpt of the live wxConfig file layout.
static const char* kWxConfigSample =
    "map_osm_file=/media/x/lithuania-latest.osm.pbf\n"
    "hr_zone_threshold_1=134\n"
    "hr_zone_threshold_2=154\n"
    "[Directory]\n"
    "LastOpened=/media/x/workouts\n"
    "[Window]\n"
    "Width=1855\n"
    "Height=1050\n"
    "[FavoriteProducts]\n"
    "Count=2\n"
    "[FavoriteProducts/Product0]\n"
    "ID=3498\n"
    "Name=Rey\n"
    "[FavoriteProducts/Product1]\n"
    "ID=4575\n"
    "Name=Enduro 3\n"
    "[last_directory]\n"
    "gpx_export=/home/u/Desktop/gpx\n"
    "fit_save=/home/u/Desktop/fit\n";

static void test_ini_roundtrip() {
    std::string path = tmpPath("ini-roundtrip.ini");
    std::remove(path.c_str());

    {
        IniFile ini;
        ini.SetString("map_osm_file", "/tmp/x.pbf");   // root key
        ini.SetLong("hr_zone_threshold_1", 134);        // root key
        ini.SetString("/Directory/LastOpened", "/data/workouts");
        ini.SetLong("/Window/Width", 1855);
        ini.SetString("/last_directory/gpx_export", "/home/u/gpx");
        CHECK(ini.Save(path));
    }
    {
        IniFile ini;
        CHECK(ini.Load(path));
        CHECK_EQ(ini.GetString("map_osm_file"), std::string("/tmp/x.pbf"));
        CHECK_EQ(ini.GetLong("hr_zone_threshold_1"), 134L);
        CHECK_EQ(ini.GetString("/Directory/LastOpened"), std::string("/data/workouts"));
        CHECK_EQ(ini.GetLong("/Window/Width"), 1855L);
        CHECK_EQ(ini.GetString("/last_directory/gpx_export"), std::string("/home/u/gpx"));
    }
    std::remove(path.c_str());
}

static void test_wxconfig_format_read() {
    std::string path = tmpPath("wxconfig-sample.ini");
    { std::ofstream f(path, std::ios::binary); f << kWxConfigSample; }

    IniFile ini;
    CHECK(ini.Load(path));

    // Root-level keys (before any [section]).
    CHECK_EQ(ini.GetString("map_osm_file"), std::string("/media/x/lithuania-latest.osm.pbf"));
    CHECK_EQ(ini.GetLong("hr_zone_threshold_1"), 134L);
    CHECK_EQ(ini.GetLong("hr_zone_threshold_2"), 154L);

    // Sectioned keys via wxConfig path syntax.
    CHECK_EQ(ini.GetString("/Directory/LastOpened"), std::string("/media/x/workouts"));
    CHECK_EQ(ini.GetLong("/Window/Width"), 1855L);
    CHECK_EQ(ini.GetLong("/Window/Height"), 1050L);

    // Nested group [FavoriteProducts/Product0] -> section "FavoriteProducts/Product0".
    CHECK_EQ(ini.GetLong("FavoriteProducts/Count"), 2L);
    CHECK_EQ(ini.GetLong("FavoriteProducts/Product0/ID"), 3498L);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product0/Name"), std::string("Rey"));
    CHECK_EQ(ini.GetLong("FavoriteProducts/Product1/ID"), 4575L);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product1/Name"), std::string("Enduro 3"));

    // last_directory remembered dirs.
    CHECK_EQ(ini.GetString("/last_directory/gpx_export"), std::string("/home/u/Desktop/gpx"));
    CHECK_EQ(ini.GetString("/last_directory/fit_save"), std::string("/home/u/Desktop/fit"));

    std::remove(path.c_str());
}

static void test_unknown_key_preservation() {
    std::string path = tmpPath("preserve.ini");
    { std::ofstream f(path, std::ios::binary); f << kWxConfigSample; }

    // Simulate the TUI touching only ONE setting it cares about.
    {
        IniFile ini;
        CHECK(ini.Load(path));
        ini.SetString("/last_directory/gpx_export", "/new/gpx/dir");
        CHECK(ini.Save(path));
    }

    // Everything the TUI does not understand must still be present & intact.
    {
        IniFile ini;
        CHECK(ini.Load(path));
        CHECK_EQ(ini.GetString("/last_directory/gpx_export"), std::string("/new/gpx/dir"));
        // Preserved:
        CHECK_EQ(ini.GetString("map_osm_file"), std::string("/media/x/lithuania-latest.osm.pbf"));
        CHECK_EQ(ini.GetLong("FavoriteProducts/Count"), 2L);
        CHECK_EQ(ini.GetString("FavoriteProducts/Product0/Name"), std::string("Rey"));
        CHECK_EQ(ini.GetString("FavoriteProducts/Product1/Name"), std::string("Enduro 3"));
        CHECK_EQ(ini.GetLong("/Window/Height"), 1050L);
    }

    // The FavoriteProducts group content must survive verbatim in the raw file too.
    std::string content = readAll(path);
    CHECK(content.find("[FavoriteProducts/Product0]") != std::string::npos);
    CHECK(content.find("Name=Enduro 3") != std::string::npos);

    std::remove(path.c_str());
}

static void test_settings_manager_via_file() {
    std::string path = tmpPath("settings-mgr.ini");
    { std::ofstream f(path, std::ios::binary); f << kWxConfigSample; }

    SettingsManager& s = SettingsManager::Instance();
    s.SetFilePathForTesting(path);

    // Reads existing GUI-written values.
    CHECK_EQ(s.GetLastDirectory(), std::string("/media/x/workouts"));
    CHECK_EQ(s.GetInt("hr_zone_threshold_1", 0), 134);
    CHECK_EQ(s.GetString("/last_directory/fit_save", ""), std::string("/home/u/Desktop/fit"));

    // Writes (write-through) and preserves unknown keys.
    s.SetLastDirectory("/media/x/new-workouts");
    s.SetInt("hr_zone_threshold_1", 140);
    CHECK_EQ(s.GetLastDirectory(), std::string("/media/x/new-workouts"));
    CHECK_EQ(s.GetInt("hr_zone_threshold_1", 0), 140);

    // FavoriteProducts preserved after SettingsManager writes.
    IniFile ini;
    ini.Load(path);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product0/Name"), std::string("Rey"));

    std::remove(path.c_str());
}

static void test_favorite_products() {
    std::string path = tmpPath("favorites.ini");
    { std::ofstream f(path, std::ios::binary); f << kWxConfigSample; }
    SettingsManager::Instance().SetFilePathForTesting(path);

    // Reads the GUI-written list.
    auto favs = FavoriteProducts::Load();
    CHECK_EQ(favs.size(), size_t(2));
    CHECK_EQ(favs[0].id, 3498);
    CHECK_EQ(favs[1].name, std::string("Enduro 3"));
    CHECK_EQ(FavoriteProducts::FindName(4575), std::string("Enduro 3"));
    CHECK_EQ(FavoriteProducts::FindName(1), std::string(""));

    // Append (TUI add) -> same layout the GUI writes.
    favs.push_back({4024, "Forerunner 965"});
    FavoriteProducts::Save(favs);
    IniFile ini;
    ini.Load(path);
    CHECK_EQ(ini.GetLong("FavoriteProducts/Count"), 3L);
    CHECK_EQ(ini.GetLong("FavoriteProducts/Product2/ID"), 4024L);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product2/Name"), std::string("Forerunner 965"));

    // Remove the first (TUI delete) -> entries shift down, stale tail removed.
    favs.erase(favs.begin());
    FavoriteProducts::Save(favs);
    ini = IniFile();
    ini.Load(path);
    CHECK_EQ(ini.GetLong("FavoriteProducts/Count"), 2L);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product0/Name"), std::string("Enduro 3"));
    CHECK_EQ(ini.GetString("FavoriteProducts/Product1/Name"), std::string("Forerunner 965"));
    CHECK(!ini.HasKey("FavoriteProducts/Product2/ID"));
    CHECK(!ini.HasKey("FavoriteProducts/Product2/Name"));
    CHECK(readAll(path).find("[FavoriteProducts/Product2]") == std::string::npos);
    // Unrelated settings untouched.
    CHECK_EQ(ini.GetLong("hr_zone_threshold_1"), 134L);

    std::remove(path.c_str());
}

// Personal API key (Garmin Connect Personal API): stored under
// [PersonalAPI] ApiKey, whitespace/newlines (from a wrapped paste) stripped,
// settings file tightened to 0600 because it now holds a secret.
static void test_personal_api_key() {
    namespace fs = std::filesystem;
    std::string path = tmpPath("api-key.ini");
    { std::ofstream f(path, std::ios::binary); f << kWxConfigSample; }
    fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write |
                          fs::perms::group_read | fs::perms::group_write |
                          fs::perms::others_read, fs::perm_options::replace);
    SettingsManager& s = SettingsManager::Instance();
    s.SetFilePathForTesting(path);

    CHECK_EQ(s.GetPersonalApiKey(), std::string(""));

    // Normalization: a 134-char key pasted across wrapped lines / with spaces.
    std::string key;
    for (int i = 0; i < 134; ++i) key += "AbCdEfGhIjKlMnOpQrStUvWxYz0123456789-_.~+/="[i % 44];
    CHECK_EQ(key.size(), size_t(134));
    std::string pasted = "  " + key.substr(0, 50) + "\n" + key.substr(50, 50) + "\r\n\t" +
                         key.substr(100) + " \n";
    CHECK_EQ(SettingsManager::NormalizeApiKey(pasted), key);

    s.SetPersonalApiKey(pasted);
    CHECK_EQ(s.GetPersonalApiKey(), key);
    CHECK_EQ(s.GetString("/PersonalAPI/ApiKey", ""), key);

    // Exactly one line holds the key; layout is [PersonalAPI] ApiKey=...
    std::string content = readAll(path);
    CHECK(content.find("[PersonalAPI]\nApiKey=" + key + "\n") != std::string::npos);

    // Secret -> file must not be group/other readable.
    auto perms = fs::status(path).permissions();
    CHECK((perms & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
    CHECK((perms & fs::perms::owner_read) != fs::perms::none);

    // Permissions survive subsequent unrelated write-through saves.
    s.SetInt("hr_zone_threshold_2", 150);
    perms = fs::status(path).permissions();
    CHECK((perms & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
    CHECK_EQ(s.GetPersonalApiKey(), key);

    // Unrelated settings preserved.
    IniFile ini;
    ini.Load(path);
    CHECK_EQ(ini.GetString("FavoriteProducts/Product0/Name"), std::string("Rey"));
    CHECK_EQ(ini.GetLong("hr_zone_threshold_1"), 134L);

    // Clearing removes the key entirely.
    s.SetPersonalApiKey("   \n ");
    CHECK_EQ(s.GetPersonalApiKey(), std::string(""));
    CHECK(readAll(path).find("ApiKey=") == std::string::npos);

    std::remove(path.c_str());
}

int main() {
    test_ini_roundtrip();
    test_wxconfig_format_read();
    test_unknown_key_preservation();
    test_settings_manager_via_file();
    test_favorite_products();
    test_personal_api_key();

    if (g_failures == 0) {
        std::cout << "test-core-settings: ALL PASSED\n";
        return 0;
    }
    std::cerr << "test-core-settings: " << g_failures << " FAILURE(S)\n";
    return 1;
}
