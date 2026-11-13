#pragma once
// Tensor-product B-spline surface:
//   S(u, v) = sum_i sum_j N_{i,p}(u) N_{j,q}(v) P_{ij}
// Control points are full 3D points, stored row by row: ctrl[j * numU + i].

#include <vector>
#include <glm/glm.hpp>

namespace selene {

struct SurfaceSample {
    glm::dvec3 pos;    // S(u, v)
    glm::dvec3 du;     // dS/du
    glm::dvec3 dv;     // dS/dv
    glm::dvec3 normal() const;
};

struct Tessellation {
    int resU = 0, resV = 0;                 // vertices per side
    std::vector<glm::vec3> positions;       // resU * resV
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
};

class BSplineSurface {
public:
    BSplineSurface() = default;
    BSplineSurface(int numU, int numV, int degU = 3, int degV = 3);

    int numU() const { return numU_; }
    int numV() const { return numV_; }
    int degreeU() const { return p_; }
    int degreeV() const { return q_; }
    const std::vector<double>& knotsU() const { return U_; }
    const std::vector<double>& knotsV() const { return V_; }

    glm::dvec3& ctrl(int i, int j) { return ctrl_[size_t(j) * numU_ + i]; }
    const glm::dvec3& ctrl(int i, int j) const { return ctrl_[size_t(j) * numU_ + i]; }
    const std::vector<glm::dvec3>& controlPoints() const { return ctrl_; }

    glm::dvec3 eval(double u, double v) const;
    SurfaceSample evalWithDerivatives(double u, double v) const;

    // Evaluate on a regular (resU x resV) grid of parameters, using precomputed basis
    // functions per row and column so the cost is O(res^2 * (p+1)(q+1)).
    Tessellation tessellate(int resU, int resV) const;

private:
    int numU_ = 0, numV_ = 0, p_ = 3, q_ = 3;
    std::vector<double> U_, V_;
    std::vector<glm::dvec3> ctrl_;
};

} // namespace selene
