#pragma once

#include "IEditCommand.hpp"

namespace darauble {

class ConvertCommand : public IEditCommand {
public:
    ConvertCommand() : IEditCommand("convert") {}

    virtual void convert(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
