#include "site/RoadCheck.h"
#include <algorithm>
#include <cmath>

namespace selene {

    SegmentCheck checkRoadSegment(const BSplineSurface& S, glm::dvec2 uvA, glm::dvec2 uvB,
                              double limitDeg, double vehicleMaxDeg, double unitScale,
                              double sampleSpacingM) {    SegmentCheck r;
        const double tanMax = std::tan(glm::radians(limitDeg));

        auto pointM = [&](glm::dvec2 uv) {
            return S.eval(std::clamp(uv.x, 0.0, 1.0), std::clamp(uv.y, 0.0,1.0)) / unitScale;
        };

        const glm::dvec3 a = pointM(uvA);
        const glm::dvec3 b = pointM(uvB);

        // Sample finer than the finest control spacing so narrow cliffs arent skipped
        const double straight = glm::length(glm::dvec2(b - a));
        const int n = std::clamp(int(std::ceil(straight / sampleSpacingM)), 8, 2000);

        glm::dvec3 prev = a;
        for (int i = 1; i <= n; ++i) {
            const glm::dvec3 p = pointM(glm::mix(uvA, uvB, double(i) / n));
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
        }

            r.riseM = b.z - a.z;
            r.avgGradeDeg = glm::degrees(std::atan2(std::abs(r.riseM), std::max(r.lengthM, 1e-6)));
            r.minRouteM = std::abs(r.riseM) / tanMax;

            if (r.maxGradeDeg <= limitDeg)
                r.level = SegmentCheck::Ok;          // within the design grade
            else if (r.maxGradeDeg > vehicleMaxDeg)
                r.level = SegmentCheck::Extreme;     // steeper than the LTV can climb
            else
                r.level = SegmentCheck::Steep;       // drivable, but over the design grade
            return r;
    }
}   // namepace selene