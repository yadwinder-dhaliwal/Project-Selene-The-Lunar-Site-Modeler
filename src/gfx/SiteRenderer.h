#pragma once
// Draws the site plan: roads as ribbons draped on S(c(t)), pads, keep-out rings, the road being
// drafted, the tool cursor, and structures (habitats and solar arrays) placed on the surface.

#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "gfx/ShadowMap.h"
#include "gfx/TerrainRenderer.h"
#include "site/Site.h"

#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace selene {

struct SiteVisualSettings {
    float structureScale = 6.0f;   // structures are drawn this many times larger than life (1 = true size)
    float liftM = 1.5f;            // overlays float this far above the ground
    bool showKeepOut = true;
    bool showStructures = true;
};

class SiteRenderer {
public:
    void init(const std::string& shaderDir);

    // Rebuild all overlay geometry from the site plan and the current terrain.
    void rebuild(const Site& site, const SiteReport& report, const BSplineSurface& terrain, const TerrainFrame& f,
                 const SiteVisualSettings& vis);
    // Points of the road being drafted (u, v), drawn as markers plus a preview of the curve.
    void setDraftRoad(const std::vector<glm::dvec2>& pts, double widthM, const BSplineSurface& terrain,
                      const TerrainFrame& f, const SiteVisualSettings& vis);
    // A ring showing the tool's footprint (radius in metres). A second radius > 0 adds an outer ring.
    void setCursor(bool visible, const glm::dvec2& uv, double radiusM, double outerRadiusM, const glm::vec3& color,
                   const BSplineSurface& terrain, const TerrainFrame& f, const SiteVisualSettings& vis);

    void render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eye, const RenderSettings& rs,
                const SiteVisualSettings& vis, const ShadowInfo& shadow, int shadowSize, double unitScale);
    void renderDepth(const glm::mat4& lightVP, const RenderSettings& rs, const SiteVisualSettings& vis, double unitScale);

    // Tallest structure in world units (for fitting the shadow map's box).
    float structureHeight(const SiteVisualSettings& vis, double unitScale) const { return 14.0f * vis.structureScale * float(unitScale); }

private:
    struct Instance {
        StructureKind kind;
        glm::vec3 pos;      // world, unscaled z
        glm::vec3 normal;   // terrain normal, unscaled
        float headingDeg;
        bool bad;
    };
    glm::mat4 instanceModel(const Instance& in, const RenderSettings& rs, const SiteVisualSettings& vis, double unitScale) const;
    void drawStructures(const Shader& sh, const glm::mat4& vp, const RenderSettings& rs, const SiteVisualSettings& vis,
                        double unitScale, bool depthOnly);

    Shader siteShader_, depthShader_;
    Mesh roads_, pads_, keepOut_, draft_, cursor_;
    Mesh habitat_, solarBase_, solarPanel_, antenna_;
    std::vector<Instance> instances_;
};

} // namespace selene
