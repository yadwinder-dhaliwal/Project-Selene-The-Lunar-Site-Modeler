#pragma once
// Knot insertion, knot refinement and curve interpolation.
//
// Knot refinement (The NURBS Book, Algorithm A5.4) inserts several knots at once without changing
// the curve: the new control points are fixed linear combinations of the old ones. Selene uses it
// to build the multiresolution hierarchy: halving every knot span of a clamped uniform cubic
// B-spline with n control points gives an identical curve with 2n - 3 control points.
//
// Global interpolation (Algorithm A9.1, chord-length parameters, averaged knots) turns the points
// a user clicks into a cubic B-spline curve that passes through all of them. Roads use it.

#include "spline/BSpline.h"

#include <glm/glm.hpp>
#include <vector>

namespace selene {

// Algorithm A5.4 for any value type with + and scalar * (double, glm::dvec3, ...).
// U: knots (n + p + 2 of them), P: n + 1 control values, X: knots to insert, sorted.
template <class T>
void refineKnotVector(int p, const std::vector<double>& U, const std::vector<T>& P,
                      const std::vector<double>& X, std::vector<double>& Ubar, std::vector<T>& Q);

// Knots to insert to halve every non-empty knot span (midpoints of the spans).
std::vector<double> spanMidpoints(const std::vector<double>& U);

// Dense refinement matrix R (rows = fine control points, cols = coarse), row-major, such that
// fine = R * coarse when every span of a clamped uniform knot vector with `numCoarse` control
// points is halved. The fine knot vector is clampedUniformKnots(2 * numCoarse - p, p).
struct RefinementMatrix {
    int rows = 0, cols = 0;
    std::vector<double> a;                       // rows * cols
    std::vector<int> first, last;                // non-zero column range of each row (inclusive)
    double operator()(int r, int c) const { return a[size_t(r) * cols + c]; }
};
RefinementMatrix midpointRefinementMatrix(int numCoarse, int p);
inline int refinedCount(int numCoarse, int p) { return 2 * numCoarse - p; }

// Refine a numV x numU grid of heights (row-major, row = v) in both directions:
// result is Rv * H * Ru^T, size Rv.rows x Ru.rows.
std::vector<double> refineGrid(const std::vector<double>& H, const RefinementMatrix& Ru, const RefinementMatrix& Rv);

// Cubic (or lower, for fewer points) B-spline curve through `pts`, parameterised by chord length
// measured with `metric` (to measure (u, v) points in metres, metric = (extentX, extentY)).
// Points are 2D; the curve's control points have z = 0.
BSplineCurve interpolateCurve(const std::vector<glm::dvec2>& pts, const glm::dvec2& metric, int degree = 3);

// Centripetal Catmull-Rom curve through `pts`, stored as a cubic B-spline made of Bezier pieces
// (interior knots of multiplicity 3). Unlike interpolateCurve, each piece depends only on its four
// nearest points, so moving or crowding points only bends the road locally, and the centripetal
// tangents (alpha = 0.5) avoid overshoots, cusps and loops between points. Knots follow chord length
// (in metres via `metric`) so equal steps in t are roughly equal distances along the road.
BSplineCurve catmullRomCurve(const std::vector<glm::dvec2>& pts, const glm::dvec2& metric);

// Solve A x = b (n x n, row-major, overwritten) by Gaussian elimination with partial pivoting.
// b holds `nrhs` right-hand sides as columns of an n x nrhs row-major matrix. Returns false if singular.
bool solveDense(std::vector<double>& A, int n, std::vector<double>& b, int nrhs);

} // namespace selene
