#include "sport-scanner.hpp"
#include "fit_profile_ext.hpp"

namespace darauble {

void SportScanner::reset() {
    sportFields.clear();
    subSportFields.clear();
}

void SportScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    // Iterate through all fields in this message definition
    for (const auto& fieldDef : d.fields) {
        // Get field metadata from FIT profile
        const fit::Profile::FIELD* fieldMeta = metadata::Profile::GetField(
            d.globalMessageNumber,
            fieldDef.fieldNumber
        );

        if (!fieldMeta) {
            continue; // Skip if field metadata not found
        }

        // Check if this field is a Sport type
        if (fieldMeta->profileType == fit::Profile::Type::Sport) {
            SportFieldLocation location;
            location.offset = m.offset + fieldDef.offset;
            location.architecture = d.architecture;
            location.globalMessageNumber = d.globalMessageNumber;
            location.fieldName = fieldMeta->name;
            location.isSubSport = false;

            // Get human-readable message name
            const fit::Profile::MESG* mesgMeta = metadata::Profile::GetMesg(d.globalMessageNumber);
            location.messageName = mesgMeta ? mesgMeta->name : "UNKNOWN";

            sportFields.push_back(location);
        }
        // Check if this field is a SubSport type
        else if (fieldMeta->profileType == fit::Profile::Type::SubSport) {
            SportFieldLocation location;
            location.offset = m.offset + fieldDef.offset;
            location.architecture = d.architecture;
            location.globalMessageNumber = d.globalMessageNumber;
            location.fieldName = fieldMeta->name;
            location.isSubSport = true;

            // Get human-readable message name
            const fit::Profile::MESG* mesgMeta = metadata::Profile::GetMesg(d.globalMessageNumber);
            location.messageName = mesgMeta ? mesgMeta->name : "UNKNOWN";

            subSportFields.push_back(location);
        }
    }
}

std::map<std::string, int> SportScanner::getSportFieldCountsByMessage() const {
    std::map<std::string, int> counts;
    for (const auto& field : sportFields) {
        counts[field.messageName]++;
    }
    return counts;
}

std::map<std::string, int> SportScanner::getSubSportFieldCountsByMessage() const {
    std::map<std::string, int> counts;
    for (const auto& field : subSportFields) {
        counts[field.messageName]++;
    }
    return counts;
}

} // namespace darauble