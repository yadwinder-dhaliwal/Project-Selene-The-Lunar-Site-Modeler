#pragma once
#include <glm/glm.hpp>
#include "spline/BSplineSurface.h"

namespace selene {

struct SegmentCheck {
    enum Level { Ok, Steep, Extreme };
    double lengthM = 0;
    double riseM = 0;
    double avgGradeDeg = 0;
    double maxGradeDeg = 0;
    double steepLengthM = 0;
    double minRouteM = 0;
    Level level = Ok;
};

SegmentCheck checkRoadSegment(const BSplineSurface& S, glm::dvec2 uvA, glm::dvec2 uvB, double limitDeg, double vehicleMaxDeg, double unitScale, double sampleSpacingM = 30.0);
}