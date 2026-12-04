#pragma once
// The site plan: roads, landing pads with keep-out zones, and structures placed on the terrain,
// plus the live constraint checks. Everything here is plain geometry (no OpenGL), so it is
// unit-tested headlessly.
//
// Positions are stored in the surface's (u, v) parameter domain. Because x(u) and y(v) are linear
// (Greville placement), distances in metres are (du * extentX, dv * extentY); TerrainFrame does
// that conversion. Constraint tests run in this metric (u, v) space.

#include "spline/BSpline.h"
#include "spline/BSplineSurface.h"

#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace selene {

struct TerrainFrame {
    double exW = 1, eyW = 1;      // terrain extent in world units
    double unitScale = 1e-3;      // metres -> world units
    double exM() const { return exW / unitScale; }
    double eyM() const { return eyW / unitScale; }
    glm::dvec2 metric() const { return {exM(), eyM()}; }
    glm::dvec2 toMetres(const glm::dvec2& uv) const { return uv * metric(); }
    glm::dvec2 uvFromWorld(double x, double y) const { return {x / exW + 0.5, y / eyW + 0.5}; }
    glm::dvec2 worldFromUv(const glm::dvec2& uv) const { return {(uv.x - 0.5) * exW, (uv.y - 0.5) * eyW}; }
};

// ---- Site objects ---------------------------------------------------------------------------

struct Road {
    std::vector<glm::dvec2> points;   // clicked points (u, v); the road passes through all of them (centripetal Catmull-Rom)
    double widthM = 40.0;
    bool graded = false;
    BSplineCurve curve;               // c(t) in (u, v), rebuilt from points
    void rebuild(const TerrainFrame& f);
    bool valid() const { return points.size() >= 2 && !curve.ctrl.empty(); }
};

struct Pad {
    glm::dvec2 uv{0.5};
    double radiusM = 100.0;
    double keepOutM = 500.0;          // width of the keep-out ring beyond the pad edge
    bool levelPad = true;             // true: horizontal plane, false: best-fit plane
    double outerRadiusM() const { return radiusM + keepOutM; }
};

enum class StructureKind { Habitat = 0, SolarArray = 1, Antenna = 2 };

struct Structure {
    StructureKind kind = StructureKind::Habitat;
    glm::dvec2 uv{0.5};
    double headingDeg = 0.0;
    double footprintM() const { return kind == StructureKind::Habitat ? 10.0 : kind == StructureKind::Antenna ? 3.0 : 4.0; }   // radius
    const char* name() const { return kind == StructureKind::Habitat ? "Habitat" : kind == StructureKind::Antenna ? "Antenna" : "Solar array"; }
};

struct Site {
    std::vector<Road> roads;
    std::vector<Pad> pads;
    std::vector<Structure> structures;
    bool empty() const { return roads.empty() && pads.empty() && structures.empty(); }

    // Plain-text save/load ("road ...", "pad ...", "structure ..." lines). Throws on I/O errors.
    void save(const std::string& path) const;
    static Site load(const std::string& path, const TerrainFrame& f);
};

// ---- Sampling -------------------------------------------------------------------------------

struct RoadSample {
    glm::dvec2 uv;
    glm::dvec3 pos;         // world position on the terrain S(c(t))
    glm::dvec2 dir;         // unit direction of travel in the x-y plane
    double s = 0.0;         // distance along the road, metres (horizontal)
    double gradeDeg = 0.0;  // signed slope along the road
    double crossDeg = 0.0;  // signed slope across the road
};

// Samples of S(c(t)) about every stepM metres. Slopes come from the surface's partial derivatives:
// d/dt S(c(t)) = S_u u'(t) + S_v v'(t).
std::vector<RoadSample> sampleRoad(const Road& road, const BSplineSurface& s, const TerrainFrame& f, double stepM);

// Terrain slope in degrees at (u, v), from the surface normal.
double slopeDegAt(const BSplineSurface& s, const glm::dvec2& uv);

// Best-fit plane z = a x + b y + c (world units) over the terrain inside a disk.
struct Plane { double a = 0, b = 0, c = 0; double at(double x, double y) const { return a * x + b * y + c; } };
Plane fitPlaneInDisk(const BSplineSurface& s, const TerrainFrame& f, const glm::dvec2& uv, double radiusM, bool horizontal);

// ---- Constraint checks ----------------------------------------------------------------------

struct SiteRules {
    double maxRoadGradeDeg    = 15.0;   // design grade for roads (margin below the vehicle)
    double vehicleMaxSlopeDeg = 20.0;   // NASA LTV slope requirement
    double maxHabitatSlopeDeg = 6.0;
    double maxSolarSlopeDeg   = 15.0;
    double maxPadSlopeDeg     = 2.0;
};

enum class ViolationKind { RoadGrade, RoadKeepOut, StructureSlope, StructureKeepOut, StructureOnRoad, PadSlope, PadOverlap };

struct Violation {
    ViolationKind kind;
    int object = -1;          // index into roads / structures / pads, depending on kind
    glm::dvec2 uv{0.0};       // where to look
    std::string text;
};

struct SiteReport {
    std::vector<Violation> violations;
    std::vector<std::vector<RoadSample>> roadSamples;
    std::vector<std::vector<char>> roadSampleBad;   // per road sample: 1 if over grade or in keep-out
    std::vector<double> roadLengthM, roadMaxGradeDeg;
    std::vector<char> structureBad;
    std::vector<double> structureSlopeDeg;
    std::vector<char> padBad;          // slope too high, or overlaps another pad
    std::vector<char> keepOutBreached; // something sits inside this pad's keep-out zone
    std::vector<double> padSlopeDeg;
};

SiteReport checkSite(const Site& site, const BSplineSurface& s, const TerrainFrame& f, const SiteRules& rules);

const char* violationLabel(ViolationKind k);

} // namespace selene
