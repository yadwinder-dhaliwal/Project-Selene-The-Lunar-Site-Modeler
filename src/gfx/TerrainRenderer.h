#pragma once
// Draws the terrain (raw data or fitted B-spline surface) and the control net.
// Independent of the window and UI, so it can also be used for offscreen rendering.

#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "spline/BSplineSurface.h"
#include "terrain/HeightGrid.h"

#include <glm/glm.hpp>
#include <string>

namespace selene {

enum class TerrainView { RawData = 0, FittedSurface = 1, FitError = 2 };

struct RenderSettings {
    TerrainView view = TerrainView::FittedSurface;
    bool showControlNet = false;
    bool wireframe = false;
    bool heightTint = false;        // colour by elevation instead of plain regolith grey
    float exaggeration = 1.5f;      // vertical scale factor
    float sunAzimuthDeg = 200.0f;   // direction the light comes from, in the map's x-y plane
    float sunElevationDeg = 12.0f;  // degrees above the horizon
    float ambient = 0.06f;
    float errorScaleM = 100.0f;     // error (m) shown at full colour in FitError view
};

class TerrainRenderer {
public:
    void init(const std::string& shaderDir);

    // World units are kilometres (unitScale = 1e-3), x/y centred on the grid.
    void setRawGrid(const HeightGrid& grid, double unitScale, int maxRes = 1024);
    // Tessellate the surface; if `grid` is given, each vertex also stores |S - data| in metres.
    void setSurface(const BSplineSurface& surf, int tessRes, const HeightGrid* grid, double unitScale);

    void render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eye, const RenderSettings& s);

    glm::vec3 boundsMin() const { return bmin_; }
    glm::vec3 boundsMax() const { return bmax_; }
    size_t surfaceTriangles() const { return surfaceMesh_.triangleCount(); }
    size_t rawTriangles() const { return rawMesh_.triangleCount(); }

private:
    Shader terrainShader_, lineShader_;
    Mesh rawMesh_, surfaceMesh_, netLines_, netPoints_;
    glm::vec3 bmin_{0}, bmax_{0};
};

glm::vec3 sunDirection(float azimuthDeg, float elevationDeg);

} // namespace selene
