#include "distance-scanner.hpp"

#include <fit_session_mesg.hpp>
#include <fit_record_mesg.hpp>
#include <fit.hpp>

namespace darauble {

DistanceScanner::DistanceScanner(BinaryMapper& _mapper) :
    BinaryScanner(_mapper)
{
}

void DistanceScanner::reset() {
    sessionDistance = 0.0;
    recordCoordinates.clear();
}

void DistanceScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    // Read distance from session message
    if (d.globalMessageNumber == FIT_MESG_NUM_SESSION) {
        for (const auto& fieldDef : d.fields) {
            if (fieldDef.fieldNumber == fit::SessionMesg::FieldDefNum::TotalDistance) {
                if (fieldDef.size == 4) {
                    uint64_t fieldOffset = m.offset + fieldDef.offset;
                    uint32_t distanceCm = mapper.readU32(fieldOffset, d.architecture);
                    if (distanceCm != FIT_UINT32_INVALID && distanceCm != 0) {
                        sessionDistance = distanceCm / 100.0;  // Convert cm to meters
                    }
                }
                break;
            }
        }
    }

    // Read coordinates from record messages
    if (d.globalMessageNumber == FIT_MESG_NUM_RECORD) {
        CoordinatePoint point;

        for (const auto& fieldDef : d.fields) {
            if (!fieldDef.developer) {
                uint64_t fieldOffset = m.offset + fieldDef.offset;

                if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::PositionLat) {
                    if (fieldDef.size == 4) {
                        int32_t lat = mapper.readS32(fieldOffset, d.architecture);
                        if (lat != FIT_SINT32_INVALID) {
                            point.latitude = lat;
                        }
                    }
                } else if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::PositionLong) {
                    if (fieldDef.size == 4) {
                        int32_t lon = mapper.readS32(fieldOffset, d.architecture);
                        if (lon != FIT_SINT32_INVALID) {
                            point.longitude = lon;
                        }
                    }
                }
            }
        }

        // Only add the point if both coordinates are valid
        if (point.isValid()) {
            recordCoordinates.push_back(point);
        }
    }
}

} // namespace darauble