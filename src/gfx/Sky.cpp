#include "gfx/Sky.h"

#include <glad/gl.h>

#include <cmath>
#include <random>
#include <vector>

namespace selene {

namespace {
const char* kStarVert = R"(#version 410 core
layout(location = 0) in vec3 aDir;     // unit direction to the star (world, z up)
layout(location = 1) in vec2 aStar;    // x: brightness 0..1, y: size in pixels
uniform mat4 uViewRot;                 // view matrix without translation
uniform mat4 uProj;
uniform float uPixelScale;
out float vBright;
void main() {
    vec4 p = uProj * uViewRot * vec4(aDir, 1.0);
    gl_Position = p.xyww;              // on the far plane, behind everything
    // Fade stars that sit right at the horizon, where the terrain edge is.
    vBright = aStar.x * smoothstep(0.0, 0.08, aDir.z);
    gl_PointSize = aStar.y * uPixelScale;
}
)";
const char* kStarFrag = R"(#version 410 core
in float vBright;
out vec4 fragColor;
void main() {
    vec2 c = gl_PointCoord * 2.0 - 1.0;
    float a = clamp(1.0 - dot(c, c), 0.0, 1.0);   // soft round dot
    // Slightly warm or cool white, like real stars.
    vec3 col = mix(vec3(0.80, 0.86, 1.00), vec3(1.00, 0.93, 0.85), fract(vBright * 7.31));
    fragColor = vec4(col * vBright, a * vBright);
}
)";
} // namespace

Sky::~Sky() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

void Sky::init(int starCount, unsigned seed) {
    shader_.build(kStarVert, kStarFrag, "stars");

    // Uniform directions on the upper hemisphere; most stars faint, a few bright (power law).
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    std::vector<float> data;
    data.reserve(size_t(starCount) * 5);
    for (int i = 0; i < starCount; ++i) {
        const float z = U(rng);                       // uniform in z gives uniform area on the sphere
        const float phi = 6.2831853f * U(rng);
        const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const float b = std::pow(U(rng), 3.0f);       // brightness: many faint, few bright
        const float bright = 0.25f + 0.75f * b;
        const float size = 1.0f + 2.2f * b;
        data.insert(data.end(), {r * std::cos(phi), r * std::sin(phi), z, bright, size});
    }
    count_ = starCount;

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
}

void Sky::render(const glm::mat4& view, const glm::mat4& proj, float pixelScale) const {
    if (!vao_) return;
    glm::mat4 rot = glm::mat4(glm::mat3(view));       // drop the translation
    shader_.use();
    shader_.set("uViewRot", rot);
    shader_.set("uProj", proj);
    shader_.set("uPixelScale", pixelScale);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);                // additive glow
    glBindVertexArray(vao_);
    glDrawArrays(GL_POINTS, 0, count_);
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

} // namespace selene
