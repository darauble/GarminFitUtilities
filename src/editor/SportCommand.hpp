#pragma once
#include "IEditCommand.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace darauble {

struct SportReplaceOptions {
    uint8_t sport {0};
    std::optional<uint8_t> subSport;
    std::string inputFile;
    std::string outputFile;
};

std::optional<SportReplaceOptions> parseSportReplaceArgs(int argc, char* argv[], std::string& error);


class SportCommand final : public IEditCommand {
public:
    SportCommand() :
        IEditCommand("sport")
    {}

    virtual void replace(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble