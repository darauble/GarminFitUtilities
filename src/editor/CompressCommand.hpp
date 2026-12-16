#pragma once
#include "IEditCommand.hpp"

#include <optional>
#include <string>
#include <vector>

namespace darauble {

struct CompressOptions {
    std::vector<std::string> files;   // *.fit files to compress in place
};

std::optional<CompressOptions> parseCompressArgs(int argc, char* argv[], std::string& error);

// garmin-edit replace compress <file name>...: x.fit -> x.fit.7z (7-Zip, highest
// compression), verified, then x.fit is removed. See core::CompressFitFile().
class CompressCommand final : public IEditCommand {
public:
    CompressCommand() : IEditCommand("compress") {}

    void replace(int argc, char* argv[]) override;
    void help(int argc, char* argv[]) override;
    const std::string description() override;
};

} // namespace darauble
