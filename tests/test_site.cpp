// Headless tests for Tier 1 multiresolution editing and Tier 2 site modeling.
// Run: selene_site_tests (or ctest).
#include "site/RoadCheck.h"
#include "site/Site.h"
#include "site/TerrainEdit.h"
#include "spline/Multires.h"
#include "spline/Refinement.h"
#include "terrain/HeightGrid.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>

using namespace selene;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) ++g_pass; else { ++g_fail; std::printf("FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// A bumpy test terrain: a 12 x 12 km grid at 40 m with a crater and some hills (heights in metres).
static HeightGrid makeTerrain(int n = 301, double spacing = 40.0) {
    HeightGrid g;
    g.width = g.height = n; g.spacing = spacing;
    g.z.resize(size_t(n) * n);
    const double half = 0.5 * spacing * (n - 1);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const double X = x * spacing - half, Y = y * spacing - half;
            const double r = std::hypot(X + 1500, Y - 800) / 3000.0;
            double z = r < 1 ? -800 * (1 - r * r) : 120 * std::exp(-(r - 1) / 0.4);
            z += 200 * std::sin(X / 1700.0) * std::cos(Y / 2300.0) + 40 * std::sin(X / 300.0 + Y / 450.0);
            g.z[size_t(y) * n + x] = float(z);
        }
    return g;
}

static void testKnotRefinementExact() {
    // Refining a random cubic curve must not change it.
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> d(-1, 1);
    BSplineCurve c;
    c.degree = 3;
    for (int i = 0; i < 9; ++i) c.ctrl.push_back({i + 0.3 * d(rng), d(rng), d(rng)});
    c.knots = clampedUniformKnots(9, 3);
    BSplineCurve f;
    f.degree = 3;
    refineKnotVector(3, c.knots, c.ctrl, spanMidpoints(c.knots), f.knots, f.ctrl);
    CHECK(f.ctrl.size() == size_t(refinedCount(9, 3)), "refined count %zu", f.ctrl.size());
    const auto Uf = clampedUniformKnots(int(f.ctrl.size()), 3);
    double kdiff = 0;
    for (size_t i = 0; i < Uf.size(); ++i) kdiff = std::max(kdiff, std::abs(Uf[i] - f.knots[i]));
    CHECK(kdiff < 1e-14, "refined knots are the uniform fine knots (%g)", kdiff);
    double worst = 0;
    for (int s = 0; s <= 500; ++s) worst = std::max(worst, glm::length(c.evalDeBoor(s / 500.0) - f.evalDeBoor(s / 500.0)));
    CHECK(worst < 1e-12, "knot refinement keeps the curve (%g)", worst);

    // Single knot insertion at an arbitrary place, too.
    BSplineCurve g;
    g.degree = 3;
    refineKnotVector(3, c.knots, c.ctrl, {0.4137}, g.knots, g.ctrl);
    worst = 0;
    for (int s = 0; s <= 500; ++s) worst = std::max(worst, glm::length(c.evalDeBoor(s / 500.0) - g.evalDeBoor(s / 500.0)));
    CHECK(g.ctrl.size() == 10 && worst < 1e-12, "single knot insertion (%g)", worst);

    // The refinement matrix applied to x = Greville must give the fine Greville abscissae (linear precision).
    const RefinementMatrix R = midpointRefinementMatrix(9, 3);
    const auto gc = grevilleAbscissae(c.knots, 9, 3), gf = grevilleAbscissae(Uf, R.rows, 3);
    double gerr = 0;
    for (int r = 0; r < R.rows; ++r) {
        double s = 0;
        for (int k = 0; k < R.cols; ++k) s += R(r, k) * gc[k];
        gerr = std::max(gerr, std::abs(s - gf[r]));
    }
    CHECK(gerr < 1e-13, "refinement preserves Greville placement (%g)", gerr);
}

static void testInterpolation() {
    const std::vector<glm::dvec2> pts = {{0.1, 0.1}, {0.3, 0.25}, {0.45, 0.2}, {0.7, 0.6}, {0.8, 0.9}};
    const BSplineCurve c = interpolateCurve(pts, {12000, 8000});
    // Recompute the chord-length parameters and check the curve passes through each point.
    std::vector<double> t(pts.size(), 0.0);
    double total = 0;
    for (size_t k = 1; k < pts.size(); ++k) total += glm::length((pts[k] - pts[k - 1]) * glm::dvec2(12000, 8000));
    for (size_t k = 1; k < pts.size(); ++k) t[k] = t[k - 1] + glm::length((pts[k] - pts[k - 1]) * glm::dvec2(12000, 8000)) / total;
    double worst = 0;
    for (size_t k = 0; k < pts.size(); ++k) worst = std::max(worst, glm::length(glm::dvec2(c.evalDeBoor(t[k])) - pts[k]));
    CHECK(worst < 1e-12, "interpolating curve passes through the clicks (%g)", worst);
    const BSplineCurve line = interpolateCurve({{0.2, 0.2}, {0.6, 0.4}}, {1000, 1000});
    CHECK(line.degree == 1 && glm::length(glm::dvec2(line.evalDeBoor(0.5)) - glm::dvec2(0.4, 0.3)) < 1e-12, "two points -> segment");
}

static void testCatmullRom() {
    const glm::dvec2 M(30000, 30000);
    // A tight cluster followed by one long jump, like a hairpin and then a long straight run.
    const std::vector<glm::dvec2> pts = {{0.40, 0.50}, {0.42, 0.52}, {0.43, 0.50}, {0.42, 0.49}, {0.44, 0.48}, {0.70, 0.60}};
    const BSplineCurve c = catmullRomCurve(pts, M);
    // Passes through every point: point i sits at the knot t_i (the 3-fold interior knots).
    double worst = glm::length(glm::dvec2(c.evalDeBoor(0.0)) - pts[0]);
    for (size_t i = 1; i + 1 < pts.size(); ++i)
        worst = std::max(worst, glm::length(glm::dvec2(c.evalDeBoor(c.knots[3 * i + 1])) - pts[i]));
    worst = std::max(worst, glm::length(glm::dvec2(c.evalDeBoor(1.0)) - pts.back()));
    CHECK(worst < 1e-12, "Catmull-Rom road passes through the clicks (%g)", worst);

    // The last piece must stay close to its chord; global interpolation swings far out.
    auto bulgeM = [&](const BSplineCurve& cv, double t0) {
        const glm::dvec2 a = pts[4] * M, b = pts[5] * M, d = glm::normalize(b - a);
        double w = 0;
        for (int k = 0; k <= 200; ++k) {
            const glm::dvec2 p = glm::dvec2(cv.evalDeBoor(t0 + (1.0 - t0) * k / 200.0)) * M - a;
            w = std::max(w, std::abs(p.x * d.y - p.y * d.x));
        }
        return w;
    };
    const double local = bulgeM(c, c.knots[3 * 4 + 1]);
    const BSplineCurve g = interpolateCurve(pts, M);
    double total = 0, t4 = 0;
    for (size_t k = 1; k < pts.size(); ++k) total += glm::length((pts[k] - pts[k - 1]) * M);
    for (size_t k = 1; k <= 4; ++k) t4 += glm::length((pts[k] - pts[k - 1]) * M) / total;
    const double global = bulgeM(g, t4);
    std::printf("    last-piece bulge: Catmull-Rom %.0f m, global interpolation %.0f m (piece %.0f m long)\n",
                local, global, glm::length((pts[5] - pts[4]) * M));
    CHECK(local < 0.1 * glm::length((pts[5] - pts[4]) * M), "Catmull-Rom stays near the chord (%.0f m)", local);
    CHECK(local < global, "Catmull-Rom bulges less than global interpolation");

    // Two points give a straight segment.
    const BSplineCurve line = catmullRomCurve({{0.2, 0.2}, {0.6, 0.4}}, {1000, 1000});
    CHECK(glm::length(glm::dvec2(line.evalDeBoor(0.37)) - glm::dvec2(0.2 + 0.4 * 0.37, 0.2 + 0.2 * 0.37)) < 1e-12, "two points -> straight segment");
}

static void testMultiresBuild() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    FitStats st;
    ms.build(g, 6, 6, 5, 1e-3, &st);   // 6, 9, 15, 27, 51
    CHECK(ms.numLevels() == 5 && ms.level(4).nu == 51, "level counts %d", ms.level(4).nu);
    // The composed finest level must equal a direct fit with the same number of control points.
    const BSplineSurface direct = fitHeightGrid(g, {51, 51, 1e-3});
    double worst = 0;
    for (int j = 0; j < 51; ++j) for (int i = 0; i < 51; ++i)
        worst = std::max(worst, std::abs(direct.ctrl(i, j).z - ms.level(4).composed[size_t(j) * 51 + i]));
    CHECK(worst < 1e-9, "composed hierarchy reproduces the finest fit (%g km)", worst);
    // Coarse levels approximate the data less well (the hierarchy really is multi-resolution).
    double coarseErr = 0, fineErr = 0;
    const BSplineSurface s0 = ms.surface(0), s4 = ms.surface(4);
    for (int y = 0; y < g.height; y += 7) for (int x = 0; x < g.width; x += 7) {
        const double u = x / double(g.width - 1), v = y / double(g.height - 1);
        coarseErr += std::abs(s0.eval(u, v).z * 1000 - g.at(x, y));
        fineErr += std::abs(s4.eval(u, v).z * 1000 - g.at(x, y));
    }
    CHECK(fineErr < 0.25 * coarseErr, "finest level fits better than the base (%g vs %g)", fineErr, coarseErr);
    CHECK(st.rmsError < 25.0, "finest rms %g m", st.rmsError);
}

static void testDetailRidesAlong() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 5, 1e-3);
    const TerrainFrame f{ms.extentX(), ms.extentY(), 1e-3};
    const BSplineSurface before = ms.surface(ms.finest());
    // Raise a broad region at level 1; detail (finest minus a smooth version) must be preserved.
    sculpt(ms, 1, f, {0.5, 0.5}, 4000.0, 0.3);   // +300 m
    const BSplineSurface after = ms.surface(ms.finest());
    const double zc0 = before.eval(0.5, 0.5).z, zc1 = after.eval(0.5, 0.5).z;
    CHECK(std::abs((zc1 - zc0) - 0.3) < 1e-9, "coarse edit raises the point under the cursor by 300 m (%g m)", (zc1 - zc0) * 1000);
    // Local relief (height differences between nearby points) is nearly unchanged where the edit is smooth.
    double worst = 0;
    for (int k = 0; k < 50; ++k) {
        const double u = 0.45 + 0.002 * k, v = 0.5;
        const double r0 = before.eval(u + 0.004, v).z - before.eval(u, v).z;
        const double r1 = after.eval(u + 0.004, v).z - after.eval(u, v).z;
        worst = std::max(worst, std::abs(r1 - r0));
    }
    CHECK(worst < 0.004, "fine relief preserved under a coarse edit (worst change %g m over 48 m)", worst * 1000);
    // Undo by snapshot.
    MultiresSurface copy = ms;
    auto snap = ms.saveOffsets();
    sculpt(ms, 4, f, {0.3, 0.3}, 500.0, -0.1);
    ms.restoreOffsets(snap);
    CHECK(std::abs(ms.surface(4).eval(0.3, 0.3).z - copy.surface(4).eval(0.3, 0.3).z) < 1e-12, "restore offsets");
}

static void testPicking() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 4, 1e-3);
    const BSplineSurface s = ms.surface(ms.finest());
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> d(0.05, 0.95);
    double worst = 0;
    int misses = 0;
    for (int k = 0; k < 40; ++k) {
        const double u = d(rng), v = d(rng);
        const glm::dvec3 target = s.eval(u, v);
        const glm::dvec3 eye = target + glm::dvec3(3.0, -4.0, 5.0) * (0.5 + d(rng));
        double hu, hv; glm::dvec3 hit;
        if (!raycastSurface(s, eye, glm::normalize(target - eye), hu, hv, hit)) { ++misses; continue; }
        // The first hit can be a ridge in front of the target; accept only exact-surface hits and check those.
        worst = std::max(worst, std::abs(hit.z - s.eval(hu, hv).z));
        if (glm::length(hit - target) < 1e-3) worst = std::max(worst, std::abs(hu - u) + std::abs(hv - v));
    }
    CHECK(misses == 0 && worst < 1e-5, "ray-cast picking (misses %d, worst %g)", misses, worst);
    double hu, hv; glm::dvec3 hit;
    CHECK(!raycastSurface(s, {0, 0, 50}, {0, 0, 1}, hu, hv, hit), "ray pointing away misses");
}

static void testPadFlatten() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 6, 1e-3);   // finest 99 x 99: about 125 m spacing
    const TerrainFrame f{ms.extentX(), ms.extentY(), 1e-3};
    Site site;
    Pad pad;
    pad.uv = {0.78, 0.3};
    pad.radiusM = 150; pad.keepOutM = 400;
    site.pads.push_back(pad);
    SiteRules rules;
    const double before = checkSite(site, ms.surface(ms.finest()), f, rules).padSlopeDeg[0];
    const BSplineSurface s0 = ms.surface(ms.finest());
    flattenPad(ms, pad, f, 300.0);
    const BSplineSurface s1 = ms.surface(ms.finest());
    const SiteReport rep = checkSite(site, s1, f, rules);
    CHECK(before > 3.0, "pad site starts sloped (%g deg)", before);
    CHECK(rep.padSlopeDeg[0] < rules.maxPadSlopeDeg, "flattened pad is level (%g deg)", rep.padSlopeDeg[0]);
    // Far away from the pad nothing changes.
    CHECK(std::abs(s1.eval(0.2, 0.8).z - s0.eval(0.2, 0.8).z) < 1e-12, "edit is local");
    const Earthworks e = earthworks(s0, s1, f);
    CHECK(e.cutM3 + e.fillM3 > 1e4, "earthworks reported (%g cut, %g fill m^3)", e.cutM3, e.fillM3);
}

static void testRoadGradeAndChecks() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 6, 1e-3);
    const TerrainFrame f{ms.extentX(), ms.extentY(), 1e-3};
    Site site;
    Road road;
    road.points = {{0.12, 0.62}, {0.3, 0.7}, {0.5, 0.45}};   // runs over the crater rim
    road.widthM = 40;
    road.rebuild(f);
    site.roads.push_back(road);
    SiteRules rules;
    rules.maxRoadGradeDeg = 8;
    const SiteReport r0 = checkSite(site, ms.surface(ms.finest()), f, rules);
    CHECK(r0.roadLengthM[0] > 3000, "road length %g m", r0.roadLengthM[0]);
    CHECK(r0.roadMaxGradeDeg[0] > rules.maxRoadGradeDeg, "ungraded road is too steep (%g deg)", r0.roadMaxGradeDeg[0]);
    bool flagged = false;
    for (const auto& v : r0.violations) flagged |= v.kind == ViolationKind::RoadGrade;
    CHECK(flagged, "steep road flagged");

    // Grade-vs-derivative sanity: the sampled grade matches finite differences of the height.
    const auto& smp = r0.roadSamples[0];
    double worst = 0;
    for (size_t k = 5; k + 5 < smp.size(); k += 17) {
        const double dz = (smp[k + 1].pos.z - smp[k - 1].pos.z) * 1000.0, ds = smp[k + 1].s - smp[k - 1].s;
        worst = std::max(worst, std::abs(std::atan(dz / ds) * 180 / 3.14159265 - smp[k].gradeDeg));
    }
    CHECK(worst < 0.5, "road grade from surface derivatives (worst %g deg)", worst);

    // Capped grading (the default): the road is never moved more than maxCutFillM from the ground,
    // so the steep crater wall keeps its slope and stays flagged instead of becoming a wall of fill.
    {
        MultiresSurface capped = ms;
        GradeOptions gc;
        gc.maxGradeDeg = 8; gc.smoothM = 600; gc.shoulderM = 250; gc.maxCutFillM = 40;
        gradeRoad(capped, site.roads[0], f, gc);
        const BSplineSurface s0 = ms.surface(ms.finest()), s1 = capped.surface(capped.finest());
        double worstMove = 0;
        for (const auto& s : r0.roadSamples[0])
            worstMove = std::max(worstMove, std::abs(s1.eval(s.uv.x, s.uv.y).z - s0.eval(s.uv.x, s.uv.y).z) / 1e-3);
        CHECK(worstMove < 40 * 1.25 + 2, "capped grading moves the road at most ~the cap (%g m)", worstMove);
        const SiteReport rc = checkSite(site, s1, f, rules);
        bool stillFlagged = false;
        for (const auto& v : rc.violations) stillFlagged |= v.kind == ViolationKind::RoadGrade;
        CHECK(stillFlagged, "a stretch too steep to grade within the cap stays flagged");

        // Uncapped grading moves far more earth than capped grading on the same road.
        MultiresSurface open = ms;
        GradeOptions gu = gc;
        gu.maxCutFillM = 1e9;
        gradeRoad(open, site.roads[0], f, gu);
        const Earthworks ec = earthworks(s0, s1, f), eu = earthworks(s0, open.surface(open.finest()), f);
        CHECK(ec.cutM3 + ec.fillM3 < 0.5 * (eu.cutM3 + eu.fillM3), "the cap limits earthworks (%g vs %g m^3)",
              ec.cutM3 + ec.fillM3, eu.cutM3 + eu.fillM3);
    }

    // Uncapped grading still enforces the grade along the profile (and levels the cross-section).
    GradeOptions go;
    go.maxGradeDeg = 8; go.smoothM = 600; go.shoulderM = 250; go.maxCutFillM = 1e9;
    const double maxAfter = gradeRoad(ms, site.roads[0], f, go);
    const SiteReport r1 = checkSite(site, ms.surface(ms.finest()), f, rules);
    CHECK(maxAfter < r0.roadMaxGradeDeg[0] * 0.75, "uncapped grading reduces the maximum grade (%g -> %g deg)", r0.roadMaxGradeDeg[0], maxAfter);
    double cross0 = 0, cross1 = 0;
    for (const auto& s : r0.roadSamples[0]) cross0 += std::abs(s.crossDeg);
    for (const auto& s : r1.roadSamples[0]) cross1 += std::abs(s.crossDeg);
    CHECK(cross1 < 0.5 * cross0, "grading levels the cross-section (mean %g -> %g deg)",
          cross0 / r0.roadSamples[0].size(), cross1 / r1.roadSamples[0].size());
}

// A tilted plane rising at slopeDeg along x (heights in metres).
static HeightGrid makeRamp(double slopeDeg, int n = 101, double spacing = 40.0) {
    HeightGrid g;
    g.width = g.height = n; g.spacing = spacing;
    g.z.resize(size_t(n) * n);
    const double k = std::tan(slopeDeg * 3.14159265358979 / 180.0);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) g.z[size_t(y) * n + x] = float(k * x * spacing);
    return g;
}

static void testTerrainEditsRoundTrip() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 5, 1e-3);
    const TerrainFrame f{ms.extentX(), ms.extentY(), 1e-3};
    sculpt(ms, 2, f, {0.4, 0.6}, 800.0, 0.05);      // +50 m bump at a coarse level
    sculpt(ms, ms.finest(), f, {0.7, 0.3}, 200.0, -0.02);
    const std::string path = (std::filesystem::temp_directory_path() / "selene_test.terrain").string();
    saveTerrainEdits(path, {6, 5, ms.saveOffsets()});

    MultiresSurface fresh;
    fresh.build(g, 6, 6, 5, 1e-3);
    TerrainEdits te;
    CHECK(loadTerrainEdits(path, te), "terrain edits load");
    CHECK(te.baseCtrl == 6 && te.numLevels == 5 && te.offsets.size() == 5, "terrain edits header");
    fresh.restoreOffsets(te.offsets);
    const BSplineSurface a = ms.surface(ms.finest()), b = fresh.surface(fresh.finest());
    double worst = 0;
    for (int j = 0; j <= 50; ++j)
        for (int i = 0; i <= 50; ++i) worst = std::max(worst, std::abs(a.eval(i / 50.0, j / 50.0).z - b.eval(i / 50.0, j / 50.0).z));
    CHECK(worst < 1e-12, "sculpted terrain restored exactly (%g)", worst);
    CHECK(!loadTerrainEdits(path + ".missing", te), "missing terrain file is reported");
    std::filesystem::remove(path);
}

static void testRoadSegmentCheck() {
    struct Case { double slope; SegmentCheck::Level want; const char* name; };
    const Case cases[] = {{0.0, SegmentCheck::Ok, "flat"}, {10.0, SegmentCheck::Ok, "10 deg"},
                          {17.0, SegmentCheck::Steep, "17 deg"}, {25.0, SegmentCheck::Extreme, "25 deg"}};
    for (const auto& c : cases) {
        MultiresSurface ms;
        ms.build(makeRamp(c.slope), 8, 8, 3, 1e-3);
        const BSplineSurface s = ms.surface(ms.finest());
        // Along x (straight up the slope), away from the edges.
        const SegmentCheck r = checkRoadSegment(s, {0.2, 0.5}, {0.8, 0.5}, 15.0, 20.0, 1e-3);
        CHECK(r.level == c.want, "%s ramp: level %d (max %.2f deg)", c.name, int(r.level), r.maxGradeDeg);
        CHECK(std::abs(r.maxGradeDeg - c.slope) < 0.5, "%s ramp: max grade %.2f deg", c.name, r.maxGradeDeg);
        CHECK(std::abs(r.lengthM - 0.6 * 4000.0) < 5.0, "%s ramp: length %.1f m", c.name, r.lengthM);
        // Across the slope (along y) the grade is ~0 whatever the ramp.
        const SegmentCheck across = checkRoadSegment(s, {0.5, 0.2}, {0.5, 0.8}, 15.0, 20.0, 1e-3);
        CHECK(across.level == SegmentCheck::Ok && across.maxGradeDeg < 0.5, "%s ramp: across the slope %.2f deg", c.name, across.maxGradeDeg);
    }
    // Rim to rim over the crater: both ends at similar heights, but the walls in between are too steep.
    MultiresSurface ms;
    ms.build(makeTerrain(), 6, 6, 6, 1e-3);
    const SegmentCheck crater = checkRoadSegment(ms.surface(ms.finest()), {0.15, 0.62}, {0.6, 0.62}, 15.0, 20.0, 1e-3);
    CHECK(crater.maxGradeDeg > crater.avgGradeDeg + 5, "crossing the crater: max %.1f deg >> average %.1f deg", crater.maxGradeDeg, crater.avgGradeDeg);
}

static void testKeepOutAndPlacement() {
    const HeightGrid g = makeTerrain();
    MultiresSurface ms;
    ms.build(g, 6, 6, 4, 1e-3);
    const TerrainFrame f{ms.extentX(), ms.extentY(), 1e-3};
    const BSplineSurface s = ms.surface(ms.finest());
    Site site;
    Pad pad; pad.uv = {0.8, 0.8}; pad.radiusM = 100; pad.keepOutM = 400;
    site.pads.push_back(pad);
    // A habitat 300 m from the pad centre is inside the 500 m keep-out; one 1 km away is not.
    site.structures.push_back({StructureKind::Habitat, pad.uv + glm::dvec2(300.0 / f.exM(), 0.0), 0});
    site.structures.push_back({StructureKind::SolarArray, pad.uv - glm::dvec2(1000.0 / f.exM(), 0.0), 0});
    // A road that ends on the pad is a service road; one that passes through the zone is not.
    Road service; service.points = {pad.uv - glm::dvec2(0.15, 0.0), pad.uv}; service.rebuild(f);
    Road through; through.points = {pad.uv + glm::dvec2(-0.1, 0.03), pad.uv + glm::dvec2(0.1, 0.03)}; through.rebuild(f);
    site.roads = {service, through};
    SiteRules rules;
    rules.maxRoadGradeDeg = 90; rules.maxHabitatSlopeDeg = 90; rules.maxSolarSlopeDeg = 90;
    const SiteReport r = checkSite(site, s, f, rules);
    int keepRoad = 0, keepStruct = 0, onRoad = 0;
    for (const auto& v : r.violations) {
        if (v.kind == ViolationKind::RoadKeepOut) { ++keepRoad; CHECK(v.object == 1, "only the through road is flagged"); }
        if (v.kind == ViolationKind::StructureKeepOut) { ++keepStruct; CHECK(v.object == 0, "only the near habitat is flagged"); }
        if (v.kind == ViolationKind::StructureOnRoad) ++onRoad;
    }
    CHECK(keepRoad == 1 && keepStruct == 1, "keep-out violations road %d structure %d", keepRoad, keepStruct);
    CHECK(onRoad == 1 && r.structureBad[1], "solar array placed on the service road is flagged (%d)", onRoad);
    CHECK(r.keepOutBreached[0], "pad reports its keep-out was breached");

    // Slope rule from the normal.
    Site steep;
    steep.structures.push_back({StructureKind::Habitat, {0.5, 0.5}, 0});
    SiteRules strict; strict.maxHabitatSlopeDeg = 0.01;
    CHECK(!checkSite(steep, s, f, strict).violations.empty(), "habitat on a slope is flagged");

    // Save / load round trip.
    const std::string path = (std::filesystem::temp_directory_path() / "selene_site_test.site").string();
    site.save(path);
    const Site back = Site::load(path, f);
    CHECK(back.roads.size() == 2 && back.pads.size() == 1 && back.structures.size() == 2, "site round trip");
    CHECK(glm::length(back.structures[0].uv - site.structures[0].uv) < 1e-9 && back.roads[1].valid(), "site values round trip");
    std::filesystem::remove(path);
}

int main() {
    testKnotRefinementExact();
    testInterpolation();
    testCatmullRom();
    testMultiresBuild();
    testDetailRidesAlong();
    testPicking();
    testPadFlatten();
    testRoadGradeAndChecks();
    testRoadSegmentCheck();
    testTerrainEditsRoundTrip();
    testKeepOutAndPlacement();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
