#pragma once
#include <cstdint>
#include <fit.hpp>
#include "../utils/time-utils.hpp"

namespace darauble {

// Get the size in bytes for a given FIT base type
inline uint8_t getBaseTypeSize(uint8_t baseType) {
    uint8_t maskedType = baseType & FIT_BASE_TYPE_NUM_MASK;  // Mask to get base type without endian bit

    switch(maskedType) {
        case (FIT_BASE_TYPE_ENUM & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_SINT8 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT8 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT8Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_BYTE & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return 1;

        case (FIT_BASE_TYPE_SINT16 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT16 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT16Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return 2;

        case (FIT_BASE_TYPE_STRING & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return 0;  // Variable size, must be specified

        case (FIT_BASE_TYPE_SINT32 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT32 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT32Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_FLOAT32 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return 4;

        case (FIT_BASE_TYPE_FLOAT64 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_SINT64 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT64 & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT64Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return 8;

        default:
            return 0;
    }
}

// Check if a base type is a "Z" variant (zero is invalid, not 0xFF...)
inline bool isBaseTypeZ(uint8_t baseType) {
    uint8_t maskedType = baseType & FIT_BASE_TYPE_NUM_MASK;
    switch(maskedType) {
        case (FIT_BASE_TYPE_UINT8Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT16Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT32Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT64Z & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK):
            return true;
        default:
            return false;
    }
}

// Check if a base type is signed
inline bool isBaseTypeSigned(uint8_t baseType) {
    switch(baseType & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK) {
        case FIT_BASE_TYPE_SINT8:
        case FIT_BASE_TYPE_SINT16:
        case FIT_BASE_TYPE_SINT32:
        case FIT_BASE_TYPE_SINT64:
            return true;
        default:
            return false;
    }
}

// Check if a base type is floating point
inline bool isBaseTypeFloat(uint8_t baseType) {
    switch(baseType & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK) {
        case FIT_BASE_TYPE_FLOAT32:
        case FIT_BASE_TYPE_FLOAT64:
            return true;
        default:
            return false;
    }
}

// Get invalid value for a base type (as uint64_t, caller casts down)
inline uint64_t getInvalidValueUnsigned(uint8_t baseType) {
    if (isBaseTypeZ(baseType)) {
        return 0;
    }

    switch(baseType & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK) {
        case FIT_BASE_TYPE_ENUM:
        case FIT_BASE_TYPE_UINT8:
        case FIT_BASE_TYPE_BYTE:
            return FIT_UINT8_INVALID;

        case FIT_BASE_TYPE_UINT16:
            return FIT_UINT16_INVALID;

        case FIT_BASE_TYPE_UINT32:
            return FIT_UINT32_INVALID;

        case FIT_BASE_TYPE_UINT64:
            return FIT_UINT64_INVALID;

        default:
            return 0xFF;
    }
}

// Get invalid value for signed types (as int64_t, caller casts down)
inline int64_t getInvalidValueSigned(uint8_t baseType) {
    switch(baseType & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK) {
        case FIT_BASE_TYPE_SINT8:
            return FIT_SINT8_INVALID;

        case FIT_BASE_TYPE_SINT16:
            return FIT_SINT16_INVALID;

        case FIT_BASE_TYPE_SINT32:
            return FIT_SINT32_INVALID;

        case FIT_BASE_TYPE_SINT64:
            return FIT_SINT64_INVALID;

        default:
            return 0x7F;
    }
}

// Get invalid value for float types
inline double getInvalidValueFloat(uint8_t baseType) {
    switch(baseType & FIT_BASE_TYPE_NUM_MASK & FIT_BASE_TYPE_NUM_MASK) {
        case FIT_BASE_TYPE_FLOAT32: {
            uint32_t bits = FIT_FLOAT32_INVALID;
            float val;
            std::memcpy(&val, &bits, sizeof(val));
            return static_cast<double>(val);
        }

        case FIT_BASE_TYPE_FLOAT64: {
            uint64_t bits = FIT_FLOAT64_INVALID;
            double val;
            std::memcpy(&val, &bits, sizeof(val));
            return val;
        }

        default:
            return 0.0;
    }
}

// Detect system endianness at runtime
// Returns 0 for little-endian, 1 for big-endian
inline uint8_t getSystemArchitecture() {
    uint16_t test = 0x0001;
    uint8_t* ptr = reinterpret_cast<uint8_t*>(&test);
    return (*ptr == 0x01) ? 0 : 1;  // 0 = little-endian, 1 = big-endian
}

// Convert Unix timestamp to Garmin timestamp with FIT validation
inline uint32_t unixToGarminTimestamp(uint64_t unixTimestamp) {
    if (unixTimestamp < time_utils::FIT_EPOCH_OFFSET) {
        return FIT_UINT32_INVALID;
    }
    return time_utils::unixToGarmin(unixTimestamp);
}

// Convert Garmin timestamp to Unix timestamp with FIT validation
inline uint64_t garminToUnixTimestamp(uint32_t garminTimestamp) {
    if (garminTimestamp == FIT_UINT32_INVALID) {
        return 0;
    }
    return time_utils::garminToUnix(garminTimestamp);
}

} // namespace darauble
