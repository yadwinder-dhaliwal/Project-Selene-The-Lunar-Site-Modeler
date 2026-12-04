#include "gfx/SiteRenderer.h"
#include "spline/Refinement.h"

#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace selene {

namespace {
constexpr float kPi = 3.14159265358979f;

// Colours are linear (the shader applies gamma).
const glm::vec4 kRoad(0.50f, 0.45f, 0.36f, 1.0f);
const glm::vec4 kRoadBad(0.85f, 0.07f, 0.04f, 1.0f);
const glm::vec4 kPad(0.72f, 0.72f, 0.70f, 1.0f);
const glm::vec4 kPadEdge(0.95f, 0.62f, 0.08f, 1.0f);
const glm::vec4 kPadBad(0.85f, 0.10f, 0.06f, 1.0f);
const glm::vec4 kKeepOut(0.98f, 0.55f, 0.04f, 0.9f);
const glm::vec4 kKeepOutBad(0.95f, 0.06f, 0.04f, 0.95f);
const glm::vec4 kDraft(0.10f, 0.75f, 1.00f, 0.9f);

struct Builder {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    unsigned add(const glm::vec3& p, const glm::vec3& n, const glm::vec4& c) {
        Vertex x{};
        x.pos = p; x.normal = n; x.color = c;
        v.push_back(x);
        return unsigned(v.size() - 1);
    }
    void tri(unsigned a, unsigned b, unsigned c) { idx.insert(idx.end(), {a, b, c}); }
    void quad(unsigned a, unsigned b, unsigned c, unsigned d) { tri(a, b, c); tri(a, c, d); }
    void upload(Mesh& m) const { m.upload(v, idx); }
};

// A point on the terrain at (u, v), lifted a little, with the terrain normal.
struct Draper {
    const BSplineSurface& s;
    const TerrainFrame& f;
    double liftW;
    void at(glm::dvec2 uv, glm::vec3& pos, glm::vec3& n) const {
        uv = glm::clamp(uv, glm::dvec2(0.0), glm::dvec2(1.0));
        const SurfaceSample ss = s.evalWithDerivatives(uv.x, uv.y);
        pos = glm::vec3(ss.pos + glm::dvec3(0, 0, liftW));
        n = glm::vec3(ss.normal());
    }
};

// Ribbon along centre points (u, v) with a half width in metres; three vertices across.
void ribbon(Builder& b, const Draper& d, const std::vector<glm::dvec2>& centre, double halfW,
            const std::vector<glm::vec4>& colors, bool closed = false) {
    const size_t n = centre.size();
    if (n < 2) return;
    const glm::dvec2 M = d.f.metric();
    unsigned prev[3] = {0, 0, 0}, first[3] = {0, 0, 0};
    for (size_t k = 0; k < n; ++k) {
        const glm::dvec2 a = centre[k > 0 ? k - 1 : (closed ? n - 1 : 0)] * M;
        const glm::dvec2 c = centre[k + 1 < n ? k + 1 : (closed ? 0 : n - 1)] * M;
        glm::dvec2 t = c - a;
        t = glm::length(t) > 0 ? glm::normalize(t) : glm::dvec2(1, 0);
        const glm::dvec2 side(-t.y, t.x);
        unsigned cur[3];
        for (int q = 0; q < 3; ++q) {
            const glm::dvec2 uv = centre[k] + side * (halfW * (q - 1)) / M;
            glm::vec3 p, nn;
            d.at(uv, p, nn);
            cur[q] = b.add(p, nn, colors[std::min(k, colors.size() - 1)]);
        }
        if (k > 0) for (int q = 0; q < 2; ++q) b.quad(prev[q], prev[q + 1], cur[q + 1], cur[q]);
        else for (int q = 0; q < 3; ++q) first[q] = cur[q];
        for (int q = 0; q < 3; ++q) prev[q] = cur[q];
    }
    if (closed) for (int q = 0; q < 2; ++q) b.quad(prev[q], prev[q + 1], first[q + 1], first[q]);
}

std::vector<glm::dvec2> circle(const TerrainFrame& f, const glm::dvec2& c, double rM, int segs) {
    std::vector<glm::dvec2> pts(segs);
    for (int k = 0; k < segs; ++k) {
        const double a = 2.0 * kPi * k / segs;
        pts[k] = c + rM * glm::dvec2(std::cos(a), std::sin(a)) / f.metric();
    }
    return pts;
}

void ring(Builder& b, const Draper& d, const glm::dvec2& c, double rM, double bandM, const glm::vec4& col) {
    const int segs = std::clamp(int(rM / 8.0), 48, 256);
    ribbon(b, d, circle(d.f, c, rM, segs), 0.5 * bandM, {col}, true);
}

void disk(Builder& b, const Draper& d, const glm::dvec2& c, double rM, const glm::vec4& col) {
    const int rings = 6, segs = 40;
    glm::vec3 p, n;
    d.at(c, p, n);
    const unsigned centre = b.add(p, n, col);
    std::vector<unsigned> prev(segs, centre);
    for (int r = 1; r <= rings; ++r) {
        std::vector<unsigned> cur(segs);
        const auto pts = circle(d.f, c, rM * r / rings, segs);
        for (int k = 0; k < segs; ++k) { d.at(pts[k], p, n); cur[k] = b.add(p, n, col); }
        for (int k = 0; k < segs; ++k) {
            const int k1 = (k + 1) % segs;
            if (r == 1) b.tri(centre, cur[k], cur[k1]);
            else b.quad(prev[k], cur[k], cur[k1], prev[k1]);
        }
        prev = cur;
    }
}

// ---- Structure models, in metres, z up, origin at ground level ------------------------------

void box(Builder& b, const glm::vec3& lo, const glm::vec3& hi, const glm::vec4& col) {
    const glm::vec3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const auto& n : N) {
        // Two axes spanning the face.
        const glm::vec3 a = std::abs(n.x) > 0 ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 c = glm::cross(n, a);
        const glm::vec3 mid = 0.5f * (lo + hi), half = 0.5f * (hi - lo);
        const glm::vec3 fc = mid + n * half;
        const glm::vec3 ea = a * half, ec = c * half;
        const unsigned i0 = b.add(fc - ea - ec, n, col), i1 = b.add(fc + ea - ec, n, col);
        const unsigned i2 = b.add(fc + ea + ec, n, col), i3 = b.add(fc - ea + ec, n, col);
        b.quad(i0, i1, i2, i3);
    }
}

void cylinder(Builder& b, float r, float z0, float z1, const glm::vec4& col, int segs = 32) {
    for (int k = 0; k < segs; ++k) {
        const float a0 = 2 * kPi * k / segs, a1 = 2 * kPi * (k + 1) / segs;
        const glm::vec3 n0(std::cos(a0), std::sin(a0), 0), n1(std::cos(a1), std::sin(a1), 0);
        const unsigned i0 = b.add(n0 * r + glm::vec3(0, 0, z0), n0, col), i1 = b.add(n1 * r + glm::vec3(0, 0, z0), n1, col);
        const unsigned i2 = b.add(n1 * r + glm::vec3(0, 0, z1), n1, col), i3 = b.add(n0 * r + glm::vec3(0, 0, z1), n0, col);
        b.quad(i0, i1, i2, i3);
    }
}

void dome(Builder& b, float r, float z0, const glm::vec4& col, int segs = 32, int rings = 8) {
    for (int j = 0; j < rings; ++j) {
        const float t0 = 0.5f * kPi * j / rings, t1 = 0.5f * kPi * (j + 1) / rings;
        for (int k = 0; k < segs; ++k) {
            const float a0 = 2 * kPi * k / segs, a1 = 2 * kPi * (k + 1) / segs;
            auto P = [&](float t, float a) { return glm::vec3(std::cos(t) * std::cos(a), std::cos(t) * std::sin(a), std::sin(t)); };
            const glm::vec3 p00 = P(t0, a0), p01 = P(t0, a1), p11 = P(t1, a1), p10 = P(t1, a0);
            const glm::vec3 o(0, 0, z0);
            b.quad(b.add(o + p00 * r, p00, col), b.add(o + p01 * r, p01, col), b.add(o + p11 * r, p11, col), b.add(o + p10 * r, p10, col));
        }
    }
}
} // namespace

void SiteRenderer::init(const std::string& shaderDir) {
    siteShader_.load(shaderDir, "site");
    depthShader_.load(shaderDir, "depth");

    // Habitat: a 16 m wide cylindrical module with a domed roof, gold band, on a low plinth.
    Builder h;
    const glm::vec4 white(0.80f, 0.80f, 0.78f, 1), gold(0.85f, 0.55f, 0.12f, 1), grey(0.35f, 0.35f, 0.36f, 1);
    cylinder(h, 9.0f, -2.0f, 0.6f, grey);
    box(h, {-9.5f, -9.5f, 0.5f}, {9.5f, 9.5f, 0.6f}, grey);
    cylinder(h, 8.0f, 0.6f, 4.0f, white);
    cylinder(h, 8.05f, 4.0f, 5.0f, gold);
    dome(h, 8.0f, 5.0f, white);
    box(h, {7.5f, -1.5f, 0.6f}, {11.0f, 1.5f, 3.2f}, white);   // airlock
    h.upload(habitat_);

    // Solar array: a mast and a vertical panel that turns to face the Sun's azimuth
    // (at the poles the Sun stays near the horizon, so vertical arrays are the usual design).
    Builder sb;
    box(sb, {-0.4f, -0.4f, -1.0f}, {0.4f, 0.4f, 14.0f}, grey);
    box(sb, {-2.0f, -2.0f, -1.0f}, {2.0f, 2.0f, 0.4f}, grey);
    sb.upload(solarBase_);
    Builder sp;
    const glm::vec4 cell(0.06f, 0.10f, 0.30f, 1), frame(0.55f, 0.55f, 0.58f, 1);
    box(sp, {0.5f, -6.0f, 5.0f}, {0.8f, 6.0f, 13.5f}, frame);
    box(sp, {0.45f, -5.8f, 5.2f}, {0.85f, 5.8f, 13.3f}, cell);
    sp.upload(solarPanel_);

    // Antenna: a 10 m mast on a footing with a round dish on top.
    Builder an;
    box(an, {-1.5f, -1.5f, -1.0f}, {1.5f, 1.5f, 0.4f}, grey);
    box(an, {-0.3f, -0.3f, 0.0f}, {0.3f, 0.3f, 10.0f}, grey);
    dome(an, 2.5f, 10.0f, white, 24, 4);
    an.upload(antenna_);
}

void SiteRenderer::rebuild(const Site& site, const SiteReport& rep, const BSplineSurface& s, const TerrainFrame& f,
                           const SiteVisualSettings& vis) {
    const Draper d{s, f, vis.liftM * f.unitScale};

    Builder rb;
    for (size_t r = 0; r < site.roads.size() && r < rep.roadSamples.size(); ++r) {
        const auto& smp = rep.roadSamples[r];
        std::vector<glm::dvec2> c;
        std::vector<glm::vec4> col;
        for (size_t k = 0; k < smp.size(); ++k) {
            c.push_back(smp[k].uv);
            col.push_back(rep.roadSampleBad[r][k] ? kRoadBad : kRoad);
        }
        ribbon(rb, d, c, 0.5 * site.roads[r].widthM, col);
    }
    rb.upload(roads_);

    Builder pb, kb;
    for (size_t i = 0; i < site.pads.size(); ++i) {
        const Pad& p = site.pads[i];
        const bool bad = i < rep.padBad.size() && rep.padBad[i];
        disk(pb, d, p.uv, p.radiusM, bad ? kPadBad : kPad);
        ring(pb, d, p.uv, p.radiusM * 0.93, std::max(4.0, p.radiusM * 0.08), kPadEdge);
        ring(pb, d, p.uv, p.radiusM * 0.45, std::max(3.0, p.radiusM * 0.05), kPadEdge);
        if (vis.showKeepOut) {
            const bool breached = i < rep.keepOutBreached.size() && rep.keepOutBreached[i];
            ring(kb, d, p.uv, p.outerRadiusM(), std::max(12.0, p.outerRadiusM() * 0.025), breached ? kKeepOutBad : kKeepOut);
        }
    }
    pb.upload(pads_);
    kb.upload(keepOut_);

    instances_.clear();
    for (size_t k = 0; k < site.structures.size(); ++k) {
        const Structure& st = site.structures[k];
        const glm::dvec2 uv = glm::clamp(st.uv, glm::dvec2(0.0), glm::dvec2(1.0));
        const SurfaceSample ss = s.evalWithDerivatives(uv.x, uv.y);
        instances_.push_back({st.kind, glm::vec3(ss.pos), glm::vec3(ss.normal()), float(st.headingDeg),
                              k < rep.structureBad.size() && rep.structureBad[k] != 0});
    }
}

void SiteRenderer::setDraftRoad(const std::vector<glm::dvec2>& pts, double widthM, const BSplineSurface& s,
                                const TerrainFrame& f, const SiteVisualSettings& vis) {
    Builder b;
    const Draper d{s, f, (vis.liftM + 0.5) * f.unitScale};
    const double marker = std::max(30.0, widthM);
    for (const auto& p : pts) ring(b, d, p, marker, marker * 0.5, kDraft);
    if (pts.size() >= 2) {
        Road r;
        r.points = pts;
        r.widthM = widthM;
        r.rebuild(f);
        if (r.valid()) {
            std::vector<glm::dvec2> c;
            for (const auto& smp : sampleRoad(r, s, f, 10.0)) c.push_back(smp.uv);
            ribbon(b, d, c, 0.5 * widthM, {glm::vec4(kDraft.r, kDraft.g, kDraft.b, 0.6f)});
        }
    }
    b.upload(draft_);
}

void SiteRenderer::setCursor(bool visible, const glm::dvec2& uv, double radiusM, double outerM, const glm::vec3& color,
                             const BSplineSurface& s, const TerrainFrame& f, const SiteVisualSettings& vis) {
    Builder b;
    if (visible) {
        const Draper d{s, f, (vis.liftM + 1.0) * f.unitScale};
        const glm::vec4 c(color, 0.95f);
        ring(b, d, uv, radiusM, std::max(6.0, radiusM * 0.04), c);
        if (outerM > radiusM) ring(b, d, uv, outerM, std::max(6.0, outerM * 0.02), glm::vec4(color, 0.5f));
        ring(b, d, uv, std::max(4.0, radiusM * 0.03), std::max(4.0, radiusM * 0.03), c);   // centre dot
    }
    b.upload(cursor_);
}

glm::mat4 SiteRenderer::instanceModel(const Instance& in, const RenderSettings& rs, const SiteVisualSettings& vis,
                                      double unitScale) const {
    const glm::vec3 p(in.pos.x, in.pos.y, in.pos.z * rs.exaggeration);
    glm::mat4 M = glm::translate(glm::mat4(1.0f), p);
    if (in.kind == StructureKind::Habitat) {
        // Align the module to the (displayed) terrain normal.
        const glm::vec3 n = glm::normalize(glm::vec3(in.normal.x, in.normal.y, in.normal.z / rs.exaggeration));
        const glm::vec3 x0 = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
        const glm::vec3 y0 = glm::cross(n, x0);
        glm::mat4 R(1.0f);
        R[0] = glm::vec4(x0, 0); R[1] = glm::vec4(y0, 0); R[2] = glm::vec4(n, 0);
        M = M * R * glm::rotate(glm::mat4(1.0f), glm::radians(in.headingDeg), glm::vec3(0, 0, 1));
    }
    const float sc = vis.structureScale * float(unitScale);
    return M * glm::scale(glm::mat4(1.0f), glm::vec3(sc));
}

void SiteRenderer::drawStructures(const Shader& sh, const glm::mat4& vp, const RenderSettings& rs,
                                  const SiteVisualSettings& vis, double unitScale, bool depthOnly) {
    if (!vis.showStructures) return;
    const glm::vec3 sun = sunDirection(rs.sunAzimuthDeg, rs.sunElevationDeg);
    const float sunAz = std::atan2(sun.y, sun.x);
    for (const auto& in : instances_) {
        const glm::mat4 M = instanceModel(in, rs, vis, unitScale);
        sh.set("uMVP", vp * M);
        if (!depthOnly) {
            sh.set("uModel", M);
            sh.set("uTint", glm::vec4(0.9f, 0.1f, 0.05f, in.bad ? 0.55f : 0.0f));
        }
        if (in.kind == StructureKind::Habitat) { habitat_.draw(GL_TRIANGLES); continue; }
        if (in.kind == StructureKind::Antenna) { antenna_.draw(GL_TRIANGLES); continue; }
        solarBase_.draw(GL_TRIANGLES);
        // Panel faces the Sun: its +x normal points at the Sun's azimuth.
        const glm::mat4 Mp = M * glm::rotate(glm::mat4(1.0f), sunAz, glm::vec3(0, 0, 1));
        sh.set("uMVP", vp * Mp);
        if (!depthOnly) sh.set("uModel", Mp);
        solarPanel_.draw(GL_TRIANGLES);
    }
}

void SiteRenderer::render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eye, const RenderSettings& rs,
                          const SiteVisualSettings& vis, const ShadowInfo& shadow, int shadowSize, double unitScale) {
    const glm::mat4 scale = glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, rs.exaggeration));
    const glm::mat4 vp = proj * view;
    siteShader_.use();
    siteShader_.set("uSunDir", sunDirection(rs.sunAzimuthDeg, rs.sunElevationDeg));
    siteShader_.set("uEye", eye);
    siteShader_.set("uAmbient", rs.ambient);
    siteShader_.set("uZScale", rs.exaggeration);
    bindShadowUniforms(siteShader_, shadow, 1, shadowSize);

    // Draped overlays: drawn slightly toward the camera so they win the depth test against the ground.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.0f, -8.0f);
    siteShader_.set("uMVP", vp * scale);
    siteShader_.set("uModel", scale);
    siteShader_.set("uDraped", 1);
    siteShader_.set("uTint", glm::vec4(0.0f));
    siteShader_.set("uEmissive", 0.15f);
    roads_.draw(GL_TRIANGLES);
    pads_.draw(GL_TRIANGLES);
    siteShader_.set("uEmissive", 0.75f);
    keepOut_.draw(GL_TRIANGLES);
    siteShader_.set("uEmissive", 1.0f);
    draft_.draw(GL_TRIANGLES);
    cursor_.draw(GL_TRIANGLES);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_BLEND);

    siteShader_.set("uDraped", 0);
    siteShader_.set("uEmissive", 0.0f);
    drawStructures(siteShader_, vp, rs, vis, unitScale, false);
    glDepthFunc(GL_LESS);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

void SiteRenderer::renderDepth(const glm::mat4& lightVP, const RenderSettings& rs, const SiteVisualSettings& vis,
                               double unitScale) {
    depthShader_.use();
    glDisable(GL_CULL_FACE);
    drawStructures(depthShader_, lightVP, rs, vis, unitScale, true);
}

} // namespace selene
