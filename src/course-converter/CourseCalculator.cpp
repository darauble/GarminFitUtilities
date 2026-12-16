#include "CourseCalculator.hpp"
#include "../utils/time-utils.hpp"
#include "formulae.hpp"
#include <fit_profile.hpp>
#include <iostream>
#include <algorithm>
#include <limits>
#include <ctime>

namespace darauble {

constexpr double EARTH_RADIUS_METERS = 6371000.0;
constexpr double PI = 3.14159265358979323846;
constexpr double LAP_TOLERANCE_METERS = 20.0;

void CourseCalculator::calculateDistancesAndSpeeds(CourseData& courseData, const CourseOptions& options) {
    if (courseData.trackPoints.empty()) {
        return;
    }

    // Determine speed to use (m/s)
    double speedMs;
    if (options.speedKmh > 0) {
        speedMs = options.speedKmh / 3.6;  // km/h to m/s
    } else {
        double defaultSpeedKmh = getDefaultSpeed(courseData.activityType);
        speedMs = defaultSpeedKmh / 3.6;
    }

    // Calculate cumulative distances and timestamps
    double cumulativeDistance = 0.0;

    // Start time: use GPX timestamp if available and requested, otherwise use current time
    // All timestamps are stored as Unix timestamps - DataMessage will convert to FIT format
    uint32_t startTime;
    if (options.useGpxTimestamps && courseData.trackPoints[0].timestamp.has_value()) {
        // GPX timestamp is already Unix format (from GpxParser)
        startTime = courseData.trackPoints[0].timestamp.value();
    } else {
        // Use current Unix timestamp
        time_t now = time(nullptr);
        startTime = static_cast<uint32_t>(now);
    }

    for (size_t i = 0; i < courseData.trackPoints.size(); ++i) {
        TrackPoint& point = courseData.trackPoints[i];

        if (i == 0) {
            // First point
            point.distance = 0.0;
            point.speed = speedMs;
            point.timestamp = startTime;
            point.totalAscent = 0.0;
            point.totalDescent = 0.0;
        } else {
            // Calculate distance from previous point
            const TrackPoint& prevPoint = courseData.trackPoints[i - 1];
            double segmentDistance = coordinates::haversine_degrees(
                prevPoint.latitude, prevPoint.longitude,
                point.latitude, point.longitude
            );

            cumulativeDistance += segmentDistance;
            point.distance = cumulativeDistance;
            point.speed = speedMs;

            double elevationDiff = point.elevation - prevPoint.elevation;
            
            if (elevationDiff >= 0) {
                point.totalAscent = prevPoint.totalAscent + elevationDiff;
                point.totalDescent = prevPoint.totalDescent;
            } else {
                point.totalAscent = prevPoint.totalAscent;
                point.totalDescent = prevPoint.totalDescent - elevationDiff;
            }

            // Calculate or use GPX timestamp
            if (options.useGpxTimestamps && point.timestamp.has_value()) {
                // Use GPX timestamp (already in FIT format from parser)
                // No change needed
            } else {
                // Calculate timestamp based on speed
                double timeElapsed = segmentDistance / speedMs;
                point.timestamp = prevPoint.timestamp.value() + static_cast<uint32_t>(timeElapsed);
            }
        }
    }

    std::cout << "CourseCalculator: Total distance = " << cumulativeDistance << " meters "  << std::endl;
}

void CourseCalculator::generateLaps(CourseData& courseData, const CourseOptions& options) {
    if (courseData.trackPoints.empty()) {
        return;
    }

    courseData.laps.clear();

    if (options.lapDistanceMeters <= 0) {
        // Single lap for entire course
        Lap lap;
        lap.startIndex = 0;
        lap.endIndex = courseData.trackPoints.size() - 1;
        lap.distance = courseData.trackPoints.back().distance;
        lap.startTime = courseData.trackPoints.front().timestamp.value();
        lap.endTime = courseData.trackPoints.back().timestamp.value();
        lap.totalAscent = courseData.trackPoints.back().totalAscent;
        lap.totalDescent = courseData.trackPoints.back().totalDescent;
        courseData.laps.push_back(lap);

        std::cout << "CourseCalculator: Generated 1 lap (entire course)" << std::endl;
    } else {
        // Distance-based lap generation
        double totalDistance = courseData.trackPoints.back().distance;
        double lapDistance = options.lapDistanceMeters;
        int lapCount = 0;
        int startIdx = 0;

        for (double targetDistance = lapDistance; targetDistance < totalDistance; targetDistance += lapDistance) {
            // Find closest point to target distance
            int closestIdx = 0;
            double minDiff = std::numeric_limits<double>::max();

            for (size_t i = startIdx; i < courseData.trackPoints.size(); ++i) {
                double diff = std::abs(courseData.trackPoints[i].distance - targetDistance);
                if (diff < minDiff) {
                    minDiff = diff;
                    closestIdx = i;
                }
            }

            int endIdx;
            if (minDiff < LAP_TOLERANCE_METERS) {
                // Approximate to nearest point
                endIdx = closestIdx;
            } else {
                // Need exact interpolation - for now, use closest point
                // TODO: Full interpolation if needed
                endIdx = closestIdx;
            }

            // Create lap
            Lap lap;
            lap.startIndex = startIdx;
            lap.endIndex = endIdx;
            lap.distance = courseData.trackPoints[endIdx].distance - courseData.trackPoints[startIdx].distance;
            lap.startTime = courseData.trackPoints[startIdx].timestamp.value();
            lap.endTime = courseData.trackPoints[endIdx].timestamp.value();
            lap.totalAscent = courseData.trackPoints[endIdx].totalAscent - courseData.trackPoints[startIdx].totalAscent;
            lap.totalDescent = courseData.trackPoints[endIdx].totalDescent - courseData.trackPoints[startIdx].totalDescent;
            courseData.laps.push_back(lap);

            lapCount++;
            startIdx = endIdx + 1;
        }

        // Final lap (remaining distance)
        if (startIdx < static_cast<int>(courseData.trackPoints.size())) {
            Lap lap;
            lap.startIndex = startIdx;
            lap.endIndex = courseData.trackPoints.size() - 1;
            lap.distance = courseData.trackPoints.back().distance - courseData.trackPoints[startIdx].distance;
            lap.startTime = courseData.trackPoints[startIdx].timestamp.value();
            lap.endTime = courseData.trackPoints.back().timestamp.value();
            lap.totalAscent = courseData.trackPoints.back().totalAscent - courseData.trackPoints[startIdx].totalAscent;
            lap.totalDescent = courseData.trackPoints.back().totalDescent - courseData.trackPoints[startIdx].totalDescent;
            courseData.laps.push_back(lap);
            lapCount++;
        }

        std::cout << "CourseCalculator: Generated " << lapCount << " laps" << std::endl;
    }
}

void CourseCalculator::assignWaypointsToTrackPoints(CourseData& courseData) {
    for (Waypoint& waypoint : courseData.waypoints) {
        // Find closest track point
        int closestIdx = findClosestTrackPoint(waypoint, courseData.trackPoints);

        // Determine insertion point (between which two points)
        int insertAfterIdx = determineInsertionPoint(waypoint, closestIdx, courseData.trackPoints);

        waypoint.insertAfterIndex = insertAfterIdx;
        waypoint.distanceAtPoint = courseData.trackPoints[insertAfterIdx].distance;

        // Assign default name if not provided
        if (waypoint.name.empty()) {
            waypoint.name = getDefaultWaypointName(waypoint.locusAction);
        }
    }

    std::cout << "CourseCalculator: Assigned " << courseData.waypoints.size()
              << " waypoints to track points" << std::endl;
}

void CourseCalculator::getSportValues(ActivityType activityType, uint8_t& sport, uint8_t& subSport) {
    switch (activityType) {
        case ActivityType::HIKING:
            sport = FIT_SPORT_HIKING;
            subSport = FIT_SUB_SPORT_GENERIC;
            break;
        case ActivityType::WALKING:
            sport = FIT_SPORT_WALKING;
            subSport = FIT_SUB_SPORT_GENERIC;
            break;
        case ActivityType::RUNNING:
            sport = FIT_SPORT_RUNNING;
            subSport = FIT_SUB_SPORT_GENERIC;
            break;
        case ActivityType::CYCLING:
            sport = FIT_SPORT_CYCLING;
            subSport = FIT_SUB_SPORT_GENERIC;
            break;
        case ActivityType::NO_ACTIVITY:
        default:
            sport = FIT_SPORT_GENERIC;
            subSport = FIT_SUB_SPORT_GENERIC;
            break;
    }
}

double CourseCalculator::getDefaultSpeed(ActivityType activityType) {
    switch (activityType) {
        case ActivityType::WALKING:
            return 6.0;  // km/h
        case ActivityType::HIKING:
            return 5.0;
        case ActivityType::RUNNING:
            return 9.0;
        case ActivityType::CYCLING:
            return 20.0;
        case ActivityType::NO_ACTIVITY:
        default:
            return 5.0;  // Default to hiking speed
    }
}

uint8_t CourseCalculator::mapWaypointToCoursePointType(const std::string& locusAction) {
    if (locusAction == "left") return FIT_COURSE_POINT_LEFT;
    if (locusAction == "left_sharp") return FIT_COURSE_POINT_SHARP_LEFT;
    if (locusAction == "left_slight") return FIT_COURSE_POINT_SLIGHT_LEFT;
    if (locusAction == "obstacle") return FIT_COURSE_POINT_OBSTACLE;
    if (locusAction == "overlook") return FIT_COURSE_POINT_OVERLOOK;
    if (locusAction == "pass_place") return FIT_COURSE_POINT_CHECKPOINT;
    if (locusAction == "rest") return FIT_COURSE_POINT_REST_AREA;
    if (locusAction == "right") return FIT_COURSE_POINT_RIGHT;
    if (locusAction == "right_sharp") return FIT_COURSE_POINT_SHARP_RIGHT;
    if (locusAction == "right_slight") return FIT_COURSE_POINT_SLIGHT_RIGHT;
    if (locusAction == "straight") return FIT_COURSE_POINT_STRAIGHT;
    if (locusAction == "shelter") return FIT_COURSE_POINT_SHELTER;
    if (locusAction == "water") return FIT_COURSE_POINT_WATER;

    return FIT_COURSE_POINT_GENERIC;
}

std::string CourseCalculator::getDefaultWaypointName(const std::string& locusAction) {
    // Directional waypoints get "Turn" name
    if (locusAction.find("left") != std::string::npos) return "Turn left";
    if (locusAction.find("right") != std::string::npos) return "Turn right";
    if (locusAction.find("straight") != std::string::npos) return "Go straight";
    if (locusAction == "obstacle") return "Obstacle";
    if (locusAction == "overlook") return "Overlook";
    if (locusAction == "pass_place") return "Checkpoint";
    if (locusAction == "rest") return "Rest Area";
    if (locusAction == "shelter") return "Shelter";
    if (locusAction == "water") return "Water";

    // Others get "Generic Point"
    return "Generic Point";
}

int CourseCalculator::findClosestTrackPoint(const Waypoint& waypoint,
                                            const std::vector<TrackPoint>& trackPoints) {
    int closestIdx = 0;
    double minDistance = std::numeric_limits<double>::max();

    for (size_t i = 0; i < trackPoints.size(); ++i) {
        double distance = coordinates::haversine_degrees(
            waypoint.latitude, waypoint.longitude,
            trackPoints[i].latitude, trackPoints[i].longitude
        );

        if (distance < minDistance) {
            minDistance = distance;
            closestIdx = i;
        }
    }

    return closestIdx;
}

int CourseCalculator::determineInsertionPoint(const Waypoint& waypoint, int closestIdx,
                                              const std::vector<TrackPoint>& trackPoints) {
    // Edge cases
    if (closestIdx == 0) {
        return 0;  // Insert after first point
    }
    if (closestIdx == static_cast<int>(trackPoints.size()) - 1) {
        return closestIdx - 1;  // Insert before last point
    }

    // Check if waypoint is between [previous, closest] or [closest, next]
    const TrackPoint& prevPoint = trackPoints[closestIdx - 1];
    const TrackPoint& closestPoint = trackPoints[closestIdx];
    const TrackPoint& nextPoint = trackPoints[closestIdx + 1];

    // Calculate distances from waypoint to each segment midpoint
    double prevMidLat = (prevPoint.latitude + closestPoint.latitude) / 2.0;
    double prevMidLon = (prevPoint.longitude + closestPoint.longitude) / 2.0;
    double distToPrevSegment = coordinates::haversine_degrees(
        waypoint.latitude, waypoint.longitude, prevMidLat, prevMidLon
    );

    double nextMidLat = (closestPoint.latitude + nextPoint.latitude) / 2.0;
    double nextMidLon = (closestPoint.longitude + nextPoint.longitude) / 2.0;
    double distToNextSegment = coordinates::haversine_degrees(
        waypoint.latitude, waypoint.longitude, nextMidLat, nextMidLon
    );

    // Waypoint is closer to previous segment - insert after previous point
    if (distToPrevSegment < distToNextSegment) {
        return closestIdx - 1;
    } else {
        // Waypoint is closer to next segment - insert after closest point
        return closestIdx;
    }
}

} // namespace darauble
