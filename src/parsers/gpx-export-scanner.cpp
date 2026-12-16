#include "gpx-export-scanner.hpp"

#include <fit_session_mesg.hpp>
#include <fit_record_mesg.hpp>
#include <fit.hpp>
#include "../coordinates/convert.hpp"
#include "../metadata/fit_profile_ext.hpp"

namespace darauble {

GpxExportScanner::GpxExportScanner(BinaryMapper& mapper)
    : BinaryScanner(mapper)
    , inSession(false)
{
}

void GpxExportScanner::reset() {
    tracks.clear();
    currentTrack = GpxTrack();
    inSession = false;
}

void GpxExportScanner::record(const FitDefinitionMessage& d, const FitDataMessage& m) {
    // Handle SESSION message - start a new track
    if (d.globalMessageNumber == FIT_MESG_NUM_SESSION) {
        // Save previous track if it has points
        if (inSession && !currentTrack.points.empty()) {
            tracks.push_back(currentTrack);
        }

        // Start new track
        currentTrack = GpxTrack();
        inSession = true;

        // Extract session metadata
        for (const auto& fieldDef : d.fields) {
            if (!fieldDef.developer) {
                uint64_t offset = m.offset + fieldDef.offset;

                if (fieldDef.fieldNumber == fit::SessionMesg::FieldDefNum::Sport) {
                    if (fieldDef.size == 1) {
                        currentTrack.sport = mapper.read(offset);
                    }
                }
                else if (fieldDef.fieldNumber == fit::SessionMesg::FieldDefNum::SubSport) {
                    if (fieldDef.size == 1) {
                        currentTrack.subSport = mapper.read(offset);
                    }
                }
                else if (fieldDef.fieldNumber == fit::SessionMesg::FieldDefNum::StartTime) {
                    if (fieldDef.size == 4) {
                        uint32_t timestamp = mapper.readU32(offset, d.architecture);
                        if (timestamp != FIT_UINT32_INVALID) {
                            currentTrack.startTimestamp = timestamp;
                        }
                    }
                }
            }
        }
    }
    // Handle RECORD message - add track point
    else if (d.globalMessageNumber == FIT_MESG_NUM_RECORD && inSession) {
        GpxTrackPoint point;

        bool hasLat = false, hasLon = false, hasTime = false;
        int32_t lat = FIT_SINT32_INVALID, lon = FIT_SINT32_INVALID;

        for (const auto& fieldDef : d.fields) {
            if (!fieldDef.developer) {
                uint64_t offset = m.offset + fieldDef.offset;

                if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::PositionLat) {
                    if (fieldDef.size == 4) {
                        lat = mapper.readS32(offset, d.architecture);
                        if (lat != FIT_SINT32_INVALID) {
                            hasLat = true;
                        }
                    }
                }
                else if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::PositionLong) {
                    if (fieldDef.size == 4) {
                        lon = mapper.readS32(offset, d.architecture);
                        if (lon != FIT_SINT32_INVALID) {
                            hasLon = true;
                        }
                    }
                }
                else if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::EnhancedAltitude) {
                    // Enhanced altitude (field 78) - more precise, preferred
                    if (fieldDef.size == 4) {
                        uint32_t alt = mapper.readU32(offset, d.architecture);
                        if (alt != FIT_UINT32_INVALID) {
                            // Get field metadata for scale and offset
                            auto fieldMeta = metadata::Profile::GetField(FIT_MESG_NUM_RECORD, fieldDef.fieldNumber);
                            if (fieldMeta && fieldMeta->scale > 1) {
                                point.elevation = static_cast<double>(alt) / fieldMeta->scale - fieldMeta->offset;
                            } else {
                                point.elevation = static_cast<double>(alt);
                            }
                        }
                    }
                }
                else if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::Altitude) {
                    // Regular altitude (field 2) - only use if enhanced_altitude not available
                    if (std::isnan(point.elevation) && fieldDef.size == 2) {
                        uint16_t alt = mapper.readU16(offset, d.architecture);
                        if (alt != FIT_UINT16_INVALID) {
                            // Get field metadata for scale and offset
                            auto fieldMeta = metadata::Profile::GetField(FIT_MESG_NUM_RECORD, fieldDef.fieldNumber);
                            if (fieldMeta && fieldMeta->scale > 1) {
                                point.elevation = static_cast<double>(alt) / fieldMeta->scale - fieldMeta->offset;
                            } else {
                                point.elevation = static_cast<double>(alt);
                            }
                        }
                    }
                }
                else if (fieldDef.fieldNumber == fit::RecordMesg::FieldDefNum::Timestamp) {
                    if (fieldDef.size == 4) {
                        point.timestamp = mapper.readU32(offset, d.architecture);
                        if (point.timestamp != FIT_UINT32_INVALID) {
                            hasTime = true;
                        }
                    }
                }
            }
        }

        // Only add point if has lat+lon+timestamp
        if (hasLat && hasLon && hasTime) {
            point.latitude = darauble::fromInt32(lat);
            point.longitude = darauble::fromInt32(lon);
            currentTrack.points.push_back(point);
        }
    }
}

void GpxExportScanner::end() {
    // Save the last track if it has points
    if (inSession && !currentTrack.points.empty()) {
        tracks.push_back(currentTrack);
    }
}

bool GpxExportScanner::hasValidData() const {
    for (const auto& track : tracks) {
        if (!track.points.empty()) {
            return true;
        }
    }
    return false;
}

} // namespace darauble
