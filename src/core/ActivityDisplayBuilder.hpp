#pragma once

#include <cstdint>
#include <string>

#include "ActivityDisplayData.hpp"

// Forward declaration to avoid pulling the FIT SDK into this header.
namespace darauble { struct ActivityData; }

namespace darauble::core {

/**
 * Wx-free bridge that fills an ActivityDisplayData from a freshly scanned
 * SessionScanner ActivityData. This is the STL counterpart of the GUI's
 * ActivitiesPanel::PopulateDisplayDataFromScan; the GUI now delegates to this so
 * both binaries produce identical display data (and therefore identical .meta
 * files).
 */
class ActivityDisplayBuilder {
public:
    static void PopulateFromScan(ActivityDisplayData& displayData,
                                 const darauble::ActivityData& activityData);

    // "Name (ID)" if the product ID is a known favorite in settings, else "ID".
    static std::string GetProductDisplayString(uint16_t productId);
};

} // namespace darauble::core
