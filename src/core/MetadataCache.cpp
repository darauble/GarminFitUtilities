#include "MetadataCache.hpp"
#include "FitArchive.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>

#include <sys/stat.h>

namespace darauble::core {

std::string MetadataCache::Trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string MetadataCache::GetMetaFilePath(const std::string& fitFilePath) {
    // "x.fit.7z" shares the sidecar of "x.fit" (x.meta), so compressing a file
    // keeps its .meta.
    const std::string path = UncompressedFitPath(fitFilePath).string();

    // Replace the extension with "meta" (mirrors wxFileName::SetExt).
    size_t slash = path.find_last_of("/\\");
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
        // No extension: append ".meta".
        return path + ".meta";
    }
    return path.substr(0, dot) + ".meta";
}

uint16_t MetadataCache::GetFitChecksum(const std::string& fitFilePath) {
    // CRC of the uncompressed content, also for .fit.7z.
    return FitContentChecksum(fitFilePath);
}

namespace {
constexpr const char* kCompressedSize = "compressed_size";
constexpr const char* kCompressedMtime = "compressed_mtime";

bool statSizeMtime(const std::string& path, std::string& size, std::string& mtime) {
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0) return false;
    size = std::to_string(static_cast<long long>(st.st_size));
    mtime = std::to_string(static_cast<long long>(st.st_mtim.tv_sec));
    return true;
}
}  // namespace

void MetadataCache::AddCompressedStamp(const std::string& fitFilePath,
                                       std::map<std::string, std::string>& meta) {
    std::string size, mtime;
    if (!IsCompressedFitPath(fitFilePath) || !statSizeMtime(fitFilePath, size, mtime)) {
        return;
    }
    meta[kCompressedSize] = size;
    meta[kCompressedMtime] = mtime;
}

bool MetadataCache::CompressedStampMatches(const std::string& fitFilePath,
                                           const std::map<std::string, std::string>& meta) {
    auto itSize = meta.find(kCompressedSize);
    auto itMtime = meta.find(kCompressedMtime);
    if (itSize == meta.end() || itMtime == meta.end()) return false;
    std::string size, mtime;
    if (!statSizeMtime(fitFilePath, size, mtime)) return false;
    return itSize->second == size && itMtime->second == mtime;
}

bool MetadataCache::IsCacheValid(const std::string& fitFilePath, bool stampCompressed) {
    std::string metaPath = GetMetaFilePath(fitFilePath);

    auto metaData = ReadKeyValueFile(metaPath);
    if (metaData.empty() || metaData.find("checksum") == metaData.end()) {
        return false;
    }

    const bool compressed = IsCompressedFitPath(fitFilePath);
    // A compressed file is practically never modified: unchanged size and mtime
    // mean the cached checksum still holds, without decompressing the archive.
    if (compressed && CompressedStampMatches(fitFilePath, metaData)) {
        return true;
    }

    uint16_t fitChecksum = GetFitChecksum(fitFilePath);
    if (fitChecksum == 0) {
        return false;
    }

    unsigned long metaChecksum = 0;
    try {
        metaChecksum = std::stoul(metaData["checksum"]);
    } catch (...) {
        return false;
    }

    if (static_cast<uint16_t>(metaChecksum) != fitChecksum) {
        return false;
    }
    if (compressed && stampCompressed) {
        AddCompressedStamp(fitFilePath, metaData);
        WriteKeyValueFile(metaPath, metaData);
    }
    return true;
}

bool MetadataCache::StampCompressed(const std::string& fitFilePath) {
    if (!IsCompressedFitPath(fitFilePath)) return false;
    std::string metaPath = GetMetaFilePath(fitFilePath);
    auto metaData = ReadKeyValueFile(metaPath);
    if (CompressedStampMatches(fitFilePath, metaData)) return true;
    // Checks the checksum and writes the stamps when it matches.
    return IsCacheValid(fitFilePath, true);
}

static void splitCsv(const std::string& value, std::vector<std::string>& out) {
    out.clear();
    std::stringstream ss(value);
    std::string token;
    while (std::getline(ss, token, ',')) {
        // Trim.
        size_t start = token.find_first_not_of(" \t");
        size_t end = token.find_last_not_of(" \t");
        if (start != std::string::npos) {
            out.push_back(token.substr(start, end - start + 1));
        }
    }
}

bool MetadataCache::LoadFromCache(const std::string& fitFilePath, ActivityDisplayData& data) {
    std::string metaPath = GetMetaFilePath(fitFilePath);

    auto metaData = ReadKeyValueFile(metaPath);
    if (metaData.empty() || metaData.find("checksum") == metaData.end()) {
        return false;
    }

    auto get = [&](const char* k) -> std::string {
        auto it = metaData.find(k);
        return it != metaData.end() ? it->second : std::string();
    };

    data.name = get("name");
    data.sportIcon = get("sport_icon");
    data.sportName = get("sport_name");
    data.duration = get("duration");
    data.distance = get("distance");
    data.speedPace = get("speed_pace");
    data.heartRate = get("heart_rate");
    data.laps = get("laps");
    data.impactLoad = get("impact_load");
    data.ascent = get("ascent");
    data.descent = get("descent");
    data.met = get("met");
    data.date = get("date");
    data.productName = get("product_name");

    splitCsv(get("flags"), data.flags);

    auto toULong = [](const std::string& s) -> unsigned long {
        if (s.empty()) return 0;
        try { return std::stoul(s); } catch (...) { return 0; }
    };

    data.timestamp = static_cast<time_t>(toULong(get("timestamp")));
    data.sport = static_cast<uint8_t>(toULong(get("sport")));
    data.subSport = static_cast<uint8_t>(toULong(get("sub_sport")));
    data.productId = static_cast<uint16_t>(toULong(get("product_id")));

    return true;
}

bool MetadataCache::SaveToCache(const std::string& fitFilePath, const ActivityDisplayData& data,
                                bool preserveName) {
    std::string metaPath = GetMetaFilePath(fitFilePath);

    uint16_t checksum = GetFitChecksum(fitFilePath);
    if (checksum == 0) {
        return false;
    }

    // Preserve user-edited fields (name and flags) when requested, exactly like
    // the wx version does.
    std::string existingName;
    std::string existingFlags;
    bool hasExistingName = false;
    bool hasExistingFlags = false;
    if (preserveName) {
        auto existing = ReadKeyValueFile(metaPath);
        auto itName = existing.find("name");
        if (itName != existing.end()) {
            existingName = itName->second;
            hasExistingName = true;
        }
        auto itFlags = existing.find("flags");
        if (itFlags != existing.end()) {
            existingFlags = itFlags->second;
            hasExistingFlags = true;
        }
    }

    std::map<std::string, std::string> metaData = ToKeyValues(data);

    metaData["checksum"] = std::to_string(checksum);

    if (preserveName && hasExistingName && !existingName.empty()) {
        metaData["name"] = existingName;
    }

    if (preserveName && hasExistingFlags) {
        metaData["flags"] = existingFlags;
    }

    AddCompressedStamp(fitFilePath, metaData);

    return WriteKeyValueFile(metaPath, metaData);
}

std::map<std::string, std::string> MetadataCache::ToKeyValues(const ActivityDisplayData& data) {
    std::map<std::string, std::string> metaData;

    metaData["name"] = data.name;

    std::string flagsStr;
    for (size_t i = 0; i < data.flags.size(); ++i) {
        if (i > 0) flagsStr += ",";
        flagsStr += data.flags[i];
    }
    metaData["flags"] = flagsStr;

    metaData["sport_icon"] = data.sportIcon;
    metaData["sport_name"] = data.sportName;
    metaData["sport"] = std::to_string(static_cast<unsigned int>(data.sport));
    metaData["sub_sport"] = std::to_string(static_cast<unsigned int>(data.subSport));
    metaData["timestamp"] = std::to_string(static_cast<unsigned long>(data.timestamp));
    metaData["date"] = data.date;
    metaData["duration"] = data.duration;
    metaData["distance"] = data.distance;
    metaData["speed_pace"] = data.speedPace;
    metaData["heart_rate"] = data.heartRate;
    metaData["laps"] = data.laps;
    metaData["impact_load"] = data.impactLoad;
    metaData["ascent"] = data.ascent;
    metaData["descent"] = data.descent;
    metaData["met"] = data.met;
    metaData["product_id"] = std::to_string(static_cast<unsigned int>(data.productId));
    metaData["product_name"] = data.productName;

    return metaData;
}

std::map<std::string, std::string> MetadataCache::ReadMetaValues(const std::string& fitFilePath) {
    return ReadKeyValueFile(GetMetaFilePath(fitFilePath));
}

std::map<std::string, std::string> MetadataCache::ReadKeyValueFile(const std::string& filePath) {
    std::map<std::string, std::string> result;

    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        return result;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            continue;
        }
        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = Trim(trimmed.substr(0, eq));
        std::string value = Trim(trimmed.substr(eq + 1));
        result[key] = value;
    }

    return result;
}

bool MetadataCache::WriteKeyValueFile(const std::string& filePath,
                                      const std::map<std::string, std::string>& data) {
    std::ofstream file(filePath, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }

    // Header comments identical to the wx version.
    file << "# Garmin FIT Activity Metadata Cache\n";
    file << "# This file is auto-generated but human-editable\n";
    file << "\n";

    static const char* orderedKeys[] = {
        "checksum", "flags", "name", "sport_name", "sport", "sub_sport", "timestamp", "date",
        "duration", "distance", "speed_pace", "heart_rate", "laps", "impact_load", "ascent",
        "descent", "met", "product_id", "product_name"
    };

    for (const char* key : orderedKeys) {
        auto it = data.find(key);
        if (it != data.end()) {
            file << key << '=' << it->second << '\n';
        }
    }

    // Any extra keys not in the ordered list, appended (matches wx behaviour).
    for (const auto& kv : data) {
        bool isOrdered = false;
        for (const char* ok : orderedKeys) {
            if (kv.first == ok) {
                isOrdered = true;
                break;
            }
        }
        if (!isOrdered) {
            file << kv.first << '=' << kv.second << '\n';
        }
    }

    return static_cast<bool>(file);
}

} // namespace darauble::core
