#pragma once
// Hierarchical (multiresolution) B-spline terrain, after Forsey & Bartels (1988).
//
// Level 0 is a coarse bicubic control grid. Level k + 1 is level k refined by knot insertion
// (every knot span halved, so n control points become 2n - 3), plus an *offset* at every fine
// control point:
//
//     H_0     = O_0
//     H_{k+1} = Rv_k * H_k * Ru_k^T + O_{k+1}        (R = refinement matrix from knot insertion)
//
// The finest composed grid H_L defines the terrain. Because refinement reproduces the coarse
// surface exactly, the offsets O_{k+1} hold only the detail that level k cannot represent.
// Editing O_k moves landforms at that scale; every finer offset is unchanged, so fine detail
// rides along on top of the coarse change instead of being flattened.
//
// Built from data by fitting every level to the elevation grid by least squares, then taking
// O_{k+1} = fit_{k+1} - refine(fit_k). The composed finest level equals the finest fit exactly.
//
// Control point x and y stay at the Greville abscissae on every level (refinement preserves
// that), so only heights are stored. Heights are in world units (kilometres in the app).

#include "spline/BSplineSurface.h"
#include "spline/LeastSquaresFit.h"
#include "spline/Refinement.h"
#include "terrain/HeightGrid.h"

#include <vector>

namespace selene {

struct MultiresLevel {
    int nu = 0, nv = 0;
    std::vector<double> offset;     // nv * nu, row-major (row = v)
    std::vector<double> composed;   // cached H_k
    std::vector<double> greU, greV; // Greville abscissae (parameter of each control column / row)
};

class MultiresSurface {
public:
    // Fit `numLevels` levels starting from baseNu x baseNv control points.
    // stats (optional) receives the error of the finest level against the data.
    void build(const HeightGrid& grid, int baseNu, int baseNv, int numLevels, double unitScale,
               FitStats* stats = nullptr);

    int numLevels() const { return int(levels_.size()); }
    int finest() const { return numLevels() - 1; }
    const MultiresLevel& level(int k) const { return levels_[k]; }
    double extentX() const { return ex_; }   // world units
    double extentY() const { return ey_; }

    // Mutable offsets of level k; call recompose(k) after changing them.
    std::vector<double>& offsets(int k) { return levels_[k].offset; }
    void recompose(int fromLevel = 0);

    // Bicubic surface of the composed grid at level k (k = finest() is the terrain).
    BSplineSurface surface(int k) const;
    // Spacing between control points of level k, in world units (along x, along y).
    double spacingX(int k) const { return ex_ / double(levels_[k].nu - 3); }
    double spacingY(int k) const { return ey_ / double(levels_[k].nv - 3); }

    // Snapshot / restore of all offsets (used for undo).
    std::vector<std::vector<double>> saveOffsets() const;
    void restoreOffsets(const std::vector<std::vector<double>>& s);

    // Counts that a hierarchy starting from `base` with `levels` levels would have.
    static std::vector<int> levelCounts(int base, int levels);

private:
    std::vector<MultiresLevel> levels_;
    std::vector<RefinementMatrix> ru_, rv_;   // ru_[k] refines level k -> k + 1
    double ex_ = 0, ey_ = 0;
};

} // namespace selene
