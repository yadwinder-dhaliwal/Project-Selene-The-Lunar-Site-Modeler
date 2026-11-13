#include "app/Camera.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace selene {

void OrbitCamera::frame(const glm::vec3& bmin, const glm::vec3& bmax) {
    target = 0.5f * (bmin + bmax);
    const float radius = 0.5f * glm::length(bmax - bmin);
    distance = radius / std::tan(glm::radians(fovDeg) * 0.5f) * 0.8f;
}

void OrbitCamera::rotate(float dx, float dy) {
    yawDeg -= dx * 0.3f;
    pitchDeg = std::clamp(pitchDeg + dy * 0.3f, 2.0f, 89.0f);
}

void OrbitCamera::pan(float dx, float dy, float viewportHeight) {
    const glm::vec3 f = glm::normalize(target - eye());
    const glm::vec3 right = glm::normalize(glm::cross(f, glm::vec3(0, 0, 1)));
    const glm::vec3 up = glm::cross(right, f);
    const float worldPerPixel = 2.0f * distance * std::tan(glm::radians(fovDeg) * 0.5f) / std::max(viewportHeight, 1.0f);
    target += (-dx * right + dy * up) * worldPerPixel;
}

void OrbitCamera::zoom(float steps) {
    distance = std::clamp(distance * std::pow(0.88f, steps), 0.05f, 5000.0f);
}

glm::vec3 OrbitCamera::eye() const {
    const float yaw = glm::radians(yawDeg), pitch = glm::radians(pitchDeg);
    const glm::vec3 dir(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
    return target + distance * dir;
}

glm::mat4 OrbitCamera::view() const {
    return glm::lookAt(eye(), target, glm::vec3(0, 0, 1));
}

glm::mat4 OrbitCamera::projection(float aspect) const {
    const float nearP = std::max(distance * 0.01f, 0.001f);
    return glm::perspective(glm::radians(fovDeg), aspect, nearP, distance * 20.0f);
}

} // namespace selene
