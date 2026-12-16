#pragma once

#include <filesystem>
#include <optional>

namespace fs = std::filesystem;

namespace tcx {

class TcxToActivityConverter {
public:
    static void convert(
        const fs::path& tcxPath,
        const fs::path& fitPath,
        std::optional<uint8_t> sportOverride = std::nullopt,
        std::optional<uint8_t> subsportOverride = std::nullopt
    );
};

} // namespace tcx
