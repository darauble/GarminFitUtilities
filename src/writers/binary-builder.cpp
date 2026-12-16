#include "binary-builder.hpp"
#include <iostream>
#include <stdexcept>

namespace darauble {

BinaryBuilder::BinaryBuilder(BinaryWriter& _writer) :
    writer(_writer), stopFlag(false)
{
    // CRITICAL: Reserve space to prevent vector reallocation which would invalidate
    // pointers stored in DataMessage objects
    definitions.reserve(10);  // Reserve space for 10 message types (typical for activity files)
    dataMessages.reserve(100);  // Reserve space for 100 data messages
}

MessageDefinition& BinaryBuilder::definitionMessage(const std::string& mesgName, uint8_t localMesgNum) {
    // Create new definition
    definitions.emplace_back(mesgName, localMesgNum);

    // Update last definition index for this message type
    lastDefinitionIndex[mesgName] = definitions.size() - 1;

    // Return reference for fluent chaining
    return definitions.back();
}

DataMessage& BinaryBuilder::newDataMessage(const std::string& mesgName) {
    // Find the last definition for this message type
    size_t defIndex = findLastDefinition(mesgName);

    // Create new data message with reference to definition
    dataMessages.emplace_back(mesgName, defIndex, &definitions[defIndex]);

    // Return reference for fluent chaining
    return dataMessages.back();
}

void BinaryBuilder::addDefinition(const MessageDefinition& def) {
    definitions.push_back(def);
    lastDefinitionIndex[def.getMessageName()] = definitions.size() - 1;
}

void BinaryBuilder::addDataMessage(const DataMessage& msg) {
    dataMessages.push_back(msg);
}

size_t BinaryBuilder::findLastDefinition(const std::string& mesgName) {
    auto it = lastDefinitionIndex.find(mesgName);
    if (it == lastDefinitionIndex.end()) {
        throw std::runtime_error("BinaryBuilder: No definition found for message '" + mesgName + "'");
    }
    return it->second;
}

void BinaryBuilder::writeAllToFile() {
    std::cout << "BinaryBuilder: Writing " << definitions.size() << " definitions and "
              << dataMessages.size() << " data messages" << std::endl;

    // Write empty header first
    writer.writeEmptyHeader();

    // Calculate offsets for all definitions first
    for (auto& def : definitions) {
        def.calculateOffsets();
    }

    // Iterate through data messages in order
    for (const auto& dataMsg : dataMessages) {
        MessageDefinition& def = definitions[dataMsg.getDefinitionIndex()];

        // Check if definition was written
        if (!def.isWritten()) {
            std::cout << "BinaryBuilder: Writing definition for message '"
                      << def.getMessageName() << "' (global #" << def.getMessageNumber()
                      << ", local #" << static_cast<int>(def.getLocalMessageNumber()) << ")" << std::endl;

            writer.writeDefinitionMessage(def);
            def.markAsWritten();
        }

        // Validate data message before writing
        dataMsg.validate();

        // Write data message
        writer.writeDataMessage(dataMsg);
    }
}

void BinaryBuilder::build() {
    std::cout << "BinaryBuilder: Starting build process" << std::endl;

    begin();

    stopFlag = false;

    createMessages();

    if (stopFlag) {
        end();
        return;
    }

    end();

    // Write everything to file
    writeAllToFile();

    // Finalize the writer (updates header, writes CRC)
    writer.finalize();

    std::cout << "BinaryBuilder: Build complete" << std::endl;
}

void BinaryBuilder::stop() {
    stopFlag = true;
}

} // namespace darauble
