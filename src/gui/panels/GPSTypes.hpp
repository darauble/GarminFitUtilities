#pragma once

#include <cstdint>
#include <algorithm>

// Shared GPS data structures used by map panels

struct GPSPoint {
    double latitude;
    double longitude;
    double altitude = 0.0;
    uint32_t timestamp = 0;
};

struct BoundingBox {
    double min_lat, max_lat;
    double min_lon, max_lon;

    BoundingBox() : min_lat(90), max_lat(-90), min_lon(180), max_lon(-180) {}

    void extend(double lat, double lon) {
        min_lat = std::min(min_lat, lat);
        max_lat = std::max(max_lat, lat);
        min_lon = std::min(min_lon, lon);
        max_lon = std::max(max_lon, lon);
    }

    bool isValid() const {
        return min_lat <= max_lat && min_lon <= max_lon;
    }

    void addPadding(double factor = 0.1) {
        if (!isValid()) return;
        double lat_padding = (max_lat - min_lat) * factor;
        double lon_padding = (max_lon - min_lon) * factor;
        min_lat -= lat_padding;
        max_lat += lat_padding;
        min_lon -= lon_padding;
        max_lon += lon_padding;
    }
};
