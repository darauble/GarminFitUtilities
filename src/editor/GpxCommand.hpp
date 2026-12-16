#pragma once

#include "IEditCommand.hpp"
#include "TrackReplacer.hpp"

#include <optional>
#include <string>

namespace darauble {

struct GpxShowOptions {
    bool distance {false};
    std::string gpxFile;
};

struct GpxReplaceOptions {
    bool sessionOnly {false};
    bool advanced {false};
    std::optional<GeoPoint> moveTo;   // --move LAT LON
    std::string fitFile;
    std::string gpxFile;              // empty: move the activity's own track (--move only)
    std::string newFitFile;
};

std::optional<GpxShowOptions> parseGpxShowArgs(int argc, char* argv[], std::string& error);
std::optional<GpxReplaceOptions> parseGpxReplaceArgs(int argc, char* argv[], std::string& error);

class GpxCommand : public IEditCommand {

public:
    GpxCommand() :
        IEditCommand("gpx")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void replace(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
