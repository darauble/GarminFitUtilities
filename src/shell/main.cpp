#include <filesystem>
#include <iostream>
#include <string>

#include "App.hpp"
#include "ActivityScanner.hpp"
#include "TreeModel.hpp"
#include "core/DetailsBuilder.hpp"
#include "core/DataDirectoryResolver.hpp"
#include "core/SettingsManager.hpp"
#include "DownloadSession.hpp"
#include "HttpClient.hpp"

#include <cstdio>
#include <sstream>

#include "sports.hpp"
#include "flags.hpp"

namespace fs = std::filesystem;

#include "garmin-version.hpp"

// Resolve the start directory: first non-switch argument > last-used from
// settings > current working directory.
static std::string ResolveStartDir(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (!arg.empty() && arg[0] != '-') {
            std::error_code ec;
            if (fs::is_directory(arg, ec)) {
                return fs::absolute(arg, ec).lexically_normal().string();
            }
        }
    }

    std::string last = darauble::core::SettingsManager::Instance().GetLastDirectory();
    if (!last.empty() && fs::is_directory(last)) {
        return last;
    }

    return fs::current_path().string();
}

int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--version" || arg == "-V") {
            std::cout << "garmin-shell " << GARMIN_FIT_UTILITIES_VERSION_STRING << "\n";
            return 0;
        }
    }

    // Load shared JSON metadata (sports + flags), same file the GUI uses.
    std::string jsonPath = darauble::core::DataDirectoryResolver::FindDataFile("sports-metadata.json");
    if (jsonPath.empty()) {
        std::cerr << "Error: could not locate data/sports-metadata.json.\n"
                     "Run from the project directory or install the data files.\n";
        return 1;
    }

    std::string errorMsg;
    if (!darauble::metadata::Sports::LoadMetadata(jsonPath, errorMsg)) {
        std::cerr << "Error loading sports metadata: " << errorMsg << "\n";
        return 1;
    }
    if (!darauble::metadata::Flags::LoadMetadata(jsonPath, errorMsg)) {
        std::cerr << "Error loading flags metadata: " << errorMsg << "\n";
        return 1;
    }

    // Non-interactive self-test: exercises the full TUI data path (scan -> list ->
    // tree -> details) without a terminal. Used for automated verification.
    //   garmin-shell --selftest <dir>
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--selftest") {
            std::string dir = (i + 1 < argc) ? argv[i + 1] : fs::current_path().string();
            auto acts = garmin_shell::ActivityScanner::Scan(dir);
            std::cout << "SELFTEST scan dir: " << dir << "\n";
            std::cout << "SELFTEST activities: " << acts.size() << "\n";

            garmin_shell::TreeModel tf, tt;
            tf.Rebuild(acts, garmin_shell::TreeMode::Folder);
            tt.Rebuild(acts, garmin_shell::TreeMode::Time);
            std::cout << "SELFTEST folder-tree nodes: " << tf.Nodes().size() << "\n";
            std::cout << "SELFTEST time-tree nodes: " << tt.Nodes().size() << "\n";

            if (!acts.empty()) {
                const auto& a = acts.front();
                std::cout << "SELFTEST first: " << a.data.date << " | "
                          << a.data.name << " | " << a.data.sportName << "\n";
                darauble::core::ActivityDetails det;
                bool ok = darauble::core::DetailsBuilder::Build(a.data.fullPath, a.data.name, det);
                std::cout << "SELFTEST details built: " << (ok ? "yes" : "no")
                          << " sections: " << det.sections.size() << "\n";
                for (const auto& sec : det.sections) {
                    std::cout << "SELFTEST section: " << sec.title
                              << " rows: " << sec.rows.size() << "\n";
                }
            }
            std::cout << "SELFTEST OK\n";
            return 0;
        }
    }

    // Non-interactive Garmin Connect download (conflicts are always kept):
    //   garmin-shell --download <dir> <YYYY-MM> [--full]
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--download") {
            using namespace darauble::connect;
            if (i + 2 >= argc) {
                std::cerr << "Usage: garmin-shell --download <dir> <YYYY-MM> [--full]\n";
                return 2;
            }
            DownloadRequest req;
            req.targetDir = argv[i + 1];
            if (std::sscanf(argv[i + 2], "%d-%d", &req.year, &req.month) != 2) {
                std::cerr << "Invalid month: " << argv[i + 2] << "\n";
                return 2;
            }
            req.mode = (i + 3 < argc && std::string(argv[i + 3]) == "--full")
                           ? DownloadMode::FullMonth : DownloadMode::OnlyNewer;
            const std::string key = darauble::core::SettingsManager::Instance().GetPersonalApiKey();
            if (key.empty()) {
                std::cerr << "No Personal API key in settings.\n";
                return 2;
            }
            CurlHttpClient http;
            PersonalApiClient api(http, key);
            DownloadSession session(api, req);
            std::string error;
            std::streambuf* saved = std::cout.rdbuf();
            std::ostringstream quiet;  // parsers print debug traces
            std::cout.rdbuf(quiet.rdbuf());
            bool ok = session.Prepare([&](const std::string& msg, int done, int total) {
                std::cerr << "[" << done << "/" << total << "] " << msg << "\n";
                return true;
            }, error);
            if (ok) session.Commit(nullptr);
            std::cout.rdbuf(saved);
            if (!ok) {
                std::cerr << "Download failed: " << error << "\n";
                return 1;
            }
            std::cout << session.Summary();
            return 0;
        }
    }

    std::string startDir = ResolveStartDir(argc, argv);

    garmin_shell::App app(startDir);
    return app.Run();
}
