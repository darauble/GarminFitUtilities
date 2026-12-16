/**
 * Copied from https://github.com/AlexandreRouma/SDRPlusPlus and adjusted
 */
#pragma once
#include <string>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace darauble {

enum CLIArgType {
    CLI_ARG_TYPE_INVALID,
    CLI_ARG_TYPE_VOID,
    CLI_ARG_TYPE_BOOL,
    CLI_ARG_TYPE_INT,
    CLI_ARG_TYPE_FLOAT,
    CLI_ARG_TYPE_STRING
};

class CommandArgsParser;

class CLIArg {
public:
    CLIArg() {
        type = CLI_ARG_TYPE_INVALID;
    }

    CLIArg(char al, std::string desc) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_VOID;
        bval = false;
    }

    CLIArg(char al, std::string desc, bool b) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_BOOL;
        bval = b;
    }

    CLIArg(char al, std::string desc, int i) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_INT;
        ival = i;
    }

    CLIArg(char al, std::string desc, double f) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_FLOAT;
        fval = f;
    }

    CLIArg(char al, std::string desc, std::string s) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_STRING;
        sval = s;
    }

    CLIArg(char al, std::string desc, const char* s) {
        alias = al;
        description = desc;
        type = CLI_ARG_TYPE_STRING;
        sval = s;
    }

    operator bool() const {
        if (type != CLI_ARG_TYPE_BOOL && type != CLI_ARG_TYPE_VOID) { throw std::runtime_error("Not a bool"); }
        return bval;
    }

    operator int() const {
        if (type != CLI_ARG_TYPE_INT) { throw std::runtime_error("Not an int"); }
        return ival;
    }

    operator float() const {
        if (type != CLI_ARG_TYPE_FLOAT) { throw std::runtime_error("Not a float"); }
        return (float)fval;
    }

    operator double() const {
        if (type != CLI_ARG_TYPE_FLOAT) { throw std::runtime_error("Not a double"); }
        return fval;
    }

    operator std::string() const {
        if (type != CLI_ARG_TYPE_STRING) { throw std::runtime_error("Not a string"); }
        return sval;
    }

    bool b() {
        if (type != CLI_ARG_TYPE_BOOL && type != CLI_ARG_TYPE_VOID) { throw std::runtime_error("Not a bool"); }
        return bval;
    }

    int i() {
        if (type != CLI_ARG_TYPE_INT) { throw std::runtime_error("Not an int"); }
        return ival;
    }

    float f() {
        if (type != CLI_ARG_TYPE_FLOAT) { throw std::runtime_error("Not a float"); }
        return (float)fval;
    }

    double d() {
        if (type != CLI_ARG_TYPE_FLOAT) { throw std::runtime_error("Not a float"); }
        return fval;
    }

    const std::string& s() {
        if (type != CLI_ARG_TYPE_STRING) { throw std::runtime_error("Not a string"); }
        return sval;
    }

    friend CommandArgsParser;

    CLIArgType type;
    char alias;
    std::string description;

private:
    bool bval;
    int ival;
    std::string sval;
    double fval;
};

class CommandArgsParser {
public:
    void define(char shortName, std::string name, std::string desc) {
        args[name] = CLIArg(shortName, desc);
        if (shortName) { aliases[shortName] = name; }
    }

    // void defineAll();   

    template<class T>
    void define(char shortName, std::string name, std::string desc, T defValue) {
        args[name] = CLIArg(shortName, desc, defValue);
        if (shortName) { aliases[shortName] = name; }
    }

    // Accept non-switch arguments (collected in positionals()) instead of failing.
    void setAllowPositionals(bool allow) { allowPositionals = allow; }

    // Print the error and the help on a parse failure (legacy behaviour, default on).
    void setPrintErrors(bool print) { printErrors = print; }

    // Parse argv[start..argc). Supports "--name value", "--name=value", "-n value"
    // and "--" (everything after it is positional). Returns 0 on success, -1 on error.
    int parse(int argc, char* argv[], int start = 1);
    void showHelp();

    CLIArg operator[](std::string name) {
        return args[name];
    }

    // True if the switch was given on the command line (not just defaulted).
    bool isSet(const std::string& name) const {
        return given.find(name) != given.end();
    }

    const std::vector<std::string>& positionals() const {
        return positionalArgs;
    }

    const std::string& error() const {
        return errorMessage;
    }

private:
    std::map<std::string, CLIArg> args;
    std::map<char, std::string> aliases;
    std::set<std::string> given;
    std::vector<std::string> positionalArgs;
    std::string errorMessage;
    bool allowPositionals {false};
    bool printErrors {true};

    int fail(const std::string& message);
};

} // namespace darauble
