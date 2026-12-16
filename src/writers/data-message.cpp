#include "data-message.hpp"
#include "field-utils.hpp"
#include <stdexcept>
#include <iostream>

namespace darauble {

DataMessage::DataMessage(const std::string& mesgName, size_t defIndex, const MessageDefinition* def) :
    mesgName(mesgName), definitionIndex(defIndex), definition(def)
{
    if (!definition) {
        throw std::runtime_error("DataMessage: Null definition pointer");
    }

    initializeFields();
}

bool DataMessage::isTimestampField(const FieldDefinition& fieldDef) const {
    // Check if field number is 253 (standard timestamp field)
    if (fieldDef.fieldNum == 253) {
        return true;
    }

    // Check if field type is DateTime from SDK
    const fit::Profile::FIELD* profileField = getProfileField(fieldDef);
    if (profileField && profileField->profileType == fit::Profile::Type::DateTime) {
        return true;
    }

    return false;
}

const fit::Profile::FIELD* DataMessage::getProfileField(const FieldDefinition& fieldDef) const {
    return fit::Profile::GetField(definition->getMessageNumber(), fieldDef.fieldNum);
}

void DataMessage::initializeFields() {
    const auto& fields = definition->getFields();

    for (const auto& fieldDef : fields) {
        FieldValue fv;
        fv.fieldName = fieldDef.fieldName;

        if (fieldDef.isArray) {
            // Initialize array with INVALID values
            switch ((fieldDef.baseType & FIT_BASE_TYPE_NUM_MASK)) {
                case (FIT_BASE_TYPE_UINT8 & FIT_BASE_TYPE_NUM_MASK):
                case (FIT_BASE_TYPE_BYTE & FIT_BASE_TYPE_NUM_MASK):
                case (FIT_BASE_TYPE_ENUM & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<uint8_t> arr(fieldDef.arraySize);
                    uint8_t invalidVal = static_cast<uint8_t>(getInvalidValueUnsigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_SINT8 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<int8_t> arr(fieldDef.arraySize);
                    int8_t invalidVal = static_cast<int8_t>(getInvalidValueSigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_UINT16 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<uint16_t> arr(fieldDef.arraySize);
                    uint16_t invalidVal = static_cast<uint16_t>(getInvalidValueUnsigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_SINT16 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<int16_t> arr(fieldDef.arraySize);
                    int16_t invalidVal = static_cast<int16_t>(getInvalidValueSigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_UINT32 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<uint32_t> arr(fieldDef.arraySize);
                    uint32_t invalidVal = static_cast<uint32_t>(getInvalidValueUnsigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_SINT32 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<int32_t> arr(fieldDef.arraySize);
                    int32_t invalidVal = static_cast<int32_t>(getInvalidValueSigned(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_UINT64 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<uint64_t> arr(fieldDef.arraySize);
                    uint64_t invalidVal = getInvalidValueUnsigned(fieldDef.baseType);
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_SINT64 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<int64_t> arr(fieldDef.arraySize);
                    int64_t invalidVal = getInvalidValueSigned(fieldDef.baseType);
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_FLOAT32 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<float> arr(fieldDef.arraySize);
                    float invalidVal = static_cast<float>(getInvalidValueFloat(fieldDef.baseType));
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                case (FIT_BASE_TYPE_FLOAT64 & FIT_BASE_TYPE_NUM_MASK): {
                    std::vector<double> arr(fieldDef.arraySize);
                    double invalidVal = getInvalidValueFloat(fieldDef.baseType);
                    std::fill(arr.begin(), arr.end(), invalidVal);
                    fv.value = arr;
                    break;
                }
                default:
                    throw std::runtime_error("DataMessage: Unsupported array type for field " + fieldDef.fieldName);
            }
        } else if (fieldDef.baseType == FIT_BASE_TYPE_STRING) {
            // Initialize string as empty
            fv.value = std::string();
        } else {
            // Initialize scalar with INVALID value
            if (isBaseTypeSigned(fieldDef.baseType)) {
                int64_t invalidVal = getInvalidValueSigned(fieldDef.baseType);
                switch ((fieldDef.baseType & FIT_BASE_TYPE_NUM_MASK)) {
                    case (FIT_BASE_TYPE_SINT8 & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<int8_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_SINT16 & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<int16_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_SINT32 & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<int32_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_SINT64 & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = invalidVal;
                        break;
                }
            } else if (isBaseTypeFloat(fieldDef.baseType)) {
                double invalidVal = getInvalidValueFloat(fieldDef.baseType);
                if (((fieldDef.baseType & FIT_BASE_TYPE_NUM_MASK)) == FIT_BASE_TYPE_FLOAT32) {
                    fv.value = static_cast<float>(invalidVal);
                } else {
                    fv.value = invalidVal;
                }
            } else {
                uint64_t invalidVal = getInvalidValueUnsigned(fieldDef.baseType);
                switch ((fieldDef.baseType & FIT_BASE_TYPE_NUM_MASK)) {
                    case (FIT_BASE_TYPE_ENUM & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_UINT8 & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_UINT8Z & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_BYTE & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<uint8_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_UINT16 & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_UINT16Z & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<uint16_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_UINT32 & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_UINT32Z & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = static_cast<uint32_t>(invalidVal);
                        break;
                    case (FIT_BASE_TYPE_UINT64 & FIT_BASE_TYPE_NUM_MASK):
                    case (FIT_BASE_TYPE_UINT64Z & FIT_BASE_TYPE_NUM_MASK):
                        fv.value = invalidVal;
                        break;
                }
            }
        }

        fieldValues[fieldDef.fieldName] = fv;
    }
}

DataMessage& DataMessage::setField(const std::string& fieldName, uint64_t value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is an array, use array setter");
    }

    // Handle timestamp conversion
    if (isTimestampField(*fieldDef)) {
        uint32_t garminTs = unixToGarminTimestamp(value);
        fieldValues[fieldName].value = garminTs;
        return *this;
    }

    // Downcast to appropriate type based on definition
    switch ((fieldDef->baseType & FIT_BASE_TYPE_NUM_MASK)) {
        case (FIT_BASE_TYPE_ENUM & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT8 & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT8Z & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_BYTE & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to uint8_t value " << static_cast<uint64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<uint8_t>(value);
            break;

        case (FIT_BASE_TYPE_UINT16 & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT16Z & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to uint16_t value " << static_cast<uint64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<uint16_t>(value);
            break;

        case (FIT_BASE_TYPE_UINT32 & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT32Z & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to uint32_t value " << static_cast<uint64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<uint32_t>(value);
            break;

        case (FIT_BASE_TYPE_UINT64 & FIT_BASE_TYPE_NUM_MASK):
        case (FIT_BASE_TYPE_UINT64Z & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to uint64_t value " << static_cast<uint64_t>(value) << std::endl;
            fieldValues[fieldName].value = value;
            break;

        default:
            throw std::runtime_error("DataMessage: Cannot set unsigned value for field '" + fieldName + "' with type " + std::to_string(fieldDef->baseType));
    }

    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, int64_t value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is an array, use array setter");
    }

    // Downcast to appropriate signed type
    switch ((fieldDef->baseType & FIT_BASE_TYPE_NUM_MASK)) {
        case (FIT_BASE_TYPE_SINT8 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to int8_t value " << static_cast<int64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<int8_t>(value);
            break;

        case (FIT_BASE_TYPE_SINT16 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to int16_t value " << static_cast<int64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<int16_t>(value);
            break;

        case (FIT_BASE_TYPE_SINT32 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to int32_t value " << static_cast<int64_t>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<int32_t>(value);
            break;

        case (FIT_BASE_TYPE_SINT64 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to int64_t value " << static_cast<int64_t>(value) << std::endl;
            fieldValues[fieldName].value = value;
            break;

        default:
            throw std::runtime_error("DataMessage: Cannot set signed value for field '" + fieldName + "' with type " + std::to_string(fieldDef->baseType));
    }

    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, double value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is an array, use array setter");
    }

    switch ((fieldDef->baseType & FIT_BASE_TYPE_NUM_MASK)) {
        case (FIT_BASE_TYPE_FLOAT32 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to float value " << static_cast<double>(value) << std::endl;
            fieldValues[fieldName].value = static_cast<float>(value);
            break;

        case (FIT_BASE_TYPE_FLOAT64 & FIT_BASE_TYPE_NUM_MASK):
            // std::cout << "Setting field '" << fieldName << "' to double value " << static_cast<double>(value) << std::endl;
            fieldValues[fieldName].value = value;
            break;

        default:
            throw std::runtime_error("DataMessage: Cannot set float value for field '" + fieldName + "' with type " + std::to_string(fieldDef->baseType));
    }

    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::string& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (fieldDef->baseType != FIT_BASE_TYPE_STRING) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not a string type");
    }

    if (value.length() > fieldDef->size) {
        throw std::runtime_error("DataMessage: String value for field '" + fieldName + "' exceeds maximum size " + std::to_string(fieldDef->size));
    }

    // std::cout << "Setting field '" << fieldName << " to " << value << std::endl;
    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<uint8_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "' (expected " + std::to_string(fieldDef->arraySize) + ", got " + std::to_string(value.size()) + ")");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<int8_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "'");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<uint16_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "'");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<int16_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "'");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<uint32_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "'");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

DataMessage& DataMessage::setField(const std::string& fieldName, const std::vector<int32_t>& value) {
    const FieldDefinition* fieldDef = definition->getFieldDef(fieldName);
    if (!fieldDef) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' not found in message definition '" + mesgName + "'");
    }

    if (!fieldDef->isArray) {
        throw std::runtime_error("DataMessage: Field '" + fieldName + "' is not an array");
    }

    if (value.size() != fieldDef->arraySize) {
        throw std::runtime_error("DataMessage: Array size mismatch for field '" + fieldName + "'");
    }

    fieldValues[fieldName].value = value;
    return *this;
}

void DataMessage::validate() const {
    // Check that timestamp field (253) is set if it exists
    const FieldDefinition* timestampField = nullptr;
    for (const auto& fieldDef : definition->getFields()) {
        if (fieldDef.fieldNum == 253) {
            timestampField = &fieldDef;
            break;
        }
    }

    if (timestampField) {
        auto it = fieldValues.find(timestampField->fieldName);
        if (it != fieldValues.end()) {
            // Check if timestamp is still INVALID
            if (std::holds_alternative<uint32_t>(it->second.value)) {
                uint32_t val = std::get<uint32_t>(it->second.value);
                if (val == FIT_UINT32_INVALID) {
                    throw std::runtime_error("DataMessage: Required timestamp field '" + timestampField->fieldName + "' not set");
                }
            }
        }
    }
}

const DataMessage::FieldValue* DataMessage::getFieldValue(const std::string& fieldName) const {
    auto it = fieldValues.find(fieldName);
    if (it == fieldValues.end()) {
        return nullptr;
    }
    return &it->second;
}

} // namespace darauble
