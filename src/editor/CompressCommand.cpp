#include "CompressCommand.hpp"

#include <iostream>

#include "CliUtils.hpp"
#include "FitArchive.hpp"
#include "core/MetadataCache.hpp"

namespace darauble {

std::optional<CompressOptions> parseCompressArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();

    if (parser.parse(argc, argv, cli::FIRST_ARG) != 0) {
        error = parser.error();
        return std::nullopt;
    }
    if (parser.positionals().empty()) {
        error = "Expected at least one file argument";
        return std::nullopt;
    }

    CompressOptions options;
    for (const auto& f : parser.positionals()) {
        if (core::IsCompressedFitPath(f)) {
            error = "'" + f + "' is already compressed";
            return std::nullopt;
        }
        if (!core::IsFitPath(f)) {
            error = "'" + f + "' is not a .fit file";
            return std::nullopt;
        }
        options.files.push_back(f);
    }
    return options;
}

void CompressCommand::replace(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseCompressArgs(argc, argv, error);
    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    for (const auto& file : options->files) {
        core::CompressResult r = core::CompressFitFile(file);
        if (!r.ok) {
            std::cerr << "Error: " << r.message << std::endl;
            continue;
        }
        core::MetadataCache::StampCompressed(r.output.string());
        std::cout << r.message << std::endl;
        std::cout << "  -> " << r.output.string() << std::endl;
    }
}

void CompressCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " replace compress <file name> [<file name>...]" << std::endl;
    std::cout << "      Compress the FIT file in place: x.fit becomes x.fit.7z (7-Zip, highest" << std::endl;
    std::cout << "      compression). The archive is verified before x.fit is removed; an existing" << std::endl;
    std::cout << "      x.fit.7z is never overwritten. The .meta sidecar stays valid." << std::endl << std::endl;
    std::cout << "All commands read compressed files (*.fit.7z) as they are; an output file name" << std::endl;
    std::cout << "ending with .fit.7z is written compressed." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Example:" << std::endl;
    std::cout << "  " << argv[0] << " replace compress 2026-10-01-06-55-58.fit" << std::endl;
}

const std::string CompressCommand::description() {
    return "compress a FIT file in place (x.fit -> x.fit.7z)";
}

} // namespace darauble
