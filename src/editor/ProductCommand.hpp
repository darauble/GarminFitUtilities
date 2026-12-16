#pragma once
#include "IEditCommand.hpp"

#include <optional>

#include <cstdint>
#include <optional>
#include <string>

namespace darauble {

struct ProductReplaceOptions {
    uint16_t from {0};
    uint16_t to {0};
    std::string file;
    std::string newFile;
};

std::optional<ProductReplaceOptions> parseProductReplaceArgs(int argc, char* argv[], std::string& error);


class ProductCommand final: public IEditCommand {
private:

public:
    ProductCommand() :
        IEditCommand("product")
    {}

    virtual void show(int argc, char* argv[]) override;
    virtual void replace(int argc, char* argv[]) override;
    virtual void help(int argc, char* argv[]) override;
    virtual const std::string description() override;
};

} // namespace darauble
