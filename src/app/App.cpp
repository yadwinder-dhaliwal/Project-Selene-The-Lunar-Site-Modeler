#include "app/App.h"
#include "gfx/Frame.h"
#include "site/RoadCheck.h"
#include "site/Site.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

namespace selene {

static const ImVec4 kGold(0.91f, 0.69f, 0.29f, 1.0f);
static const ImVec4 kRed(0.95f, 0.35f, 0.30f, 1.0f);
static const ImVec4 kGreen(0.45f, 0.85f, 0.55f, 1.0f);

App::App(std::string rootDir) : root_(std::move(rootDir)) {}

App::~App() {
    // Delete GL objects while the context still exists.
    albedo_.release();
    shadow_.reset();
    siteRenderer_.reset();
    sky_.reset();
    renderer_.reset();
    if (window_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        glfwDestroyWindow(window_);
    }
    glfwTerminate();
}

void App::setFullscreen(bool on) {
    if (!window_ || on == fullscreen_) return;
    if (on) {
        glfwGetWindowPos(window_, &winX_, &winY_);
        glfwGetWindowSize(window_, &winW_, &winH_);
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
        if (!mode) return;
        // The monitor's current mode, so the screen doesn't change resolution ("windowed fullscreen").
        glfwSetWindowMonitor(window_, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window_, nullptr, winX_, winY_, winW_, winH_, 0);
    }
    fullscreen_ = on;
    glfwSwapInterval(1);   // some drivers reset vsync when the window changes monitor
}

void App::onScroll(GLFWwindow* w, double, double dy) {
    auto* app = static_cast<App*>(glfwGetWindowUserPointer(w));
    if (app && !ImGui::GetIO().WantCaptureMouse) app->pendingScroll_ += float(dy);
}

void App::initWindow() {
    glfwSetErrorCallback([](int code, const char* msg) { std::fprintf(stderr, "GLFW error %d: %s\n", code, msg); });
    if (!glfwInit()) throw std::runtime_error("glfwInit failed");
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    window_ = glfwCreateWindow(1440, 900, "Project Selene - Lunar Site Modeler", nullptr, nullptr);
    if (!window_) throw std::runtime_error("could not create an OpenGL 4.1 window");
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);
    if (!gladLoadGL(glfwGetProcAddress)) throw std::runtime_error("failed to load OpenGL functions");

    setFullscreen(true);   // start fullscreen on the monitor (F11 switches back to a window)

    glfwSetWindowUserPointer(window_, this);
    glfwSetScrollCallback(window_, onScroll);   // set before ImGui so ImGui chains to it

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    // Neutral dark-grey theme with low-Sun gold accents (sliders, checkmarks, active items).
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 8.0f; st.ChildRounding = 6.0f; st.FrameRounding = 5.0f; st.PopupRounding = 6.0f;
    st.GrabRounding = 5.0f; st.ScrollbarRounding = 6.0f;
    st.WindowPadding = ImVec2(10, 10); st.FramePadding = ImVec2(8, 4); st.ItemSpacing = ImVec2(8, 6);
    st.WindowBorderSize = 1.0f; st.FrameBorderSize = 0.0f; st.GrabMinSize = 10.0f;
    auto grey = [](float v, float a = 1.0f) { return ImVec4(v, v, v * 1.06f, a); };
    const ImVec4 goldSoft(kGold.x, kGold.y, kGold.z, 0.45f);
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.90f, 0.90f, 0.88f, 1.0f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.52f, 0.52f, 0.55f, 1.0f);
    c[ImGuiCol_WindowBg]             = grey(0.095f, 0.92f);
    c[ImGuiCol_ChildBg]              = grey(0.0f, 0.0f);
    c[ImGuiCol_PopupBg]              = grey(0.085f, 0.97f);
    c[ImGuiCol_Border]               = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    c[ImGuiCol_FrameBg]              = grey(0.17f);
    c[ImGuiCol_FrameBgHovered]       = grey(0.22f);
    c[ImGuiCol_FrameBgActive]        = grey(0.26f);
    c[ImGuiCol_TitleBg]              = grey(0.07f);
    c[ImGuiCol_TitleBgActive]        = grey(0.12f);
    c[ImGuiCol_TitleBgCollapsed]     = grey(0.07f, 0.8f);
    c[ImGuiCol_Header]               = grey(0.19f);
    c[ImGuiCol_HeaderHovered]        = grey(0.25f);
    c[ImGuiCol_HeaderActive]         = grey(0.29f);
    c[ImGuiCol_Button]               = grey(0.20f);
    c[ImGuiCol_ButtonHovered]        = grey(0.27f);
    c[ImGuiCol_ButtonActive]         = goldSoft;
    c[ImGuiCol_SliderGrab]           = kGold;                                 // low-Sun gold
    c[ImGuiCol_SliderGrabActive]     = ImVec4(1.0f, 0.80f, 0.40f, 1.0f);
    c[ImGuiCol_CheckMark]            = kGold;
    c[ImGuiCol_Separator]            = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    c[ImGuiCol_SeparatorHovered]     = goldSoft;
    c[ImGuiCol_SeparatorActive]      = kGold;
    c[ImGuiCol_ResizeGrip]           = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    c[ImGuiCol_ResizeGripHovered]    = goldSoft;
    c[ImGuiCol_ResizeGripActive]     = kGold;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.0f, 0.0f, 0.0f, 0.15f);
    c[ImGuiCol_ScrollbarGrab]        = grey(0.28f);
    c[ImGuiCol_ScrollbarGrabHovered] = grey(0.34f);
    c[ImGuiCol_ScrollbarGrabActive]  = grey(0.40f);
    c[ImGuiCol_TextSelectedBg]       = goldSoft;
    // Use a proper system font instead of ImGui's pixel font, scaled for high-DPI screens.
    float xscale = 1.0f, yscale = 1.0f;
    glfwGetWindowContentScale(window_, &xscale, &yscale);
    ImGuiIO& io = ImGui::GetIO();
    const char* fontCandidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",                         // Windows
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",        // Ubuntu
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",      // most Linux
        "/System/Library/Fonts/SFNS.ttf"};                      // macOS
    for (const char* f : fontCandidates)
        if (fs::exists(f)) { io.Fonts->AddFontFromFileTTF(f, 16.0f * xscale); break; }
    st.ScaleAllSizes(xscale);
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 410");

    glEnable(GL_MULTISAMPLE);
}

// ---------------------------------------------------------------------------------------------
// Data and terrain
// ---------------------------------------------------------------------------------------------

void App::scanDatasets() {
    datasets_.clear();
    const fs::path dataDir = fs::path(root_) / "data";
    if (fs::exists(dataDir))
        for (const auto& e : fs::directory_iterator(dataDir))
            if (e.path().extension() == ".hdr")
                datasets_.push_back((e.path().parent_path() / e.path().stem()).string());
    std::sort(datasets_.begin(), datasets_.end());
}

void App::loadDataset(const std::string& basePath) {
    grid_ = HeightGrid::load(basePath);
    datasetPath_ = basePath;
    renderer_->setRawGrid(grid_, kUnitScale);
    // Orbital image draped through (u, v): <base>.png (LROC crop, or the synthetic albedo).
    albedo_.load(basePath + ".png");
    site_ = Site{};
    draft_.clear();
    undo_.clear(); redo_.clear();
    rebuildHierarchy();
    camera_.frame(renderer_->boundsMin(), renderer_->boundsMax());
    status_ = "Loaded " + fs::path(basePath).filename().string() + (albedo_.valid() ? " (with image)" : "");
}

void App::rebuildHierarchy(bool reapplyEarthworks) {
    // Keep the finest level within the data's resolution.
    const int maxN = std::min(grid_.width, grid_.height);
    baseCtrl_ = std::clamp(baseCtrl_, 4, std::max(4, maxN));
    while (numLevels_ > 1 && MultiresSurface::levelCounts(baseCtrl_, numLevels_).back() > maxN) --numLevels_;
    const double aspect = double(grid_.height) / double(grid_.width);
    const int baseV = std::max(4, int(std::lround(baseCtrl_ * aspect)));
    ms_.build(grid_, baseCtrl_, baseV, numLevels_, kUnitScale, &fitStats_);
    reference_ = ms_.surface(ms_.finest());
    renderer_->invalidateReference();
    editLevel_ = std::clamp(editLevel_, 0, ms_.finest());
    if (viewLevel_ > ms_.finest()) viewLevel_ = -1;
    if (reapplyEarthworks) reapplySiteEarthworks();
    undo_.clear(); redo_.clear();
    terrainChanged(true);
}

void App::reapplySiteEarthworks() {
    const TerrainFrame f = frame();
    for (const auto& p : site_.pads) flattenPad(ms_, p, f, padFalloff_);
    for (const auto& r : site_.roads)
        if (r.graded) { GradeOptions g = grade_; g.maxGradeDeg = rules_.maxRoadGradeDeg; gradeRoad(ms_, r, f, g); }
}

const BSplineSurface& App::displaySurface() const { return display_; }

void App::terrainChanged(bool final) {
    terrain_ = ms_.surface(ms_.finest());
    display_ = displayLevel() == ms_.finest() ? terrain_ : ms_.surface(displayLevel());
    renderer_->setSurface(display_, tessRes_, &grid_, kUnitScale, &reference_);
    renderer_->setControlNet(ms_.surface(editLevel()));
    if (final) earthworks_ = earthworks(reference_, terrain_, frame(), 160);
    siteChanged();
}

void App::siteChanged() {
    const TerrainFrame f = frame();
    report_ = checkSite(site_, terrain_, f, rules_);
    siteRenderer_->rebuild(site_, report_, display_, f, vis_);
    siteRenderer_->setDraftRoad(draft_, roadWidth_, display_, f, vis_);
}

void App::pushUndo() {
    undo_.push_back({ms_.saveOffsets(), site_});
    if (undo_.size() > 40) undo_.pop_front();
    redo_.clear();
}

void App::undo() {
    if (undo_.empty()) { status_ = "Nothing to undo"; return; }
    redo_.push_back({ms_.saveOffsets(), site_});
    ms_.restoreOffsets(undo_.back().offsets);
    site_ = undo_.back().site;
    undo_.pop_back();
    terrainChanged(true);
    status_ = "Undo";
}

void App::redo() {
    if (redo_.empty()) { status_ = "Nothing to redo"; return; }
    undo_.push_back({ms_.saveOffsets(), site_});
    ms_.restoreOffsets(redo_.back().offsets);
    site_ = redo_.back().site;
    redo_.pop_back();
    terrainChanged(true);
    status_ = "Redo";
}

// ---------------------------------------------------------------------------------------------
// Picking and tools
// ---------------------------------------------------------------------------------------------

bool App::pick(double mx, double my, glm::dvec2& uv) const {
    int w, h;
    glfwGetWindowSize(window_, &w, &h);
    if (w <= 0 || h <= 0) return false;
    const glm::mat4 proj = camera_.projection(float(w) / float(h));
    const glm::mat4 inv = glm::inverse(proj * camera_.view());
    const float nx = float(2.0 * mx / w - 1.0), ny = float(1.0 - 2.0 * my / h);
    glm::vec4 a = inv * glm::vec4(nx, ny, -1.0f, 1.0f), b = inv * glm::vec4(nx, ny, 1.0f, 1.0f);
    a /= a.w; b /= b.w;
    // The view shows z scaled by the exaggeration; undo that so the ray lives in surface space.
    const double e = settings_.exaggeration;
    const glm::dvec3 o(a.x, a.y, a.z / e), d = glm::normalize(glm::dvec3(b.x - a.x, b.y - a.y, (b.z - a.z) / e));
    double u, v;
    glm::dvec3 hit;
    if (!raycastSurface(display_, o, d, u, v, hit)) return false;
    uv = {u, v};
    return true;
}

void App::focusOn(const glm::dvec2& uv) {
    const glm::dvec3 p = terrain_.eval(std::clamp(uv.x, 0.0, 1.0), std::clamp(uv.y, 0.0, 1.0));
    camera_.target = glm::vec3(float(p.x), float(p.y), float(p.z) * settings_.exaggeration);
    camera_.distance = std::min(camera_.distance, 6.0f);
}

void App::toolClick(const glm::dvec2& uv) {
    const TerrainFrame f = frame();
    switch (tool_) {
    case Tool::Road:
        if (!draft_.empty()) {
            const SegmentCheck c = checkRoadSegment(terrain_, draft_.back(), uv,
                 rules_.maxRoadGradeDeg, rules_.vehicleMaxSlopeDeg, kUnitScale);
            if (c.level == SegmentCheck::Extreme && !ImGui::GetIO().KeyShift) {
                char buf[200];
                std::snprintf(buf, sizeof buf,
                            "Segment refused: avg %.1f deg, max %.1f deg (limit %.0f). Needs >= %.1f km of road. Shift+click to force.",
                            c.avgGradeDeg, c.maxGradeDeg, rules_.maxRoadGradeDeg, c.minRouteM / 1000.0);
                status_ = buf;
                break;
            }
        }
        draft_.push_back(uv);
        siteRenderer_->setDraftRoad(draft_, roadWidth_, display_, f, vis_);
        status_ = "Road: " + std::to_string(draft_.size()) + " points (Enter to finish, Backspace to undo a point)";
        break;
    
    case Tool::Pad: {
        pushUndo();
        Pad p;
        p.uv = uv; p.radiusM = padRadius_; p.keepOutM = padKeepOut_; p.levelPad = padLevel_;
        site_.pads.push_back(p);
        if (padFlatten_) flattenPad(ms_, p, f, padFalloff_);
        terrainChanged(true);
        status_ = "Pad " + std::to_string(site_.pads.size()) + " placed" + (padFlatten_ ? " and flattened" : "");
        break;
    }
    case Tool::Habitat:
    case Tool::SolarArray:
    case Tool::Antenna: {
        pushUndo();
        Structure s;
        s.kind = tool_ == Tool::Habitat ? StructureKind::Habitat
               : tool_ == Tool::Antenna ? StructureKind::Antenna : StructureKind::SolarArray;
        s.uv = uv;
        s.headingDeg = structureHeading_;
        site_.structures.push_back(s);
        siteChanged();
        status_ = std::string(s.name()) + " placed";
        break;
    }
    case Tool::Erase: eraseAt(uv); break;
    default: break;
    }
}

void App::finishRoad() {
    if (draft_.size() < 2) { status_ = "A road needs at least two points"; return; }
    pushUndo();
    Road r;
    r.points = draft_;
    r.widthM = roadWidth_;
    const TerrainFrame f = frame();
    try { r.rebuild(f); } catch (const std::exception& e) { status_ = e.what(); undo_.pop_back(); return; }
    draft_.clear();
    if (autoGrade_) {
        GradeOptions g = grade_;
        g.maxGradeDeg = rules_.maxRoadGradeDeg;
        gradeRoad(ms_, r, f, g);
        r.graded = true;
    }
    site_.roads.push_back(r);
    terrainChanged(true);
    char buf[128];
    std::snprintf(buf, sizeof buf, "Road %zu: %.2f km, max grade %.1f deg%s", site_.roads.size(),
                  report_.roadLengthM.back() / 1000.0, report_.roadMaxGradeDeg.back(), r.graded ? " (graded)" : "");
    status_ = buf;
}

void App::eraseAt(const glm::dvec2& uv) {
    const TerrainFrame f = frame();
    auto dist = [&](const glm::dvec2& a) { return glm::length(f.toMetres(a - uv)); };
    const double tol = 40.0 + 4.0 * vis_.structureScale;
    for (size_t k = 0; k < site_.structures.size(); ++k)
        if (dist(site_.structures[k].uv) < site_.structures[k].footprintM() * vis_.structureScale + tol) {
            pushUndo();
            site_.structures.erase(site_.structures.begin() + long(k));
            siteChanged();
            status_ = "Structure removed";
            return;
        }
    for (size_t k = 0; k < site_.roads.size() && k < report_.roadSamples.size(); ++k)
        for (const auto& s : report_.roadSamples[k])
            if (dist(s.uv) < 0.5 * site_.roads[k].widthM + tol) {
                pushUndo();
                site_.roads.erase(site_.roads.begin() + long(k));
                siteChanged();
                status_ = "Road removed (its grading stays; Ctrl+Z restores both)";
                return;
            }
    for (size_t k = 0; k < site_.pads.size(); ++k)
        if (dist(site_.pads[k].uv) < site_.pads[k].radiusM + tol) {
            pushUndo();
            site_.pads.erase(site_.pads.begin() + long(k));
            siteChanged();
            status_ = "Pad removed (its flattening stays; Ctrl+Z restores both)";
            return;
        }
    status_ = "Nothing to erase here";
}

void App::updateCursor() {
    const TerrainFrame f = frame();
    double r = 0, outer = 0;
    glm::vec3 col(0.2f, 0.85f, 1.0f);
    switch (tool_) {
    case Tool::Sculpt:
        r = sculptRadius_ * std::max(ms_.spacingX(editLevel()), ms_.spacingY(editLevel())) / kUnitScale;
        col = glm::vec3(0.95f, 0.75f, 0.25f);
        break;
    case Tool::Road:
        r = std::max(15.0, 0.5 * roadWidth_);
        if (hoverCheckValid_)
            col = hoverCheck_.level == SegmentCheck::Ok    ? glm::vec3(0.30f, 0.85f, 0.45f)
                : hoverCheck_.level == SegmentCheck::Steep ? glm::vec3(0.95f, 0.75f, 0.25f)
                                                           : glm::vec3(1.00f, 0.30f, 0.25f);
        break;
    case Tool::Pad: r = padRadius_; outer = padRadius_ + padKeepOut_; break;
    case Tool::Habitat: case Tool::SolarArray: case Tool::Antenna: r = 12.0 * vis_.structureScale; break;
    case Tool::Erase: r = 60.0; col = glm::vec3(1.0f, 0.3f, 0.25f); break;
    default: break;
    }
    const bool show = tool_ != Tool::Navigate && (hoverValid_ || sculpting_);
    siteRenderer_->setCursor(show, sculpting_ ? sculptUv_ : hoverUv_, r, outer, col, display_, f, vis_);
}

bool App::toScreen(const glm::dvec2& uv, glm::vec2& out) const {
    const ImGuiIO& io = ImGui::GetIO();
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (w <= 0 || h <= 0) return false;
    const glm::mat4 vp = camera_.projection(w / h) * camera_.view();
    const glm::dvec3 p = display_.eval(std::clamp(uv.x, 0.0, 1.0), std::clamp(uv.y, 0.0, 1.0));
    const glm::vec4 c = vp * glm::vec4(float(p.x), float(p.y), float(p.z) * settings_.exaggeration, 1.0f);
    if (c.w <= 0.0f) return false;                                   // behind the camera
    out = glm::vec2((c.x / c.w * 0.5f + 0.5f) * w, (0.5f - c.y / c.w * 0.5f) * h);
    return true;
}

bool App::findRoadPoint(double mx, double my, int& road, int& point) const {
    // Pick in screen space so grabbing feels the same at any zoom.
    const double tolPx = 14.0;   // pixels
    double best = tolPx * tolPx;
    bool found = false;
    glm::vec2 s;
    auto test = [&](const glm::dvec2& uv, int r, int i) {
        if (!toScreen(uv, s)) return;
        const double d2 = (s.x - mx) * (s.x - mx) + (s.y - my) * (s.y - my);
        if (d2 < best) { best = d2; road = r; point = i; found = true; }
    };
    for (size_t i = 0; i < draft_.size(); ++i) test(draft_[i], -1, int(i));
    for (size_t k = 0; k < site_.roads.size(); ++k)
        for (size_t i = 0; i < site_.roads[k].points.size(); ++i) test(site_.roads[k].points[i], int(k), int(i));
    return found;
}

void App::drawRoadPreview() {
    // Road tool: show every road point as a handle that can be dragged.
    if (tool_ == Tool::Road) {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        glm::vec2 s;
        auto handle = [&](const glm::dvec2& uv, bool draft, bool active) {
            if (!toScreen(uv, s)) return;
            const float r = active ? 7.0f : 5.0f;
            const ImU32 fill = active ? IM_COL32(255, 210, 80, 255) : draft ? IM_COL32(255, 255, 255, 235) : IM_COL32(120, 200, 255, 235);
            dl->AddCircleFilled(ImVec2(s.x, s.y), r, fill);
            dl->AddCircle(ImVec2(s.x, s.y), r, IM_COL32(0, 0, 0, 170), 0, 1.5f);
        };
        for (size_t k = 0; k < site_.roads.size(); ++k)
            for (size_t i = 0; i < site_.roads[k].points.size(); ++i)
                handle(site_.roads[k].points[i], false, dragRoad_ == int(k) && dragPoint_ == int(i));
        for (size_t i = 0; i < draft_.size(); ++i) handle(draft_[i], true, dragRoad_ == -1 && dragPoint_ == int(i));
    }

    if (!hoverCheckValid_ || draft_.empty()) return;
    const SegmentCheck& c = hoverCheck_;

    const ImU32 col = c.level == SegmentCheck::Ok    ? IM_COL32( 80, 220, 120, 255)
                    : c.level == SegmentCheck::Steep ? IM_COL32(240, 190,  60, 255)
                                                     : IM_COL32(240,  70,  60, 255);

    // Line from the last road point to the cursor, projected the same way the 3D view is.
    ImGuiIO& io = ImGui::GetIO();
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (w > 0 && h > 0) {
        const glm::mat4 vp = camera_.projection(w / h) * camera_.view();
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImVec2 prev; bool havePrev = false;
        const int N = 64;
        for (int i = 0; i <= N; ++i) {
            const glm::dvec2 uv = glm::mix(draft_.back(), hoverUv_, double(i) / N);
            const glm::dvec3 p = display_.eval(std::clamp(uv.x, 0.0, 1.0), std::clamp(uv.y, 0.0, 1.0));
            const glm::vec4 clip = vp * glm::vec4(float(p.x), float(p.y), float(p.z) * settings_.exaggeration, 1.0f);
            if (clip.w <= 0.0f) { havePrev = false; continue; }      // behind the camera
            const ImVec2 s((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
            if (havePrev) dl->AddLine(prev, s, col, 3.0f);
            prev = s; havePrev = true;
        }
    }

    // Tooltip next to the cursor.
    ImGui::BeginTooltip();
    ImGui::Text("Segment %.2f km, height change %+.0f m", c.lengthM / 1000.0, c.riseM);
    ImGui::Text("Average %.1f deg, max %.1f deg (limit %.0f)", c.avgGradeDeg, c.maxGradeDeg, rules_.maxRoadGradeDeg);
    if (c.level == SegmentCheck::Steep)
        ImGui::TextColored(kGold, "%.0f m over the limit - will be flagged", c.steepLengthM);
    if (c.level == SegmentCheck::Extreme) {
        ImGui::TextColored(kRed, "Steeper than the vehicle can climb (%.0f deg).", rules_.vehicleMaxSlopeDeg);
        ImGui::Text("Needs at least %.1f km of road (switchbacks).", c.minRouteM / 1000.0);
        ImGui::TextDisabled("Shift+click to place anyway");
    }
    ImGui::EndTooltip();
}

void App::handleInput() {
    double x, y;
    glfwGetCursorPos(window_, &x, &y);
    const float dx = float(x - lastX_), dy = float(y - lastY_);
    lastX_ = x; lastY_ = y;
    ImGuiIO& io = ImGui::GetIO();

    // Esc: open the menu, close it, or back out of a confirmation. (Cancel a road with the Cancel button.)
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !io.WantTextInput) {
        if (menuOpen_) { if (menuConfirm_) menuConfirm_ = 0; else menuOpen_ = false; }
        else { menuOpen_ = true; menuConfirm_ = 0; }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) setFullscreen(!fullscreen_);

    // Keyboard shortcuts (not while typing in a text field, and not while the menu is open).
    if (!io.WantTextInput && !menuOpen_) {
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) { io.KeyShift ? redo() : undo(); }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) redo();
        if (tool_ == Tool::Road) {
            if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) finishRoad();
            if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !draft_.empty()) { draft_.pop_back(); siteChanged(); }
        }
        if (!io.KeyCtrl && !io.WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_H, false)) presentation_ = !presentation_;
        if (!io.KeyCtrl && !io.WantCaptureKeyboard) {
            const ImGuiKey keys[8] = {ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5, ImGuiKey_6, ImGuiKey_7, ImGuiKey_8};
            for (int k = 0; k < 8; ++k) if (ImGui::IsKeyPressed(keys[k], false)) tool_ = Tool(k);
        }
    }

    if (tool_ != Tool::Road) dragPoint_ = -1;   // a tool switch ends any drag
    const bool overUi = io.WantCaptureMouse && !sculpting_ && dragPoint_ < 0;
    hoverValid_ = !overUi && pick(x, y, hoverUv_);

    // Road tool: check the next segment before it's clicked.
    hoverCheckValid_ = false;
    if (tool_ == Tool::Road && hoverValid_ && !draft_.empty() && dragPoint_ < 0) {
        hoverCheck_ = checkRoadSegment(terrain_, draft_.back(), hoverUv_,
                 rules_.maxRoadGradeDeg, rules_.vehicleMaxSlopeDeg, kUnitScale);
        hoverCheckValid_ = true;
    }

    if (overUi) { pendingScroll_ = 0; leftDown_ = false; updateCursor(); return; }

    int w, h;
    glfwGetWindowSize(window_, &w, &h);
    const bool L = glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    const bool R = glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    const bool M = glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;
    const bool shift = glfwGetKey(window_, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window_, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;

    if (tool_ == Tool::Navigate) {
        if (L) camera_.rotate(dx, dy);
        if (R || M) camera_.pan(dx, dy, float(h));
    } else {
        // Tools use the left button; right drag rotates, middle (or shift + right) drag pans.
        if (R && !shift) camera_.rotate(dx, dy);
        if (M || (R && shift)) camera_.pan(dx, dy, float(h));

        if (L && !leftDown_) {                       // press
            pressX_ = x; pressY_ = y;
            if (tool_ == Tool::Sculpt && hoverValid_) { pushUndo(); sculpting_ = true; sculptUv_ = hoverUv_; }
            // Road tool: pressing on an existing point grabs it (Shift+click adds a new point instead).
            if (tool_ == Tool::Road && !shift && findRoadPoint(x, y, dragRoad_, dragPoint_)) {
                dragMoved_ = false;
                if (dragRoad_ >= 0) pushUndo();      // moving a finished road is undoable
            }
        }
        if (L && dragPoint_ >= 0 && hoverValid_ && (dx != 0.0f || dy != 0.0f)) {   // drag a road point
            if (dragRoad_ < 0) {
                if (dragPoint_ < int(draft_.size())) draft_[size_t(dragPoint_)] = hoverUv_;
            } else if (dragRoad_ < int(site_.roads.size())) {
                Road& r = site_.roads[size_t(dragRoad_)];
                r.points[size_t(dragPoint_)] = hoverUv_;
                try { r.rebuild(frame()); } catch (const std::exception& e) { status_ = e.what(); }
            }
            dragMoved_ = true;
            siteChanged();
        }
        if (L && sculpting_ && dy != 0.0f) {          // drag: up raises, down lowers
            const double spacingKm = std::max(ms_.spacingX(editLevel()), ms_.spacingY(editLevel()));
            const double metresPerPixel = sculptRate_ * spacingKm / 0.1;   // 1 m/px at 100 m spacing
            const double radiusM = sculptRadius_ * spacingKm / kUnitScale;
            sculpt(ms_, editLevel(), frame(), sculptUv_, radiusM, -dy * metresPerPixel * kUnitScale);
            terrainChanged(false);
        }
        if (!L && leftDown_) {                       // release
            if (sculpting_) { sculpting_ = false; terrainChanged(true); }
            else if (dragPoint_ >= 0) {
                const bool finished = dragRoad_ >= 0 && dragRoad_ < int(site_.roads.size());
                if (!dragMoved_) {
                    if (finished && !undo_.empty()) undo_.pop_back();   // a click without a move changes nothing
                } else if (finished && site_.roads[size_t(dragRoad_)].graded) {
                    site_.roads[size_t(dragRoad_)].graded = false;
                    status_ = "Road point moved. Its old grading stays in the terrain: Grade it again (Objects), or Ctrl+Z.";
                } else {
                    status_ = finished ? "Road point moved" : "Draft point moved";
                }
                dragPoint_ = dragRoad_ = -1;
                siteChanged();
            }
            else if (std::hypot(x - pressX_, y - pressY_) < 5.0) {
                glm::dvec2 uv;
                if (pick(x, y, uv)) toolClick(uv);
            }
        }
    }
    leftDown_ = L;
    if (pendingScroll_ != 0.0f) { camera_.zoom(pendingScroll_); pendingScroll_ = 0.0f; }
    updateCursor();
}

// ---------------------------------------------------------------------------------------------
// UI
// ---------------------------------------------------------------------------------------------

void App::drawUI() {
    drawMenu();
    if (presentation_) {
        // Presentation mode: only the scene (and the road preview while drawing), plus a faint hint.
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        const char* hint = "H: show panels";
        const ImVec2 size = ImGui::CalcTextSize(hint);
        ImGui::GetForegroundDrawList()->AddText(ImVec2(vp->Pos.x + 14, vp->Pos.y + vp->Size.y - size.y - 12),
                                                IM_COL32(255, 255, 255, 90), hint);
        drawRoadPreview();
        return;
    }

    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("Project Selene");
    ImGui::TextColored(kGold, "Lunar Site Modeler");
    ImGui::TextDisabled("Tier 1 terrain + Tier 2 site modeling");
    ImGui::Separator();
    drawTerrainPanel();
    ImGui::Separator();
    ImGui::Text("%.0f fps", ImGui::GetIO().Framerate);
    ImGui::SameLine();
    if (ImGui::SmallButton("Presentation mode (H)")) presentation_ = true;
    ImGui::SameLine();
    if (ImGui::SmallButton(fullscreen_ ? "Window (F11)" : "Fullscreen (F11)")) setFullscreen(!fullscreen_);
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
    ImGui::End();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Size.x - 12, 12), ImGuiCond_FirstUseEver, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(400, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("Site plan");
    drawSitePanel();
    ImGui::End();

    // Violations in their own window: move it anywhere, resize it to show every line.
    if (violationsWindow_) {
        ImGui::SetNextWindowSize(ImVec2(520, 320), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Violations", &violationsWindow_)) {
            if (report_.violations.empty()) ImGui::TextColored(kGreen, "All constraints satisfied.");
            else {
                ImGui::TextDisabled("%zu violations. Click one to fly there.", report_.violations.size());
                ImGui::Separator();
                drawViolationList();
            }
        }
        ImGui::End();
    }
    drawRoadPreview();
}

void App::drawTerrainPanel() {
    // ---- Data ---------------------------------------------------------------
    if (ImGui::CollapsingHeader("Data", ImGuiTreeNodeFlags_DefaultOpen)) {
        const std::string cur = fs::path(datasetPath_).filename().string();
        if (ImGui::BeginCombo("Dataset", cur.c_str())) {
            for (const auto& d : datasets_) {
                const std::string name = fs::path(d).filename().string();
                if (ImGui::Selectable(name.c_str(), d == datasetPath_)) {
                    try { loadDataset(d); } catch (const std::exception& e) { status_ = e.what(); }
                }
            }
            ImGui::EndCombo();
        }
        float lo, hi;
        grid_.range(lo, hi);
        ImGui::Text("%d x %d samples, %.0f m spacing", grid_.width, grid_.height, grid_.spacing);
        ImGui::Text("%.1f x %.1f km, heights %.0f .. %.0f m", grid_.extentX() / 1000, grid_.extentY() / 1000, lo, hi);
        if (auto it = grid_.meta.find("source"); it != grid_.meta.end()) ImGui::TextDisabled("Source: %s", it->second.c_str());
        ImGui::TextDisabled("Image: %s", albedo_.valid() ? (fs::path(datasetPath_).filename().string() + ".png").c_str() : "none");
    }

    // ---- View ---------------------------------------------------------------
    if (ImGui::CollapsingHeader("View", ImGuiTreeNodeFlags_DefaultOpen)) {
        int v = int(settings_.view);
        ImGui::RadioButton("Raw data", &v, 0); ImGui::SameLine();
        ImGui::RadioButton("Surface", &v, 1); ImGui::SameLine();
        ImGui::RadioButton("Fit error", &v, 2); ImGui::SameLine();
        ImGui::RadioButton("Cut/fill", &v, 3);
        settings_.view = TerrainView(v);
        ImGui::Checkbox("Control net", &settings_.showControlNet); ImGui::SameLine();
        ImGui::Checkbox("Wireframe", &settings_.wireframe); ImGui::SameLine();
        ImGui::Checkbox("Height colours", &settings_.heightTint);
        ImGui::Checkbox("Space sky (stars)", &settings_.spaceSky);
        ImGui::SameLine();
        ImGui::Checkbox("Fade edges", &settings_.edgeFade);
        if (settings_.edgeFade) {
            ImGui::SameLine();
            ImGui::Checkbox("Round", &settings_.edgeFadeRound);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120);
            ImGui::SliderFloat("Fade width", &settings_.edgeFadeWidth, 0.02f, 0.3f, "%.2f");
        }
        ImGui::BeginDisabled(!albedo_.valid());
        ImGui::Checkbox("Orbital image", &settings_.useTexture);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120);
        ImGui::SliderFloat("Brightness", &settings_.textureGain, 0.3f, 2.5f, "%.1f");
        ImGui::EndDisabled();
        ImGui::SliderFloat("Vertical scale", &settings_.exaggeration, 1.0f, 5.0f, "%.1fx");
        if (settings_.view == TerrainView::FitError || settings_.view == TerrainView::CutFill)
            ImGui::SliderFloat("Colour scale", &settings_.errorScaleM, 2.0f, 500.0f, "%.0f m");
        if (settings_.view == TerrainView::FitError) ImGui::TextDisabled("Blue: surface below the data, red: above.");
        if (settings_.view == TerrainView::CutFill) ImGui::TextDisabled("Blue: cut, red: fill (against the unedited fit).");
        if (ImGui::Button("Reset camera")) camera_.frame(renderer_->boundsMin(), renderer_->boundsMax());
        ImGui::SameLine();
        ImGui::TextDisabled("L-drag rotate, R-drag pan, wheel zoom");
    }

    // ---- Hierarchy -----------------------------------------------------------
    if (ImGui::CollapsingHeader("Multiresolution B-spline", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool rebuild = false;
        ImGui::SliderInt("Base control points", &baseCtrl_, 4, 16);
        rebuild |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SliderInt("Levels", &numLevels_, 1, 8);
        rebuild |= ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Refitting clears sculpting and undo; pads and graded roads are re-applied.");
        if (rebuild) { try { rebuildHierarchy(); } catch (const std::exception& e) { status_ = e.what(); } }
        std::string chain;
        for (int k = 0; k < ms_.numLevels(); ++k) chain += (k ? " > " : "") + std::to_string(ms_.level(k).nu);
        ImGui::TextWrapped("Control points per side: %s", chain.c_str());
        ImGui::Text("Finest spacing %.0f m, RMS error %.2f m (max %.1f m)",
                    ms_.spacingX(ms_.finest()) / kUnitScale, fitStats_.rmsError, fitStats_.maxError);

        int show = displayLevel();
        if (ImGui::SliderInt("Show level", &show, 0, ms_.finest(), show == ms_.finest() ? "%d (full terrain)" : "%d")) {
            viewLevel_ = show == ms_.finest() ? -1 : show;
            terrainChanged(false);
        }
        int edit = editLevel();
        if (ImGui::SliderInt("Edit level", &edit, 0, ms_.finest())) { editLevel_ = edit; renderer_->setControlNet(ms_.surface(editLevel())); }
        ImGui::TextDisabled("Edit level %d: %d x %d, spacing %.0f m. Detail from finer levels rides along.",
                            editLevel(), ms_.level(editLevel()).nu, ms_.level(editLevel()).nv, ms_.spacingX(editLevel()) / kUnitScale);
        ImGui::SliderInt("Tessellation", &tessRes_, 32, 768);
        if (ImGui::IsItemDeactivatedAfterEdit()) { renderer_->invalidateReference(); terrainChanged(false); }
        ImGui::Text("Triangles: %zu", renderer_->surfaceTriangles());
        if (ImGui::Button("Undo (Ctrl+Z)")) undo();
        ImGui::SameLine();
        if (ImGui::Button("Redo (Ctrl+Y)")) redo();
        ImGui::SameLine();
        if (ImGui::Button("Reset terrain")) {
            try { rebuildHierarchy(); } catch (const std::exception& e) { status_ = e.what(); }
        }
    }

    // ---- Sun ----------------------------------------------------------------
    if (ImGui::CollapsingHeader("Sun and shadows", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Azimuth", &settings_.sunAzimuthDeg, 0.0f, 360.0f, "%.0f deg");
        ImGui::SliderFloat("Elevation", &settings_.sunElevationDeg, -2.0f, 90.0f, "%.1f deg");
        ImGui::SliderFloat("Ambient", &settings_.ambient, 0.0f, 0.3f, "%.2f");
        if (ImGui::Button("Polar Sun (1.5 deg)")) settings_.sunElevationDeg = 1.5f;
        ImGui::SameLine();
        if (ImGui::Button("High Sun (45 deg)")) settings_.sunElevationDeg = 45.0f;
        ImGui::Checkbox("Cast shadows", &settings_.shadows);
        ImGui::SameLine();
        ImGui::Checkbox("Focus on view", &shadowFocus_);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fit the shadow map around the camera target for sharper close-up shadows.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120);
        ImGui::SliderInt("Softness", &settings_.pcfRadius, 0, 3);
        const int sizes[3] = {2048, 4096, 8192};
        int si = shadowSize_ == 2048 ? 0 : shadowSize_ == 8192 ? 2 : 1;
        const char* names[3] = {"2048", "4096", "8192"};
        ImGui::SetNextItemWidth(120);
        if (ImGui::Combo("Shadow map", &si, names, 3) && sizes[si] != shadowSize_) {
            shadowSize_ = sizes[si];
            shadow_ = std::make_unique<ShadowMap>();
            shadow_->init(shadowSize_);
        }
    }
}

void App::drawViolationList() {
    for (size_t k = 0; k < report_.violations.size(); ++k) {
        ImGui::PushID(int(k));
        ImGui::PushStyleColor(ImGuiCol_Text, kRed);
        if (ImGui::Selectable(report_.violations[k].text.c_str(), focusViolation_ == int(k))) {
            focusViolation_ = int(k);
            focusOn(report_.violations[k].uv);
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
}

void App::drawSitePanel() {
    const TerrainFrame f = frame();
    // ---- Tools --------------------------------------------------------------
    const char* toolNames[8] = {"Navigate", "Sculpt", "Road", "Pad", "Habitat", "Solar array", "Erase", "Antenna"};
    int t = int(tool_);
    for (int k = 0; k < 8; ++k) {
        if (k == 4) ImGui::NewLine();
        else if (k) ImGui::SameLine();
        ImGui::RadioButton(toolNames[k], &t, k);
    }
    if (Tool(t) != tool_) { tool_ = Tool(t); if (tool_ != Tool::Road && !draft_.empty()) { draft_.clear(); siteChanged(); } }
    ImGui::TextDisabled("Keys 1-8 pick a tool. With a tool: L click/drag uses it, R drag rotates, M drag pans.");

    switch (tool_) {
    case Tool::Sculpt:
        ImGui::TextWrapped("Drag up or down on the terrain to raise or lower it at the edit level (%d). "
                           "Coarse levels move whole landforms; fine levels move local detail.", editLevel());
        ImGui::SliderFloat("Brush radius", &sculptRadius_, 0.6f, 4.0f, "%.1f spacings");
        ImGui::SliderFloat("Strength", &sculptRate_, 0.1f, 5.0f, "%.1f");
        break;
    case Tool::Road:
        ImGui::TextWrapped("Click points; the road is a centripetal Catmull-Rom curve c(t) through them (cubic Bezier pieces, no overshoot) in (u, v), draped as S(c(t)). "
                           "Enter finishes, Backspace removes a point, Cancel discards the road. "
                           "Drag any road point to move it (Shift+click adds a point there instead). "
                           "Tip: untick 'Grade when finished' to shape a road before grading it.");
        ImGui::SliderFloat("Road width", &roadWidth_, 10.0f, 120.0f, "%.0f m");
        ImGui::Checkbox("Grade when finished", &autoGrade_);
        {
            float sh = float(grade_.shoulderM), sm = float(grade_.smoothM);
            if (ImGui::SliderFloat("Shoulder", &sh, 50.0f, 600.0f, "%.0f m")) grade_.shoulderM = sh;
            if (ImGui::SliderFloat("Profile smoothing", &sm, 100.0f, 2000.0f, "%.0f m")) grade_.smoothM = sm;
            float cf = float(grade_.maxCutFillM);
            if (ImGui::SliderFloat("Max cut/fill", &cf, 0.0f, 200.0f, "%.0f m")) grade_.maxCutFillM = cf;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Grading never moves the road more than this from the ground.\n"
                                  "Stretches that would need more stay as they are and are flagged.");
        }
        if (ImGui::Button("Finish road")) finishRoad();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) { draft_.clear(); siteChanged(); }
        ImGui::SameLine();
        ImGui::Text("%zu points", draft_.size());
        break;
    case Tool::Pad:
        ImGui::TextWrapped("Click to place a landing pad. The brush pulls control points toward a plane with a smooth falloff; "
                           "the keep-out zone is an offset circle around the pad, draped on the surface.");
        ImGui::SliderFloat("Pad radius", &padRadius_, 30.0f, 400.0f, "%.0f m");
        ImGui::SliderFloat("Keep-out width", &padKeepOut_, 0.0f, 2000.0f, "%.0f m");
        ImGui::SliderFloat("Falloff", &padFalloff_, 50.0f, 800.0f, "%.0f m");
        ImGui::Checkbox("Flatten terrain", &padFlatten_); ImGui::SameLine();
        ImGui::Checkbox("Level (else best-fit plane)", &padLevel_);
        break;
    case Tool::Habitat:
    case Tool::SolarArray:
        ImGui::TextWrapped("Click to place. Habitats align to the surface normal; solar arrays stay vertical and turn to face the Sun.");
        ImGui::SliderFloat("Heading", &structureHeading_, 0.0f, 360.0f, "%.0f deg");
        break;
    case Tool::Antenna:
        ImGui::TextWrapped("Click to place a communications antenna (10 m mast with a dish).");
        break;
    case Tool::Erase:
        ImGui::TextWrapped("Click a structure, road or pad to remove it. Terrain edits stay (Ctrl+Z undoes both).");
        break;
    default:
        ImGui::TextWrapped("Pick a tool to model the site. Roads, pads and structures are checked live against the rules below.");
        break;
    }

    // ---- Rules and checks ---------------------------------------------------
    if (ImGui::CollapsingHeader("Constraint rules")) {
        float g = float(rules_.maxRoadGradeDeg), hs = float(rules_.maxHabitatSlopeDeg);
        float ss = float(rules_.maxSolarSlopeDeg), ps = float(rules_.maxPadSlopeDeg);
        float vm = float(rules_.vehicleMaxSlopeDeg);
        bool ch = false;
        ch |= ImGui::SliderFloat("Max road grade", &g, 2.0f, 30.0f, "%.0f deg");
        ch |= ImGui::SliderFloat("Max habitat slope", &hs, 1.0f, 30.0f, "%.0f deg");
        ch |= ImGui::SliderFloat("Max solar array slope", &ss, 1.0f, 30.0f, "%.0f deg");
        ch |= ImGui::SliderFloat("Max pad slope", &ps, 0.5f, 10.0f, "%.1f deg");
        ch |= ImGui::SliderFloat("Vehicle max slope (LTV)", &vm, 5.0f, 35.0f, "%.0f deg");
        if (ch) {
            rules_.maxRoadGradeDeg = g; rules_.maxHabitatSlopeDeg = hs; rules_.maxSolarSlopeDeg = ss; rules_.maxPadSlopeDeg = ps;
            rules_.vehicleMaxSlopeDeg = vm;
            siteChanged();
        }
    }

    double roadKm = 0;
    for (double l : report_.roadLengthM) roadKm += l / 1000.0;
    ImGui::Text("%zu roads (%.2f km), %zu pads, %zu structures", site_.roads.size(), roadKm, site_.pads.size(), site_.structures.size());
    ImGui::Text("Earthworks: cut %.0f k m3, fill %.0f k m3", earthworks_.cutM3 / 1000.0, earthworks_.fillM3 / 1000.0);

    if (report_.violations.empty()) {
        ImGui::TextColored(kGreen, site_.empty() ? "No site objects yet." : "All constraints satisfied.");
    } else {
        // Only the count here; the list itself opens in its own movable, resizable window.
        ImGui::TextColored(kRed, "%zu violation%s", report_.violations.size(), report_.violations.size() == 1 ? "" : "s");
        ImGui::SameLine();
        if (ImGui::SmallButton(violationsWindow_ ? "Hide list" : "Show list")) violationsWindow_ = !violationsWindow_;
    }

    // ---- Objects ------------------------------------------------------------
    if (ImGui::CollapsingHeader("Objects")) {
        for (size_t k = 0; k < site_.roads.size(); ++k) {
            ImGui::PushID(int(1000 + k));
            const double len = k < report_.roadLengthM.size() ? report_.roadLengthM[k] : 0.0;
            const double mg = k < report_.roadMaxGradeDeg.size() ? report_.roadMaxGradeDeg[k] : 0.0;
            ImGui::Text("Road %zu: %.2f km, max %.1f deg%s", k + 1, len / 1000.0, mg, site_.roads[k].graded ? ", graded" : "");
            ImGui::SameLine();
            if (ImGui::SmallButton("Grade")) {
                pushUndo();
                GradeOptions g = grade_;
                g.maxGradeDeg = rules_.maxRoadGradeDeg;
                gradeRoad(ms_, site_.roads[k], f, g);
                site_.roads[k].graded = true;
                terrainChanged(true);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Go")) focusOn(site_.roads[k].points.front());
            ImGui::PopID();
        }
        for (size_t k = 0; k < site_.pads.size(); ++k) {
            ImGui::PushID(int(2000 + k));
            ImGui::Text("Pad %zu: r %.0f m, keep-out %.0f m, slope %.1f deg", k + 1, site_.pads[k].radiusM, site_.pads[k].keepOutM,
                        k < report_.padSlopeDeg.size() ? report_.padSlopeDeg[k] : 0.0);
            ImGui::SameLine();
            if (ImGui::SmallButton("Go")) focusOn(site_.pads[k].uv);
            ImGui::PopID();
        }
        for (size_t k = 0; k < site_.structures.size(); ++k) {
            ImGui::PushID(int(3000 + k));
            ImGui::Text("%s %zu: slope %.1f deg", site_.structures[k].name(), k + 1,
                        k < report_.structureSlopeDeg.size() ? report_.structureSlopeDeg[k] : 0.0);
            ImGui::SameLine();
            if (ImGui::SmallButton("Go")) focusOn(site_.structures[k].uv);
            ImGui::PopID();
        }
    }

    // ---- Display and files --------------------------------------------------
    if (ImGui::CollapsingHeader("Display")) {
        bool ch = false;
        ch |= ImGui::SliderFloat("Structure size", &vis_.structureScale, 1.0f, 20.0f, "%.0fx life size");
        ch |= ImGui::Checkbox("Keep-out zones", &vis_.showKeepOut);
        ImGui::SameLine();
        ch |= ImGui::Checkbox("Structures", &vis_.showStructures);
        if (ch) siteChanged();
    }
    if (ImGui::Button("Save site")) saveSite();
    ImGui::SameLine();
    if (ImGui::Button("Load site")) loadSite();
    ImGui::SameLine();
    if (ImGui::Button("Clear site")) { pushUndo(); site_ = Site{}; draft_.clear(); siteChanged(); }
    ImGui::TextDisabled("%s   (Esc: menu)", fs::path(datasetPath_ + ".site").filename().string().c_str());
}

void App::saveSite() {
    const std::string sitePath = datasetPath_ + ".site";
    const std::string terrainPath = datasetPath_ + ".terrain";   // sculpting, pads and grading as edited
    try {
        site_.save(sitePath);
        saveTerrainEdits(terrainPath, {baseCtrl_, numLevels_, ms_.saveOffsets()});
        status_ = "Saved " + fs::path(sitePath).filename().string() + " and terrain edits";
    } catch (const std::exception& e) { status_ = e.what(); }
}

void App::loadSite() {
    const std::string sitePath = datasetPath_ + ".site";
    const std::string terrainPath = datasetPath_ + ".terrain";
    try {
        Site s = Site::load(sitePath, frame());
        site_ = s;
        draft_.clear();
        TerrainEdits te;
        const bool haveTerrain = loadTerrainEdits(terrainPath, te);
        if (haveTerrain) { baseCtrl_ = te.baseCtrl; numLevels_ = te.numLevels; }
        rebuildHierarchy(!haveTerrain);   // fresh fit; without saved edits, pads and graded roads are re-applied
        bool restored = haveTerrain && te.offsets.size() == size_t(ms_.numLevels());
        for (int k = 0; restored && k < ms_.numLevels(); ++k) restored = te.offsets[k].size() == ms_.offsets(k).size();
        if (restored) {
            ms_.restoreOffsets(te.offsets);   // the terrain exactly as saved, sculpting included
            terrainChanged(true);
        } else if (haveTerrain) {
            reapplySiteEarthworks();          // saved edits don't fit this hierarchy: fall back
            terrainChanged(true);
        }
        status_ = "Loaded " + fs::path(sitePath).filename().string() +
                  (restored ? " with terrain edits" : " (pads and graded roads re-applied)");
    } catch (const std::exception& e) { status_ = e.what(); }
}

void App::newSite() {
    // A fresh start on the same dataset: no roads, pads or structures, and the terrain refitted
    // from the data (sculpting and earthworks gone). Saved files are not touched.
    site_ = Site{};
    draft_.clear();
    rebuildHierarchy();
    status_ = "New site (unsaved). The saved site is unchanged until you Save.";
}

void App::drawMenu() {
    if (menuOpen_ && !ImGui::IsPopupOpen("Menu")) ImGui::OpenPopup("Menu");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Menu", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                                     ImGuiWindowFlags_NoMove)) return;
    if (!menuOpen_) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }

    const float w = 260.0f * ImGui::GetStyle().FramePadding.x / 8.0f;   // scales with the UI
    ImGui::TextColored(kGold, "Project Selene");
    ImGui::TextDisabled("%s", fs::path(datasetPath_).filename().string().c_str());
    ImGui::Separator();
    auto close = [&] { menuOpen_ = false; menuConfirm_ = 0; ImGui::CloseCurrentPopup(); };

    if (menuConfirm_ == 0) {
        if (ImGui::Button("Resume", ImVec2(w, 0))) close();
        if (ImGui::Button("Save site", ImVec2(w, 0))) { saveSite(); close(); }
        if (ImGui::Button("Load site", ImVec2(w, 0))) { loadSite(); close(); }
        if (ImGui::Button("New site", ImVec2(w, 0))) menuConfirm_ = 1;
        if (ImGui::Button(fullscreen_ ? "Window mode (F11)" : "Fullscreen (F11)", ImVec2(w, 0))) setFullscreen(!fullscreen_);
        ImGui::Separator();
        if (ImGui::Button("Quit", ImVec2(w, 0))) menuConfirm_ = 2;
        ImGui::TextDisabled("Esc: close this menu");
    } else {
        // Confirm the two actions that throw away unsaved work.
        ImGui::TextUnformatted(menuConfirm_ == 1 ? "Start a new site?" : "Quit Project Selene?");
        ImGui::TextDisabled("Unsaved changes will be lost.");
        if (ImGui::Button("Save first", ImVec2(w, 0))) saveSite();
        if (ImGui::Button(menuConfirm_ == 1 ? "New site" : "Quit", ImVec2(w, 0))) {
            if (menuConfirm_ == 1) newSite();
            else glfwSetWindowShouldClose(window_, GLFW_TRUE);
            close();
        }
        if (ImGui::Button("Back", ImVec2(w, 0))) menuConfirm_ = 0;
    }
    ImGui::EndPopup();
}

// ---------------------------------------------------------------------------------------------

void App::run(const std::string& initialDataset) {
    initWindow();
    renderer_ = std::make_unique<TerrainRenderer>();
    renderer_->init(root_ + "/shaders");
    siteRenderer_ = std::make_unique<SiteRenderer>();
    siteRenderer_->init(root_ + "/shaders");
    shadow_ = std::make_unique<ShadowMap>();
    shadow_->init(shadowSize_);
    sky_ = std::make_unique<Sky>();
    sky_->init();
    scanDatasets();

    std::string start = initialDataset;
    if (start.empty()) {
        // Prefer real data if it has been prepared, otherwise the synthetic sample.
        for (const char* name : {"shackleton", "synthetic_shackleton"})
            if (fs::exists(fs::path(root_) / "data" / (std::string(name) + ".hdr"))) { start = (fs::path(root_) / "data" / name).string(); break; }
        if (start.empty() && !datasets_.empty()) start = datasets_.front();
    }
    if (start.empty()) throw std::runtime_error("no dataset found in data/ (run tools/make_synthetic.py)");
    loadDataset(start);

    glfwGetCursorPos(window_, &lastX_, &lastY_);
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        handleInput();
        drawUI();

        int fbw, fbh;
        glfwGetFramebufferSize(window_, &fbw, &fbh);
        if (fbw > 0 && fbh > 0) {
            FrameInputs in;
            in.terrain = renderer_.get();
            in.site = siteRenderer_.get();
            in.shadow = shadow_.get();
            in.albedo = &albedo_;
            in.sky = sky_.get();
            in.rs = settings_;
            in.vis = vis_;
            in.unitScale = kUnitScale;
            in.view = camera_.view();
            in.proj = camera_.projection(float(fbw) / float(fbh));
            in.eye = camera_.eye();
            in.focus = camera_.target;
            // Sharp shadows around what the camera looks at; the whole terrain when zoomed out.
            in.focusRadius = shadowFocus_ ? camera_.distance * 2.5f : 0.0f;
            in.width = fbw; in.height = fbh;
            renderFrame(in);
        }

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_);
    }
}

} // namespace selene
