#pragma once
// Directional-light shadow map (Williams 1978): render depth from the Sun, then compare in the
// main pass. The light's orthographic box is fitted around the scene in light space each frame,
// so even a Sun 1.5 degrees above the horizon covers the whole terrain.

#include <glm/glm.hpp>

namespace selene {

struct ShadowInfo {
    bool enabled = false;
    unsigned depthTex = 0;
    glm::mat4 lightVP{1.0f};
    float normalOffset = 0.0f;   // world units to push the lookup point off the surface
    int pcfRadius = 1;           // (2r + 1)^2 taps
};

class ShadowMap {
public:
    ~ShadowMap();
    void init(int size);
    int size() const { return size_; }
    // Light view-projection for a Sun direction (unit vector toward the Sun). The box's sides are fitted
    // to the receivers (the part of the scene in view), its depth to all possible casters, so a
    // zoomed-in view gets sharp shadows while distant crater rims still cast into it.
    glm::mat4 fit(const glm::vec3& sunDir, const glm::vec3& recvMin, const glm::vec3& recvMax,
                  const glm::vec3& castMin, const glm::vec3& castMax) const;
    void begin(); // bind the depth FBO and clear it
    void end(int viewportW, int viewportH);
    unsigned texture() const { return tex_; }

private:
    unsigned fbo_ = 0, tex_ = 0;
    int size_ = 0;
};

} // namespace selene
