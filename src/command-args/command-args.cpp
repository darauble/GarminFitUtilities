/**
 * Copied from https://github.com/AlexandreRouma/SDRPlusPlus and adjusted
 */
#include "command-args.hpp"
#include <filesystem>
#include <cstdio>

namespace darauble {

/*void CommandArgsParser::defineAll() {
#if defined(_WIN32)
        std::string root = ".";
        define('c', "con", "Show console on Windows");
#elif defined(IS_MACOS_BUNDLE)
        std::string root = (std::string)getenv("HOME") + "/Library/Application Support/sdrpp";
#elif defined(__ANDROID__)
        std::string root = "/storage/self/primary/sdrpp";
#else
        std::string root = (std::string)getenv("HOME") + "/.config/sdrpp";
#endif

        define('a', "addr", "Server mode address", "0.0.0.0");
        define('h', "help", "Show help");
        define('p', "port", "Server mode port", 5259);
        define('r', "root", "Root directory, where all config files are stored", std::filesystem::absolute(root).string());
        define('s', "server", "Run in server mode");
        define('\0', "autostart", "Automatically start the SDR after loading");
}*/

int CommandArgsParser::fail(const std::string& message) {
    errorMessage = message;

    if (printErrors) {
        printf("%s\n", message.c_str());
        showHelp();
    }

    return -1;
}

int CommandArgsParser::parse(int argc, char* argv[], int start) {
    errorMessage.clear();
    given.clear();
    positionalArgs.clear();

    bool onlyPositionals {false};

    for (int i = start; i < argc; i++) {
        std::string arg = argv[i];
        std::string inlineValue;
        bool hasInlineValue {false};

        if (onlyPositionals) {
            positionalArgs.push_back(arg);
            continue;
        }

        // Check for long and short name arguments
        if (arg == "--") {
            onlyPositionals = true;
            continue;
        }
        else if (!arg.rfind("--", 0)) {
            arg = arg.substr(2);

            size_t eq = arg.find('=');
            if (eq != std::string::npos) {
                inlineValue = arg.substr(eq + 1);
                hasInlineValue = true;
                arg = arg.substr(0, eq);
            }
        }
        else if (!arg.rfind("-", 0) && arg.size() == 2) {
            if (aliases.find(arg[1]) == aliases.end()) {
                return fail("Unknown argument: " + arg);
            }
            arg = aliases[arg[1]];
        }
        else if (allowPositionals) {
            positionalArgs.push_back(arg);
            continue;
        }
        else {
            return fail("Invalid argument: " + arg);
        }

        // Make sure the argument exists
        if (args.find(arg) == args.end()) {
            return fail("Unknown argument: --" + arg);
        }

        // Parse depending on type
        CLIArg& carg = args[arg];
        given.insert(arg);

        // Parse void since arg won't be needed
        if (carg.type == CLI_ARG_TYPE_VOID) {
            if (hasInlineValue) {
                return fail("Argument --" + arg + " does not take a value");
            }
            carg.bval = true;
            continue;
        }

        // If not void, make sure an argument is available and retrieve it
        if (!hasInlineValue) {
            if (i + 1 >= argc) {
                return fail("Missing value for argument --" + arg);
            }
            inlineValue = argv[++i];
        }

        std::string value = inlineValue;

        // Parse types that require parsing
        if (carg.type == CLI_ARG_TYPE_BOOL) {
            // Enforce lower case
            for (size_t j = 0; j < value.size(); j++) { value[j] = std::tolower(value[j]); }

            if (value == "true" || value == "on" || value == "1") {
                carg.bval = true;
            }
            else if (value == "false" || value == "off" || value == "0") {
                carg.bval = false;
            }
            else {
                return fail("Invalid value for --" + arg + ", expected bool (true, false, on, off, 1, 0)");
            }
        }
        else if (carg.type == CLI_ARG_TYPE_INT) {
            try {
                size_t pos {0};
                carg.ival = std::stoi(value, &pos);
                if (pos != value.size()) { throw std::invalid_argument(value); }
            }
            catch (const std::exception&) {
                return fail("Invalid value for --" + arg + ", failed to parse integer: " + value);
            }
        }
        else if (carg.type == CLI_ARG_TYPE_FLOAT) {
            try {
                size_t pos {0};
                carg.fval = std::stod(value, &pos);
                if (pos != value.size()) { throw std::invalid_argument(value); }
            }
            catch (const std::exception&) {
                return fail("Invalid value for --" + arg + ", failed to parse float: " + value);
            }
        }
        else if (carg.type == CLI_ARG_TYPE_STRING) {
            carg.sval = value;
        }
    }

    return 0;
}

void CommandArgsParser::showHelp() {
    for (auto const& [ln, arg] : args) {
        if (arg.alias) {
            printf("-%c --%s\t\t%s\n", arg.alias, ln.c_str(), arg.description.c_str());
        }
        else {
            printf("   --%s\t\t%s\n", ln.c_str(), arg.description.c_str());
        }
    }
}

} // namespace darauble
