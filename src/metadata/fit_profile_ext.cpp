#include "fit_profile_ext.hpp"

namespace darauble::metadata
{
    static const fit::Profile::FIELD fileCreatorFields[] =
    {
        { 0, 0, "+name", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 2, FIT_FIT_BASE_TYPE_STRING, false, fit::Profile::Type::String },
    };

    static const fit::Profile::FIELD sessionFields[] = {
        // Resting (BMR) part of total_calories; Garmin Connect's "Active Calories" = total - resting.
        { 0, 0, "+resting_calories", "kcal", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 196, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+impact_load", "m", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 221, FIT_FIT_BASE_TYPE_UINT32, false, fit::Profile::Type::Uint32 },
        // Health Snapshot (sport 60), verified against the per-second records of an Enduro 3 snapshot:
        // 201 = max of record current_stress, 227/228 = min/max of record +spo2 (133).
        { 0, 0, "+max_stress", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 201, FIT_FIT_BASE_TYPE_UINT8, false, fit::Profile::Type::Uint8 },
        { 0, 0, "+min_spo2", "percent", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 227, FIT_FIT_BASE_TYPE_UINT8, false, fit::Profile::Type::Uint8 },
        { 0, 0, "+max_spo2", "percent", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 228, FIT_FIT_BASE_TYPE_UINT8, false, fit::Profile::Type::Uint8 },
    };

    static const fit::Profile::FIELD recordFields[] =
    {
        { 0, 0, "total_ascent", "m", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 121, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "total_descent", "m", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 122, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        // Pulse Ox per second (Health Snapshot records; 255 while the sensor settles).
        { 0, 0, "+spo2", "percent", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 133, FIT_FIT_BASE_TYPE_UINT8, false, fit::Profile::Type::Uint8 },
    };

    static const fit::Profile::FIELD deviceInfoFields[] =
    {
        { 0, 0, "+ant_id", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 24, FIT_FIT_BASE_TYPE_UINT32Z, false, fit::Profile::Type::Uint32z },
    };

    static const fit::Profile::FIELD locationFields[] =
    {
        { 0, 0, "timestamp", "s", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 253, FIT_FIT_BASE_TYPE_UINT32, false, fit::Profile::Type::DateTime },
        { 0, 0, "+name", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 0, FIT_FIT_BASE_TYPE_STRING, false, fit::Profile::Type::String },
        { 0, 0, "+position_lat", "semicircles", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 1, FIT_FIT_BASE_TYPE_SINT32, false, fit::Profile::Type::Sint32 },
        { 0, 0, "+position_lon", "semicircles", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 2, FIT_FIT_BASE_TYPE_SINT32, false, fit::Profile::Type::Sint32 },
        { 0, 0, "message_index", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 254, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::MessageIndex },
        { 0, 0, "+map_symbol", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 3, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+altitude", "", (FIT_FLOAT64)5, (FIT_FLOAT64)500, 0, 0, 4, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+enhanced_altitude", "", (FIT_FLOAT64)5, (FIT_FLOAT64)500, 0, 0, 5, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+description", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 6, FIT_FIT_BASE_TYPE_STRING, false, fit::Profile::Type::String },
    };

    static const fit::Profile::FIELD deviceStatusFields[] =
    {
        { 0, 0, "timestamp", "s", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 253, FIT_FIT_BASE_TYPE_UINT32, false, fit::Profile::Type::DateTime },
        { 0, 0, "+battery_voltage", "V", (FIT_FLOAT64)1000, (FIT_FLOAT64)0, 0, 0, 0, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+battery_status", "%", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 2, FIT_FIT_BASE_TYPE_UINT8, false, fit::Profile::Type::BatteryStatus },
        { 0, 0, "+temperature", "°C", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 3, FIT_FIT_BASE_TYPE_SINT8, false, fit::Profile::Type::Sint8 },
    };

    static const fit::Profile::FIELD sensorSettingsFields[] =
    {
        { 0, 0, "+ant_id", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 0, FIT_FIT_BASE_TYPE_UINT32Z, false, fit::Profile::Type::Uint32z },
        { 0, 0, "+name", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 2, FIT_FIT_BASE_TYPE_STRING, false, fit::Profile::Type::String },
        { 0, 0, "+wheel_size_manual", "mm", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 10, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+calibration_factor", "", (FIT_FLOAT64)10, (FIT_FLOAT64)0, 0, 0, 11, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+wheel_size_auto", "mm", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 21, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::Uint16 },
        { 0, 0, "+use_for_speed", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 45, FIT_FIT_BASE_TYPE_ENUM, false, fit::Profile::Type::Enum },
        { 0, 0, "+use_for_distance", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 46, FIT_FIT_BASE_TYPE_ENUM, false, fit::Profile::Type::Enum },
        { 0, 0, "+connection_type", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 51, FIT_FIT_BASE_TYPE_ENUM, false, fit::Profile::Type::Enum },
        { 0, 0, "message_index", "", (FIT_FLOAT64)1, (FIT_FLOAT64)0, 0, 0, 254, FIT_FIT_BASE_TYPE_UINT16, false, fit::Profile::Type::MessageIndex },
    };

    const fit::Profile::MESG Profile::mesgs[MESGS] =
    {
        { fileCreatorFields, "file_creator", FIT_MESG_NUM_FILE_CREATOR, 1 },
        { sessionFields, "session", FIT_MESG_NUM_SESSION, 5 },
        { recordFields, "record", FIT_MESG_NUM_RECORD, 3 },
        { deviceInfoFields, "device_info", FIT_MESG_NUM_DEVICE_INFO, 1 },
        { locationFields, "+location", FIT_MESG_NUM_LOCATION, 9 },
        { deviceStatusFields, "+device_status", FIT_MESG_NUM_DEVICE_STATUS, 4 },
        { sensorSettingsFields, "+sensor_settings", FIT_MESG_NUM_SENSOR_SETTINGS, 9 },
        { NULL, "pad", FIT_MESG_NUM_PAD, 0 },
    };

    const fit::Profile::MESG* Profile::GetMesgExt(const FIT_UINT16 num)
    {
        for (int i = 0; i < MESGS; i++)
        {
            if (mesgs[i].num == num)
                return &mesgs[i];
        }

        return NULL;
    }

    const fit::Profile::MESG* Profile::GetMesgExt(const std::string& name)
    {
        for (int i = 0; i < MESGS; i++)
        {
            if (mesgs[i].name == name)
                return &mesgs[i];
        }

        return NULL;
    }

    const fit::Profile::MESG* Profile::GetMesg(const FIT_UINT16 num)
    {
        fit::Profile::MESG const* mesg = fit::Profile::GetMesg(num);

        if (mesg != NULL)
            return mesg;

        return GetMesgExt(num);
    }

    const fit::Profile::MESG* Profile::GetMesg(const std::string& name)
    {
        fit::Profile::MESG const* mesg = fit::Profile::GetMesg(name);

        if (mesg != NULL)
            return mesg;

        return GetMesgExt(name);
    }

    const FIT_UINT16 Profile::GetFieldExtIndex(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum)
    {
        const fit::Profile::MESG *mesg = GetMesgExt(mesgNum);

        if (mesg == NULL)
            return FIT_UINT16_INVALID;

        for (FIT_UINT16 i = 0; i < mesg->numFields; i++)
        {
            if (mesg->fields[i].num == fieldNum)
                return i;
        }

        return FIT_UINT16_INVALID;
    }

    const FIT_UINT16 Profile::GetFieldExtIndex(const std::string& mesgName, const std::string& fieldName)
    {
        const fit::Profile::MESG *mesg = GetMesgExt(mesgName);

        if (mesg == NULL)
            return FIT_UINT16_INVALID;

        for (FIT_UINT16 i = 0; i < mesg->numFields; i++)
        {
            if (mesg->fields[i].name == fieldName)
                return i;

            for (FIT_UINT16 j = 0; j < mesg->fields[i].numSubFields; j++)
            {
                if (mesg->fields[i].subFields[j].name == fieldName)
                    return i;
            }
        }

        return FIT_UINT16_INVALID;
    }

    const fit::Profile::FIELD* Profile::GetFieldExt(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum)
    {
        const fit::Profile::MESG *mesg = GetMesgExt(mesgNum);

        if (mesg == NULL)
            return NULL;

        FIT_UINT16 fieldIndex = GetFieldExtIndex(mesgNum, fieldNum);

        if (fieldIndex >= mesg->numFields)
            return NULL;

        return &(mesg->fields[fieldIndex]);
    }

    const fit::Profile::FIELD* Profile::GetFieldExt(const std::string& mesgName, const std::string& fieldName)
    {
        const fit::Profile::MESG *mesg = GetMesgExt(mesgName);

        if (mesg == NULL)
            return NULL;

        FIT_UINT16 fieldIndex = GetFieldExtIndex(mesgName, fieldName);

        if (fieldIndex >= mesg->numFields)
            return NULL;

        return &(mesg->fields[fieldIndex]);
    }

    const fit::Profile::FIELD* Profile::GetField(const FIT_UINT16 mesgNum, const FIT_UINT8 fieldNum)
    {
        const fit::Profile::FIELD* field = fit::Profile::GetField(mesgNum, fieldNum);

        if (field != NULL)
            return field;

        return GetFieldExt(mesgNum, fieldNum);
    }

    const fit::Profile::FIELD* Profile::GetField(const std::string& mesgName, const std::string& fieldName)
    {
        const fit::Profile::FIELD* field = fit::Profile::GetField(mesgName, fieldName);

        if (field != NULL)
            return field;

        return GetFieldExt(mesgName, fieldName);
    }

} // namespace darauble
