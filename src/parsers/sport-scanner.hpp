#ifndef SPORT_SCANNER_HPP
#define SPORT_SCANNER_HPP

#include "binary-scanner.hpp"
#include <vector>
#include <map>
#include <string>

namespace darauble {

// Represents a Sport or SubSport field location in the FIT file
struct SportFieldLocation {
    uint64_t offset;                    // Byte offset in file
    uint8_t architecture;                // Endianness (0 = little-endian, 1 = big-endian)
    uint16_t globalMessageNumber;        // Message type (e.g., SESSION, LAP, SPORT)
    std::string messageName;             // Human-readable message name
    std::string fieldName;               // Field name (e.g., "sport", "sub_sport")
    bool isSubSport;                     // true if SubSport field, false if Sport field
};

class SportScanner : public BinaryScanner {
public:
    explicit SportScanner(BinaryMapper& mapper) : BinaryScanner(mapper) {}

    // Get all detected Sport field locations
    const std::vector<SportFieldLocation>& getSportFields() const { return sportFields; }

    // Get all detected SubSport field locations
    const std::vector<SportFieldLocation>& getSubSportFields() const { return subSportFields; }

    // Get counts of fields by message type (for reporting)
    std::map<std::string, int> getSportFieldCountsByMessage() const;
    std::map<std::string, int> getSubSportFieldCountsByMessage() const;

protected:
    void reset() override;
    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;

private:
    std::vector<SportFieldLocation> sportFields;
    std::vector<SportFieldLocation> subSportFields;
};

} // namespace darauble

#endif // SPORT_SCANNER_HPP