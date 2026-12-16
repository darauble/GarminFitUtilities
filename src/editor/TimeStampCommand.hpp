#pragma once
#include "IEditCommand.hpp"

#include <optional>
#include <string>

namespace darauble {

struct TimeStampSetOptions {
    std::string time;       // YYYY-MM-DD-HH:mm:ss
    std::string file;
    std::string newFile;
};

std::optional<TimeStampSetOptions> parseTimeStampSetArgs(int argc, char* argv[], std::string& error);


class TimeStampCommand: public IEditCommand {
public:
    TimeStampCommand() : 
        IEditCommand("timestamp")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void set(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble