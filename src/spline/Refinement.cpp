#include "spline/Refinement.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace selene {

template <class T>
void refineKnotVector(int p, const std::vector<double>& U, const std::vector<T>& P,
                      const std::vector<double>& X, std::vector<double>& Ubar, std::vector<T>& Q) {
    const int n = int(P.size()) - 1;
    const int m = n + p + 1;
    const int r = int(X.size()) - 1;
    if (int(U.size()) != m + 1) throw std::invalid_argument("refineKnotVector: knot count does not match");
    if (r < 0) { Ubar = U; Q = P; return; }

    const int a = findSpan(n, p, X[0], U);
    const int b = findSpan(n, p, X[r], U) + 1;
    Ubar.assign(size_t(m + r + 2), 0.0);
    Q.assign(size_t(n + r + 2), T{});
    for (int j = 0; j <= a - p; ++j) Q[j] = P[j];
    for (int j = b - 1; j <= n; ++j) Q[j + r + 1] = P[j];
    for (int j = 0; j <= a; ++j) Ubar[j] = U[j];
    for (int j = b + p; j <= m; ++j) Ubar[j + r + 1] = U[j];

    int i = b + p - 1, k = b + p + r;
    for (int j = r; j >= 0; --j) {
        while (X[j] <= U[i] && i > a) {
            Q[k - p - 1] = P[i - p - 1];
            Ubar[k] = U[i];
            --k; --i;
        }
        Q[k - p - 1] = Q[k - p];
        for (int l = 1; l <= p; ++l) {
            const int ind = k - p + l;
            double alfa = Ubar[k + l] - X[j];
            if (std::abs(alfa) == 0.0) {
                Q[ind - 1] = Q[ind];
            } else {
                alfa /= (Ubar[k + l] - U[i - p + l]);
                Q[ind - 1] = alfa * Q[ind - 1] + (1.0 - alfa) * Q[ind];
            }
        }
        Ubar[k] = X[j];
        --k;
    }
}

template void refineKnotVector<double>(int, const std::vector<double>&, const std::vector<double>&,
                                       const std::vector<double>&, std::vector<double>&, std::vector<double>&);
template void refineKnotVector<glm::dvec3>(int, const std::vector<double>&, const std::vector<glm::dvec3>&,
                                           const std::vector<double>&, std::vector<double>&, std::vector<glm::dvec3>&);

std::vector<double> spanMidpoints(const std::vector<double>& U) {
    std::vector<double> X;
    for (size_t i = 0; i + 1 < U.size(); ++i)
        if (U[i + 1] > U[i]) X.push_back(0.5 * (U[i] + U[i + 1]));
    return X;
}

RefinementMatrix midpointRefinementMatrix(int numCoarse, int p) {
    const std::vector<double> U = clampedUniformKnots(numCoarse, p);
    const std::vector<double> X = spanMidpoints(U);
    RefinementMatrix R;
    R.cols = numCoarse;
    R.rows = refinedCount(numCoarse, p);
    R.a.assign(size_t(R.rows) * R.cols, 0.0);
    // Refining is linear in the control values, so refining each unit vector gives one column.
    std::vector<double> e(numCoarse, 0.0), Ubar, Q;
    for (int c = 0; c < numCoarse; ++c) {
        std::fill(e.begin(), e.end(), 0.0);
        e[c] = 1.0;
        refineKnotVector(p, U, e, X, Ubar, Q);
        if (int(Q.size()) != R.rows) throw std::logic_error("unexpected refined size");
        for (int r = 0; r < R.rows; ++r) R.a[size_t(r) * R.cols + c] = Q[r];
    }
    R.first.assign(R.rows, 0); R.last.assign(R.rows, -1);
    for (int r = 0; r < R.rows; ++r) {
        int lo = R.cols, hi = -1;
        for (int c = 0; c < R.cols; ++c) if (R.a[size_t(r) * R.cols + c] != 0.0) { lo = std::min(lo, c); hi = c; }
        R.first[r] = lo; R.last[r] = hi;
    }
    return R;
}

std::vector<double> refineGrid(const std::vector<double>& H, const RefinementMatrix& Ru, const RefinementMatrix& Rv) {
    const int nu = Ru.cols, nv = Rv.cols, fu = Ru.rows, fv = Rv.rows;
    if (H.size() != size_t(nu) * nv) throw std::invalid_argument("refineGrid: size mismatch");
    // Rows first: T = H * Ru^T  (nv x fu). Each fine control point depends on at most p + 1
    // coarse ones, so only each row's non-zero column range is visited.
    std::vector<double> T(size_t(nv) * fu, 0.0);
    for (int j = 0; j < nv; ++j)
        for (int r = 0; r < fu; ++r) {
            double s = 0.0;
            const double* rr = &Ru.a[size_t(r) * nu];
            for (int c = Ru.first[r]; c <= Ru.last[r]; ++c) s += rr[c] * H[size_t(j) * nu + c];
            T[size_t(j) * fu + r] = s;
        }
    // Then columns: out = Rv * T  (fv x fu).
    std::vector<double> out(size_t(fv) * fu, 0.0);
    for (int r = 0; r < fv; ++r) {
        const double* rr = &Rv.a[size_t(r) * nv];
        double* o = &out[size_t(r) * fu];
        for (int c = Rv.first[r]; c <= Rv.last[r]; ++c) {
            const double* t = &T[size_t(c) * fu];
            for (int i = 0; i < fu; ++i) o[i] += rr[c] * t[i];
        }
    }
    return out;
}

bool solveDense(std::vector<double>& A, int n, std::vector<double>& b, int nrhs) {
    for (int col = 0; col < n; ++col) {
        int piv = col;
        for (int r = col + 1; r < n; ++r)
            if (std::abs(A[size_t(r) * n + col]) > std::abs(A[size_t(piv) * n + col])) piv = r;
        if (std::abs(A[size_t(piv) * n + col]) < 1e-14) return false;
        if (piv != col) {
            for (int k = 0; k < n; ++k) std::swap(A[size_t(col) * n + k], A[size_t(piv) * n + k]);
            for (int k = 0; k < nrhs; ++k) std::swap(b[size_t(col) * nrhs + k], b[size_t(piv) * nrhs + k]);
        }
        for (int r = col + 1; r < n; ++r) {
            const double f = A[size_t(r) * n + col] / A[size_t(col) * n + col];
            if (f == 0.0) continue;
            for (int k = col; k < n; ++k) A[size_t(r) * n + k] -= f * A[size_t(col) * n + k];
            for (int k = 0; k < nrhs; ++k) b[size_t(r) * nrhs + k] -= f * b[size_t(col) * nrhs + k];
        }
    }
    for (int r = n - 1; r >= 0; --r)
        for (int k = 0; k < nrhs; ++k) {
            double s = b[size_t(r) * nrhs + k];
            for (int c = r + 1; c < n; ++c) s -= A[size_t(r) * n + c] * b[size_t(c) * nrhs + k];
            b[size_t(r) * nrhs + k] = s / A[size_t(r) * n + r];
        }
    return true;
}

BSplineCurve interpolateCurve(const std::vector<glm::dvec2>& pts, const glm::dvec2& metric, int degree) {
    BSplineCurve c;
    const int n = int(pts.size()) - 1;
    if (n < 1) throw std::invalid_argument("interpolateCurve needs at least two points");
    const int p = std::min(degree, n);
    c.degree = p;

    // Chord-length parameters (A9.1, eq. 9.5), distances measured in metres.
    std::vector<double> ub(n + 1, 0.0);
    double total = 0.0;
    for (int k = 1; k <= n; ++k) total += glm::length((pts[k] - pts[k - 1]) * metric);
    if (total <= 0.0) throw std::invalid_argument("interpolateCurve: all points coincide");
    for (int k = 1; k < n; ++k) ub[k] = ub[k - 1] + glm::length((pts[k] - pts[k - 1]) * metric) / total;
    ub[n] = 1.0;

    // Knots by averaging (eq. 9.8).
    const int m = n + p + 1;
    c.knots.assign(m + 1, 0.0);
    for (int i = m - p; i <= m; ++i) c.knots[i] = 1.0;
    for (int j = 1; j <= n - p; ++j) {
        double s = 0.0;
        for (int i = j; i <= j + p - 1; ++i) s += ub[i];
        c.knots[j + p] = s / p;
    }

    // Collocation system N P = Q.
    std::vector<double> A(size_t(n + 1) * (n + 1), 0.0), B(size_t(n + 1) * 2);
    double N[8];
    for (int k = 0; k <= n; ++k) {
        const int span = findSpan(n, p, ub[k], c.knots);
        basisFuns(span, ub[k], p, c.knots, N);
        for (int j = 0; j <= p; ++j) A[size_t(k) * (n + 1) + span - p + j] = N[j];
        B[size_t(k) * 2] = pts[k].x;
        B[size_t(k) * 2 + 1] = pts[k].y;
    }
    if (!solveDense(A, n + 1, B, 2)) throw std::runtime_error("interpolateCurve: singular system");
    c.ctrl.resize(n + 1);
    for (int k = 0; k <= n; ++k) c.ctrl[k] = glm::dvec3(B[size_t(k) * 2], B[size_t(k) * 2 + 1], 0.0);
    return c;
}

BSplineCurve catmullRomCurve(const std::vector<glm::dvec2>& pts, const glm::dvec2& metric) {
    const int n = int(pts.size()) - 1;               // number of pieces
    if (n < 1) throw std::invalid_argument("catmullRomCurve needs at least two points");

    // Work in metres so the x and y extents count equally.
    std::vector<glm::dvec2> q(n + 1);
    for (int k = 0; k <= n; ++k) q[k] = pts[k] * metric;
    // Phantom end points (reflections) so the first and last pieces have neighbours.
    auto at = [&](int k) -> glm::dvec2 {
        if (k < 0) return 2.0 * q[0] - q[1];
        if (k > n) return 2.0 * q[n] - q[n - 1];
        return q[k];
    };
    auto dt = [&](int k) {                           // centripetal interval between point k and k+1
        return std::max(std::sqrt(glm::length(at(k + 1) - at(k))), 1e-6);
    };

    BSplineCurve c;
    c.degree = 3;
    std::vector<double> len(n);
    double total = 0.0;
    for (int i = 0; i < n; ++i) { len[i] = glm::length(q[i + 1] - q[i]); total += len[i]; }
    if (total <= 0.0) throw std::invalid_argument("catmullRomCurve: all points coincide");

    // Knots: 0,0,0,0, t1,t1,t1, ..., 1,1,1,1 with t_i at the chord-length position of point i.
    c.knots.assign(4, 0.0);
    double acc = 0.0;
    for (int i = 1; i < n; ++i) {
        acc += len[i - 1] / total;
        c.knots.insert(c.knots.end(), 3, acc);
    }
    c.knots.insert(c.knots.end(), 4, 1.0);

    // Each piece P1 -> P2 becomes a cubic Bezier P1, P1 + m1/3, P2 - m2/3, P2 (Barry-Goldman tangents).
    auto toUv = [&](const glm::dvec2& m) { return glm::dvec3(m / metric, 0.0); };
    c.ctrl.push_back(toUv(q[0]));
    for (int i = 0; i < n; ++i) {
        const glm::dvec2 p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        const double t0 = dt(i - 1), t1 = dt(i), t2 = dt(i + 1);
        glm::dvec2 m1 = (p1 - p0) / t0 - (p2 - p0) / (t0 + t1) + (p2 - p1) / t1;
        glm::dvec2 m2 = (p2 - p1) / t1 - (p3 - p1) / (t1 + t2) + (p3 - p2) / t2;
        m1 *= t1;
        m2 *= t1;
        c.ctrl.push_back(toUv(p1 + m1 / 3.0));
        c.ctrl.push_back(toUv(p2 - m2 / 3.0));
        c.ctrl.push_back(toUv(p2));
    }
    return c;
}

} // namespace selene
