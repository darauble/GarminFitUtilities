#pragma once
#include "binary-writer.hpp"
#include "message-definition.hpp"
#include "data-message.hpp"

#include <vector>
#include <unordered_map>
#include <string>

namespace darauble {

class BinaryBuilder {
protected:
    BinaryWriter& writer;
    std::vector<MessageDefinition> definitions;
    std::vector<DataMessage> dataMessages;
    std::unordered_map<std::string, size_t> lastDefinitionIndex;  // mesgName -> index in definitions

    bool stopFlag;

    void writeAllToFile();
    size_t findLastDefinition(const std::string& mesgName);

public:
    BinaryBuilder(BinaryWriter& _writer);
    virtual ~BinaryBuilder() = default;

    // Create definition message (returns reference for chaining)
    MessageDefinition& definitionMessage(const std::string& mesgName, uint8_t localMesgNum);

    // Create data message (returns reference for chaining)
    DataMessage& newDataMessage(const std::string& mesgName);

    // Accept external messages
    void addDefinition(const MessageDefinition& def);
    void addDataMessage(const DataMessage& msg);

    // Build orchestration (final - cannot be overridden)
    virtual void build() final;
    virtual void stop() final;

    // Template method pattern (can be overridden)
    virtual void begin() {}
    virtual void createMessages() = 0;
    virtual void end() {}
};

} // namespace darauble
