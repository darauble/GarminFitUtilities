#include "binary-writer.hpp"
#include "field-utils.hpp"
#include "FitArchive.hpp"

#include <iostream>
#include <iomanip>
#include <fstream>
#include <cstring>
#include <stdexcept>

#include <fit_crc.hpp>

namespace darauble {

BinaryWriter::BinaryWriter() :
    binarySize {0}, binaryCapacity {INITIAL_BUFFER_SIZE}, currentOffset {0},
    defaultArchitecture {getSystemArchitecture()},
    headerWritten {false}, finalized {false}
{
    // Allocate initial buffer
    binaryData.reset(new uint8_t[binaryCapacity], std::default_delete<uint8_t[]>());
    std::memset(binaryData.get(), 0, binaryCapacity);

    // Initialize header with defaults
    fitHeader.headerSize = 14;
    fitHeader.protocolVersion = 32;  // Version 2.0
    fitHeader.profileVersion = 2117; // 21.17
    fitHeader.dataSize = 0;

    std::cout << "BinaryWriter: System architecture detected as "
              << (defaultArchitecture == 0 ? "little-endian" : "big-endian") << std::endl;
}

void BinaryWriter::ensureCapacity(size_t requiredSize) {
    if (requiredSize > binaryCapacity) {
        size_t newCapacity = binaryCapacity;
        while (newCapacity < requiredSize) {
            newCapacity *= BUFFER_GROWTH_FACTOR;
        }
        growBuffer(newCapacity);
    }
}

void BinaryWriter::growBuffer(size_t newCapacity) {
    std::shared_ptr<uint8_t[]> newBuffer(new uint8_t[newCapacity], std::default_delete<uint8_t[]>());
    std::memcpy(newBuffer.get(), binaryData.get(), binarySize);
    std::memset(newBuffer.get() + binarySize, 0, newCapacity - binarySize);
    binaryData = newBuffer;
    binaryCapacity = newCapacity;
}

void BinaryWriter::setProtocolVersion(uint8_t version) {
    fitHeader.protocolVersion = version;
}

void BinaryWriter::setProfileVersion(uint16_t version) {
    fitHeader.profileVersion = version;
}

void BinaryWriter::writeEmptyHeader() {
    if (headerWritten) {
        throw std::runtime_error("BinaryWriter: Header already written");
    }

    ensureCapacity(fitHeader.headerSize);

    // Write header fields
    binaryData[0] = fitHeader.headerSize;
    binaryData[1] = fitHeader.protocolVersion;
    binaryData[2] = fitHeader.profileVersion & 0xFF;
    binaryData[3] = (fitHeader.profileVersion >> 8) & 0xFF;

    // Data size - will be updated in finalize()
    binaryData[4] = 0;
    binaryData[5] = 0;
    binaryData[6] = 0;
    binaryData[7] = 0;

    // ".FIT" signature
    binaryData[8] = '.';
    binaryData[9] = 'F';
    binaryData[10] = 'I';
    binaryData[11] = 'T';

    // Header CRC (bytes 12-13) - calculate for first 12 bytes
    uint16_t headerCrc = 0;
    for (int i = 0; i < 12; i++) {
        headerCrc = fit::CRC::Get16(headerCrc, binaryData[i]);
    }
    binaryData[12] = headerCrc & 0xFF;
    binaryData[13] = (headerCrc >> 8) & 0xFF;

    currentOffset = fitHeader.headerSize;
    binarySize = fitHeader.headerSize;
    headerWritten = true;
}

void BinaryWriter::updateHeaderDataSize() {
    uint32_t dataSize = binarySize - fitHeader.headerSize;
    fitHeader.dataSize = dataSize;

    binaryData[4] = dataSize & 0xFF;
    binaryData[5] = (dataSize >> 8) & 0xFF;
    binaryData[6] = (dataSize >> 16) & 0xFF;
    binaryData[7] = (dataSize >> 24) & 0xFF;
}

// Low-level write methods
void BinaryWriter::write(uint8_t value) {
    ensureCapacity(currentOffset + 1);
    binaryData[currentOffset++] = value;
    if (currentOffset > binarySize) {
        binarySize = currentOffset;
    }
}

void BinaryWriter::write(int8_t value) {
    write(static_cast<uint8_t>(value));
}

void BinaryWriter::write(uint16_t value) {
    ensureCapacity(currentOffset + 2);

    if (defaultArchitecture == 0) {
        // Little-endian
        binaryData[currentOffset++] = value & 0xFF;
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
    } else {
        // Big-endian
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
        binaryData[currentOffset++] = value & 0xFF;
    }

    if (currentOffset > binarySize) {
        binarySize = currentOffset;
    }
}

void BinaryWriter::write(int16_t value) {
    uint16_t uValue;
    std::memcpy(&uValue, &value, sizeof(uValue));
    write(uValue);
}

void BinaryWriter::write(uint32_t value) {
    ensureCapacity(currentOffset + 4);

    if (defaultArchitecture == 0) {
        // Little-endian
        binaryData[currentOffset++] = value & 0xFF;
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
        binaryData[currentOffset++] = (value >> 16) & 0xFF;
        binaryData[currentOffset++] = (value >> 24) & 0xFF;
    } else {
        // Big-endian
        binaryData[currentOffset++] = (value >> 24) & 0xFF;
        binaryData[currentOffset++] = (value >> 16) & 0xFF;
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
        binaryData[currentOffset++] = value & 0xFF;
    }

    if (currentOffset > binarySize) {
        binarySize = currentOffset;
    }
}

void BinaryWriter::write(int32_t value) {
    uint32_t uValue;
    std::memcpy(&uValue, &value, sizeof(uValue));
    write(uValue);
}

void BinaryWriter::write(uint64_t value) {
    ensureCapacity(currentOffset + 8);

    if (defaultArchitecture == 0) {
        // Little-endian
        binaryData[currentOffset++] = value & 0xFF;
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
        binaryData[currentOffset++] = (value >> 16) & 0xFF;
        binaryData[currentOffset++] = (value >> 24) & 0xFF;
        binaryData[currentOffset++] = (value >> 32) & 0xFF;
        binaryData[currentOffset++] = (value >> 40) & 0xFF;
        binaryData[currentOffset++] = (value >> 48) & 0xFF;
        binaryData[currentOffset++] = (value >> 56) & 0xFF;
    } else {
        // Big-endian
        binaryData[currentOffset++] = (value >> 56) & 0xFF;
        binaryData[currentOffset++] = (value >> 48) & 0xFF;
        binaryData[currentOffset++] = (value >> 40) & 0xFF;
        binaryData[currentOffset++] = (value >> 32) & 0xFF;
        binaryData[currentOffset++] = (value >> 24) & 0xFF;
        binaryData[currentOffset++] = (value >> 16) & 0xFF;
        binaryData[currentOffset++] = (value >> 8) & 0xFF;
        binaryData[currentOffset++] = value & 0xFF;
    }

    if (currentOffset > binarySize) {
        binarySize = currentOffset;
    }
}

void BinaryWriter::write(int64_t value) {
    uint64_t uValue;
    std::memcpy(&uValue, &value, sizeof(uValue));
    write(uValue);
}

void BinaryWriter::write(float value) {
    uint32_t uValue;
    std::memcpy(&uValue, &value, sizeof(uValue));
    write(uValue);
}

void BinaryWriter::write(double value) {
    uint64_t uValue;
    std::memcpy(&uValue, &value, sizeof(uValue));
    write(uValue);
}

void BinaryWriter::write(const std::string& value, size_t length) {
    ensureCapacity(currentOffset + length);
    size_t copyLen = std::min(value.length(), length);

    for (size_t i = 0; i < copyLen; i++) {
        binaryData[currentOffset++] = value[i];
    }

    // Pad with nulls if necessary
    for (size_t i = copyLen; i < length; i++) {
        binaryData[currentOffset++] = 0;
    }

    if (currentOffset > binarySize) {
        binarySize = currentOffset;
    }
}

// Array write methods
void BinaryWriter::write(const std::vector<uint8_t>& value) {
    for (uint8_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<int8_t>& value) {
    for (int8_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<uint16_t>& value) {
    for (uint16_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<int16_t>& value) {
    for (int16_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<uint32_t>& value) {
    for (uint32_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<int32_t>& value) {
    for (int32_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<uint64_t>& value) {
    for (uint64_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<int64_t>& value) {
    for (int64_t v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<float>& value) {
    for (float v : value) {
        write(v);
    }
}

void BinaryWriter::write(const std::vector<double>& value) {
    for (double v : value) {
        write(v);
    }
}

void BinaryWriter::writeDefinitionMessage(const MessageDefinition& def) {
    // Record header byte
    uint8_t recordHeader = TYPE_MASK | (def.getLocalMessageNumber() & NORMAL_LOCAL_MASK);
    write(recordHeader);

    // Reserved byte
    write((uint8_t)0);

    // Architecture
    write(defaultArchitecture);

    // Global message number
    write(def.getMessageNumber());

    // Field count
    write(static_cast<uint8_t>(def.getFieldCount()));

    // Write field definitions
    for (const auto& field : def.getFields()) {
        // IMPORTANT: The endian bit (0x80) in base type indicates byte order:
        // - Bit 7 = 1: little-endian
        // - Bit 7 = 0: big-endian
        // SDK constants have bit 7 set (0x84, 0x86, etc.) for little-endian.
        uint8_t baseTypeToWrite = field.baseType;

        if (defaultArchitecture == 1) {
            // On big-endian systems, clear the endian flag since we're writing big-endian data
            baseTypeToWrite &= ~0x80;
        }
        // On little-endian systems (defaultArchitecture == 0), keep the flag set

        write(field.fieldNum);
        write(field.size);
        write(baseTypeToWrite);
    }
}

void BinaryWriter::writeDataMessage(const DataMessage& msg) {
    const MessageDefinition* def = msg.getDefinition();
    if (!def) {
        throw std::runtime_error("BinaryWriter: DataMessage has null definition");
    }

    // Write record header (normal, not compressed)
    uint8_t recordHeader = def->getLocalMessageNumber() & NORMAL_LOCAL_MASK;
    write(recordHeader);

    // Write fields in definition order
    for (const auto& fieldDef : def->getFields()) {
        const auto* fieldValue = msg.getFieldValue(fieldDef.fieldName);

        if (!fieldValue) {
            throw std::runtime_error("BinaryWriter: Field '" + fieldDef.fieldName + "' not found in data message");
        }

        // Use std::visit to write the variant value
        std::visit([&](auto&& val) {
            using T = std::decay_t<decltype(val)>;

            if constexpr (std::is_same_v<T, std::string>) {
                write(val, fieldDef.size);
            } else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<int8_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<uint16_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<int16_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<uint32_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<int32_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<uint64_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<int64_t>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<float>>) {
                write(val);
            } else if constexpr (std::is_same_v<T, std::vector<double>>) {
                write(val);
            } else {
                // Scalar types
                write(val);
            }
        }, fieldValue->value);
    }
}

uint16_t BinaryWriter::calculateCRC() {
    uint16_t crc = 0;

    for (size_t i = 0; i < binarySize; i++) {
        crc = fit::CRC::Get16(crc, binaryData[i]);
    }

    return crc;
}

void BinaryWriter::writeCRC() {
    uint16_t crc = calculateCRC();

    ensureCapacity(binarySize + 2);

    // Write CRC in little-endian
    binaryData[binarySize++] = crc & 0xFF;
    binaryData[binarySize++] = (crc >> 8) & 0xFF;

    currentOffset = binarySize;
}

void BinaryWriter::finalize() {
    if (finalized) {
        return;
    }

    if (!headerWritten) {
        writeEmptyHeader();
    }

    // Update data size in header
    updateHeaderDataSize();

    // Write CRC
    writeCRC();

    finalized = true;
}

void BinaryWriter::save(const fs::path& filename) {
    if (!finalized) {
        finalize();
    }

    // A ".fit.7z" name writes a compressed file.
    core::WriteFitBytes(filename, binaryData.get(), binarySize);

    std::cout << "BinaryWriter: Saved " << binarySize << " bytes to " << filename.string() << std::endl;
}

} // namespace darauble
