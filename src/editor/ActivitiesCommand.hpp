#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "IEditCommand.hpp"
#include "table.hpp"

namespace darauble {

struct ActivitiesOptions {
    std::string path;                 // directory or a single FIT file
    bool meta {false};                // --meta: read from .meta sidecars
    bool listFields {false};          // --list-fields
    bool details {false};             // --details: the garmin-shell details view
    std::vector<std::string> fields;  // --fields "a|b|c", as typed
};

// Where a column's value comes from.
struct ActivityColumn {
    enum class Source { Meta, Session };

    std::string header;               // column header (the name as typed)
    Source source {Source::Session};
    std::string metaKey;              // Source::Meta
    uint8_t fieldNumber {0};          // Source::Session
};

// Parse "garmin-edit show activities ..." arguments. std::nullopt + error on failure.
std::optional<ActivitiesOptions> parseActivitiesArgs(int argc, char* argv[], std::string& error);

// Resolve the columns (after "File Name") for --meta and/or --fields.
// std::nullopt + error for unknown fields or .meta-only fields without --meta.
std::optional<std::vector<ActivityColumn>> resolveActivityColumns(const ActivitiesOptions& options,
                                                                  std::string& error);

// Build the activities table for --meta/--fields modes (never writes .meta files).
// Throws std::invalid_argument for bad fields, std::runtime_error for a bad path.
containers::Table buildActivitiesTable(const ActivitiesOptions& options);

// The --details text of each activity (the garmin-shell F3 view), sorted by path.
// The name comes from the .meta sidecar (even a stale one). Never writes .meta files.
// Throws std::runtime_error for a bad path.
std::string buildActivitiesDetails(const ActivitiesOptions& options);

class ActivitiesCommand : public IEditCommand {

public:
    // Values of absent/invalid fields.
    static const std::string NO_VALUE;
    static const std::string HEAD_FILE_NAME;

    ActivitiesCommand() :
        IEditCommand("activities")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
