#pragma once
// Least-squares fitting of a bicubic B-spline surface to gridded elevation data.
//
// Data: heights D (rows = v samples, columns = u samples), sample k at parameter t_k = k / (count - 1).
// Unknowns: control heights P (numV x numU). The fitted heights are  Nv * P * Nu^T,  where
// Nu (samplesU x numU) and Nv (samplesV x numV) hold the basis function values at the samples.
//
// Because the data lies on a grid, the 2D problem separates into two sets of 1D problems:
//   1. For every data row r:     (Nu^T Nu) q_r = Nu^T d_r      -> intermediate rows Q
//   2. For every column c of Q:  (Nv^T Nv) p_c = Nv^T q_c      -> control heights P
// Each normal-equation matrix is small (numU x numU), symmetric positive definite and banded,
// so it is factored once with Cholesky and reused for every right-hand side.
//
// The x and y coordinates of the control points are placed at the Greville abscissae, which makes
// x(u) and y(v) exactly linear, so the surface is a height field over the data's footprint.

#include "spline/BSplineSurface.h"
#include "terrain/HeightGrid.h"

namespace selene {

struct FitStats {
    double rmsError = 0.0;   // metres
    double maxError = 0.0;   // metres
    double seconds = 0.0;
};

struct FitOptions {
    int numU = 32;           // control points along u (x)
    int numV = 32;           // control points along v (y)
    double unitScale = 1e-3; // metres -> world units (default: kilometres)
};

// Fit and report how well the surface matches the data at every sample.
BSplineSurface fitHeightGrid(const HeightGrid& grid, const FitOptions& opt, FitStats* stats = nullptr);

// Solve A x = b for many right-hand sides with a dense Cholesky factorization.
// Exposed for testing. A is n x n row-major and is overwritten by its factor.
bool choleskyFactor(std::vector<double>& A, int n);
void choleskySolve(const std::vector<double>& L, int n, double* b);

} // namespace selene
