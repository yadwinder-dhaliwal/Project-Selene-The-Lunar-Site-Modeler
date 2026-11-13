#include "spline/BSplineSurface.h"
#include "spline/BSpline.h"

namespace selene {

glm::dvec3 SurfaceSample::normal() const {
    const glm::dvec3 n = glm::cross(du, dv);
    const double len = glm::length(n);
    return len > 0.0 ? n / len : glm::dvec3(0, 0, 1);
}

BSplineSurface::BSplineSurface(int numU, int numV, int degU, int degV)
    : numU_(numU), numV_(numV), p_(degU), q_(degV),
      U_(clampedUniformKnots(numU, degU)), V_(clampedUniformKnots(numV, degV)),
      ctrl_(size_t(numU) * numV, glm::dvec3(0.0)) {}

glm::dvec3 BSplineSurface::eval(double u, double v) const {
    const int su = findSpan(numU_ - 1, p_, u, U_);
    const int sv = findSpan(numV_ - 1, q_, v, V_);
    double Nu[8], Nv[8];
    basisFuns(su, u, p_, U_, Nu);
    basisFuns(sv, v, q_, V_, Nv);
    glm::dvec3 s(0.0);
    for (int l = 0; l <= q_; ++l) {
        glm::dvec3 row(0.0);
        for (int k = 0; k <= p_; ++k) row += Nu[k] * ctrl(su - p_ + k, sv - q_ + l);
        s += Nv[l] * row;
    }
    return s;
}

SurfaceSample BSplineSurface::evalWithDerivatives(double u, double v) const {
    const int su = findSpan(numU_ - 1, p_, u, U_);
    const int sv = findSpan(numV_ - 1, q_, v, V_);
    double Du[16], Dv[16];
    dersBasisFuns(su, u, p_, 1, U_, Du);
    dersBasisFuns(sv, v, q_, 1, V_, Dv);
    SurfaceSample out{glm::dvec3(0.0), glm::dvec3(0.0), glm::dvec3(0.0)};
    for (int l = 0; l <= q_; ++l) {
        for (int k = 0; k <= p_; ++k) {
            const glm::dvec3& P = ctrl(su - p_ + k, sv - q_ + l);
            out.pos += Du[k] * Dv[l] * P;
            out.du  += Du[(p_ + 1) + k] * Dv[l] * P;
            out.dv  += Du[k] * Dv[(q_ + 1) + l] * P;
        }
    }
    return out;
}

namespace {
struct BasisRow { int span; double N[8]; double dN[8]; };

std::vector<BasisRow> precompute(int res, int n, int p, const std::vector<double>& U) {
    std::vector<BasisRow> rows(res);
    double ders[16];
    for (int s = 0; s < res; ++s) {
        const double t = res > 1 ? double(s) / (res - 1) : 0.0;
        rows[s].span = findSpan(n, p, t, U);
        dersBasisFuns(rows[s].span, t, p, 1, U, ders);
        for (int k = 0; k <= p; ++k) { rows[s].N[k] = ders[k]; rows[s].dN[k] = ders[(p + 1) + k]; }
    }
    return rows;
}
} // namespace

Tessellation BSplineSurface::tessellate(int resU, int resV) const {
    Tessellation t;
    t.resU = resU; t.resV = resV;
    const size_t count = size_t(resU) * resV;
    t.positions.resize(count); t.normals.resize(count); t.uvs.resize(count);

    const auto bu = precompute(resU, numU_ - 1, p_, U_);
    const auto bv = precompute(resV, numV_ - 1, q_, V_);

    for (int b = 0; b < resV; ++b) {
        const BasisRow& rv = bv[b];
        for (int a = 0; a < resU; ++a) {
            const BasisRow& ru = bu[a];
            glm::dvec3 S(0.0), Su(0.0), Sv(0.0);
            for (int l = 0; l <= q_; ++l) {
                glm::dvec3 row(0.0), rowDu(0.0);
                for (int k = 0; k <= p_; ++k) {
                    const glm::dvec3& P = ctrl(ru.span - p_ + k, rv.span - q_ + l);
                    row += ru.N[k] * P;
                    rowDu += ru.dN[k] * P;
                }
                S += rv.N[l] * row;
                Su += rv.N[l] * rowDu;
                Sv += rv.dN[l] * row;
            }
            const size_t idx = size_t(b) * resU + a;
            t.positions[idx] = glm::vec3(S);
            glm::dvec3 n = glm::cross(Su, Sv);
            const double len = glm::length(n);
            t.normals[idx] = glm::vec3(len > 0.0 ? n / len : glm::dvec3(0, 0, 1));
            t.uvs[idx] = glm::vec2(float(a) / float(resU - 1), float(b) / float(resV - 1));
        }
    }
    return t;
}

} // namespace selene
