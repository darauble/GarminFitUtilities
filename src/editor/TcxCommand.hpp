#pragma once

#include "IEditCommand.hpp"
#include <optional>
#include <string>
#include <cstdint>

namespace darauble {

struct TcxOptions {
    std::optional<uint8_t> sport;
    std::optional<uint8_t> subSport;
    std::string tcxFile;
    std::string fitFile;
};

std::optional<TcxOptions> parseTcxArgs(int argc, char* argv[], std::string& error);

class TcxCommand : public IEditCommand {
public:
    TcxCommand() : IEditCommand("tcx") {}

    virtual void convert(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;

    static std::optional<uint8_t> lookupSportInBiMap(const std::string& sportName);
    static std::optional<uint8_t> lookupSubsportInBiMap(const std::string& subsportName);

private:
    static std::string toUpperCase(const std::string& str);
};

} // namespace darauble
