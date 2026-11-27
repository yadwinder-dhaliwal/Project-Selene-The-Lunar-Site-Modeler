#include "gfx/ShadowMap.h"

#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace selene {

ShadowMap::~ShadowMap() {
    if (tex_) glDeleteTextures(1, &tex_);
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
}

void ShadowMap::init(int size) {
    size_ = size;
    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);   // hardware 2x2 PCF
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};   // outside the map: lit
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("shadow map framebuffer is incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

glm::mat4 ShadowMap::fit(const glm::vec3& sunDir, const glm::vec3& rmin, const glm::vec3& rmax,
                         const glm::vec3& cmin, const glm::vec3& cmax) const {
    const glm::vec3 c = 0.5f * (rmin + rmax);
    const float r = 0.5f * glm::length(cmax - cmin);
    const glm::vec3 up = std::abs(sunDir.z) > 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    const glm::mat4 view = glm::lookAt(c + sunDir * (2.0f * r), c, up);
    auto extent = [&](const glm::vec3& bmin, const glm::vec3& bmax, glm::vec3& lo, glm::vec3& hi) {
        lo = glm::vec3(1e30f); hi = glm::vec3(-1e30f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 p((k & 1) ? bmax.x : bmin.x, (k & 2) ? bmax.y : bmin.y, (k & 4) ? bmax.z : bmin.z);
            const glm::vec3 q = glm::vec3(view * glm::vec4(p, 1.0f));
            lo = glm::min(lo, q); hi = glm::max(hi, q);
        }
    };
    glm::vec3 rlo, rhi, clo, chi;
    extent(rmin, rmax, rlo, rhi);
    extent(cmin, cmax, clo, chi);
    const float pad = 0.01f * glm::length(rmax - rmin) + 1e-4f;
    // View space looks down -z, so near/far are the negated z extents (taken from the casters).
    const glm::mat4 proj = glm::ortho(rlo.x - pad, rhi.x + pad, rlo.y - pad, rhi.y + pad,
                                      -std::max(chi.z, rhi.z) - pad, -std::min(clo.z, rlo.z) + pad);
    return proj * view;
}

void ShadowMap::begin() {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, size_, size_);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);   // slope-scaled bias against shadow acne
}

void ShadowMap::end(int w, int h) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
}

} // namespace selene
