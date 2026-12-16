#pragma once

#include <string>
#include <cstdint>

namespace darauble {
namespace conversions {

/**
 * Convert speed (km/h) to pace (min/km)
 * @param speedKmh Speed in kilometers per hour
 * @return Pace in minutes per kilometer (returns 0 if speed is too low)
 */
double SpeedToPace(double speedKmh);

/**
 * Format pace as min:sec string
 * @param paceMinPerKm Pace in minutes per kilometer
 * @return Formatted string in "m:ss" format (e.g., "4:48")
 */
std::string FormatPace(double paceMinPerKm);

/**
 * Convert speed (km/h) to formatted pace string
 * @param speedKmh Speed in kilometers per hour
 * @return Formatted pace string in "m:ss" format, or "--" if speed is too low
 */
std::string FormatPaceFromSpeed(double speedKmh);

/**
 * Convert speed (m/s) to pace for swimming (seconds per 100m)
 * @param speedMs Speed in meters per second
 * @return Pace in seconds per 100 meters (returns 0 if speed is too low)
 */
double SpeedToSwimPace(double speedMs);

/**
 * Format swimming pace as min:sec string
 * @param pace100m Pace in seconds per 100 meters
 * @return Formatted string in "m:ss" format (e.g., "1:30")
 */
std::string FormatSwimPace(double pace100m);

} // namespace conversions
} // namespace darauble
