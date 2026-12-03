#pragma once
// Space backdrop: a fixed field of stars on the upper half of the sky, drawn behind everything.
// Only the camera's rotation is used, so the stars stay infinitely far away while you orbit.

#include "gfx/Shader.h"
#include <glm/glm.hpp>

namespace selene {

class Sky {
public:
    Sky() = default;
    ~Sky();
    Sky(const Sky&) = delete;
    Sky& operator=(const Sky&) = delete;

    void init(int starCount = 4000, unsigned seed = 589u);
    void render(const glm::mat4& view, const glm::mat4& proj, float pixelScale) const;

private:
    Shader shader_;
    unsigned vao_ = 0, vbo_ = 0;
    int count_ = 0;
};

} // namespace selene
