#include "spline/LeastSquaresFit.h"
#include "spline/BSpline.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace selene {

bool choleskyFactor(std::vector<double>& A, int n) {
    for (int j = 0; j < n; ++j) {
        double d = A[size_t(j) * n + j];
        for (int k = 0; k < j; ++k) d -= A[size_t(j) * n + k] * A[size_t(j) * n + k];
        if (d <= 0.0) return false;
        const double ljj = std::sqrt(d);
        A[size_t(j) * n + j] = ljj;
        for (int i = j + 1; i < n; ++i) {
            double s = A[size_t(i) * n + j];
            for (int k = 0; k < j; ++k) s -= A[size_t(i) * n + k] * A[size_t(j) * n + k];
            A[size_t(i) * n + j] = s / ljj;
        }
    }
    return true;
}

void choleskySolve(const std::vector<double>& L, int n, double* b) {
    for (int i = 0; i < n; ++i) {                // forward: L y = b
        double s = b[i];
        for (int k = 0; k < i; ++k) s -= L[size_t(i) * n + k] * b[k];
        b[i] = s / L[size_t(i) * n + i];
    }
    for (int i = n - 1; i >= 0; --i) {           // backward: L^T x = y
        double s = b[i];
        for (int k = i + 1; k < n; ++k) s -= L[size_t(k) * n + i] * b[k];
        b[i] = s / L[size_t(i) * n + i];
    }
}

namespace {

// Sparse basis matrix: each sample row has p + 1 non-zeros starting at column span - p.
struct BasisMatrix {
    int samples = 0, numCtrl = 0, p = 3;
    std::vector<int> first;        // first non-zero column per sample
    std::vector<double> vals;      // samples * (p + 1)
};

BasisMatrix buildBasis(int samples, int numCtrl, int p, const std::vector<double>& U) {
    BasisMatrix B;
    B.samples = samples; B.numCtrl = numCtrl; B.p = p;
    B.first.resize(samples);
    B.vals.resize(size_t(samples) * (p + 1));
    for (int s = 0; s < samples; ++s) {
        const double t = double(s) / (samples - 1);
        const int span = findSpan(numCtrl - 1, p, t, U);
        basisFuns(span, t, p, U, &B.vals[size_t(s) * (p + 1)]);
        B.first[s] = span - p;
    }
    return B;
}

// Normal matrix N^T N (dense, n x n) plus a tiny ridge term for robustness.
std::vector<double> normalMatrix(const BasisMatrix& B) {
    const int n = B.numCtrl, w = B.p + 1;
    std::vector<double> A(size_t(n) * n, 0.0);
    for (int s = 0; s < B.samples; ++s) {
        const double* v = &B.vals[size_t(s) * w];
        const int c0 = B.first[s];
        for (int a = 0; a < w; ++a)
            for (int b = 0; b < w; ++b) A[size_t(c0 + a) * n + (c0 + b)] += v[a] * v[b];
    }
    double trace = 0.0;
    for (int i = 0; i < n; ++i) trace += A[size_t(i) * n + i];
    const double ridge = 1e-12 * trace / n;
    for (int i = 0; i < n; ++i) A[size_t(i) * n + i] += ridge;
    return A;
}

// rhs = N^T d, where d has stride `stride` (to read rows or columns of a 2D array).
void normalRhs(const BasisMatrix& B, const double* d, size_t stride, double* rhs) {
    std::fill(rhs, rhs + B.numCtrl, 0.0);
    const int w = B.p + 1;
    for (int s = 0; s < B.samples; ++s) {
        const double ds = d[size_t(s) * stride];
        const double* v = &B.vals[size_t(s) * w];
        for (int a = 0; a < w; ++a) rhs[B.first[s] + a] += v[a] * ds;
    }
}

} // namespace

BSplineSurface fitHeightGrid(const HeightGrid& grid, const FitOptions& opt, FitStats* stats) {
    const auto t0 = std::chrono::steady_clock::now();
    const int p = 3;
    const int nu = std::clamp(opt.numU, p + 1, grid.width);
    const int nv = std::clamp(opt.numV, p + 1, grid.height);
    const int W = grid.width, H = grid.height;

    BSplineSurface surf(nu, nv, p, p);
    const BasisMatrix Bu = buildBasis(W, nu, p, surf.knotsU());
    const BasisMatrix Bv = buildBasis(H, nv, p, surf.knotsV());

    std::vector<double> Au = normalMatrix(Bu), Av = normalMatrix(Bv);
    if (!choleskyFactor(Au, nu) || !choleskyFactor(Av, nv))
        throw std::runtime_error("normal equations are not positive definite (too many control points?)");

    // Heights in world units, centred on the mean so the numbers stay well-scaled.
    std::vector<double> D(size_t(W) * H);
    double mean = 0.0;
    for (size_t k = 0; k < D.size(); ++k) mean += grid.z[k];
    mean /= double(D.size());
    for (size_t k = 0; k < D.size(); ++k) D[k] = (grid.z[k] - mean);

    // Step 1: fit every data row along u.  Q is H x nu.
    std::vector<double> Q(size_t(H) * nu);
    for (int r = 0; r < H; ++r) {
        double* q = &Q[size_t(r) * nu];
        normalRhs(Bu, &D[size_t(r) * W], 1, q);
        choleskySolve(Au, nu, q);
    }
    // Step 2: fit every column of Q along v.  P is nv x nu.
    std::vector<double> P(size_t(nv) * nu), col(nv);
    for (int c = 0; c < nu; ++c) {
        normalRhs(Bv, &Q[c], size_t(nu), col.data());
        choleskySolve(Av, nv, col.data());
        for (int j = 0; j < nv; ++j) P[size_t(j) * nu + c] = col[j];
    }

    // Assemble 3D control points: x, y at Greville abscissae, z = fitted height.
    const auto gu = grevilleAbscissae(surf.knotsU(), nu, p);
    const auto gv = grevilleAbscissae(surf.knotsV(), nv, p);
    const double ex = grid.extentX() * opt.unitScale, ey = grid.extentY() * opt.unitScale;
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i)
            surf.ctrl(i, j) = glm::dvec3((gu[i] - 0.5) * ex, (gv[j] - 0.5) * ey,
                                         (P[size_t(j) * nu + i] + mean) * opt.unitScale);

    if (stats) {
        // Residuals at every sample: fitted = Nv P Nu^T (+ mean).
        double sq = 0.0, mx = 0.0;
        const int w = p + 1;
        std::vector<double> rowFit(nu);
        for (int r = 0; r < H; ++r) {
            const double* vv = &Bv.vals[size_t(r) * w];
            std::fill(rowFit.begin(), rowFit.end(), 0.0);
            for (int b = 0; b < w; ++b) {
                const double* prow = &P[size_t(Bv.first[r] + b) * nu];
                for (int i = 0; i < nu; ++i) rowFit[i] += vv[b] * prow[i];
            }
            for (int c = 0; c < W; ++c) {
                const double* uu = &Bu.vals[size_t(c) * w];
                double f = 0.0;
                for (int a = 0; a < w; ++a) f += uu[a] * rowFit[Bu.first[c] + a];
                const double e = f - D[size_t(r) * W + c];
                sq += e * e;
                mx = std::max(mx, std::abs(e));
            }
        }
        stats->rmsError = std::sqrt(sq / double(D.size()));
        stats->maxError = mx;
        stats->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    return surf;
}

} // namespace selene
