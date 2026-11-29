#include "RoadCheck.h"
#include "spline/BSplineSurface.h"
#include <algorithm>
#include <cmath>
#include <glm/fwd.hpp>
#include <glm/geometric.hpp>

SegmentCheck checkRoadSegment(const BSplineSurface& S, glm::dvec2 uvA, glm::dvec2 uvB, double maxGradeDeg, double sampleSpacingM) {
    SegmentCheck r;
    const double tanMax = std::tan(glm::radians(maxGradeDeg));

    const glm::dvec3 a = S.evaluate(uvA.x, uvA.y);      // meters
    const glm::dvec3 b = S.evaluate(uvB.x, uvB.y);

    // Sample finer than the finest control spacing so narrow cliffs arent skipped
    const double straight = glm::length(glm::dvec2(b - a));
    const int n = std::clamp(int(std::ceil(straight / sampleSpacingM)), 8, 2000);

    glm::dvec3 prev = a;
    for (int i = 1; i <= n; ++i) {
        const double t = double(i) / n;
        const glm::dvec2 uv = glm::mix(uvA, uvB, t);
        const glm::dvec3 p = S.evaluate(uv.x, uv.y);

        const double run = glm::length(glm::dvec2(p.x - prev.x, p.y - prev.y));
        const double rise = std::abs(p.z - prev.z);
        r.lengthM += run;
        if (run > 1e-6) {
            r.maxGradeDeg = std::max(r.maxGradeDeg, glm::degrees(std::atan2(rise, run)));
            if (rise > run * tanMax) {
                r.steepLengthM += run;
            }
            prev = p;
        }

        r.riseM = b.z - a.z;
        r.avgGradeDeg = glm::degrees(std::atan2(std::abs(r.riseM), std::max(r.lengthM, 1e-6)));
        r.minRouteM = std::abs(r.riseM) / tanMax;

        if (r.maxGradeDeg <= maxGradeDeg)
            r.level = SegmentCheck::Ok;
        else if (r.avgGradeDeg > maxGradeDeg || r.maxGradeDeg > 2.0 * maxGradeDeg)
            r.level = SegmentCheck::Extreme;
        else
            r.level = SegmentCheck::Steep;
        return r;
    }
}