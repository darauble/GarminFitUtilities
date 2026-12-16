#include "FitNaming.hpp"
#include "FitArchive.hpp"

#include "binary-mapper.hpp"
#include "binary-scanner.hpp"
#include "time-utils.hpp"

#include <fit.hpp>
#include <fit_file_id_mesg.hpp>

#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace darauble::core {

namespace {

// Reads file_id.type and file_id.time_created, then stops.
class FileIdScanner : public BinaryScanner {
public:
    explicit FileIdScanner(BinaryMapper& mapper) : BinaryScanner(mapper) {}

    void reset() override { m_id = FitFileId{}; }

    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override {
        if (d.globalMessageNumber != FIT_MESG_NUM_FILE_ID) {
            return;
        }
        for (const auto& f : d.fields) {
            uint64_t off = m.offset + f.offset;
            if (f.fieldNumber == fit::FileIdMesg::FieldDefNum::TimeCreated) {
                uint32_t tc = mapper.readU32(off, d.architecture);
                if (tc != FIT_UINT32_INVALID) {
                    m_id.created = time_utils::garminToUnix(tc);
                    m_id.found = true;
                }
            } else if (f.fieldNumber == fit::FileIdMesg::FieldDefNum::Type) {
                m_id.type = mapper.read(off);
            }
        }
        stop();
    }

    const FitFileId& id() const { return m_id; }

private:
    FitFileId m_id;
};

} // namespace

FitFileId ReadFitFileId(const std::string& fitPath) {
    try {
        std::error_code ec;
        if (!fs::is_regular_file(fitPath, ec)) {
            return {};
        }
        BinaryMapper mapper(fitPath);
        FileIdScanner scanner(mapper);
        scanner.scan();
        return scanner.id();
    } catch (const std::exception&) {
        return {};
    }
}

std::string DateBaseName(std::time_t created) {
    std::tm tm{};
    localtime_r(&created, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d-%H-%M-%S", &tm);
    return buf;
}

std::string DateFileName(std::time_t created, int suffix) {
    std::string name = DateBaseName(created);
    if (suffix > 0) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "-%02d", suffix);
        name += buf;
    }
    return name + ".fit";
}

RenameResult RenameFitToDate(const std::string& fitPath) {
    RenameResult r;
    FitFileId id = ReadFitFileId(fitPath);
    r.type = id.type;
    r.created = id.created;

    if (!id.found) {
        r.status = RenameStatus::NoFileId;
        r.message = "No file_id message found, skipping.";
        return r;
    }
    if (id.type != FIT_FILE_ACTIVITY) {
        r.status = RenameStatus::NotActivity;
        r.message = "File is not an activity (type=" + std::to_string(int(id.type)) + "), skipping.";
        return r;
    }

    const fs::path src(fitPath);
    const bool compressed = IsCompressedFitPath(src);
    fs::path dst = src.parent_path() / DateFileName(id.created);
    if (compressed) dst = CompressedFitPath(dst);
    r.newPath = dst.string();

    std::error_code ec;
    if (fs::exists(dst, ec)) {
        if (fs::equivalent(src, dst, ec)) {
            r.status = RenameStatus::AlreadyNamed;
            r.message = "Already named by its creation date.";
        } else {
            r.status = RenameStatus::TargetExists;
            r.message = "Target file already exists, skipping.";
        }
        return r;
    }

    // Sidecar: "x.fit.meta" or "x.meta" (x.fit.7z uses the sidecar of x.fit);
    // keep the same pattern for the new name.
    const fs::path srcFit = UncompressedFitPath(src);
    const fs::path dstFit = UncompressedFitPath(dst);
    fs::path meta1 = srcFit; meta1 += ".meta";
    fs::path meta2 = srcFit; meta2.replace_extension(".meta");
    fs::path meta, newMeta;
    if (fs::exists(meta1, ec)) {
        meta = meta1;
        newMeta = dstFit; newMeta += ".meta";
    } else if (fs::exists(meta2, ec)) {
        meta = meta2;
        newMeta = dstFit; newMeta.replace_extension(".meta");
    }
    if (!meta.empty() && fs::exists(newMeta, ec)) {
        r.status = RenameStatus::TargetExists;
        r.message = "Target sidecar " + newMeta.string() + " already exists, skipping.";
        return r;
    }

    fs::rename(src, dst, ec);
    if (ec) {
        r.status = RenameStatus::Error;
        r.message = "Rename failed: " + ec.message();
        return r;
    }
    if (!meta.empty()) {
        fs::rename(meta, newMeta, ec);
        if (ec) {
            r.status = RenameStatus::Error;
            r.message = "FIT renamed, but sidecar rename failed: " + ec.message();
            return r;
        }
        r.oldMetaPath = meta.string();
        r.newMetaPath = newMeta.string();
    }
    r.status = RenameStatus::Renamed;
    r.message = "Renamed.";
    return r;
}

} // namespace darauble::core
