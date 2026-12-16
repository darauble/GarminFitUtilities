#pragma once

#include <cstdint>
#include <vector>

#include "binary-scanner.hpp"
#include <fit_profile.hpp>

namespace darauble {

struct CoordinatePoint {
    int32_t latitude = FIT_SINT32_INVALID;   // semicircles
    int32_t longitude = FIT_SINT32_INVALID;  // semicircles
    bool isValid() const {
        return latitude != FIT_SINT32_INVALID && longitude != FIT_SINT32_INVALID;
    }
};

class DistanceScanner : public BinaryScanner {
private:
    double sessionDistance = 0.0;  // meters - from session message
    std::vector<CoordinatePoint> recordCoordinates;  // coordinates from record messages

public:
    DistanceScanner(BinaryMapper& _mapper);
    virtual ~DistanceScanner() = default;

    virtual void reset() override;
    virtual void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;

    double getSessionDistance() const { return sessionDistance; }
    const std::vector<CoordinatePoint>& getRecordCoordinates() const { return recordCoordinates; }
};

} // namespace darauble