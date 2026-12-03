#pragma once
// Terrain-aware editing on the multiresolution surface: sculpting a level, grading a road and
// flattening a pad. All three work the same way: they move control points (offsets of one level of
// the hierarchy) with a smooth falloff, so the surface stays a smooth bicubic B-spline and finer
// detail outside the edited region is untouched.
//
// A B-spline surface does not interpolate its control points, so grading and flattening use a few
// rounds of correction: evaluate the terrain at each affected control point's Greville parameters,
// then move that control point by the remaining (weighted) difference to the target height.
// For a uniform cubic grid this is a damped Jacobi iteration and converges quickly.

#include "site/Site.h"
#include "spline/Multires.h"

#include <functional>
#include <string>
#include <vector>

namespace selene {

// Ray-cast picking against a height-field B-spline surface (world units, x(u) and y(v) linear).
// Returns false if the ray misses. On success (u, v) and the world hit point are filled in.
bool raycastSurface(const BSplineSurface& s, const glm::dvec3& origin, const glm::dvec3& dir,
                    double& u, double& v, glm::dvec3& hit);

// Smooth falloff: 1 for d <= inner, 0 for d >= inner + width, smoothstep in between.
double falloff(double d, double inner, double width);

// Generic target-height editor. `target(uv, w, z)` returns false to skip a control point, or sets
// a weight w in [0, 1] and a target height z (world units) for the terrain at that (u, v).
void applyHeightTargets(MultiresSurface& ms, int level, const TerrainFrame& f,
                        const std::function<bool(const glm::dvec2& uv, double& w, double& z)>& target,
                        int iterations = 8);

// Raise or lower the terrain at one level of the hierarchy around uv by `delta` world units
// (control points move by delta * falloff). Coarse levels move large landforms.
void sculpt(MultiresSurface& ms, int level, const TerrainFrame& f, const glm::dvec2& uv, double radiusM, double delta);

struct GradeOptions {
    double shoulderM = 150.0;    // falloff width beside the road
    double smoothM = 500.0;      // length of the moving average on the height profile
    double maxGradeDeg = 12.0;   // profile is clamped to this grade where the ends allow it
    double maxCutFillM = 40.0;   // the road surface never moves more than this from the ground;
                                 // stretches that would need more keep their slope and are flagged
    double sideSlopeDeg = 30.0;  // embankment / cut side slope: the shoulder widens with the height change
    int level = -1;              // hierarchy level to edit; -1 = finest
};

// Cut and fill so the road's cross-section is level and its profile is smooth, and within
// maxGradeDeg where that costs at most maxCutFillM of cut or fill. Beside the road the terrain is
// blended back over the shoulder, widened by the height change at the side slope, so big changes
// become embankments instead of walls. Returns the road's new maximum grade in degrees.
double gradeRoad(MultiresSurface& ms, const Road& road, const TerrainFrame& f, const GradeOptions& opt);

// Pull the terrain inside the pad toward a plane (horizontal, or best fit), with a smooth falloff
// of width falloffM outside it. Returns the plane used.
Plane flattenPad(MultiresSurface& ms, const Pad& pad, const TerrainFrame& f, double falloffM, int level = -1);

// Earthworks between two height grids of the same surface footprint: volumes in cubic metres.
struct Earthworks { double cutM3 = 0, fillM3 = 0; };
Earthworks earthworks(const BSplineSurface& before, const BSplineSurface& after, const TerrainFrame& f, int res = 256);

// Terrain edits saved next to a site plan: the offsets of every hierarchy level (they hold
// sculpting, pad flattening and road grading) plus the hierarchy shape they belong to.
struct TerrainEdits {
    int baseCtrl = 0, numLevels = 0;
    std::vector<std::vector<double>> offsets;
};
void saveTerrainEdits(const std::string& path, const TerrainEdits& e);   // binary; throws on I/O errors
bool loadTerrainEdits(const std::string& path, TerrainEdits& e);         // false if missing or not valid

} // namespace selene
