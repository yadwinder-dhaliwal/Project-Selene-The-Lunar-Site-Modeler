#include "gfx/Ground.h"
#include "gfx/TerrainRenderer.h"   // RenderSettings, sunDirection

#include <glad/gl.h>

namespace selene {

namespace {
const char* kGroundVert = R"(#version 410 core
layout(location = 0) in vec3 aPos;
uniform mat4 uVP;
uniform float uZScale;    // vertical exaggeration, same as the terrain
out vec2 vXY;
void main() {
    vXY = aPos.xy;
    gl_Position = uVP * vec4(aPos.xy, aPos.z * uZScale, 1.0);
}
)";
// Same regolith colour and flat-ground lighting as the terrain shader's edge blend, so they match.
const char* kGroundFrag = R"(#version 410 core
in vec2 vXY;
uniform vec3 uSunDir;
uniform float uAmbient;
uniform vec3 uCenter;    // only x, y used (Shader::set has no vec2 overload)
uniform float uR1;       // fully lit out to this distance from the tile centre
uniform float uR2;       // black (the horizon) from here on
out vec4 fragColor;
void main() {
    vec3 sun = vec3(1.0, 0.97, 0.90);
    vec3 color = vec3(0.62, 0.61, 0.58) * (uAmbient + max(uSunDir.z, 0.0) * sun);
    color *= 1.0 - smoothstep(uR1, uR2, length(vXY - uCenter.xy));
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
)";
} // namespace

Ground::~Ground() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

void Ground::init() {
    shader_.build(kGroundVert, kGroundFrag, "ground");
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
}

void Ground::setBorder(const std::vector<glm::vec3>& border, const glm::vec2& center, float tileSize, float level) {
    center_ = center;
    size_ = tileSize;
    const size_t n = border.size();
    if (n < 3) { count_ = 0; return; }
    // Three rings, each a scaled copy of the border around the centre:
    //   inner = the terrain border itself (its real heights) -> no gap with the terrain
    //   mid   = 20% further out, at the plain's level        -> a gentle slope down or up to the plain
    //   outer = 8x as far out, at the plain's level           -> the plain, out past the horizon fade
    auto ring = [&](size_t i, float k, bool flat) {
        const glm::vec2 xy = center + (glm::vec2(border[i]) - center) * k;
        return glm::vec3(xy, flat ? level : border[i].z);
    };
    std::vector<float> v;
    v.reserve(n * 2 * 6 * 3);
    auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        for (const glm::vec3& p : {a, b, c}) v.insert(v.end(), {p.x, p.y, p.z});
    };
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const glm::vec3 a0 = ring(i, 1.0f, false), a1 = ring(j, 1.0f, false);
        const glm::vec3 b0 = ring(i, 1.2f, true), b1 = ring(j, 1.2f, true);
        const glm::vec3 c0 = ring(i, 8.0f, true), c1 = ring(j, 8.0f, true);
        tri(a0, a1, b1); tri(a0, b1, b0);
        tri(b0, b1, c1); tri(b0, c1, c0);
    }
    count_ = int(v.size() / 3);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void Ground::render(const glm::mat4& view, const glm::mat4& proj, const RenderSettings& rs) const {
    if (!count_) return;
    shader_.use();
    shader_.set("uVP", proj * view);
    shader_.set("uZScale", rs.exaggeration);
    shader_.set("uSunDir", sunDirection(rs.sunAzimuthDeg, rs.sunElevationDeg));
    shader_.set("uAmbient", rs.ambient);
    shader_.set("uCenter", glm::vec3(center_, 0.0f));
    shader_.set("uR1", 0.75f * size_);   // past the tile's corners (0.71 sizes from the centre)
    shader_.set("uR2", 3.5f * size_);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);             // the rings wind either way; draw both sides
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, count_);
    glBindVertexArray(0);
}

} // namespace selene
