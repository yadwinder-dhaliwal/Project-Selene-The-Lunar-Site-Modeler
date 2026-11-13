#include "spline/BSpline.h"

#include <algorithm>
#include <cassert>
#include <stdexcept>

namespace selene {

std::vector<double> clampedUniformKnots(int numCtrl, int p) {
    if (numCtrl < p + 1) throw std::invalid_argument("need at least p + 1 control points");
    const int n = numCtrl - 1;
    const int m = n + p + 1;
    std::vector<double> U(m + 1);
    const int interior = n - p; // number of interior knots
    for (int i = 0; i <= m; ++i) {
        if (i <= p)            U[i] = 0.0;
        else if (i >= m - p)   U[i] = 1.0;
        else                   U[i] = double(i - p) / double(interior + 1);
    }
    return U;
}

std::vector<double> grevilleAbscissae(const std::vector<double>& U, int numCtrl, int p) {
    std::vector<double> g(numCtrl);
    for (int i = 0; i < numCtrl; ++i) {
        double s = 0.0;
        for (int k = 1; k <= p; ++k) s += U[i + k];
        g[i] = s / p;
    }
    return g;
}

int findSpan(int n, int p, double u, const std::vector<double>& U) {
    if (u >= U[n + 1]) return n;      // special case: u at the right end
    if (u <= U[p]) return p;
    int low = p, high = n + 1;
    int mid = (low + high) / 2;
    while (u < U[mid] || u >= U[mid + 1]) {
        if (u < U[mid]) high = mid; else low = mid;
        mid = (low + high) / 2;
    }
    return mid;
}

void basisFuns(int span, double u, int p, const std::vector<double>& U, double* N) {
    double left[8], right[8];   // p <= 7 is plenty for this project
    assert(p < 8);
    N[0] = 1.0;
    for (int j = 1; j <= p; ++j) {
        left[j] = u - U[span + 1 - j];
        right[j] = U[span + j] - u;
        double saved = 0.0;
        for (int r = 0; r < j; ++r) {
            const double temp = N[r] / (right[r + 1] + left[j - r]);
            N[r] = saved + right[r + 1] * temp;
            saved = left[j - r] * temp;
        }
        N[j] = saved;
    }
}

void dersBasisFuns(int span, double u, int p, int nd, const std::vector<double>& U, double* ders) {
    assert(p < 8);
    double ndu[8][8], a[2][8], left[8], right[8];
    ndu[0][0] = 1.0;
    for (int j = 1; j <= p; ++j) {
        left[j] = u - U[span + 1 - j];
        right[j] = U[span + j] - u;
        double saved = 0.0;
        for (int r = 0; r < j; ++r) {
            ndu[j][r] = right[r + 1] + left[j - r];          // lower triangle: knot differences
            const double temp = ndu[r][j - 1] / ndu[j][r];
            ndu[r][j] = saved + right[r + 1] * temp;         // upper triangle: basis functions
            saved = left[j - r] * temp;
        }
        ndu[j][j] = saved;
    }
    for (int j = 0; j <= p; ++j) ders[j] = ndu[j][p];

    for (int r = 0; r <= p; ++r) {
        int s1 = 0, s2 = 1;
        a[0][0] = 1.0;
        for (int k = 1; k <= nd; ++k) {
            double d = 0.0;
            const int rk = r - k, pk = p - k;
            if (r >= k) {
                a[s2][0] = a[s1][0] / ndu[pk + 1][rk];
                d = a[s2][0] * ndu[rk][pk];
            }
            const int j1 = (rk >= -1) ? 1 : -rk;
            const int j2 = (r - 1 <= pk) ? k - 1 : p - r;
            for (int j = j1; j <= j2; ++j) {
                a[s2][j] = (a[s1][j] - a[s1][j - 1]) / ndu[pk + 1][rk + j];
                d += a[s2][j] * ndu[rk + j][pk];
            }
            if (r <= pk) {
                a[s2][k] = -a[s1][k - 1] / ndu[pk + 1][r];
                d += a[s2][k] * ndu[r][pk];
            }
            ders[k * (p + 1) + r] = d;
            std::swap(s1, s2);
        }
    }
    int r = p;
    for (int k = 1; k <= nd; ++k) {
        for (int j = 0; j <= p; ++j) ders[k * (p + 1) + j] *= r;
        r *= (p - k);
    }
}

double basisCoxDeBoor(int i, int p, double u, const std::vector<double>& U) {
    if (p == 0) {
        // Half-open spans, except the last non-empty span also includes the end of the domain.
        if (u >= U[i] && u < U[i + 1]) return 1.0;
        if (u == U.back() && U[i] < U[i + 1] && U[i + 1] == U.back()) return 1.0;
        return 0.0;
    }
    double a = 0.0, b = 0.0;
    const double d1 = U[i + p] - U[i];
    const double d2 = U[i + p + 1] - U[i + 1];
    if (d1 > 0.0) a = (u - U[i]) / d1 * basisCoxDeBoor(i, p - 1, u, U);
    if (d2 > 0.0) b = (U[i + p + 1] - u) / d2 * basisCoxDeBoor(i + 1, p - 1, u, U);
    return a + b;
}

glm::dvec3 BSplineCurve::evalDeBoor(double u) const {
    const int p = degree;
    const int n = int(ctrl.size()) - 1;
    const int k = findSpan(n, p, u, knots);
    glm::dvec3 d[8];
    for (int j = 0; j <= p; ++j) d[j] = ctrl[j + k - p];
    for (int r = 1; r <= p; ++r) {
        for (int j = p; j >= r; --j) {
            const int i = j + k - p;
            const double denom = knots[i + p - r + 1] - knots[i];
            const double alpha = denom > 0.0 ? (u - knots[i]) / denom : 0.0;
            d[j] = (1.0 - alpha) * d[j - 1] + alpha * d[j];
        }
    }
    return d[p];
}

glm::dvec3 BSplineCurve::evalBasis(double u) const {
    const int p = degree;
    const int n = int(ctrl.size()) - 1;
    const int span = findSpan(n, p, u, knots);
    double N[8];
    basisFuns(span, u, p, knots, N);
    glm::dvec3 c(0.0);
    for (int j = 0; j <= p; ++j) c += N[j] * ctrl[span - p + j];
    return c;
}

glm::dvec3 BSplineCurve::derivative(double u) const {
    const int p = degree;
    const int n = int(ctrl.size()) - 1;
    const int span = findSpan(n, p, u, knots);
    double ders[2 * 8];
    dersBasisFuns(span, u, p, 1, knots, ders);
    glm::dvec3 c(0.0);
    for (int j = 0; j <= p; ++j) c += ders[(p + 1) + j] * ctrl[span - p + j];
    return c;
}

} // namespace selene
