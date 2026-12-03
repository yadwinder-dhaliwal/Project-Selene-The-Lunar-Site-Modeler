#pragma once
// One complete frame: shadow pass from the Sun, then terrain and site. Kept outside App so the
// same code can render offscreen (screenshots, headless checks).

#include "gfx/ShadowMap.h"
#include "gfx/Sky.h"
#include "gfx/SiteRenderer.h"
#include "gfx/TerrainRenderer.h"
#include "gfx/Texture.h"

namespace selene {

struct FrameInputs {
    TerrainRenderer* terrain = nullptr;
    SiteRenderer* site = nullptr;          // optional
    ShadowMap* shadow = nullptr;           // optional
    const Texture2D* albedo = nullptr;     // optional
    const Sky* sky = nullptr;              // optional star field
    RenderSettings rs;
    SiteVisualSettings vis;
    double unitScale = 1e-3;
    glm::mat4 view{1.0f}, proj{1.0f};
    glm::vec3 eye{0.0f};
    glm::vec3 focus{0.0f};                 // camera target; shadows are sharpest around it
    float focusRadius = 0.0f;              // world units; 0 = fit shadows to the whole terrain
    int width = 1, height = 1;             // framebuffer size
    unsigned targetFbo = 0;                // framebuffer to draw into (0 = window)
};

void renderFrame(const FrameInputs& in);

} // namespace selene
