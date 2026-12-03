#include "gfx/TerrainRenderer.h"

#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace selene {

glm::vec3 sunDirection(float azDeg, float elDeg) {
    const float az = glm::radians(azDeg), el = glm::radians(elDeg);
    return glm::normalize(glm::vec3(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)));
}

void TerrainRenderer::init(const std::string& shaderDir) {
    terrainShader_.load(shaderDir, "terrain");
    lineShader_.load(shaderDir, "lines");
    depthShader_.load(shaderDir, "depth");
}

glm::mat4 TerrainRenderer::zScale(const RenderSettings& s) const {
    return glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, s.exaggeration));
}

void TerrainRenderer::renderDepth(const glm::mat4& lightVP, const RenderSettings& s) {
    depthShader_.use();
    depthShader_.set("uMVP", lightVP * zScale(s));
    if (s.view == TerrainView::RawData) rawMesh_.draw(GL_TRIANGLES);
    else surfaceMesh_.draw(GL_TRIANGLES);
}

void bindShadowUniforms(const Shader& sh, const ShadowInfo& shadow, int shadowUnit, int shadowSize) {
    sh.set("uShadows", shadow.enabled ? 1 : 0);
    sh.set("uShadowMap", shadowUnit);
    sh.set("uLightVP", shadow.lightVP);
    sh.set("uNormalOffset", shadow.normalOffset);
    sh.set("uShadowTexel", 1.0f / float(std::max(shadowSize, 1)));
    sh.set("uPcf", shadow.pcfRadius);
    glActiveTexture(GL_TEXTURE0 + shadowUnit);
    glBindTexture(GL_TEXTURE_2D, shadow.enabled ? shadow.depthTex : 0);
    glActiveTexture(GL_TEXTURE0);
}

static std::vector<unsigned> gridIndices(int resU, int resV) {
    std::vector<unsigned> idx;
    idx.reserve(size_t(resU - 1) * (resV - 1) * 6);
    for (int b = 0; b + 1 < resV; ++b)
        for (int a = 0; a + 1 < resU; ++a) {
            const unsigned i0 = unsigned(b * resU + a), i1 = i0 + 1, i2 = i0 + unsigned(resU), i3 = i2 + 1;
            idx.insert(idx.end(), {i0, i1, i3, i0, i3, i2});
        }
    return idx;
}

void TerrainRenderer::setRawGrid(const HeightGrid& g, double unitScale, int maxRes) {
    // Subsample very large grids so the raw view stays interactive.
    const int step = std::max(1, (std::max(g.width, g.height) + maxRes - 1) / maxRes);
    const int resU = (g.width - 1) / step + 1, resV = (g.height - 1) / step + 1;
    const double ex = g.extentX() * unitScale, ey = g.extentY() * unitScale;
    const double d = g.spacing * unitScale;

    std::vector<Vertex> verts(size_t(resU) * resV);
    bmin_ = glm::vec3(1e30f); bmax_ = glm::vec3(-1e30f);
    for (int b = 0; b < resV; ++b)
        for (int a = 0; a < resU; ++a) {
            const int x = a * step, y = b * step;
            const double u = double(x) / (g.width - 1), v = double(y) / (g.height - 1);
            Vertex& vt = verts[size_t(b) * resU + a];
            vt.pos = glm::vec3(float((u - 0.5) * ex), float((v - 0.5) * ey), float(g.at(x, y) * unitScale));
            // Normal from central differences of the height field.
            const int xl = std::max(x - 1, 0), xr = std::min(x + 1, g.width - 1);
            const int yd = std::max(y - 1, 0), yu = std::min(y + 1, g.height - 1);
            const double dzdx = (g.at(xr, y) - g.at(xl, y)) * unitScale / ((xr - xl) * d);
            const double dzdy = (g.at(x, yu) - g.at(x, yd)) * unitScale / ((yu - yd) * d);
            vt.normal = glm::normalize(glm::vec3(float(-dzdx), float(-dzdy), 1.0f));
            vt.uv = glm::vec2(float(u), float(v));
            bmin_ = glm::min(bmin_, vt.pos); bmax_ = glm::max(bmax_, vt.pos);
        }
    rawMesh_.upload(verts, gridIndices(resU, resV));
}

static float bilinear(const HeightGrid& g, double u, double v) {
    const double fx = std::clamp(u, 0.0, 1.0) * (g.width - 1), fy = std::clamp(v, 0.0, 1.0) * (g.height - 1);
    const int x0 = std::min(int(fx), g.width - 2), y0 = std::min(int(fy), g.height - 2);
    const double tx = fx - x0, ty = fy - y0;
    const double a = g.at(x0, y0) * (1 - tx) + g.at(x0 + 1, y0) * tx;
    const double b = g.at(x0, y0 + 1) * (1 - tx) + g.at(x0 + 1, y0 + 1) * tx;
    return float(a * (1 - ty) + b * ty);
}

void TerrainRenderer::setSurface(const BSplineSurface& surf, int tessRes, const HeightGrid* grid, double unitScale,
                                 const BSplineSurface* reference) {
    const Tessellation t = surf.tessellate(tessRes, tessRes);
    if (reference && reference->numU() > 0 && refTess_.resU != tessRes) refTess_ = reference->tessellate(tessRes, tessRes);
    static const Tessellation kNone;
    const Tessellation& ref = reference ? refTess_ : kNone;
    std::vector<Vertex> verts(t.positions.size());
    for (size_t k = 0; k < verts.size(); ++k) {
        verts[k].pos = t.positions[k];
        verts[k].normal = t.normals[k];
        verts[k].uv = t.uvs[k];
        if (grid) verts[k].scalar = t.positions[k].z / float(unitScale) - bilinear(*grid, t.uvs[k].x, t.uvs[k].y);
        verts[k].color = glm::vec4(ref.positions.empty() ? 0.0f : (t.positions[k].z - ref.positions[k].z) / float(unitScale), 0, 0, 1);
    }
    surfaceMesh_.upload(verts, gridIndices(t.resU, t.resV));
}

void TerrainRenderer::setControlNet(const BSplineSurface& surf) {
    // Control net: lines along u and v, plus the points themselves.
    std::vector<Vertex> pts, lines;
    const int nu = surf.numU(), nv = surf.numV();
    auto vtx = [&](int i, int j) { Vertex v{}; v.pos = glm::vec3(surf.ctrl(i, j)); return v; };
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            pts.push_back(vtx(i, j));
            if (i + 1 < nu) { lines.push_back(vtx(i, j)); lines.push_back(vtx(i + 1, j)); }
            if (j + 1 < nv) { lines.push_back(vtx(i, j)); lines.push_back(vtx(i, j + 1)); }
        }
    netPoints_.upload(pts, {});
    netLines_.upload(lines, {});
}

void TerrainRenderer::render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eye, const RenderSettings& s,
                             const ShadowInfo& shadow, const Texture2D* albedo) {
    glEnable(GL_DEPTH_TEST);
    const glm::mat4 scale = zScale(s);
    const glm::mat4 mvp = proj * view * scale;

    terrainShader_.use();
    terrainShader_.set("uMVP", mvp);
    terrainShader_.set("uModel", scale);
    terrainShader_.set("uZScale", s.exaggeration);
    terrainShader_.set("uSunDir", sunDirection(s.sunAzimuthDeg, s.sunElevationDeg));
    terrainShader_.set("uEye", eye);
    terrainShader_.set("uAmbient", s.ambient);
    terrainShader_.set("uZMin", bmin_.z);
    terrainShader_.set("uZMax", bmax_.z);
    terrainShader_.set("uErrorScale", s.errorScaleM);
    int mode = s.heightTint ? 1 : 0;
    if (s.view == TerrainView::FitError) mode = 2;
    if (s.view == TerrainView::CutFill) mode = 3;
    terrainShader_.set("uColorMode", mode);
    const bool tex = s.useTexture && albedo && albedo->valid();
    terrainShader_.set("uUseTexture", tex ? 1 : 0);
    terrainShader_.set("uTexGain", s.textureGain);
    terrainShader_.set("uEdgeFade", s.edgeFade ? s.edgeFadeWidth : 0.0f);
    terrainShader_.set("uEdgeRound", s.edgeFadeRound ? 1 : 0);
    terrainShader_.set("uAlbedoTex", 0);
    if (tex) albedo->bind(0);
    bindShadowUniforms(terrainShader_, shadow, 1, shadowMapSize_);

    glPolygonMode(GL_FRONT_AND_BACK, s.wireframe ? GL_LINE : GL_FILL);
    if (s.view == TerrainView::RawData) rawMesh_.draw(GL_TRIANGLES);
    else surfaceMesh_.draw(GL_TRIANGLES);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    if (s.showControlNet && s.view != TerrainView::RawData) {
        lineShader_.use();
        lineShader_.set("uMVP", mvp);
        glEnable(GL_PROGRAM_POINT_SIZE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        lineShader_.set("uColor", glm::vec3(0.91f, 0.69f, 0.29f));
        // Pass 1: the parts hidden behind the terrain, drawn faintly ("x-ray").
        glDisable(GL_DEPTH_TEST);
        lineShader_.set("uAlpha", 0.22f);
        lineShader_.set("uPointSize", 1.0f);
        netLines_.drawArrays(GL_LINES);
        lineShader_.set("uPointSize", 5.0f);
        netPoints_.drawArrays(GL_POINTS);
        // Pass 2: the visible parts at full strength.
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        lineShader_.set("uAlpha", 0.95f);
        lineShader_.set("uPointSize", 1.0f);
        netLines_.drawArrays(GL_LINES);
        lineShader_.set("uPointSize", 6.0f);
        netPoints_.drawArrays(GL_POINTS);
        glDepthFunc(GL_LESS);
        glDisable(GL_BLEND);
    }
}

} // namespace selene
