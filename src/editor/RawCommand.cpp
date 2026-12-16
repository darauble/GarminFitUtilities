#include "RawCommand.hpp"

#include "binary-mapper.hpp"
#include "CliUtils.hpp"

#include <algorithm>

#include <cstring>

/*
TODO:
  * Sutvarkyti visus tipus, kad juos būtų galima įrašyti.
*/

namespace darauble {

std::optional<RawSetOptions> parseRawSetArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('t', "type", "Value type: u8, u16, u32 or s (string)", "");
    parser.define('o', "offset", "Offset in the file", "");
    parser.define('v', "value", "Value to write", "");

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    for (const char* name : {"type", "offset", "value"}) {
        if (!parser.isSet(name)) {
            error = std::string("Missing --") + name;
            return std::nullopt;
        }
    }

    RawSetOptions options;
    options.type = parser["type"].s();

    if (options.type != "u8" && options.type != "u16" && options.type != "u32" && options.type != "s") {
        error = "Unsupported --type '" + options.type + "', use u8, u16, u32 or s";
        return std::nullopt;
    }

    std::string offset = parser["offset"].s();

    if (offset.empty() || !std::all_of(offset.begin(), offset.end(), ::isdigit)) {
        error = "--offset must be a non-negative number, got '" + offset + "'";
        return std::nullopt;
    }

    try {
        options.offset = std::stoull(offset);
    } catch (const std::exception&) {
        error = "--offset is out of range: " + offset;
        return std::nullopt;
    }

    options.value = parser["value"].s();

    if (options.type != "s") {
        try {
            size_t pos {0};
            long long value = std::stoll(options.value, &pos);
            long long max = options.type == "u8" ? 0xFF : options.type == "u16" ? 0xFFFF : 0xFFFFFFFFLL;

            if (pos != options.value.size() || value < 0 || value > max) {
                throw std::out_of_range(options.value);
            }
        } catch (const std::exception&) {
            error = "--value '" + options.value + "' is not a valid " + options.type + " number";
            return std::nullopt;
        }
    }

    options.file = parser.positionals()[0];
    options.newFile = parser.positionals()[1];

    return options;
}

void RawCommand::show(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    CommandArgsParser parser = cli::makeParser();

    if (!cli::parseCommand(parser, argc, argv, 1, error)) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(parser.positionals()[0], true);
        mapper.parse();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void RawCommand::set(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseRawSetArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(options->file);
        mapper.parse();

        uint64_t offset = options->offset;
        uint8_t architecture {0};

        for (size_t i = 0; i < mapper.dataMessages().size() - 1; i++) {
            if ((mapper.dataMessages().at(i).offset <= offset) && (mapper.dataMessages().at(i + 1).offset >= offset)) {
                architecture = mapper.definitions().at(mapper.dataMessages().at(i).definitionIndex).architecture;
                break;
            }
        }

        const std::string& type = options->type;
        const char* rawValue = options->value.c_str();

        if (type == "u8") {
            uint8_t value = static_cast<uint8_t>(std::stoll(rawValue));
            mapper.write(offset, value);
        } else if (type == "u16") {
            uint16_t value = static_cast<uint16_t>(std::stoll(rawValue));
            mapper.write(offset, value, architecture);
        } else if (type == "u32") {
            uint32_t value = static_cast<uint32_t>(std::stoll(rawValue));
            mapper.write(offset, value, architecture);
        } else if (type == "s") {
            std::string stringValue = options->value;
            mapper.write(offset, stringValue.data(), stringValue.size());
        } else {
            std::cerr << "The type " << type << " is not supported yet!" << std::endl;
            return;
        }

        mapper.writeCRC();
        mapper.save(options->newFile);
        std::cout << "Updated file with value " << options->value << "." << std::endl;
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void RawCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " show raw <file name>" << std::endl;
    std::cout << "      parse the file and show its raw structure." << std::endl;
    std::cout << "  " << argv[0] << " set raw --type TYPE --offset OFFSET --value VALUE <file name> <new file name>" << std::endl;
    std::cout << "      set a raw value at offset in the file." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -t, --type TYPE      u8 - unsigned byte, u16 - unsigned 2 byte, u32 - unsigned 4 byte, s - string." << std::endl;
    std::cout << "  -o, --offset OFFSET  Offset in the file (see \"show message --offset\")." << std::endl;
    std::cout << "  -v, --value VALUE    Value to write." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Example:" << std::endl;
    std::cout << "  " << argv[0] << " set raw --type s --offset 1803 --value \"Long walk\" activity.fit modified.fit" << std::endl;
}

const std::string RawCommand::description() {
    return "set a raw value at a particular offset in the FIT file";
}
    

} // namespace darauble
