#include "ActivitiesCommand.hpp"

#include "activities.hpp"
#include "binary-mapper.hpp"
#include "CliUtils.hpp"
#include "directory-scanner.hpp"
#include "session-field-scanner.hpp"
#include "session-scanner.hpp"
#include "sports.hpp"
#include "table.hpp"

#include "core/ActivityDisplayBuilder.hpp"
#include "core/DataDirectoryResolver.hpp"
#include "core/DetailsBuilder.hpp"
#include "core/MetadataCache.hpp"

#include <algorithm>
#include <cstring>
#include <iomanip>
#include <map>
#include <stdexcept>
#include <streambuf>

namespace darauble {

const std::string ActivitiesCommand::NO_VALUE {"-"};
const std::string ActivitiesCommand::HEAD_FILE_NAME {ActivityScanner::HEAD_FILE_NAME};

namespace {

// Keys of a .meta sidecar that can be selected with --meta --fields.
const std::vector<std::string> META_KEYS {
    "checksum", "flags", "name", "sport_name", "sport", "sub_sport", "timestamp", "date",
    "duration", "distance", "speed_pace", "heart_rate", "laps", "impact_load", "ascent",
    "descent", "met", "product_id", "product_name", "sport_icon",
};

// Session fields whose (formatted) value the .meta file holds under another key.
// Derived from core::ActivityDisplayBuilder::PopulateFromScan(). These win over a
// direct key match, so e.g. "sport" shows sport_name, not the raw sport number.
const std::map<std::string, std::string> SESSION_TO_META {
    {"timestamp", "date"},
    {"sport", "sport_name"},
    {"total_timer_time", "duration"},
    {"total_distance", "distance"},
    {"avg_speed", "speed_pace"},
    {"enhanced_avg_speed", "speed_pace"},
    {"avg_heart_rate", "heart_rate"},
    {"num_laps", "laps"},
    {"impact_load", "impact_load"},
    {"+impact_load", "impact_load"},
    {"total_ascent", "ascent"},
    {"total_descent", "descent"},
};

// The garmin-disconnect / garmin-shell activity list (gui/panels/ActivitiesPanel.cpp).
const std::vector<std::pair<std::string, std::string>> META_LIST_COLUMNS {
    {"Date", "date"},
    {"Name", "name"},
    {"Sport", "sport_name"},
    {"Duration", "duration"},
    {"Work", "distance"},
    {"Result", "speed_pace"},
    {"Avg HR", "heart_rate"},
    {"Device", "product_name"},
};

bool isMetaKey(const std::string& name) {
    return std::find(META_KEYS.begin(), META_KEYS.end(), name) != META_KEYS.end();
}

// Sports metadata is only needed when a .meta has to be rebuilt from the FIT file.
void ensureSportsMetadata() {
    static bool attempted {false};

    if (attempted) {
        return;
    }

    attempted = true;

    std::string jsonPath = core::DataDirectoryResolver::FindDataFile("sports-metadata.json");
    std::string errorMsg;

    if (jsonPath.empty()) {
        std::cerr << "Warning: sports-metadata.json not found, sport names of activities without "
            "a valid .meta file may be missing." << std::endl;
    } else if (!metadata::Sports::LoadMetadata(jsonPath, errorMsg)) {
        std::cerr << "Warning: failed to load " << jsonPath << ": " << errorMsg << std::endl;
    }
}

// .meta key/values of a FIT file. A valid sidecar is read as is; otherwise the
// values are computed from the FIT file the same way the GUI/TUI would write them,
// keeping a user-edited name/flags of a stale sidecar. Nothing is written.
std::optional<std::map<std::string, std::string>> loadMetaValues(const std::string& fitPath) {
    if (core::MetadataCache::IsCacheValid(fitPath)) {
        auto values = core::MetadataCache::ReadMetaValues(fitPath);

        if (!values.empty()) {
            return values;
        }
    }

    ensureSportsMetadata();

    BinaryMapper mapper(fitPath);
    SessionScanner scanner(fitPath, mapper, SessionScanMode::LIST);
    scanner.scan();

    if (!scanner.hasData()) {
        return std::nullopt;
    }

    core::ActivityDisplayData data;
    core::ActivityDisplayBuilder::PopulateFromScan(data, scanner.getData());

    auto values = core::MetadataCache::ToKeyValues(data);
    values["checksum"] = std::to_string(core::MetadataCache::GetFitChecksum(fitPath));

    auto stale = core::MetadataCache::ReadMetaValues(fitPath);
    auto staleName = stale.find("name");
    auto staleFlags = stale.find("flags");

    if (staleName != stale.end() && !staleName->second.empty()) {
        values["name"] = staleName->second;
    }

    if (staleFlags != stale.end()) {
        values["flags"] = staleFlags->second;
    }

    return values;
}

class FieldsActivityHandler : public IFileHandler {
private:
    containers::Table& table;
    const std::vector<ActivityColumn>& columns;
    bool needMeta {false};
    std::vector<uint8_t> sessionFields;

public:
    FieldsActivityHandler(containers::Table& _table, const std::vector<ActivityColumn>& _columns) :
        table {_table},
        columns {_columns}
    {
        for (const auto& column : columns) {
            if (column.source == ActivityColumn::Source::Meta) {
                needMeta = true;
            } else {
                sessionFields.push_back(column.fieldNumber);
            }
        }
    }

    void handle(const fs::path& filename) override {
        std::unordered_map<std::string, std::string> row;
        row[ActivitiesCommand::HEAD_FILE_NAME] = filename.filename().string();

        try {
            std::map<std::string, std::string> metaValues;
            bool found {false};

            if (needMeta) {
                auto values = loadMetaValues(filename.string());

                if (values) {
                    metaValues = *values;
                    found = true;
                }
            }

            std::map<uint8_t, std::string> sessionValues;

            if (!sessionFields.empty()) {
                BinaryMapper mapper(filename);
                SessionFieldScanner sessionScanner(mapper, sessionFields);
                sessionScanner.scan();
                found = found || sessionScanner.hasSession();

                for (uint8_t fieldNumber : sessionFields) {
                    if (auto value = sessionScanner.value(fieldNumber)) {
                        sessionValues[fieldNumber] = *value;
                    }
                }
            }

            if (!found) {
                return;
            }

            for (const auto& column : columns) {
                std::string value;

                if (column.source == ActivityColumn::Source::Meta) {
                    auto it = metaValues.find(column.metaKey);

                    if (it != metaValues.end()) {
                        value = it->second;
                    }
                } else {
                    auto it = sessionValues.find(column.fieldNumber);

                    if (it != sessionValues.end()) {
                        value = it->second;
                    }
                }

                row[column.header] = value.empty() ? ActivitiesCommand::NO_VALUE : value;
            }
        } catch (const std::exception& e) {
            std::cerr << "Skipping " << filename.string() << ": " << e.what() << std::endl;
            return;
        }

        table.addRow(row);
    }
};

// Collects the FIT files found by the directory scanner.
class CollectingHandler : public IFileHandler {
public:
    std::vector<fs::path> files;

    void handle(const fs::path& filename) override {
        files.push_back(filename);
    }
};

// Silences the parsers' debug traces on std::cout/std::cerr while it lives.
class QuietStreams {
    class NullBuffer : public std::streambuf {
    protected:
        int overflow(int c) override { return traits_type::not_eof(c); }
    };
    NullBuffer sink;
    std::streambuf* savedOut;
    std::streambuf* savedErr;

public:
    QuietStreams() :
        savedOut {std::cout.rdbuf(&sink)},
        savedErr {std::cerr.rdbuf(&sink)}
    {}
    ~QuietStreams() {
        std::cout.rdbuf(savedOut);
        std::cerr.rdbuf(savedErr);
    }
};

} // namespace

std::optional<ActivitiesOptions> parseActivitiesArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('m', "meta", "Read activity data from .meta sidecar files");
    parser.define('f', "fields", "Session fields to show, separated by |", "");
    parser.define('\0', "list-fields", "List the field names usable with --fields");
    parser.define('d', "details", "Show the details view of each activity");

    if (parser.parse(argc, argv, cli::FIRST_ARG) != 0) {
        error = parser.error();
        return std::nullopt;
    }

    ActivitiesOptions options;
    options.meta = parser["meta"].b();
    options.listFields = parser["list-fields"].b();
    options.details = parser["details"].b();

    if (parser.isSet("fields")) {
        options.fields = cli::splitList(parser["fields"].s());

        if (options.fields.empty() || std::any_of(options.fields.begin(), options.fields.end(),
                                                  [](const std::string& f) { return f.empty(); })) {
            error = "--fields needs a non-empty list of field names separated by |, e.g. \"total_distance|avg_heart_rate\"";
            return std::nullopt;
        }
    }

    if (options.details && (options.meta || !options.fields.empty() || options.listFields)) {
        error = "--details cannot be combined with --meta, --fields or --list-fields";
        return std::nullopt;
    }

    const auto& positionals = parser.positionals();

    if (options.listFields) {
        if (!positionals.empty()) {
            error = "--list-fields takes no directory or file";
            return std::nullopt;
        }

        return options;
    }

    if (positionals.size() != 1) {
        error = positionals.empty() ? "Missing <directory|file>"
            : "Expected one <directory|file>, got " + std::to_string(positionals.size()) + " arguments";
        return std::nullopt;
    }

    options.path = positionals[0];

    return options;
}

std::optional<std::vector<ActivityColumn>> resolveActivityColumns(const ActivitiesOptions& options,
                                                                  std::string& error) {
    std::vector<ActivityColumn> columns;

    if (options.fields.empty()) {
        if (options.meta) {
            for (const auto& [header, key] : META_LIST_COLUMNS) {
                columns.push_back({header, ActivityColumn::Source::Meta, key, 0});
            }
        }

        return columns;
    }

    for (const auto& name : options.fields) {
        ActivityColumn column;
        column.header = name;

        auto alias = SESSION_TO_META.find(name);

        if (options.meta && alias != SESSION_TO_META.end()) {
            column.source = ActivityColumn::Source::Meta;
            column.metaKey = alias->second;
        } else if (options.meta && isMetaKey(name)) {
            column.source = ActivityColumn::Source::Meta;
            column.metaKey = name;
        } else if (auto fieldNumber = SessionFieldScanner::resolveField(name)) {
            column.source = ActivityColumn::Source::Session;
            column.fieldNumber = *fieldNumber;
        } else if (isMetaKey(name)) {
            error = "Field '" + name + "' is a .meta key and requires --meta";
            return std::nullopt;
        } else {
            error = "Unknown session field '" + name + "', see --list-fields";
            return std::nullopt;
        }

        columns.push_back(column);
    }

    return columns;
}

containers::Table buildActivitiesTable(const ActivitiesOptions& options) {
    std::string error;
    auto columns = resolveActivityColumns(options, error);

    if (!columns) {
        throw std::invalid_argument(error);
    }

    std::vector<std::string> header {ActivitiesCommand::HEAD_FILE_NAME};

    for (const auto& column : *columns) {
        header.push_back(column.header);
    }

    containers::Table table {header};
    FieldsActivityHandler handler {table, *columns};
    DirectoryScanner scanner {handler, { ".fit", ".fit.7z" }};

    scanner.scan(options.path);
    table.sortByColumn(ActivitiesCommand::HEAD_FILE_NAME);

    return table;
}

std::string buildActivitiesDetails(const ActivitiesOptions& options) {
    ensureSportsMetadata();  // warnings stay visible

    CollectingHandler handler;
    DirectoryScanner scanner {handler, { ".fit", ".fit.7z" }};
    scanner.scan(options.path);
    std::sort(handler.files.begin(), handler.files.end());

    std::string out;
    size_t count = 0;

    for (const auto& file : handler.files) {
        std::string path = file.string();
        auto meta = core::MetadataCache::ReadMetaValues(path);
        auto name = meta.find("name");

        core::ActivityDetails details;
        bool ok;
        {
            QuietStreams quiet;
            ok = core::DetailsBuilder::Build(path, name != meta.end() ? name->second : "", details);
        }
        if (!ok) {
            std::cerr << "Skipping " << path << ": cannot read activity details" << std::endl;
            continue;
        }

        if (count++ > 0) {
            out += "\n";
        }
        out += "==== " + path + " ====\n";
        out += core::DetailsBuilder::FormatText(details);
    }

    return out;
}

void ActivitiesCommand::show(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseActivitiesArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    if (options->listFields) {
        std::cout << "Session fields (--fields), from the FIT session message:" << std::endl;

        for (const auto& field : SessionFieldScanner::availableFields()) {
            std::cout << "  " << std::setw(3) << +field.num << "  " << field.name;

            if (!field.units.empty()) {
                std::cout << " [" << field.units << "]";
            }

            auto alias = SESSION_TO_META.find(field.name);
            if (alias != SESSION_TO_META.end()) {
                std::cout << "  (--meta: " << alias->second << ")";
            }

            std::cout << std::endl;
        }

        std::cout << std::endl << ".meta keys (--meta --fields):" << std::endl << " ";

        for (const auto& key : META_KEYS) {
            std::cout << " " << key;
        }

        std::cout << std::endl;
        return;
    }

    try {
        if (options->details) {
            std::cout << buildActivitiesDetails(*options);
            return;
        }

        if (!options->meta && options->fields.empty()) {
            containers::Table table {{ActivityScanner::HEAD_FILE_NAME, ActivityScanner::HEAD_ACTIVITY_NAME, ActivityScanner::HEAD_SPORT}};
            ActivityHandler handler {table};
            DirectoryScanner scanner {handler, { ".fit", ".fit.7z" }};

            scanner.scan(options->path);

            std::cout << "Found " << table.getData().size() << " activities." << std::endl;

            table.sortByColumn(ActivityScanner::HEAD_FILE_NAME);

            std::cout << table << std::endl;
            return;
        }

        containers::Table table = buildActivitiesTable(*options);

        std::cout << "Found " << table.getData().size() << " activities." << std::endl;
        std::cout << table << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

void ActivitiesCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " show activities [--meta] [--fields \"field1|field2|...\"] <directory|file>" << std::endl;
    std::cout << "  " << argv[0] << " show activities --details <directory|file>" << std::endl;
    std::cout << "  " << argv[0] << " show activities --list-fields" << std::endl << std::endl;
    std::cout << "  Scan the given directory (recursively) or a single file and show a table of activities." << std::endl;
    std::cout << "  Without switches: File Name, Activity Name and Sport (from the FIT sport message)." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -m, --meta           Show the garmin-disconnect/garmin-shell list (Date, Name, Sport, Duration," << std::endl;
    std::cout << "                       Work, Result, Avg HR, Device) from the .meta sidecar files. If a .meta" << std::endl;
    std::cout << "                       file is missing or outdated, the values are computed from the FIT file." << std::endl;
    std::cout << "                       .meta files are never written." << std::endl;
    std::cout << "  -f, --fields LIST    Show the given fields of the session message, names (or numbers)" << std::endl;
    std::cout << "                       separated by |. Values are taken from the first session of a file." << std::endl;
    std::cout << "                       With --meta, fields that the .meta file holds are read from it" << std::endl;
    std::cout << "                       (e.g. total_distance -> distance, avg_heart_rate -> heart_rate), and" << std::endl;
    std::cout << "                       .meta keys (name, met, product_name, ...) can be used as well." << std::endl;
    std::cout << "  -d, --details        Show the details of each activity, as garmin-shell shows them (F3):" << std::endl;
    std::cout << "                       Activity, Training Details, Other Metrics, Devices. The name is taken" << std::endl;
    std::cout << "                       from the .meta file. Cannot be combined with --meta or --fields." << std::endl;
    std::cout << "      --list-fields    List the session field names and .meta keys." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  " << argv[0] << " show activities ~/activities" << std::endl;
    std::cout << "  " << argv[0] << " show activities --meta ~/activities" << std::endl;
    std::cout << "  " << argv[0] << " show activities --details 2025-12-22-15-56-39.fit.7z" << std::endl;
    std::cout << "  " << argv[0] << " show activities --fields \"start_time|total_distance|avg_heart_rate\" ~/activities" << std::endl;
    std::cout << "  " << argv[0] << " show activities --meta --fields \"name|total_distance|total_calories\" ~/activities" << std::endl;
}

const std::string ActivitiesCommand::description() {
    return "display activities in the given directory or a single file";
}
} // namespace darauble
