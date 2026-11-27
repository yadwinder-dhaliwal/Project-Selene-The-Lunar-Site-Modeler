#include "spline/Multires.h"

#include <algorithm>
#include <stdexcept>

namespace selene {

std::vector<int> MultiresSurface::levelCounts(int base, int levels) {
    std::vector<int> c;
    int n = base;
    for (int k = 0; k < levels; ++k) { c.push_back(n); n = refinedCount(n, 3); }
    return c;
}

void MultiresSurface::build(const HeightGrid& grid, int baseNu, int baseNv, int numLevels, double unitScale,
                            FitStats* stats) {
    if (numLevels < 1) throw std::invalid_argument("need at least one level");
    const int p = 3;
    ex_ = grid.extentX() * unitScale;
    ey_ = grid.extentY() * unitScale;
    levels_.assign(numLevels, {});
    ru_.clear(); rv_.clear();

    const auto cu = levelCounts(baseNu, numLevels), cv = levelCounts(baseNv, numLevels);
    if (cu.back() > grid.width || cv.back() > grid.height)
        throw std::invalid_argument("finest level has more control points than data samples");

    std::vector<double> prevFit;
    for (int k = 0; k < numLevels; ++k) {
        MultiresLevel& L = levels_[k];
        L.nu = cu[k]; L.nv = cv[k];
        FitOptions opt;
        opt.numU = L.nu; opt.numV = L.nv; opt.unitScale = unitScale;
        FitStats st;
        const BSplineSurface fit = fitHeightGrid(grid, opt, k == numLevels - 1 ? &st : nullptr);
        if (k == numLevels - 1 && stats) *stats = st;
        std::vector<double> h(size_t(L.nu) * L.nv);
        for (int j = 0; j < L.nv; ++j)
            for (int i = 0; i < L.nu; ++i) h[size_t(j) * L.nu + i] = fit.ctrl(i, j).z;
        L.greU = grevilleAbscissae(fit.knotsU(), L.nu, p);
        L.greV = grevilleAbscissae(fit.knotsV(), L.nv, p);

        if (k == 0) {
            L.offset = h;
        } else {
            ru_.push_back(midpointRefinementMatrix(levels_[k - 1].nu, p));
            rv_.push_back(midpointRefinementMatrix(levels_[k - 1].nv, p));
            const std::vector<double> pred = refineGrid(prevFit, ru_.back(), rv_.back());
            L.offset.resize(h.size());
            for (size_t q = 0; q < h.size(); ++q) L.offset[q] = h[q] - pred[q];
        }
        prevFit = std::move(h);
    }
    recompose(0);
}

void MultiresSurface::recompose(int fromLevel) {
    if (levels_.empty()) return;
    fromLevel = std::max(fromLevel, 0);
    for (int k = fromLevel; k < numLevels(); ++k) {
        MultiresLevel& L = levels_[k];
        if (k == 0) { L.composed = L.offset; continue; }
        L.composed = refineGrid(levels_[k - 1].composed, ru_[k - 1], rv_[k - 1]);
        for (size_t q = 0; q < L.composed.size(); ++q) L.composed[q] += L.offset[q];
    }
}

BSplineSurface MultiresSurface::surface(int k) const {
    const MultiresLevel& L = levels_.at(k);
    BSplineSurface s(L.nu, L.nv, 3, 3);
    for (int j = 0; j < L.nv; ++j)
        for (int i = 0; i < L.nu; ++i)
            s.ctrl(i, j) = glm::dvec3((L.greU[i] - 0.5) * ex_, (L.greV[j] - 0.5) * ey_, L.composed[size_t(j) * L.nu + i]);
    return s;
}

std::vector<std::vector<double>> MultiresSurface::saveOffsets() const {
    std::vector<std::vector<double>> s;
    for (const auto& L : levels_) s.push_back(L.offset);
    return s;
}

void MultiresSurface::restoreOffsets(const std::vector<std::vector<double>>& s) {
    if (s.size() != levels_.size()) return;
    for (size_t k = 0; k < s.size(); ++k)
        if (s[k].size() == levels_[k].offset.size()) levels_[k].offset = s[k];
    recompose(0);
}

} // namespace selene
