#pragma once
#include "IEditCommand.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace darauble {

struct RawSetOptions {
    std::string type;       // u8, u16, u32, s
    uint64_t offset {0};
    std::string value;
    std::string file;
    std::string newFile;
};

std::optional<RawSetOptions> parseRawSetArgs(int argc, char* argv[], std::string& error);


class RawCommand : public IEditCommand {
public:
    RawCommand() : 
      IEditCommand("raw")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void set(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
