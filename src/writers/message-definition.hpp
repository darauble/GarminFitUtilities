#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <fit_profile_ext.hpp>

namespace darauble {

struct FieldDefinition {
    std::string fieldName;
    uint8_t fieldNum;      // From metadata::Profile::GetField()
    uint8_t baseType;
    uint8_t size;          // Total size in bytes (for arrays: elementSize * count)
    uint16_t offset;       // Offset from message start (calculated)
    bool isArray;          // True if field contains multiple elements
    uint8_t arraySize;     // Number of elements if array (1 for non-arrays)
};

class MessageDefinition {
private:
    std::string mesgName;
    uint16_t mesgNum;                              // From metadata::Profile::GetMesg()
    uint8_t localMesgNum;
    std::vector<FieldDefinition> fields;
    std::unordered_map<std::string, size_t> fieldIndex;
    bool writtenToBinary;
    uint32_t totalMessageSize;
    bool offsetsCalculated;

    void lookupMessageNumber();
    void lookupFieldNumber(FieldDefinition& fieldDef);
    void sortFieldsByNumber();  // Sort fields by SDK field number

public:
    MessageDefinition(const std::string& name, uint8_t localNum);

    // Fluent interface for adding fields
    MessageDefinition& addFieldDefinition(
        const std::string& fieldName,
        uint8_t fieldBaseType,
        uint8_t fieldSize = 0  // Required for STRING, optional for arrays (element count)
    );

    // Calculate field offsets after all fields added
    void calculateOffsets();

    // Query methods
    const FieldDefinition* getFieldDef(const std::string& name) const;
    const FieldDefinition& getFieldDefByIndex(size_t index) const;

    // Getters
    const std::string& getMessageName() const { return mesgName; }
    uint16_t getMessageNumber() const { return mesgNum; }
    uint8_t getLocalMessageNumber() const { return localMesgNum; }
    const std::vector<FieldDefinition>& getFields() const { return fields; }
    size_t getFieldCount() const { return fields.size(); }
    bool isWritten() const { return writtenToBinary; }
    void markAsWritten() { writtenToBinary = true; }
    uint32_t getMessageSize() const { return totalMessageSize; }
};

} // namespace darauble
