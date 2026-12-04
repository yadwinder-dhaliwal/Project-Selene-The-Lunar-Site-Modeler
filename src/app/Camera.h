#pragma once
#include <glm/glm.hpp>

namespace selene {

// Orbit camera around a target point, with +z up.
//   left drag  : rotate     right drag : pan     scroll : zoom
class OrbitCamera {
public:
    glm::vec3 target{0.0f};
    float yawDeg = -60.0f;     // rotation around z
    float pitchDeg = 35.0f;    // angle above the horizontal plane
    float distance = 30.0f;
    float fovDeg = 45.0f;
    float sceneRadius = 30.0f;  // half the diagonal of the framed box; keeps the far plane past the whole scene

    void frame(const glm::vec3& bmin, const glm::vec3& bmax);   // look at a bounding box
    void rotate(float dxPixels, float dyPixels);
    void pan(float dxPixels, float dyPixels, float viewportHeight);
    void zoom(float scrollSteps);

    glm::vec3 eye() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
};

} // namespace selene
