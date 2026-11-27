#include "site/Site.h"
#include "spline/Refinement.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace selene {

namespace {
constexpr double kPi = 3.14159265358979323846;
double deg(double rad) { return rad * 180.0 / kPi; }
glm::dvec2 clampUv(glm::dvec2 uv) { return glm::clamp(uv, glm::dvec2(0.0), glm::dvec2(1.0)); }

// Height gradient (dz/dx, dz/dy) of a height-field surface, from its normal.
glm::dvec2 gradientAt(const SurfaceSample& ss) {
    const glm::dvec3 n = ss.normal();
    const double nz = std::max(std::abs(n.z), 1e-9);
    return glm::dvec2(-n.x, -n.y) / nz;
}
} // namespace

void Road::rebuild(const TerrainFrame& f) {
    curve = BSplineCurve{};
    if (points.size() < 2) return;
    // Drop consecutive duplicates (double clicks) so the interpolation stays well posed.
    std::vector<glm::dvec2> pts;
    for (const auto& p : points)
        if (pts.empty() || glm::length(f.toMetres(p - pts.back())) > 1e-3) pts.push_back(p);
    if (pts.size() < 2) return;
    curve = interpolateCurve(pts, f.metric(), 3);
}

double slopeDegAt(const BSplineSurface& s, const glm::dvec2& uv) {
    const glm::dvec2 c = clampUv(uv);
    const glm::dvec3 n = s.evalWithDerivatives(c.x, c.y).normal();
    return deg(std::acos(std::clamp(std::abs(n.z), 0.0, 1.0)));
}

std::vector<RoadSample> sampleRoad(const Road& road, const BSplineSurface& s, const TerrainFrame& f, double stepM) {
    std::vector<RoadSample> out;
    if (!road.valid()) return out;
    // Length estimate from a dense polyline in metres, then (roughly) uniform steps in t.
    double len = 0.0;
    glm::dvec2 prev = glm::dvec2(road.curve.evalDeBoor(0.0));
    for (int k = 1; k <= 256; ++k) {
        const glm::dvec2 c = glm::dvec2(road.curve.evalDeBoor(k / 256.0));
        len += glm::length(f.toMetres(c - prev));
        prev = c;
    }
    const int n = std::max(2, int(std::ceil(len / std::max(stepM, 1e-3))) + 1);
    out.reserve(n);
    double sAcc = 0.0;
    for (int k = 0; k < n; ++k) {
        const double t = double(k) / (n - 1);
        RoadSample rs;
        rs.uv = clampUv(glm::dvec2(road.curve.evalDeBoor(t)));
        const glm::dvec2 dc = glm::dvec2(road.curve.derivative(t));
        const SurfaceSample ss = s.evalWithDerivatives(rs.uv.x, rs.uv.y);
        rs.pos = ss.pos;
        const glm::dvec3 d = ss.du * dc.x + ss.dv * dc.y;        // d/dt S(c(t))
        const glm::dvec2 dxy(d.x, d.y);
        rs.dir = glm::length(dxy) > 0.0 ? glm::normalize(dxy) : glm::dvec2(1, 0);
        const glm::dvec2 g = gradientAt(ss);
        rs.gradeDeg = deg(std::atan(glm::dot(g, rs.dir)));
        rs.crossDeg = deg(std::atan(glm::dot(g, glm::dvec2(-rs.dir.y, rs.dir.x))));
        if (k > 0) sAcc += glm::length(f.toMetres(rs.uv - out.back().uv));
        rs.s = sAcc;
        out.push_back(rs);
    }
    return out;
}

Plane fitPlaneInDisk(const BSplineSurface& s, const TerrainFrame& f, const glm::dvec2& uv, double radiusM, bool horizontal) {
    // Least squares on samples of a polar grid inside the disk.
    double sxx = 0, sxy = 0, syy = 0, sx = 0, sy = 0, sz = 0, sxz = 0, syz = 0, n = 0;
    const glm::dvec2 c = f.worldFromUv(uv);
    const int rings = 8, spokes = 24;
    for (int r = 0; r <= rings; ++r) {
        const double rr = radiusM * double(r) / rings;
        const int ns = r == 0 ? 1 : spokes;
        for (int a = 0; a < ns; ++a) {
            const double th = 2 * kPi * a / ns;
            const glm::dvec2 m = f.toMetres(uv) + rr * glm::dvec2(std::cos(th), std::sin(th));
            const glm::dvec2 q = clampUv(m / f.metric());
            const glm::dvec3 p = s.eval(q.x, q.y);
            const double x = p.x - c.x, y = p.y - c.y;
            sxx += x * x; sxy += x * y; syy += y * y; sx += x; sy += y; sz += p.z; sxz += x * p.z; syz += y * p.z; n += 1;
        }
    }
    Plane pl;
    if (horizontal) { pl.c = sz / n; }
    else {
        std::vector<double> A = {sxx, sxy, sx, sxy, syy, sy, sx, sy, n}, b = {sxz, syz, sz};
        if (solveDense(A, 3, b, 1)) { pl.a = b[0]; pl.b = b[1]; pl.c = b[2]; }
        else pl.c = sz / n;
    }
    // Express relative to world origin instead of the disk centre.
    pl.c -= pl.a * c.x + pl.b * c.y;
    return pl;
}

const char* violationLabel(ViolationKind k) {
    switch (k) {
    case ViolationKind::RoadGrade: return "Road too steep";
    case ViolationKind::RoadKeepOut: return "Road in keep-out zone";
    case ViolationKind::StructureSlope: return "Structure on steep ground";
    case ViolationKind::StructureKeepOut: return "Structure in keep-out zone";
    case ViolationKind::StructureOnRoad: return "Structure on a road";
    case ViolationKind::PadSlope: return "Pad not level";
    case ViolationKind::PadOverlap: return "Pad inside another pad's keep-out";
    }
    return "?";
}

SiteReport checkSite(const Site& site, const BSplineSurface& s, const TerrainFrame& f, const SiteRules& rules) {
    SiteReport R;
    const size_t nr = site.roads.size(), np = site.pads.size(), ns = site.structures.size();
    R.roadSamples.resize(nr); R.roadSampleBad.resize(nr); R.roadLengthM.assign(nr, 0); R.roadMaxGradeDeg.assign(nr, 0);
    R.structureBad.assign(ns, 0); R.structureSlopeDeg.assign(ns, 0);
    R.padBad.assign(np, 0); R.keepOutBreached.assign(np, 0); R.padSlopeDeg.assign(np, 0);
    char buf[256];
    auto dist = [&](const glm::dvec2& a, const glm::dvec2& b) { return glm::length(f.toMetres(a - b)); };

    // Pads: slope over the pad and spacing between pads.
    for (size_t i = 0; i < np; ++i) {
        const Pad& p = site.pads[i];
        double worst = 0.0;
        for (int r = 0; r <= 4; ++r)
            for (int a = 0; a < (r ? 12 : 1); ++a) {
                const double rr = p.radiusM * 0.9 * r / 4.0, th = 2 * kPi * a / 12.0;
                const glm::dvec2 q = p.uv + rr * glm::dvec2(std::cos(th), std::sin(th)) / f.metric();
                worst = std::max(worst, slopeDegAt(s, q));
            }
        R.padSlopeDeg[i] = worst;
        if (worst > rules.maxPadSlopeDeg) {
            R.padBad[i] = 1;
            std::snprintf(buf, sizeof buf, "Pad %zu: slope up to %.1f deg (limit %.1f)", i + 1, worst, rules.maxPadSlopeDeg);
            R.violations.push_back({ViolationKind::PadSlope, int(i), p.uv, buf});
        }
        for (size_t j = 0; j < np; ++j) {
            if (i == j) continue;
            const Pad& q = site.pads[j];
            if (dist(p.uv, q.uv) < q.outerRadiusM() + p.radiusM) {
                R.padBad[i] = 1; R.keepOutBreached[j] = 1;
                std::snprintf(buf, sizeof buf, "Pad %zu is inside the keep-out zone of pad %zu", i + 1, j + 1);
                R.violations.push_back({ViolationKind::PadOverlap, int(i), p.uv, buf});
            }
        }
    }

    // Roads: grade along the road, and keep-out zones (a road may end on a pad it serves).
    for (size_t r = 0; r < nr; ++r) {
        const Road& road = site.roads[r];
        auto& smp = R.roadSamples[r];
        smp = sampleRoad(road, s, f, 10.0);
        auto& bad = R.roadSampleBad[r];
        bad.assign(smp.size(), 0);
        if (smp.empty()) continue;
        R.roadLengthM[r] = smp.back().s;
        double maxG = 0.0; int steep = 0; glm::dvec2 steepAt{0};
        for (size_t k = 0; k < smp.size(); ++k) {
            const double g = std::abs(smp[k].gradeDeg);
            if (g > maxG) { maxG = g; steepAt = smp[k].uv; }
            if (g > rules.maxRoadGradeDeg) { bad[k] = 1; ++steep; }
        }
        R.roadMaxGradeDeg[r] = maxG;
        if (steep > 0) {
            std::snprintf(buf, sizeof buf, "Road %zu: %.0f m steeper than %.0f deg (max %.1f deg)",
                          r + 1, steep * 10.0, rules.maxRoadGradeDeg, maxG);
            R.violations.push_back({ViolationKind::RoadGrade, int(r), steepAt, buf});
        }
        for (size_t i = 0; i < np; ++i) {
            const Pad& p = site.pads[i];
            const double reachPad = p.radiusM + road.widthM;   // a road ending on (or at the edge of) a pad serves it
            const bool serves = dist(smp.front().uv, p.uv) <= reachPad || dist(smp.back().uv, p.uv) <= reachPad;
            if (serves) continue;
            bool hit = false; glm::dvec2 at{0};
            for (size_t k = 0; k < smp.size(); ++k)
                if (dist(smp[k].uv, p.uv) < p.outerRadiusM() + 0.5 * road.widthM) { bad[k] = 1; if (!hit) at = smp[k].uv; hit = true; }
            if (hit) {
                R.keepOutBreached[i] = 1;
                std::snprintf(buf, sizeof buf, "Road %zu crosses the keep-out zone of pad %zu", r + 1, i + 1);
                R.violations.push_back({ViolationKind::RoadKeepOut, int(r), at, buf});
            }
        }
    }

    // Structures: slope from the normal, keep-out zones, and roads.
    for (size_t k = 0; k < ns; ++k) {
        const Structure& st = site.structures[k];
        const double slope = slopeDegAt(s, st.uv);
        R.structureSlopeDeg[k] = slope;
        const double limit = st.kind == StructureKind::Habitat ? rules.maxHabitatSlopeDeg : rules.maxSolarSlopeDeg;
        if (slope > limit) {
            R.structureBad[k] = 1;
            std::snprintf(buf, sizeof buf, "%s %zu: slope %.1f deg (limit %.0f)", st.name(), k + 1, slope, limit);
            R.violations.push_back({ViolationKind::StructureSlope, int(k), st.uv, buf});
        }
        for (size_t i = 0; i < np; ++i)
            if (dist(st.uv, site.pads[i].uv) < site.pads[i].outerRadiusM() + st.footprintM()) {
                R.structureBad[k] = 1; R.keepOutBreached[i] = 1;
                std::snprintf(buf, sizeof buf, "%s %zu is inside the keep-out zone of pad %zu", st.name(), k + 1, i + 1);
                R.violations.push_back({ViolationKind::StructureKeepOut, int(k), st.uv, buf});
            }
        for (size_t r = 0; r < nr; ++r) {
            const double reach = 0.5 * site.roads[r].widthM + st.footprintM();
            for (const auto& smp : R.roadSamples[r])
                if (dist(st.uv, smp.uv) < reach) {
                    R.structureBad[k] = 1;
                    std::snprintf(buf, sizeof buf, "%s %zu stands on road %zu", st.name(), k + 1, r + 1);
                    R.violations.push_back({ViolationKind::StructureOnRoad, int(k), st.uv, buf});
                    break;
                }
        }
    }
    return R;
}

void Site::save(const std::string& path) const {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot write " + path);
    out.precision(10);
    out << "# Selene site plan v1 (positions are surface (u, v) parameters)\n";
    for (const auto& r : roads) {
        out << "road " << r.widthM << ' ' << int(r.graded) << ' ' << r.points.size();
        for (const auto& p : r.points) out << ' ' << p.x << ' ' << p.y;
        out << '\n';
    }
    for (const auto& p : pads)
        out << "pad " << p.uv.x << ' ' << p.uv.y << ' ' << p.radiusM << ' ' << p.keepOutM << ' ' << int(p.levelPad) << '\n';
    for (const auto& s : structures)
        out << "structure " << int(s.kind) << ' ' << s.uv.x << ' ' << s.uv.y << ' ' << s.headingDeg << '\n';
}

Site Site::load(const std::string& path, const TerrainFrame& f) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    Site site;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string kind;
        ss >> kind;
        if (kind == "road") {
            Road r; int graded = 0; size_t n = 0;
            ss >> r.widthM >> graded >> n;
            r.graded = graded != 0;
            for (size_t k = 0; k < n; ++k) { glm::dvec2 p; ss >> p.x >> p.y; r.points.push_back(p); }
            if (!ss) throw std::runtime_error("bad road line in " + path);
            r.rebuild(f);
            site.roads.push_back(r);
        } else if (kind == "pad") {
            Pad p; int lvl = 1;
            ss >> p.uv.x >> p.uv.y >> p.radiusM >> p.keepOutM >> lvl;
            p.levelPad = lvl != 0;
            if (!ss) throw std::runtime_error("bad pad line in " + path);
            site.pads.push_back(p);
        } else if (kind == "structure") {
            Structure s; int k = 0;
            ss >> k >> s.uv.x >> s.uv.y >> s.headingDeg;
            s.kind = StructureKind(std::clamp(k, 0, 1));
            if (!ss) throw std::runtime_error("bad structure line in " + path);
            site.structures.push_back(s);
        }
    }
    return site;
}

} // namespace selene
