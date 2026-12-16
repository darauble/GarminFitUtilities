#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <filesystem>
#include <memory>

#include <fit_profile.hpp>
#include "message-definition.hpp"
#include "data-message.hpp"

namespace fs = std::filesystem;
namespace darauble {

struct FitFileHeader {
    uint8_t headerSize;
    uint8_t protocolVersion;
    uint16_t profileVersion;
    uint32_t dataSize;
};

class BinaryWriter {
private:
    static const uint8_t NORMAL_HEADER_MASK = 0x80;
    static const uint8_t TYPE_MASK = 0x40;
    static const uint8_t DEV_DATA_MASK = 0x20;

    static const uint8_t NORMAL_LOCAL_MASK = 0x0F;
    static const uint8_t TS_LOCAL_MASK = 0x60;
    static const uint8_t TS_LOCAL_SHIFT = 5;
    static const uint8_t TS_OFFSET_MASK = 0x1F;

    static const size_t INITIAL_BUFFER_SIZE = 4096;
    static const size_t BUFFER_GROWTH_FACTOR = 2;

    std::shared_ptr<uint8_t[]> binaryData;
    size_t binarySize;
    size_t binaryCapacity;
    uint64_t currentOffset;

    FitFileHeader fitHeader;

    uint8_t defaultArchitecture;  // Auto-detected, 0 = little-endian, 1 = big-endian

    bool headerWritten;
    bool finalized;

    void ensureCapacity(size_t requiredSize);
    void growBuffer(size_t newCapacity);
    void updateHeaderDataSize();

public:
    void writeEmptyHeader();
    BinaryWriter();
    ~BinaryWriter() = default;

    std::shared_ptr<uint8_t[]> data() { return binaryData; }
    size_t size() const { return binarySize; }
    uint64_t offset() const { return currentOffset; }

    void setProtocolVersion(uint8_t version);
    void setProfileVersion(uint16_t version);

    // Low-level write methods
    void write(uint8_t value);
    void write(int8_t value);
    void write(uint16_t value);
    void write(int16_t value);
    void write(uint32_t value);
    void write(int32_t value);
    void write(uint64_t value);
    void write(int64_t value);
    void write(float value);
    void write(double value);
    void write(const std::string& value, size_t length);

    // Array write methods
    void write(const std::vector<uint8_t>& value);
    void write(const std::vector<int8_t>& value);
    void write(const std::vector<uint16_t>& value);
    void write(const std::vector<int16_t>& value);
    void write(const std::vector<uint32_t>& value);
    void write(const std::vector<int32_t>& value);
    void write(const std::vector<uint64_t>& value);
    void write(const std::vector<int64_t>& value);
    void write(const std::vector<float>& value);
    void write(const std::vector<double>& value);

    // High-level message writing
    void writeDefinitionMessage(const MessageDefinition& def);
    void writeDataMessage(const DataMessage& msg);

    uint16_t calculateCRC();
    void writeCRC();
    void finalize();
    void save(const fs::path& filename);

    const FitFileHeader& header() const { return fitHeader; }
    uint8_t architecture() const { return defaultArchitecture; }
};

} // namespace darauble
