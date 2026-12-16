#pragma once

#include "IEditCommand.hpp"

namespace darauble {

class DistanceCommand : public IEditCommand {

public:
    DistanceCommand() :
        IEditCommand("distance")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble