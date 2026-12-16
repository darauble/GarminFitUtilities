#include "sport-replacer.hpp"
#include "sports.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <sstream>

namespace darauble {

SportReplacer::SportReplacer(BinaryMapper& mapper)
    : mapper(mapper), sportValue(0), subSportValue(std::nullopt), sportSet(false) {
}

void SportReplacer::setSport(uint8_t sportValue) {
    this->sportValue = sportValue;
    this->sportSet = true;
}

void SportReplacer::setSubSport(std::optional<uint8_t> subSportValue) {
    this->subSportValue = subSportValue;
}

bool SportReplacer::validateSingleSport(std::string& errorMessage) {
    // Use SessionScanner to check activity structure
    SessionScanner sessionScanner("", mapper);
    sessionScanner.scan();

    const ActivityData& activityData = sessionScanner.getData();

    // Check if it's a multisport activity
    if (activityData.isMultisport()) {
        std::ostringstream oss;
        oss << "Error: Cannot replace sport in multisport activities.\n";
        oss << "Activity contains " << activityData.sessions.size() << " sessions:\n";

        for (size_t i = 0; i < activityData.sessions.size(); i++) {
            const auto& session = activityData.sessions[i];
            oss << "  Session " << (i + 1) << ": ";

            // Format sport/subsport combination
            if (metadata::Sports::names.containsKey(session.sport)) {
                oss << metadata::Sports::names.atKey(session.sport);
            } else {
                oss << "SPORT_" << static_cast<int>(session.sport);
            }

            if (session.subSport != FIT_SUB_SPORT_GENERIC &&
                session.subSport != FIT_SUB_SPORT_INVALID) {
                oss << " / ";
                if (metadata::Sports::subNames.containsKey(session.subSport)) {
                    oss << metadata::Sports::subNames.atKey(session.subSport);
                } else {
                    oss << "SUBSPORT_" << static_cast<int>(session.subSport);
                }
            }
            oss << "\n";
        }

        errorMessage = oss.str();
        return false;
    }

    // Check if there's exactly one session
    if (activityData.sessions.size() != 1) {
        std::ostringstream oss;
        oss << "Error: Expected exactly one session, found " << activityData.sessions.size() << ".\n";
        oss << "This command only works with single-sport activities.";
        errorMessage = oss.str();
        return false;
    }

    return true;
}

SportReplacementResult SportReplacer::replace() {
    SportReplacementResult result;
    result.sportFieldsModified = 0;
    result.subSportFieldsModified = 0;
    result.success = false;

    if (!sportSet) {
        result.errorMessage = "Sport value not set";
        return result;
    }

    // Validate single sport activity
    std::string validationError;
    if (!validateSingleSport(validationError)) {
        result.errorMessage = validationError;
        return result;
    }

    // Scan for all sport and subsport fields
    SportScanner scanner(mapper);
    scanner.scan();

    // Replace all sport fields
    const auto& sportFields = scanner.getSportFields();
    for (const auto& field : sportFields) {
        uint64_t offset = field.offset;
        mapper.write(offset, sportValue);
        modifiedSportFields.push_back(field);
        result.sportFieldsModified++;
        result.messageTypesCounts[field.messageName]++;
    }

    // Replace all subsport fields (only if subsport is set)
    if (subSportValue.has_value()) {
        const auto& subSportFields = scanner.getSubSportFields();
        for (const auto& field : subSportFields) {
            uint64_t offset = field.offset;
            mapper.write(offset, subSportValue.value());
            modifiedSubSportFields.push_back(field);
            result.subSportFieldsModified++;
            result.messageTypesCounts[field.messageName]++;
        }
    }

    result.success = true;
    return result;
}

std::string SportReplacer::toLower(const std::string& str) {
    std::string lower = str;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return lower;
}

bool SportReplacer::tryParseNumeric(const std::string& input, uint8_t& value) {
    try {
        size_t pos;
        int intValue = std::stoi(input, &pos);

        // Check if entire string was consumed and value is in valid range
        if (pos == input.length() && intValue >= 0 && intValue <= 255) {
            value = static_cast<uint8_t>(intValue);
            return true;
        }
    } catch (...) {
        // Parsing failed
    }
    return false;
}

uint8_t SportReplacer::parseSportInput(const std::string& input) {
    // Try parsing as numeric value first
    uint8_t numericValue;
    if (tryParseNumeric(input, numericValue)) {
        return numericValue;
    }

    // Try parsing as string name (case-insensitive)
    std::string upperInput = input;
    std::transform(upperInput.begin(), upperInput.end(), upperInput.begin(),
                   [](unsigned char c) { return std::toupper(c); });

    // Check if the name exists in the sports map
    if (metadata::Sports::names.containsValue(upperInput)) {
        return metadata::Sports::names.atValue(upperInput);
    }

    // If we get here, the input is invalid
    throw std::invalid_argument("Invalid sport value: '" + input +
                                "'. Must be a numeric value (0-255) or a valid sport name.");
}

uint8_t SportReplacer::parseSubSportInput(const std::string& input) {
    // Try parsing as numeric value first
    uint8_t numericValue;
    if (tryParseNumeric(input, numericValue)) {
        return numericValue;
    }

    // Try parsing as string name (case-insensitive)
    std::string upperInput = input;
    std::transform(upperInput.begin(), upperInput.end(), upperInput.begin(),
                   [](unsigned char c) { return std::toupper(c); });

    // Check if the name exists in the subsports map
    if (metadata::Sports::subNames.containsValue(upperInput)) {
        return metadata::Sports::subNames.atValue(upperInput);
    }

    // If we get here, the input is invalid
    throw std::invalid_argument("Invalid subsport value: '" + input +
                                "'. Must be a numeric value (0-255) or a valid subsport name.");
}

} // namespace darauble