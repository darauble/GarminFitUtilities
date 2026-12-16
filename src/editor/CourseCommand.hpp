#pragma once

#include "IEditCommand.hpp"
#include "../course-converter/CourseDataModel.hpp"

#include <optional>
#include <string>

namespace darauble {

struct CourseCommandOptions {
    CourseOptions course;
    std::string gpxFile;
    std::string fitFile;
};

std::optional<CourseCommandOptions> parseCourseArgs(int argc, char* argv[], std::string& error);

class CourseCommand : public IEditCommand {
public:
    CourseCommand() : IEditCommand("course") {}

    virtual void set(int argc, char* argv[]) override;
    virtual void convert(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
