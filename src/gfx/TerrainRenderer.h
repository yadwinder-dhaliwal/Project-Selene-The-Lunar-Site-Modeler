#pragma once
// Draws the terrain (raw data or fitted B-spline surface) and the control net.
// Independent of the window and UI, so it can also be used for offscreen rendering.

#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "gfx/ShadowMap.h"
#include "gfx/Texture.h"
#include "spline/BSplineSurface.h"
#include "terrain/HeightGrid.h"

#include <glm/glm.hpp>
#include <string>

namespace selene {

enum class TerrainView { RawData = 0, FittedSurface = 1, FitError = 2, CutFill = 3 };

struct RenderSettings {
    TerrainView view = TerrainView::FittedSurface;
    bool showControlNet = false;
    bool wireframe = false;
    bool heightTint = false;        // colour by elevation instead of plain regolith grey
    float exaggeration = 1.5f;      // vertical scale factor
    float sunAzimuthDeg = 200.0f;   // direction the light comes from, in the map's x-y plane
    float sunElevationDeg = 12.0f;  // degrees above the horizon
    float ambient = 0.06f;
    float errorScaleM = 100.0f;     // difference (m) shown at full colour in FitError / CutFill views
    bool useTexture = true;         // drape the orbital image (if the dataset has one)
    float textureGain = 1.0f;
    bool shadows = true;
    int pcfRadius = 2;
    bool spaceSky = true;           // black sky with stars (off: the old plain blue background)
    bool edgeFade = true;           // fade the terrain's border into the sky
    float edgeFadeWidth = 0.12f;    // how much of the terrain (u, v fraction) the fade covers
    bool edgeFadeRound = false;     // round fade (a circle around the centre) instead of the square border
};

class TerrainRenderer {
public:
    void init(const std::string& shaderDir);

    // World units are kilometres (unitScale = 1e-3), x/y centred on the grid.
    void setRawGrid(const HeightGrid& grid, double unitScale, int maxRes = 1024);
    // Tessellate the surface. If `grid` is given, each vertex also stores S - data in metres; if
    // `reference` is given (the unedited fit), S - reference in metres for the cut-and-fill view.
    void setSurface(const BSplineSurface& surf, int tessRes, const HeightGrid* grid, double unitScale,
                    const BSplineSurface* reference = nullptr);
    // Forget the cached tessellation of the reference surface (call when the reference changes).
    void invalidateReference() { refTess_ = Tessellation{}; }

    // Control net to overlay (e.g. the level being edited in the hierarchy).
    void setControlNet(const BSplineSurface& surf);

    void render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eye, const RenderSettings& s,
                const ShadowInfo& shadow, const Texture2D* albedo);
    void renderDepth(const glm::mat4& lightVP, const RenderSettings& s);   // shadow pass
    glm::mat4 zScale(const RenderSettings& s) const;

    glm::vec3 boundsMin() const { return bmin_; }
    glm::vec3 boundsMax() const { return bmax_; }
    size_t surfaceTriangles() const { return surfaceMesh_.triangleCount(); }
    size_t rawTriangles() const { return rawMesh_.triangleCount(); }
    void setShadowMapSize(int n) { shadowMapSize_ = n; }

private:
    Shader terrainShader_, lineShader_, depthShader_;
    Mesh rawMesh_, surfaceMesh_, netLines_, netPoints_;
    glm::vec3 bmin_{0}, bmax_{0};
    int shadowMapSize_ = 1;
    Tessellation refTess_;   // cached tessellation of the cut-and-fill reference
};

// Set the shadow-map uniforms of a shader that includes the shadowFactor() code, and bind the map.
void bindShadowUniforms(const Shader& sh, const ShadowInfo& shadow, int shadowUnit, int shadowSize);

glm::vec3 sunDirection(float azimuthDeg, float elevationDeg);

} // namespace selene
