#pragma once

#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "command-args.hpp"

namespace darauble::cli {

// Index of the first command-specific argument: garmin-edit <action> <command> ...
constexpr int FIRST_ARG = 3;

// Split "a|b|c" into trimmed tokens. Empty tokens are kept (as ""), so callers
// can reject inputs like "a||b".
inline std::vector<std::string> splitList(const std::string& list, char separator = '|') {
    std::vector<std::string> tokens;
    std::istringstream stream(list);
    std::string token;

    while (std::getline(stream, token, separator)) {
        size_t first = token.find_first_not_of(" \t");
        size_t last = token.find_last_not_of(" \t");
        tokens.push_back(first == std::string::npos ? "" : token.substr(first, last - first + 1));
    }

    return tokens;
}

// True if the command was called as "... <command> help" or with --help / -h
// anywhere among its arguments.
inline bool wantsHelp(int argc, char* argv[]) {
    if (argc == FIRST_ARG + 1 && std::strcmp(argv[FIRST_ARG], "help") == 0) {
        return true;
    }

    for (int i = FIRST_ARG; i < argc; i++) {
        if (std::strcmp(argv[i], "--") == 0) {
            break;
        }
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            return true;
        }
    }

    return false;
}

// A parser set up for an editor command: positionals allowed, errors returned
// to the caller instead of being printed.
inline CommandArgsParser makeParser() {
    CommandArgsParser parser;
    parser.setAllowPositionals(true);
    parser.setPrintErrors(false);
    parser.define('h', "help", "Show help");
    return parser;
}

// Parse argv[FIRST_ARG..] and check the positional count. Returns false and fills
// `error` on failure.
inline bool parseCommand(CommandArgsParser& parser, int argc, char* argv[], size_t positionals,
                         std::string& error) {
    if (parser.parse(argc, argv, FIRST_ARG) != 0) {
        error = parser.error();
        return false;
    }

    if (parser.positionals().size() != positionals) {
        error = "Expected " + std::to_string(positionals) + " file argument(s), got "
            + std::to_string(parser.positionals().size());
        if (!parser.positionals().empty()) {
            error += ":";
            for (const auto& p : parser.positionals()) {
                error += " '" + p + "'";
            }
        }
        return false;
    }

    return true;
}

} // namespace darauble::cli
