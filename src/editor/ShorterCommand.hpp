#pragma once
#include "IEditCommand.hpp"

#include <optional>
#include <string>

namespace darauble {

struct ShorterReplaceOptions {
    std::optional<double> start;   // seconds from the activity start
    std::optional<double> end;     // seconds from the activity start
    std::string inputFile;
    std::string outputFile;
};

std::optional<ShorterReplaceOptions> parseShorterReplaceArgs(int argc, char* argv[], std::string& error);

class ShorterCommand final : public IEditCommand {
public:
    ShorterCommand() :
        IEditCommand("shorter")
    {}

    virtual void replace(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
