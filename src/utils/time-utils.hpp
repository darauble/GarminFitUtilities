#pragma once

#include <cstdint>
#include <ctime>

namespace darauble {
namespace time_utils {

// FIT epoch: Dec 31, 1989 00:00:00 UTC
// Unix epoch: Jan 1, 1970 00:00:00 UTC
// Difference: 631065600 seconds
constexpr time_t FIT_EPOCH_OFFSET = 631065600;

/**
 * Convert Unix timestamp to Garmin FIT timestamp
 * @param unixTimestamp Unix timestamp (seconds since Jan 1, 1970 00:00:00 UTC)
 * @return FIT timestamp (seconds since Dec 31, 1989 00:00:00 UTC)
 */
inline uint32_t unixToGarmin(time_t unixTimestamp) {
    return static_cast<uint32_t>(unixTimestamp - FIT_EPOCH_OFFSET);
}

/**
 * Convert Garmin FIT timestamp to Unix timestamp
 * @param garminTimestamp FIT timestamp (seconds since Dec 31, 1989 00:00:00 UTC)
 * @return Unix timestamp (seconds since Jan 1, 1970 00:00:00 UTC)
 */
inline time_t garminToUnix(uint32_t garminTimestamp) {
    return static_cast<time_t>(garminTimestamp) + FIT_EPOCH_OFFSET;
}

/**
 * Get current time as Garmin FIT timestamp
 * @return Current time as FIT timestamp
 */
inline uint32_t currentGarminTime() {
    return unixToGarmin(time(nullptr));
}

/**
 * Get current time as Unix timestamp
 * @return Current time as Unix timestamp
 */
inline time_t currentUnixTime() {
    return time(nullptr);
}

} // namespace time_utils
} // namespace darauble
