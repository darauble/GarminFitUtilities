#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "binary-scanner.hpp"
#include "print-scanner.hpp"

namespace darauble {

// A session field known to the FIT profile (SDK + fit_profile_ext extensions).
struct SessionFieldInfo {
    uint8_t num;
    std::string name;   // as in the profile; extension fields keep their "+" prefix
    std::string units;
};

/**
 * Reads the requested fields of the FIRST session message of a FIT file and
 * formats them the same way as `show message` does (see formatFieldValue()).
 * Invalid (unset) values and fields missing from the session definition are
 * reported as std::nullopt.
 */
class SessionFieldScanner : public BinaryScanner {
private:
    std::vector<uint8_t> fieldNumbers;
    PrintScannerOptions options;
    std::map<uint8_t, std::string> values;
    bool sessionFound {false};

public:
    SessionFieldScanner(BinaryMapper& _mapper, const std::vector<uint8_t>& _fieldNumbers);

    void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;

    bool hasSession() const { return sessionFound; }
    std::optional<std::string> value(uint8_t fieldNumber) const;

    // All session fields of the profile, ordered by field number.
    static std::vector<SessionFieldInfo> availableFields();

    // Resolve a session field by profile name (extension fields with or without
    // their "+" prefix) or by number. std::nullopt if unknown.
    static std::optional<uint8_t> resolveField(const std::string& nameOrNumber);

    // True if the field holds the FIT INVALID value of its base type.
    static bool isInvalidValue(BinaryMapper& mapper, const FitDataMessage& m,
                               const FitDefinitionMessage& d, const FitFieldDefinition& field);
};

} // namespace darauble
