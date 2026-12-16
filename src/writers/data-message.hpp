#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <variant>
#include <fit_profile.hpp>
#include "message-definition.hpp"

namespace darauble {

class DataMessage {
public:
    // Variant to hold any FIT field value type
    using FieldValueVariant = std::variant<
        uint8_t, int8_t,
        uint16_t, int16_t,
        uint32_t, int32_t,
        uint64_t, int64_t,
        float, double,
        std::string,
        std::vector<uint8_t>,   // For byte arrays
        std::vector<int8_t>,
        std::vector<uint16_t>,
        std::vector<int16_t>,
        std::vector<uint32_t>,
        std::vector<int32_t>,
        std::vector<uint64_t>,
        std::vector<int64_t>,
        std::vector<float>,
        std::vector<double>
    >;

private:
    std::string mesgName;
    size_t definitionIndex;
    const MessageDefinition* definition;  // Reference for validation

    struct FieldValue {
        std::string fieldName;
        FieldValueVariant value;
    };

    std::unordered_map<std::string, FieldValue> fieldValues;

    // Helper to check if field is timestamp
    bool isTimestampField(const FieldDefinition& fieldDef) const;

    // Helper to get profile field type
    const fit::Profile::FIELD* getProfileField(const FieldDefinition& fieldDef) const;

public:
    DataMessage(const std::string& mesgName, size_t defIndex, const MessageDefinition* def);

    // Initialize all fields with INVALID values
    void initializeFields();

    // Setters - fluent interface
    DataMessage& setField(const std::string& fieldName, uint64_t value);
    DataMessage& setField(const std::string& fieldName, int64_t value);
    DataMessage& setField(const std::string& fieldName, double value);
    DataMessage& setField(const std::string& fieldName, const std::string& value);

    // Array setters
    DataMessage& setField(const std::string& fieldName, const std::vector<uint8_t>& value);
    DataMessage& setField(const std::string& fieldName, const std::vector<int8_t>& value);
    DataMessage& setField(const std::string& fieldName, const std::vector<uint16_t>& value);
    DataMessage& setField(const std::string& fieldName, const std::vector<int16_t>& value);
    DataMessage& setField(const std::string& fieldName, const std::vector<uint32_t>& value);
    DataMessage& setField(const std::string& fieldName, const std::vector<int32_t>& value);

    // Validation
    void validate() const;

    // Getters
    const FieldValue* getFieldValue(const std::string& fieldName) const;
    const std::unordered_map<std::string, FieldValue>& getAllFields() const { return fieldValues; }
    size_t getDefinitionIndex() const { return definitionIndex; }
    const std::string& getMessageName() const { return mesgName; }
    const MessageDefinition* getDefinition() const { return definition; }
};

} // namespace darauble
