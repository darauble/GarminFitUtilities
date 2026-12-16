#include "MessageCommand.hpp"
#include "binary-mapper.hpp"
#include "CliUtils.hpp"
#include "print-scanner.hpp"

#include <fit_profile.hpp>
#include <fit_profile_ext.hpp>

#include <algorithm>
#include <string>
#include <unordered_set>

namespace darauble {

namespace {

std::optional<uint16_t> parseNumber(const std::string& token) {
    if (token.empty() || !std::all_of(token.begin(), token.end(), ::isdigit)) {
        return std::nullopt;
    }

    try {
        int number = std::stoi(token);

        if (number >= 0 && number < FIT_UINT16_INVALID) {
            return static_cast<uint16_t>(number);
        }
    } catch (...) {
        // Too large
    }

    return std::nullopt;
}

bool isWildcard(const std::string& list) {
    return list.empty() || list == "*";
}

} // namespace

std::optional<MessageOptions> parseMessageArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('o', "offset", "Show every field's offset in the file");
    parser.define('r', "raw", "Show raw values (no date, duration or scale conversion)");
    parser.define('d', "degrees", "Show semicircle coordinates in degrees");
    parser.define('m', "messages", "Message names or numbers separated by |", "");
    parser.define('f', "fields", "Field names or numbers separated by | (one message only)", "");

    if (!cli::parseCommand(parser, argc, argv, 1, error)) {
        return std::nullopt;
    }

    MessageOptions options;
    PrintScanner::defaultOptions(options.print);
    options.print.offset = parser["offset"].b();
    options.print.raw = parser["raw"].b();
    options.print.degrees = parser["degrees"].b();
    options.messages = parser["messages"].s();
    options.fields = parser["fields"].s();
    options.file = parser.positionals()[0];

    return options;
}

std::optional<std::unordered_set<uint16_t>> resolveMessageFilter(const std::string& list, std::string& error) {
    std::unordered_set<uint16_t> messageFilter;

    if (isWildcard(list)) {
        return messageFilter;
    }

    for (const auto& token : cli::splitList(list)) {
        if (auto number = parseNumber(token)) {
            messageFilter.insert(*number);
        } else if (const auto* mesg = metadata::Profile::GetMesg(token)) {
            messageFilter.insert(mesg->num);
        } else {
            error = "Unknown message '" + token + "'";
            return std::nullopt;
        }
    }

    return messageFilter;
}

std::optional<std::unordered_set<uint16_t>> resolveFieldFilter(const std::unordered_set<uint16_t>& messages,
                                                               const std::string& list, std::string& error) {
    std::unordered_set<uint16_t> fieldFilter;

    if (isWildcard(list)) {
        return fieldFilter;
    }

    if (messages.size() != 1) {
        error = "--fields can be used only with exactly ONE message in --messages";
        return std::nullopt;
    }

    uint16_t messageNumber = *messages.begin();

    for (const auto& token : cli::splitList(list)) {
        if (auto number = parseNumber(token)) {
            fieldFilter.insert(*number);
            continue;
        }

        bool found {false};

        for (const auto* mesg : {fit::Profile::GetMesg(messageNumber), metadata::Profile::GetMesgExt(messageNumber)}) {
            if (!mesg) {
                continue;
            }

            for (FIT_UINT16 i = 0; i < mesg->numFields; i++) {
                std::string name = mesg->fields[i].name;

                if (name == token || (name.size() > 1 && name[0] == '+' && name.substr(1) == token)) {
                    fieldFilter.insert(mesg->fields[i].num);
                    found = true;
                }
            }
        }

        if (!found) {
            error = "Unknown field '" + token + "' in message " + std::to_string(messageNumber);
            return std::nullopt;
        }
    }

    return fieldFilter;
}

void MessageCommand::show(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseMessageArgs(argc, argv, error);
    std::optional<std::unordered_set<uint16_t>> messageFilter;
    std::optional<std::unordered_set<uint16_t>> fieldFilter;

    if (options) {
        messageFilter = resolveMessageFilter(options->messages, error);
    }

    if (messageFilter) {
        fieldFilter = resolveFieldFilter(*messageFilter, options->fields, error);
    }

    if (!fieldFilter) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(options->file);
        PrintScanner scanner(mapper, *messageFilter, *fieldFilter, options->print);
        scanner.scan();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void MessageCommand::help(int argc, char* argv[]) {
    std::cout << "Usage: " << argv[0] << " show message [--offset] [--raw] [--degrees] [--messages LIST] [--fields LIST] <file name>" << std::endl << std::endl;
    std::cout << "      Show all the messages in the file as tables." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -o, --offset         Show every field's offset in the file." << std::endl;
    std::cout << "  -r, --raw            Show raw values: no date/time, duration or scale conversion." << std::endl;
    std::cout << "  -d, --degrees        Show coordinates (\"semicircles\" fields) in degrees." << std::endl;
    std::cout << "  -m, --messages LIST  Show only the given messages. Message names (as per fit::Profile::mesgs)" << std::endl;
    std::cout << "                       or numbers, separated by |: \"file_id\", \"file_id|record\", \"0|20\"." << std::endl;
    std::cout << "  -f, --fields LIST    Show only the given fields, names or numbers separated by |." << std::endl;
    std::cout << "                       Requires exactly ONE message in --messages." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  " << argv[0] << " show message --offset activity.fit" << std::endl;
    std::cout << "  " << argv[0] << " show message --messages \"file_id|record\" activity.fit" << std::endl;
    std::cout << "  " << argv[0] << " show message --messages session --fields \"timestamp|start_time\" activity.fit" << std::endl;
    std::cout << "  " << argv[0] << " show message --degrees --messages record --fields \"timestamp|position_lat|position_long\" activity.fit" << std::endl;
}

const std::string MessageCommand::description() {
    return "show messages in a table";
}

} // namespace darauble
