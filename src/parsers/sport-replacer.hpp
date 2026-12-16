#ifndef SPORT_REPLACER_HPP
#define SPORT_REPLACER_HPP

#include "binary-mapper.hpp"
#include "sport-scanner.hpp"
#include "session-scanner.hpp"
#include <optional>
#include <string>
#include <vector>

namespace darauble {

// Result of a sport replacement operation
struct SportReplacementResult {
    int sportFieldsModified;
    int subSportFieldsModified;
    std::map<std::string, int> messageTypesCounts;  // Message type name -> count of modified fields
    bool success;
    std::string errorMessage;
};

class SportReplacer {
public:
    explicit SportReplacer(BinaryMapper& mapper);

    // Set the sport value to replace (mandatory)
    void setSport(uint8_t sportValue);

    // Set the subsport value to replace (optional)
    // If not set (std::nullopt), subsport fields will not be modified
    void setSubSport(std::optional<uint8_t> subSportValue);

    // Validate that the activity is a single-sport activity
    // Returns true if valid, false if multisport or multiple sessions
    // If false, errorMessage will contain details
    bool validateSingleSport(std::string& errorMessage);

    // Perform the sport replacement
    // Returns result with modification counts and success status
    SportReplacementResult replace();

    // Get the list of modified field locations (for debugging/reporting)
    const std::vector<SportFieldLocation>& getModifiedSportFields() const { return modifiedSportFields; }
    const std::vector<SportFieldLocation>& getModifiedSubSportFields() const { return modifiedSubSportFields; }

    // Parse sport input (handles both numeric values and string names, case-insensitive)
    // Throws std::invalid_argument if input is invalid
    static uint8_t parseSportInput(const std::string& input);

    // Parse subsport input (handles both numeric values and string names, case-insensitive)
    // Throws std::invalid_argument if input is invalid
    static uint8_t parseSubSportInput(const std::string& input);

private:
    BinaryMapper& mapper;
    uint8_t sportValue;
    std::optional<uint8_t> subSportValue;
    bool sportSet;

    std::vector<SportFieldLocation> modifiedSportFields;
    std::vector<SportFieldLocation> modifiedSubSportFields;

    // Helper: Convert string to lowercase
    static std::string toLower(const std::string& str);

    // Helper: Try to parse as numeric value
    static bool tryParseNumeric(const std::string& input, uint8_t& value);
};

} // namespace darauble

#endif // SPORT_REPLACER_HPP