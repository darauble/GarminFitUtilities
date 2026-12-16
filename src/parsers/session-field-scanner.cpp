#include "session-field-scanner.hpp"

#include <algorithm>

#include <fit_profile.hpp>
#include <fit_profile_ext.hpp>

namespace darauble {

SessionFieldScanner::SessionFieldScanner(BinaryMapper& _mapper, const std::vector<uint8_t>& _fieldNumbers) :
    BinaryScanner {_mapper},
    fieldNumbers {_fieldNumbers}
{
    PrintScanner::defaultOptions(options);
}

void SessionFieldScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    if (d.globalMessageNumber != FIT_MESG_NUM_SESSION || sessionFound) {
        return;
    }

    sessionFound = true;

    for (const auto& field : d.fields) {
        // Developer field numbers overlap the standard ones, they are not session fields.
        if (field.developer) {
            continue;
        }

        if (std::find(fieldNumbers.begin(), fieldNumbers.end(), field.fieldNumber) == fieldNumbers.end()) {
            continue;
        }

        if (isInvalidValue(mapper, m, d, field)) {
            continue;
        }

        std::string formatted = formatFieldValue(mapper, d, m, field, options);

        if (!formatted.empty()) {
            values[field.fieldNumber] = formatted;
        }
    }

    stop();
}

std::optional<std::string> SessionFieldScanner::value(uint8_t fieldNumber) const {
    auto it = values.find(fieldNumber);

    if (it == values.end()) {
        return std::nullopt;
    }

    return it->second;
}

std::vector<SessionFieldInfo> SessionFieldScanner::availableFields() {
    std::vector<SessionFieldInfo> fields;

    for (const auto* mesg : {fit::Profile::GetMesg(FIT_MESG_NUM_SESSION),
                             metadata::Profile::GetMesgExt(FIT_MESG_NUM_SESSION)}) {
        if (!mesg) {
            continue;
        }

        for (FIT_UINT16 i = 0; i < mesg->numFields; i++) {
            fields.push_back({mesg->fields[i].num, mesg->fields[i].name, mesg->fields[i].units});
        }
    }

    std::stable_sort(fields.begin(), fields.end(), [](const auto& a, const auto& b) {
        return a.num < b.num;
    });

    return fields;
}

std::optional<uint8_t> SessionFieldScanner::resolveField(const std::string& nameOrNumber) {
    if (nameOrNumber.empty()) {
        return std::nullopt;
    }

    if (std::all_of(nameOrNumber.begin(), nameOrNumber.end(), ::isdigit)) {
        try {
            int number = std::stoi(nameOrNumber);

            if (number >= 0 && number < 255) {
                return static_cast<uint8_t>(number);
            }
        } catch (...) {
            // Too large: unknown
        }

        return std::nullopt;
    }

    for (const auto& field : availableFields()) {
        if (field.name == nameOrNumber || (field.name.size() > 1 && field.name[0] == '+' && field.name.substr(1) == nameOrNumber)) {
            return field.num;
        }
    }

    return std::nullopt;
}

bool SessionFieldScanner::isInvalidValue(BinaryMapper& mapper, const FitDataMessage& m,
                                         const FitDefinitionMessage& d, const FitFieldDefinition& field) {
    uint64_t offset = m.offset + field.offset;

    switch (field.baseType) {
        case FIT_BASE_TYPE_ENUM:
        case FIT_BASE_TYPE_BYTE:
        case FIT_BASE_TYPE_UINT8:
            return mapper.read(offset) == FIT_UINT8_INVALID;
        case FIT_BASE_TYPE_UINT8Z:
            return mapper.read(offset) == FIT_UINT8Z_INVALID;
        case FIT_BASE_TYPE_SINT8:
            return mapper.readS(offset) == FIT_SINT8_INVALID;
        case FIT_BASE_TYPE_UINT16:
            return mapper.readU16(offset, d.architecture) == FIT_UINT16_INVALID;
        case FIT_BASE_TYPE_UINT16Z:
            return mapper.readU16(offset, d.architecture) == FIT_UINT16Z_INVALID;
        case FIT_BASE_TYPE_SINT16:
            return mapper.readS16(offset, d.architecture) == FIT_SINT16_INVALID;
        case FIT_BASE_TYPE_UINT32:
        case FIT_BASE_TYPE_FLOAT32:
            return mapper.readU32(offset, d.architecture) == FIT_UINT32_INVALID;
        case FIT_BASE_TYPE_UINT32Z:
            return mapper.readU32(offset, d.architecture) == FIT_UINT32Z_INVALID;
        case FIT_BASE_TYPE_SINT32:
            return mapper.readS32(offset, d.architecture) == FIT_SINT32_INVALID;
        case FIT_BASE_TYPE_UINT64:
        case FIT_BASE_TYPE_FLOAT64:
            return mapper.readU64(offset, d.architecture) == FIT_UINT64_INVALID;
        case FIT_BASE_TYPE_UINT64Z:
            return mapper.readU64(offset, d.architecture) == FIT_UINT64Z_INVALID;
        case FIT_BASE_TYPE_SINT64:
            return mapper.readS64(offset, d.architecture) == FIT_SINT64_INVALID;
        case FIT_BASE_TYPE_STRING:
            return mapper.readString(offset, field.size).c_str()[0] == '\0';
        default:
            return false;
    }
}

} // namespace darauble
