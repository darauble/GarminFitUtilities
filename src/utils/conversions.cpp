#include "conversions.hpp"
#include <cmath>
#include <sstream>
#include <iomanip>

namespace darauble {
namespace conversions {

double SpeedToPace(double speedKmh) {
    // Avoid division by zero or very slow speeds
    if (speedKmh < 0.1) {
        return 0.0;
    }
    return 60.0 / speedKmh;  // minutes per kilometer
}

std::string FormatPace(double paceMinPerKm) {
    if (paceMinPerKm <= 0.0 || std::isnan(paceMinPerKm) || std::isinf(paceMinPerKm)) {
        return "--";
    }

    int minutes = static_cast<int>(paceMinPerKm);
    int seconds = static_cast<int>((paceMinPerKm - minutes) * 60.0);

    std::ostringstream oss;
    oss << minutes << ":" << std::setfill('0') << std::setw(2) << seconds;
    return oss.str();
}

std::string FormatPaceFromSpeed(double speedKmh) {
    double pace = SpeedToPace(speedKmh);
    return FormatPace(pace);
}

double SpeedToSwimPace(double speedMs) {
    // Avoid division by zero or very slow speeds
    if (speedMs < 0.01) {
        return 0.0;
    }
    return 100.0 / speedMs;  // seconds per 100 meters
}

std::string FormatSwimPace(double pace100m) {
    if (pace100m <= 0.0 || std::isnan(pace100m) || std::isinf(pace100m)) {
        return "--";
    }

    int minutes = static_cast<int>(pace100m / 60.0);
    int seconds = static_cast<int>(pace100m) % 60;

    std::ostringstream oss;
    oss << minutes << ":" << std::setfill('0') << std::setw(2) << seconds;
    return oss.str();
}

} // namespace conversions
} // namespace darauble
