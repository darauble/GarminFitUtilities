#pragma once

#include "CourseDataModel.hpp"
#include <cmath>

namespace darauble {

class CourseCalculator {
public:
    // Calculate distances and speeds for track points
    static void calculateDistancesAndSpeeds(CourseData& courseData, const CourseOptions& options);

    // Generate laps based on options
    static void generateLaps(CourseData& courseData, const CourseOptions& options);

    // Assign waypoints to track points (determine insertion positions)
    static void assignWaypointsToTrackPoints(CourseData& courseData);

    // Map activity type to FIT sport and sub_sport values
    static void getSportValues(ActivityType activityType, uint8_t& sport, uint8_t& subSport);

    // Get default speed for activity type (in km/h)
    static double getDefaultSpeed(ActivityType activityType);

    // Map Locus waypoint action to FIT course point type
    static uint8_t mapWaypointToCoursePointType(const std::string& locusAction);

    // Get default name for waypoint based on type
    static std::string getDefaultWaypointName(const std::string& locusAction);

private:
    // Find closest track point to a waypoint
    static int findClosestTrackPoint(const Waypoint& waypoint,
                                     const std::vector<TrackPoint>& trackPoints);

    // Determine if waypoint is between [closest, next] or [previous, closest]
    static int determineInsertionPoint(const Waypoint& waypoint, int closestIdx,
                                       const std::vector<TrackPoint>& trackPoints);

    // Interpolate position at exact distance
    static TrackPoint interpolateAtDistance(const std::vector<TrackPoint>& trackPoints,
                                           double targetDistance);
};

} // namespace darauble
