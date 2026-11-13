#pragma once
// B-spline basics: knot vectors, basis functions and curve evaluation.
// Notation follows Piegl & Tiller, "The NURBS Book" (2nd ed.), Chapter 2-3:
//   p      degree (Selene uses cubic, p = 3)
//   n + 1  number of control points
//   U      knot vector with m + 1 = n + p + 2 entries

#include <vector>
#include <glm/glm.hpp>

namespace selene {

// Clamped (open) uniform knot vector for `numCtrl` control points of degree p on [0, 1].
// The first and last p + 1 knots are repeated so the curve interpolates its end points.
std::vector<double> clampedUniformKnots(int numCtrl, int p);

// Greville abscissae: the parameter "home" of each control point (average of p knots).
// Placing control points at Greville x-positions makes a B-spline reproduce a straight line exactly.
std::vector<double> grevilleAbscissae(const std::vector<double>& U, int numCtrl, int p);

// Index of the knot span [U[s], U[s+1]) that contains u (Algorithm A2.1).
int findSpan(int n, int p, double u, const std::vector<double>& U);

// The p + 1 non-zero basis functions N[span-p .. span] at u (Algorithm A2.2).
void basisFuns(int span, double u, int p, const std::vector<double>& U, double* N);

// Basis functions and their derivatives up to order `nd` (Algorithm A2.3).
// ders[k * (p + 1) + j] = k-th derivative of N_{span-p+j}.
void dersBasisFuns(int span, double u, int p, int nd, const std::vector<double>& U, double* ders);

// Value of a single basis function N_{i,p}(u) by the Cox-de Boor recursion.
// Slow; used for teaching and for tests.
double basisCoxDeBoor(int i, int p, double u, const std::vector<double>& U);

// A B-spline curve with 3D control points.
struct BSplineCurve {
    int degree = 3;
    std::vector<double> knots;
    std::vector<glm::dvec3> ctrl;

    // Evaluate with de Boor's algorithm (repeated linear interpolation of control points).
    glm::dvec3 evalDeBoor(double u) const;
    // Evaluate as sum_i N_{i,p}(u) P_i. Gives the same point as evalDeBoor.
    glm::dvec3 evalBasis(double u) const;
    // First derivative C'(u).
    glm::dvec3 derivative(double u) const;
};

} // namespace selene
