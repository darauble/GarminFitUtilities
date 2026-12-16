#pragma once

#include "fit_profile.hpp"

#define FIT_MESG_NUM_LOCATION        ((FIT_MESG_NUM)29)
#define FIT_MESG_NUM_DEVICE_STATUS   ((FIT_MESG_NUM)104)
#define FIT_MESG_NUM_SENSOR_SETTINGS ((FIT_MESG_NUM)147)

// Sports
#define FIT_SPORT_STOPWATCH       ((FIT_SPORT)52)
#define FIT_SPORT_INCIDENT        ((FIT_SPORT)54)
#define FIT_SPORT_HEALTH_SNAPSHOT ((FIT_SPORT)60)
#define FIT_SPORT_OVERLAND        ((FIT_SPORT)81) // Non-driving with subsport 0 (FIT_SUB_SPORT_GENERIC)
#define FIT_SPORT_MOBILITY        ((FIT_SPORT)86)

// Subsports
#define FIT_SUB_SPORT_INCIDENT ((FIT_SUB_SPORT)61) // Incident reporting
#define FIT_SUB_SPORT_OVERLAND ((FIT_SUB_SPORT)98) // Driving overland
#define FIT_SUB_SPORT_RUCKING  ((FIT_SUB_SPORT)124) // Hiking with a weighted pack


namespace darauble::metadata {
    class Profile {
    public:
        typedef enum
        {
            MESG_FILE_CREATOR,
            MESG_SESSION,
            MESG_RECORD,
            MESG_DEVICE_INFO,
            MESG_LOCATION,
            MESG_DEVICE_STATUS,
            MESG_SENSOR_SETTINGS,
            MESG_PAD,
            MESGS
        } MESG_INDEX;

        static const fit::Profile::MESG mesgs[MESGS];

        static const fit::Profile::MESG* GetMesgExt(const FIT_UINT16 num);
        static const fit::Profile::MESG* GetMesgExt(const std::string& name);

        static const fit::Profile::MESG* GetMesg(const FIT_UINT16 num);
        static const fit::Profile::MESG* GetMesg(const std::string& name);

        static const FIT_UINT16 GetFieldExtIndex(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum);
        static const FIT_UINT16 GetFieldExtIndex(const std::string& mesgName, const std::string& fieldName);

        static const fit::Profile::FIELD* GetFieldExt(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum);
        static const fit::Profile::FIELD* GetFieldExt(const std::string& mesgName, const std::string& fieldName);

        static const fit::Profile::FIELD* GetField(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum);
        static const fit::Profile::FIELD* GetField(const std::string& mesgName, const std::string& fieldName);
    }; // class Profile
}; // namespace darauble
