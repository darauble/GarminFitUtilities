#include "ActivityDisplayBuilder.hpp"
#include "FavoriteProducts.hpp"

#include "session-scanner.hpp"   // darauble::ActivityData / SessionData

#include <cstdio>
#include <ctime>

namespace darauble::core {

std::string ActivityDisplayBuilder::GetProductDisplayString(uint16_t productId) {
    std::string productName = FavoriteProducts::FindName(productId);
    if (!productName.empty()) {
        return productName + " (" + std::to_string(productId) + ")";
    }
    return std::to_string(productId);
}

void ActivityDisplayBuilder::PopulateFromScan(ActivityDisplayData& displayData,
                                              const darauble::ActivityData& activityData) {
    auto aggregated = activityData.getAggregatedData();

    displayData.timestamp = aggregated.timestamp;

    // Format timestamp as "YYYY-MM-DD HH:MM" in local time, matching the GUI's
    // wxDateTime(timestamp).Format("%Y-%m-%d %H:%M").
    if (aggregated.timestamp > 0) {
        std::time_t t = static_cast<std::time_t>(aggregated.timestamp);
        std::tm tmv{};
#if defined(_WIN32)
        localtime_s(&tmv, &t);
#else
        localtime_r(&t, &tmv);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmv);
        displayData.date = buf;
    } else {
        displayData.date = "Unknown Date";
    }

    displayData.name = activityData.activityName;
    displayData.sportIcon = activityData.getPrimarySportIcon();
    displayData.sportName = activityData.getPrimarySportName();
    displayData.sport = activityData.primarySport;
    displayData.subSport = activityData.primarySubSport;
    if (activityData.isMultisport()) {
        displayData.sportName += " (" + std::to_string(activityData.sessions.size()) + " sessions)";
    }

    displayData.duration = aggregated.getFormattedTimerTime();
    displayData.distance = aggregated.getFormattedDistance(activityData.primarySport, activityData.primarySubSport);
    displayData.speedPace = aggregated.getFormattedSpeed(activityData.primarySport, activityData.primarySubSport);
    displayData.heartRate = aggregated.getFormattedHeartRate();
    displayData.laps = aggregated.getFormattedLaps();
    displayData.impactLoad = aggregated.getFormattedImpactLoad();
    displayData.ascent = aggregated.getFormattedAscent();
    displayData.descent = aggregated.getFormattedDescent();

    if (aggregated.met > 0.0f) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%.1f", aggregated.met);
        displayData.met = buf;
    } else {
        displayData.met = "--";
    }

    displayData.productId = activityData.productId;
    if (activityData.productId != FIT_UINT16_INVALID) {
        displayData.productName = GetProductDisplayString(activityData.productId);
    } else {
        displayData.productName = "--";
    }
}

} // namespace darauble::core
