#include "gfx/Frame.h"

#include <glad/gl.h>

namespace selene {

void renderFrame(const FrameInputs& in) {
    const RenderSettings& rs = in.rs;
    ShadowInfo info;
    int shadowSize = 1;
    const glm::vec3 sun = sunDirection(rs.sunAzimuthDeg, rs.sunElevationDeg);
    if (in.shadow && rs.shadows && rs.sunElevationDeg > -1.0f) {
        glm::vec3 bmin = in.terrain->boundsMin(), bmax = in.terrain->boundsMax();
        bmin.z *= rs.exaggeration;
        bmax.z *= rs.exaggeration;
        if (in.site) bmax.z += in.site->structureHeight(in.vis, in.unitScale);
        glm::vec3 rmin = bmin, rmax = bmax;
        if (in.focusRadius > 0.0f) {
            rmin = glm::vec3(glm::max(glm::vec2(bmin), glm::vec2(in.focus) - in.focusRadius), bmin.z);
            rmax = glm::vec3(glm::min(glm::vec2(bmax), glm::vec2(in.focus) + in.focusRadius), bmax.z);
            if (rmin.x >= rmax.x || rmin.y >= rmax.y) { rmin = bmin; rmax = bmax; }
        }
        info.enabled = true;
        info.lightVP = in.shadow->fit(sun, rmin, rmax, bmin, bmax);
        info.depthTex = in.shadow->texture();
        info.pcfRadius = rs.pcfRadius;
        shadowSize = in.shadow->size();
        // About one shadow-map texel, in world units, to push lookups off the surface.
        info.normalOffset = 1.2f * glm::length(glm::vec2(rmax - rmin)) / float(shadowSize);
        in.shadow->begin();
        in.terrain->renderDepth(info.lightVP, rs);
        if (in.site) in.site->renderDepth(info.lightVP, rs, in.vis, in.unitScale);
        in.shadow->end(in.width, in.height);
    }
    in.terrain->setShadowMapSize(shadowSize);

    glBindFramebuffer(GL_FRAMEBUFFER, in.targetFbo);
    glViewport(0, 0, in.width, in.height);
    if (rs.spaceSky) glClearColor(0.0f, 0.0f, 0.0f, 1.0f);   // airless sky: black even in daylight
    else glClearColor(0.027f, 0.039f, 0.098f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (rs.spaceSky && in.sky) in.sky->render(in.view, in.proj, float(in.height) / 1200.0f + 0.4f);
    in.terrain->render(in.view, in.proj, in.eye, rs, info, in.albedo);
    if (in.site && rs.view != TerrainView::RawData)
        in.site->render(in.view, in.proj, in.eye, rs, in.vis, info, shadowSize, in.unitScale);
}

} // namespace selene
