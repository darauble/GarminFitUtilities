#include "EditorOps.hpp"

#include <cstdint>

#include "core/MetadataCache.hpp"
#include "core/ActivityDisplayData.hpp"

#include "binary-mapper.hpp"
#include "product-scanner.hpp"
#include "session-scanner.hpp"
#include "sport-replacer.hpp"
#include "gpx-export-scanner.hpp"
#include "gpx-writer.hpp"

#include <fit_profile.hpp>

namespace garmin_shell {

bool EditorOps::ReadCurrentProductId(const std::string& fitFullPath, uint16_t& outProductId) {
    using namespace darauble;
    try {
        BinaryMapper mapper(fitFullPath);
        SessionScanner scanner(fitFullPath, mapper, SessionScanMode::LIST);
        scanner.scan();
        if (!scanner.hasData()) return false;
        outProductId = scanner.getData().productId;
        return outProductId != FIT_UINT16_INVALID;
    } catch (const std::exception&) {
        return false;
    }
}

EditorOps::Result EditorOps::ReplaceProduct(const std::string& srcFullPath,
                                            uint16_t oldProductId,
                                            uint16_t newProductId,
                                            const std::string& outputPath) {
    using namespace darauble;
    Result r;
    if (newProductId == oldProductId) {
        r.message = "New product ID is the same as current.";
        return r;
    }
    try {
        BinaryMapper mapper(srcFullPath);
        mapper.parse();
        if (!mapper.isParsed()) {
            r.message = "Failed to parse FIT file.";
            return r;
        }
        ProductScanner scanner(mapper, oldProductId);
        scanner.scan();

        for (const auto& pid : scanner.productIds()) {
            uint64_t offset = pid.offset;
            mapper.write(offset, newProductId, pid.architecture);
        }

        mapper.writeCRC();
        mapper.save(outputPath.c_str());

        r.success = true;
        r.message = "Product ID changed " + std::to_string(oldProductId) + " -> " +
                    std::to_string(newProductId) + "\nSaved to: " + outputPath;
        return r;
    } catch (const std::exception& e) {
        r.message = std::string("Error: ") + e.what();
        return r;
    }
}

bool EditorOps::ReadCurrentSport(const std::string& fitFullPath,
                                 uint8_t& sport, uint8_t& subSport) {
    using namespace darauble;
    try {
        BinaryMapper mapper(fitFullPath);
        SessionScanner scanner(fitFullPath, mapper, SessionScanMode::LIST);
        scanner.scan();
        if (!scanner.hasData()) return false;
        sport = scanner.getData().primarySport;
        subSport = scanner.getData().primarySubSport;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

EditorOps::Result EditorOps::ReplaceSport(const std::string& srcFullPath,
                                          uint8_t newSport, uint8_t newSubSport) {
    using namespace darauble;
    Result r;
    try {
        BinaryMapper mapper(srcFullPath);
        mapper.parse();
        if (!mapper.isParsed()) {
            r.message = "Failed to parse FIT file.";
            return r;
        }
        SportReplacer replacer(mapper);
        replacer.setSport(newSport);
        replacer.setSubSport(newSubSport);

        auto result = replacer.replace();
        if (!result.success) {
            r.message = "Error: " + result.errorMessage;
            return r;
        }

        mapper.writeCRC();
        mapper.save(srcFullPath);

        r.success = true;
        r.message = "Sport updated (" + std::to_string(result.sportFieldsModified) +
                    " sport, " + std::to_string(result.subSportFieldsModified) + " subsport fields).";
        return r;
    } catch (const std::exception& e) {
        r.message = std::string("Error: ") + e.what();
        return r;
    }
}

EditorOps::Result EditorOps::ExportGpx(const std::string& fitFullPath,
                                       const std::string& gpxOutputPath) {
    using namespace darauble;
    Result r;
    try {
        BinaryMapper mapper(fitFullPath);
        GpxExportScanner scanner(mapper);
        scanner.scan();

        if (!scanner.hasValidData()) {
            r.message = "No GPS track found in this activity.";
            return r;
        }

        std::string errorMsg;
        if (!GpxWriter::write(scanner.getTracks(), gpxOutputPath, errorMsg)) {
            r.message = "GPX export failed: " + errorMsg;
            return r;
        }

        r.success = true;
        r.message = "Exported GPX to: " + gpxOutputPath;
        return r;
    } catch (const std::exception& e) {
        r.message = std::string("Error: ") + e.what();
        return r;
    }
}

EditorOps::Result EditorOps::RenameActivity(const std::string& fitFullPath,
                                            const std::string& newName) {
    Result r;
    // Update ONLY the .meta name, exactly like the GUI's ActivityRenamer.
    darauble::core::ActivityDisplayData data;
    bool loaded = darauble::core::MetadataCache::LoadFromCache(fitFullPath, data);
    if (loaded) {
        data.name = newName;
        r.success = darauble::core::MetadataCache::SaveToCache(fitFullPath, data, false);
    } else {
        // No cache yet: create minimal .meta with the name.
        data = darauble::core::ActivityDisplayData{};
        data.name = newName;
        data.fullPath = fitFullPath;
        r.success = darauble::core::MetadataCache::SaveToCache(fitFullPath, data, false);
    }
    r.message = r.success ? "Renamed." : "Failed to update metadata cache.";
    return r;
}

} // namespace garmin_shell
