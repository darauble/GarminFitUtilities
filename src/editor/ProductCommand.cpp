#include "ProductCommand.hpp"

#include <cstring>
#include <iostream>

#include "binary-mapper.hpp"
#include "CliUtils.hpp"
#include "product-scanner.hpp"

namespace darauble {

std::optional<ProductReplaceOptions> parseProductReplaceArgs(int argc, char* argv[], std::string& error) {
    CommandArgsParser parser = cli::makeParser();
    parser.define('f', "from", "Product number to replace", 0);
    parser.define('t', "to", "New product number", 0);

    if (!cli::parseCommand(parser, argc, argv, 2, error)) {
        return std::nullopt;
    }

    for (const char* name : {"from", "to"}) {
        if (!parser.isSet(name)) {
            error = std::string("Missing --") + name;
            return std::nullopt;
        }

        int value = parser[name].i();

        if (value < 0 || value >= FIT_UINT16_INVALID) {
            error = std::string("--") + name + " must be a product number 0.." + std::to_string(FIT_UINT16_INVALID - 1);
            return std::nullopt;
        }
    }

    ProductReplaceOptions options;
    options.from = static_cast<uint16_t>(parser["from"].i());
    options.to = static_cast<uint16_t>(parser["to"].i());
    options.file = parser.positionals()[0];
    options.newFile = parser.positionals()[1];

    return options;
}

void ProductCommand::show(int argc, char* argv[]) {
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
        BinaryMapper mapper(parser.positionals()[0]);
        ProductScanner scanner(mapper);
        scanner.scan();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void ProductCommand::replace(int argc, char* argv[]) {
    if (cli::wantsHelp(argc, argv)) {
        help(argc, argv);
        return;
    }

    std::string error;
    auto options = parseProductReplaceArgs(argc, argv, error);

    if (!options) {
        std::cerr << "Error: " << error << std::endl << std::endl;
        help(argc, argv);
        return;
    }

    try {
        BinaryMapper mapper(options->file);

        std::cout << "File size: " << mapper.size() << " bytes" << std::endl;

        mapper.parse();

        if (mapper.isParsed()) {
            uint16_t productNumber = options->from;
            uint16_t newProductNumber = options->to;

            ProductScanner scanner(mapper, productNumber);
            scanner.scan();

            std::cout << "File parsed successfully!" << std::endl;

            std::cout << "Header size: " << +mapper.header().headerSize << std::endl;
            std::cout << "Protocol version: " << +mapper.header().protocolVersion << std::endl;
            std::cout << "Profile version: " << mapper.header().profileVersion << std::endl;
            std::cout << "Data size: " << mapper.header().dataSize << " bytes" << std::endl;
            std::cout << "CRC:       " << mapper.CRC() << std::endl;

            std::cout << std::endl << "Modifying the file..." << std::endl;

            for (auto& productId : scanner.productIds()) {
                std::cout << "Modify Product ID at offset " << productId.offset << std::endl;
                uint64_t modificationOffset = productId.offset;
                mapper.write(modificationOffset, newProductNumber, productId.architecture);
            }

            mapper.writeCRC();
            mapper.save(options->newFile);
        } else {
            std::cerr << "Error: Failed to parse file" << std::endl;
        }
        
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}

void ProductCommand::help(int argc, char* argv[]) {
    std::cout << "Usage:" << std::endl;
    std::cout << "  " << argv[0] << " show product <file name>" << std::endl;
    std::cout << "      Show all the messages that have product IDs in them and their offsets." << std::endl;
    std::cout << "  " << argv[0] << " replace product --from <product number> --to <new product number> <file name> <new file name>" << std::endl;
    std::cout << "      Replace the given product number with a new one in the file." << std::endl << std::endl;
    std::cout << "Switches:" << std::endl;
    std::cout << "  -f, --from NUMBER    (replace) Product number to replace." << std::endl;
    std::cout << "  -t, --to NUMBER      (replace) New product number." << std::endl;
    std::cout << "  -h, --help           Show this help." << std::endl << std::endl;
    std::cout << "Example:" << std::endl;
    std::cout << "  " << argv[0] << " replace product --from 4575 --to 3113 activity.fit modified.fit" << std::endl;
}

const std::string ProductCommand::description() {
    return "show or replace product IDs in the file";
}

} // namespace darauble
