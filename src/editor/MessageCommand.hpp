#pragma once
#include "IEditCommand.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>

#include "print-scanner.hpp"

namespace darauble {

struct MessageOptions {
    PrintScannerOptions print;
    std::string messages;   // --messages "file_id|20" ("" = all)
    std::string fields;     // --fields "timestamp|253" ("" = all)
    std::string file;
};

// Parse "garmin-edit show message ..." arguments. std::nullopt + error on failure.
std::optional<MessageOptions> parseMessageArgs(int argc, char* argv[], std::string& error);

// Message names (fit::Profile + fit_profile_ext) or numbers separated by |.
// Empty or "*" = no filter. std::nullopt + error for unknown messages.
std::optional<std::unordered_set<uint16_t>> resolveMessageFilter(const std::string& list, std::string& error);

// Field names or numbers of the ONE message in `messages`, separated by |.
// Empty or "*" = no filter. std::nullopt + error for unknown fields or if
// `messages` doesn't hold exactly one message.
std::optional<std::unordered_set<uint16_t>> resolveFieldFilter(const std::unordered_set<uint16_t>& messages,
                                                               const std::string& list, std::string& error);

class MessageCommand : public IEditCommand {
public:
    MessageCommand() : IEditCommand("message") {}

    virtual void show(int argc, char* argv[]) override;
    // virtual void set(int argc, char* argv[]) override;
    // virtual void replace(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
