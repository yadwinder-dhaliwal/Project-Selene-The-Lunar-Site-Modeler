#include "site/TerrainEdit.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <limits>

namespace selene {

bool raycastSurface(const BSplineSurface& s, const glm::dvec3& o, const glm::dvec3& d,
                    double& u, double& v, glm::dvec3& hit) {
    if (s.numU() == 0) return false;
    // Bounding box from the control points (the surface lies in their convex hull).
    glm::dvec3 lo(std::numeric_limits<double>::max()), hi(-std::numeric_limits<double>::max());
    for (const auto& p : s.controlPoints()) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
    double t0 = 0.0, t1 = std::numeric_limits<double>::max();
    for (int a = 0; a < 3; ++a) {
        if (std::abs(d[a]) < 1e-15) { if (o[a] < lo[a] || o[a] > hi[a]) return false; continue; }
        double ta = (lo[a] - o[a]) / d[a], tb = (hi[a] - o[a]) / d[a];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta); t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    const double ex = hi.x - lo.x, ey = hi.y - lo.y;
    auto above = [&](double t, double& uu, double& vv) {
        const glm::dvec3 p = o + t * d;
        uu = std::clamp((p.x - lo.x) / ex, 0.0, 1.0);
        vv = std::clamp((p.y - lo.y) / ey, 0.0, 1.0);
        return p.z - s.eval(uu, vv).z;
    };
    // March in steps of about a quarter of a control-point spacing (in x-y), then bisect.
    const double cell = std::min(ex / s.numU(), ey / s.numV()) * 0.25;
    const double horiz = std::max(std::hypot(d.x, d.y), 1e-12);
    const double dt = std::max(cell / horiz, (t1 - t0) / 20000.0);
    double ua, va, fa = above(t0, ua, va);
    if (fa < 0) { u = ua; v = va; hit = o + t0 * d; return true; }   // starts below: hit the box face
    for (double ta = t0; ta < t1; ta += dt) {
        const double tb = std::min(ta + dt, t1);
        double ub, vb;
        const double fb = above(tb, ub, vb);
        if (fb <= 0.0) {
            double lo_t = ta, hi_t = tb;
            for (int it = 0; it < 40; ++it) {
                const double m = 0.5 * (lo_t + hi_t);
                double um, vm;
                (above(m, um, vm) > 0.0 ? lo_t : hi_t) = m;
            }
            const double th = 0.5 * (lo_t + hi_t);
            above(th, u, v);
            hit = o + th * d;
            hit.z = s.eval(u, v).z;
            return true;
        }
    }
    return false;
}

double falloff(double d, double inner, double width) {
    if (d <= inner) return 1.0;
    if (width <= 0.0 || d >= inner + width) return 0.0;
    const double t = 1.0 - (d - inner) / width;
    return t * t * (3.0 - 2.0 * t);
}

void applyHeightTargets(MultiresSurface& ms, int level, const TerrainFrame& f,
                        const std::function<bool(const glm::dvec2&, double&, double&)>& target, int iterations) {
    (void)f;   // targets are given in (u, v); the frame is part of the interface for callers
    if (level < 0 || level > ms.finest()) level = ms.finest();
    const MultiresLevel& L = ms.level(level);
    struct Item { size_t idx; glm::dvec2 uv; double w, z; };
    std::vector<Item> items;
    for (int j = 0; j < L.nv; ++j)
        for (int i = 0; i < L.nu; ++i) {
            Item it{size_t(j) * L.nu + i, glm::dvec2(L.greU[i], L.greV[j]), 0.0, 0.0};
            if (target(it.uv, it.w, it.z) && it.w > 0.0) items.push_back(it);
        }
    if (items.empty()) return;
    std::vector<double> step(items.size());
    for (int iter = 0; iter < iterations; ++iter) {
        const BSplineSurface S = ms.surface(ms.finest());
        for (size_t k = 0; k < items.size(); ++k)
            step[k] = items[k].w * (items[k].z - S.eval(items[k].uv.x, items[k].uv.y).z);
        std::vector<double>& off = ms.offsets(level);
        for (size_t k = 0; k < items.size(); ++k) off[items[k].idx] += step[k];
        ms.recompose(level);
    }
}

void sculpt(MultiresSurface& ms, int level, const TerrainFrame& f, const glm::dvec2& uv, double radiusM, double delta) {
    level = std::clamp(level, 0, ms.finest());
    const MultiresLevel& L = ms.level(level);
    std::vector<double>& off = ms.offsets(level);
    const glm::dvec2 c = f.toMetres(uv);
    // Weights per control point, and how much the surface at uv moves per unit of control movement
    // (sum of w_ij N_i(u) N_j(v)). Dividing by it makes the point under the cursor move by delta.
    const std::vector<double> U = clampedUniformKnots(L.nu, 3), V = clampedUniformKnots(L.nv, 3);
    const double uc = std::clamp(uv.x, 0.0, 1.0), vc = std::clamp(uv.y, 0.0, 1.0);
    const int su = findSpan(L.nu - 1, 3, uc, U), sv = findSpan(L.nv - 1, 3, vc, V);
    double Nu[4], Nv[4];
    basisFuns(su, uc, 3, U, Nu);
    basisFuns(sv, vc, 3, V, Nv);
    std::vector<double> w(size_t(L.nu) * L.nv, 0.0);
    double gain = 0.0;
    for (int j = 0; j < L.nv; ++j)
        for (int i = 0; i < L.nu; ++i) {
            const double d = glm::length(f.toMetres(glm::dvec2(L.greU[i], L.greV[j])) - c);
            const double wij = falloff(d, 0.0, radiusM);
            w[size_t(j) * L.nu + i] = wij;
            if (i >= su - 3 && i <= su && j >= sv - 3 && j <= sv) gain += wij * Nu[i - su + 3] * Nv[j - sv + 3];
        }
    const double scale = delta / std::max(gain, 0.2);
    for (size_t q = 0; q < w.size(); ++q) off[q] += scale * w[q];
    ms.recompose(level);
}

double gradeRoad(MultiresSurface& ms, const Road& road, const TerrainFrame& f, const GradeOptions& opt) {
    if (!road.valid()) return 0.0;
    const BSplineSurface S0 = ms.surface(ms.finest());
    const double step = 10.0;
    std::vector<RoadSample> smp = sampleRoad(road, S0, f, step);
    const size_t n = smp.size();
    if (n < 2) return 0.0;

    // 1. Target profile: moving average of the current heights along the road...
    std::vector<double> h(n), t(n);
    for (size_t k = 0; k < n; ++k) h[k] = smp[k].pos.z;
    const int half = std::max(1, int(opt.smoothM / step / 2));
    for (size_t k = 0; k < n; ++k) {
        double sum = 0; int cnt = 0;
        for (int q = -half; q <= half; ++q) {
            const long idx = long(k) + q;
            if (idx < 0 || idx >= long(n)) continue;
            sum += h[size_t(idx)]; ++cnt;
        }
        t[k] = sum / cnt;
    }
    t.front() = h.front(); t.back() = h.back();   // keep the end points where they are
    // ...then limit the grade: alternate forward and backward passes that clamp each step.
    // If the end points are further apart in height than the limit allows, no profile can meet it;
    // relax the limit to just above the average grade instead of piling up fill.
    const double lengthW = smp.back().s * f.unitScale;
    const double needed = lengthW > 0.0 ? std::abs(t.back() - t.front()) / lengthW : 0.0;
    const double maxRise = std::max(std::tan(opt.maxGradeDeg * 3.14159265358979 / 180.0), 1.1 * needed);
    for (int pass = 0; pass < 6; ++pass) {
        for (size_t k = 1; k < n; ++k) {
            const double ds = (smp[k].s - smp[k - 1].s) * f.unitScale;
            t[k] = std::clamp(t[k], t[k - 1] - maxRise * ds, t[k - 1] + maxRise * ds);
        }
        for (size_t k = n - 1; k-- > 0;) {
            const double ds = (smp[k + 1].s - smp[k].s) * f.unitScale;
            t[k] = std::clamp(t[k], t[k + 1] - maxRise * ds, t[k + 1] + maxRise * ds);
        }
    }

    // never move the road more than maxCutFillM from the ground. Where the grade limit would
    // need more (a road straight down a crater wall), the road keeps its natural slope and the
    // constraint check flags it, instead of grading building cliffs of fill or cut.
    const double cap = std::max(0.0, opt.maxCutFillM) * f.unitScale;
    for (size_t k = 0; k < n; ++k) t[k] = std::clamp(t[k], h[k] - cap, h[k] + cap);

    // Shoulder per sample: the base width plus the run of a side slope over the height change,
    // so a 30 m fill gets a ~50 m embankment (at 30 deg) rather than a vertical step.
    const double tanSide = std::tan(std::clamp(opt.sideSlopeDeg, 5.0, 85.0) * 3.14159265358979 / 180.0);
    std::vector<double> shoulder(n);
    for (size_t k = 0; k < n; ++k) shoulder[k] = opt.shoulderM + std::abs(t[k] - h[k]) / f.unitScale / tanSide;

    // 2. Every control point near the road gets the profile height of its closest road sample.
    std::vector<glm::dvec2> sm(n);
    glm::dvec2 bmin(1e30), bmax(-1e30);
    for (size_t k = 0; k < n; ++k) { sm[k] = f.toMetres(smp[k].uv); bmin = glm::min(bmin, sm[k]); bmax = glm::max(bmax, sm[k]); }
    // A B-spline can only hold a level cross-section if the control points on both sides of the
    // road share the target, so the fully-weighted band is at least one control spacing wide.
    const int lvl = (opt.level < 0 || opt.level > ms.finest()) ? ms.finest() : opt.level;
    const double spacingM = std::max(ms.spacingX(lvl) / f.unitScale, ms.spacingY(lvl) / f.unitScale);
    const double inner = std::max(0.5 * road.widthM, 0.75 * spacingM);
    const double reach = inner + *std::max_element(shoulder.begin(), shoulder.end());

    // Bucket the road samples in a grid of reach-sized cells, so each control point only compares
    // against samples in its own and the 8 neighbouring cells instead of the whole road. Any sample
    // that can give a non-zero weight is within reach, so it is always in those 9 cells.
    const double cell = std::max(reach, 1.0);
    const int gx = int((bmax.x - bmin.x) / cell) + 1, gy = int((bmax.y - bmin.y) / cell) + 1;
    std::vector<std::vector<unsigned>> buckets(size_t(gx) * gy);
    for (size_t k = 0; k < n; ++k) {
        const int cx = std::min(gx - 1, int((sm[k].x - bmin.x) / cell));
        const int cy = std::min(gy - 1, int((sm[k].y - bmin.y) / cell));
        buckets[size_t(cy) * gx + cx].push_back(unsigned(k));
    }

    applyHeightTargets(ms, opt.level, f, [&](const glm::dvec2& uv, double& w, double& z) {
        const glm::dvec2 m = f.toMetres(uv);
        if (m.x < bmin.x - reach || m.y < bmin.y - reach || m.x > bmax.x + reach || m.y > bmax.y + reach) return false;
        const int cx = int(std::floor((m.x - bmin.x) / cell)), cy = int(std::floor((m.y - bmin.y) / cell));
        double best = 1e30; size_t bi = 0;
        for (int y = std::max(0, cy - 1); y <= std::min(gy - 1, cy + 1); ++y)
            for (int x = std::max(0, cx - 1); x <= std::min(gx - 1, cx + 1); ++x)
                for (unsigned k : buckets[size_t(y) * gx + x]) {
                    const glm::dvec2 dd = m - sm[k];
                    const double d2 = glm::dot(dd, dd);
                    if (d2 < best) { best = d2; bi = k; }
                }
        if (best >= reach * reach) return false;   // nothing within reach: weight 0
        w = falloff(std::sqrt(best), inner, shoulder[bi]);
        z = t[bi];
        return w > 0.0;
    });

    double maxG = 0.0;
    for (const auto& r : sampleRoad(road, ms.surface(ms.finest()), f, step)) maxG = std::max(maxG, std::abs(r.gradeDeg));
    return maxG;
}

Plane flattenPad(MultiresSurface& ms, const Pad& pad, const TerrainFrame& f, double falloffM, int level) {
    const BSplineSurface S0 = ms.surface(ms.finest());
    const Plane pl = fitPlaneInDisk(S0, f, pad.uv, pad.radiusM, pad.levelPad);
    const glm::dvec2 c = f.toMetres(pad.uv);
    // Fully-weighted out to one control spacing beyond the pad edge, so the surface (which only
    // approximates its control points) is level across the whole pad.
    const int lvl = (level < 0 || level > ms.finest()) ? ms.finest() : level;
    const double spacingM = std::max(ms.spacingX(lvl) / f.unitScale, ms.spacingY(lvl) / f.unitScale);
    const double inner = pad.radiusM + spacingM;
    applyHeightTargets(ms, level, f, [&](const glm::dvec2& uv, double& w, double& z) {
        const double d = glm::length(f.toMetres(uv) - c);
        w = falloff(d, inner, falloffM);
        if (w <= 0.0) return false;
        const glm::dvec2 xy = f.worldFromUv(uv);
        z = pl.at(xy.x, xy.y);
        return true;
    }, 10);
    return pl;
}

Earthworks earthworks(const BSplineSurface& before, const BSplineSurface& after, const TerrainFrame& f, int res) {
    Earthworks e;
    if (before.numU() == 0 || after.numU() == 0) return e;
    const Tessellation a = before.tessellate(res, res), b = after.tessellate(res, res);
    const double cell = (f.exM() / (res - 1)) * (f.eyM() / (res - 1));
    for (size_t k = 0; k < a.positions.size(); ++k) {
        const double dz = double(b.positions[k].z - a.positions[k].z) / f.unitScale;   // metres
        if (dz > 0) e.fillM3 += dz * cell; else e.cutM3 -= dz * cell;
    }
    return e;
}

static const char kTerrainMagic[8] = {'S', 'E', 'L', 'T', 'E', 'R', '1', '\n'};

void saveTerrainEdits(const std::string& path, const TerrainEdits& e) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + path);
    out.write(kTerrainMagic, sizeof kTerrainMagic);
    const std::int32_t head[3] = {e.baseCtrl, e.numLevels, std::int32_t(e.offsets.size())};
    out.write(reinterpret_cast<const char*>(head), sizeof head);
    for (const auto& level : e.offsets) {
        const std::uint64_t n = level.size();
        out.write(reinterpret_cast<const char*>(&n), sizeof n);
        out.write(reinterpret_cast<const char*>(level.data()), std::streamsize(n * sizeof(double)));
    }
    if (!out) throw std::runtime_error("error writing " + path);
}

bool loadTerrainEdits(const std::string& path, TerrainEdits& e) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[sizeof kTerrainMagic];
    std::int32_t head[3];
    if (!in.read(magic, sizeof magic) || !std::equal(magic, magic + sizeof magic, kTerrainMagic)) return false;
    if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[2] < 0 || head[2] > 64) return false;
    TerrainEdits t;
    t.baseCtrl = head[0]; t.numLevels = head[1];
    t.offsets.resize(size_t(head[2]));
    for (auto& level : t.offsets) {
        std::uint64_t n = 0;
        if (!in.read(reinterpret_cast<char*>(&n), sizeof n) || n > (1u << 26)) return false;
        level.resize(size_t(n));
        if (!in.read(reinterpret_cast<char*>(level.data()), std::streamsize(n * sizeof(double)))) return false;
    }
    e = std::move(t);
    return true;
}

} // namespace selene
