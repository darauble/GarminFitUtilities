#include "message-definition.hpp"
#include "field-utils.hpp"
#include <algorithm>
#include <stdexcept>
#include <iostream>

namespace darauble {

MessageDefinition::MessageDefinition(const std::string& name, uint8_t localNum) :
    mesgName(name), mesgNum(0), localMesgNum(localNum),
    writtenToBinary(false), totalMessageSize(0), offsetsCalculated(false)
{
    lookupMessageNumber();
}

void MessageDefinition::lookupMessageNumber() {
    const fit::Profile::MESG* mesg = metadata::Profile::GetMesg(mesgName);

    if (!mesg) {
        throw std::runtime_error("MessageDefinition: Unknown message name '" + mesgName + "' in FIT SDK");
    }

    mesgNum = mesg->num;
}

void MessageDefinition::lookupFieldNumber(FieldDefinition& fieldDef) {
    const fit::Profile::FIELD* field = metadata::Profile::GetField(mesgName, fieldDef.fieldName);

    if (!field) {
        throw std::runtime_error("MessageDefinition: Unknown field name '" + fieldDef.fieldName +
                               "' for message '" + mesgName + "' in FIT SDK");
    }

    fieldDef.fieldNum = field->num;
}

void MessageDefinition::sortFieldsByNumber() {
    // Sort fields by field number (SDK order)
    std::sort(fields.begin(), fields.end(),
        [](const FieldDefinition& a, const FieldDefinition& b) {
            return a.fieldNum < b.fieldNum;
        });

    // Rebuild the index map after sorting
    fieldIndex.clear();
    for (size_t i = 0; i < fields.size(); i++) {
        fieldIndex[fields[i].fieldName] = i;
    }
}

MessageDefinition& MessageDefinition::addFieldDefinition(
    const std::string& fieldName,
    uint8_t fieldBaseType,
    uint8_t fieldSize)
{
    FieldDefinition fieldDef;
    fieldDef.fieldName = fieldName;
    fieldDef.baseType = fieldBaseType;
    fieldDef.isArray = false;
    fieldDef.arraySize = 1;

    // Look up field number from SDK
    lookupFieldNumber(fieldDef);

    // Determine field size
    if (fieldBaseType == FIT_BASE_TYPE_STRING) {
        if (fieldSize == 0) {
            throw std::runtime_error("MessageDefinition: STRING field '" + fieldName +
                                   "' requires explicit size");
        }
        fieldDef.size = fieldSize;
        fieldDef.isArray = false;
        fieldDef.arraySize = 1;
    } else {
        uint8_t elementSize = getBaseTypeSize(fieldBaseType);
        if (elementSize == 0) {
            throw std::runtime_error("MessageDefinition: Unknown base type " +
                                   std::to_string(fieldBaseType));
        }

        if (fieldSize == 0) {
            // Single element
            fieldDef.size = elementSize;
            fieldDef.isArray = false;
            fieldDef.arraySize = 1;
        } else {
            // Array of elements
            fieldDef.size = elementSize * fieldSize;
            fieldDef.isArray = true;
            fieldDef.arraySize = fieldSize;
        }
    }

    // Add to vector and index
    fields.push_back(fieldDef);
    fieldIndex[fieldName] = fields.size() - 1;

    offsetsCalculated = false;  // Need to recalculate

    return *this;  // Fluent interface
}

void MessageDefinition::calculateOffsets() {
    if (fields.empty()) {
        totalMessageSize = 0;
        offsetsCalculated = true;
        return;
    }

    // Sort fields by SDK field number first
    sortFieldsByNumber();

    // Calculate offsets
    uint16_t currentOffset = 0;

    for (auto& field : fields) {
        field.offset = currentOffset;
        currentOffset += field.size;
    }

    totalMessageSize = currentOffset;
    offsetsCalculated = true;
}

const FieldDefinition* MessageDefinition::getFieldDef(const std::string& name) const {
    auto it = fieldIndex.find(name);
    if (it == fieldIndex.end()) {
        return nullptr;
    }
    return &fields[it->second];
}

const FieldDefinition& MessageDefinition::getFieldDefByIndex(size_t index) const {
    if (index >= fields.size()) {
        throw std::out_of_range("MessageDefinition: Field index out of range");
    }
    return fields[index];
}

} // namespace darauble
