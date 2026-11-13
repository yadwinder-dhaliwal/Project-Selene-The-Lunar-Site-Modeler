// Headless unit tests for the B-spline core. Run: selene_tests (or ctest).
#include "spline/BSpline.h"
#include "spline/BSplineSurface.h"
#include "spline/LeastSquaresFit.h"
#include "terrain/HeightGrid.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>

using namespace selene;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) ++g_pass; else { ++g_fail; std::printf("FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static bool near(double a, double b, double tol) { return std::abs(a - b) <= tol; }

static void testKnots() {
    const auto U = clampedUniformKnots(6, 3);   // n = 5, m = 9
    CHECK(U.size() == 10, "knot count %zu", U.size());
    CHECK(U[0] == 0 && U[3] == 0 && U[6] == 1 && U[9] == 1, "clamped ends");
    CHECK(near(U[4], 1.0 / 3.0, 1e-15) && near(U[5], 2.0 / 3.0, 1e-15), "interior knots");
}

static void testBasis() {
    const int p = 3, nc = 9;
    const auto U = clampedUniformKnots(nc, p);
    double N[8], D[16];
    double worstPU = 0, worstCox = 0, worstDer = 0;
    for (int s = 0; s <= 200; ++s) {
        const double u = s / 200.0;
        const int span = findSpan(nc - 1, p, u, U);
        basisFuns(span, u, p, U, N);
        double sum = 0;
        for (int j = 0; j <= p; ++j) {
            sum += N[j];
            CHECK(N[j] >= -1e-14, "basis negative");
            worstCox = std::max(worstCox, std::abs(N[j] - basisCoxDeBoor(span - p + j, p, u, U)));
        }
        worstPU = std::max(worstPU, std::abs(sum - 1.0));
        if (u > 0.01 && u < 0.99) {   // derivative vs central difference
            dersBasisFuns(span, u, p, 1, U, D);
            const double h = 1e-6;
            for (int j = 0; j <= p; ++j) {
                const int i = span - p + j;
                const double fd = (basisCoxDeBoor(i, p, u + h, U) - basisCoxDeBoor(i, p, u - h, U)) / (2 * h);
                worstDer = std::max(worstDer, std::abs(D[(p + 1) + j] - fd));
            }
        }
    }
    CHECK(worstPU < 1e-14, "partition of unity error %g", worstPU);
    CHECK(worstCox < 1e-13, "A2.2 vs Cox-de Boor %g", worstCox);
    CHECK(worstDer < 1e-5, "derivative vs finite difference %g", worstDer);
}

static void testCurve() {
    BSplineCurve c;
    c.degree = 3;
    c.ctrl = {{0, 0, 0}, {1, 2, 0}, {3, 3, 1}, {4, 0, 2}, {6, 1, 0}, {7, 3, -1}};
    c.knots = clampedUniformKnots(int(c.ctrl.size()), 3);
    double worst = 0, worstD = 0;
    for (int s = 0; s <= 100; ++s) {
        const double u = s / 100.0;
        worst = std::max(worst, glm::length(c.evalDeBoor(u) - c.evalBasis(u)));
        if (u > 0.01 && u < 0.99) {
            const double h = 1e-6;
            const glm::dvec3 fd = (c.evalBasis(u + h) - c.evalBasis(u - h)) / (2 * h);
            worstD = std::max(worstD, glm::length(c.derivative(u) - fd));
        }
    }
    CHECK(worst < 1e-12, "de Boor vs basis sum %g", worst);
    CHECK(worstD < 1e-5, "curve derivative %g", worstD);
    CHECK(glm::length(c.evalDeBoor(0.0) - c.ctrl.front()) < 1e-14, "interpolates first point");
    CHECK(glm::length(c.evalDeBoor(1.0) - c.ctrl.back()) < 1e-14, "interpolates last point");
}

static void testGrevilleLinear() {
    const int nc = 11, p = 3;
    BSplineCurve c;
    c.knots = clampedUniformKnots(nc, p);
    const auto g = grevilleAbscissae(c.knots, nc, p);
    for (double t : g) c.ctrl.push_back({t, 0, 0});
    double worst = 0;
    for (int s = 0; s <= 100; ++s) worst = std::max(worst, std::abs(c.evalBasis(s / 100.0).x - s / 100.0));
    CHECK(worst < 1e-13, "Greville control points reproduce a line: %g", worst);
}

static void testSurface() {
    BSplineSurface S(7, 6);
    std::mt19937 rng(1);
    std::uniform_real_distribution<double> d(-1, 1);
    for (int j = 0; j < 6; ++j) for (int i = 0; i < 7; ++i) S.ctrl(i, j) = {i + 0.2 * d(rng), j + 0.2 * d(rng), d(rng)};
    const Tessellation T = S.tessellate(17, 13);
    double worstP = 0, worstN = 0, worstDu = 0;
    for (int b = 0; b < 13; ++b) for (int a = 0; a < 17; ++a) {
        const double u = a / 16.0, v = b / 12.0;
        const SurfaceSample s = S.evalWithDerivatives(u, v);
        worstP = std::max(worstP, glm::length(glm::dvec3(T.positions[b * 17 + a]) - s.pos));
        worstP = std::max(worstP, glm::length(S.eval(u, v) - s.pos));
        worstN = std::max(worstN, glm::length(glm::dvec3(T.normals[b * 17 + a]) - s.normal()));
        if (u > 0.05 && u < 0.95) {
            const double h = 1e-6;
            worstDu = std::max(worstDu, glm::length((S.eval(u + h, v) - S.eval(u - h, v)) / (2 * h) - s.du));
        }
    }
    CHECK(worstP < 1e-5, "tessellate vs eval %g", worstP);
    CHECK(worstN < 1e-5, "normals %g", worstN);
    CHECK(worstDu < 1e-5, "surface du vs finite difference %g", worstDu);
}

static void testCholesky() {
    std::vector<double> A = {4, 2, 0.6, 2, 5, 1, 0.6, 1, 3};
    const std::vector<double> A0 = A;
    double b[3] = {1, 2, 3};
    CHECK(choleskyFactor(A, 3), "SPD factorization");
    choleskySolve(A, 3, b);
    for (int i = 0; i < 3; ++i) {
        const double r = A0[i * 3] * b[0] + A0[i * 3 + 1] * b[1] + A0[i * 3 + 2] * b[2];
        CHECK(near(r, i + 1.0, 1e-12), "residual row %d", i);
    }
}

static void testFitReproducesCubic() {
    // A product of cubics lies in the bicubic spline space, so the fit must be exact.
    HeightGrid g;
    g.width = 61; g.height = 47; g.spacing = 100.0;
    g.z.resize(size_t(g.width) * g.height);
    for (int y = 0; y < g.height; ++y) for (int x = 0; x < g.width; ++x) {
        const double u = x / 60.0, v = y / 46.0;
        g.z[size_t(y) * g.width + x] = float(1000.0 * (u * u * u - 0.5 * u + 0.2) * (1.0 + v - 2.0 * v * v * v));
    }
    FitStats st;
    BSplineSurface S = fitHeightGrid(g, {8, 6, 1e-3}, &st);
    CHECK(st.rmsError < 1e-3 && st.maxError < 5e-3, "cubic reproduction rms %g max %g (m)", st.rmsError, st.maxError);
    // x, y of the control net must make S a height field over the footprint (in km, centred).
    const glm::dvec3 c0 = S.eval(0, 0), c1 = S.eval(1, 1);
    CHECK(near(c0.x, -3.0, 1e-9) && near(c1.x, 3.0, 1e-9) && near(c1.y, 2.3, 1e-9), "footprint %g %g %g", c0.x, c1.x, c1.y);
    CHECK(near(S.eval(0.3, 0.6).x, -3.0 + 0.3 * 6.0, 1e-9), "x(u) linear");
}

static void testFitConverges() {
    const std::string base = std::string(SELENE_ROOT) + "/data/synthetic_shackleton";
    if (!std::filesystem::exists(base + ".hdr")) { std::printf("skip: %s not found\n", base.c_str()); return; }
    HeightGrid g = HeightGrid::load(base);
    double prev = 1e30;
    for (int n : {8, 16, 32, 64}) {
        FitStats st;
        fitHeightGrid(g, {n, n, 1e-3}, &st);
        std::printf("  synthetic fit %3d x %-3d  rms %8.2f m   max %8.2f m   %.3f s\n", n, n, st.rmsError, st.maxError, st.seconds);
        CHECK(st.rmsError < prev, "error should drop as control points increase");
        prev = st.rmsError;
    }
}

int main() {
    testKnots();
    testBasis();
    testCurve();
    testGrevilleLinear();
    testSurface();
    testCholesky();
    testFitReproducesCubic();
    testFitConverges();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
