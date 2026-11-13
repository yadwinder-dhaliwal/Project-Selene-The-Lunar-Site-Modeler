#include "app/App.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

namespace selene {

static constexpr double kUnitScale = 1e-3;   // metres -> kilometres

App::App(std::string rootDir) : root_(std::move(rootDir)) {}

App::~App() {
    renderer_.reset();   // delete GL buffers while the context still exists
    if (window_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        glfwDestroyWindow(window_);
    }
    glfwTerminate();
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

    glfwSetWindowUserPointer(window_, this);
    glfwSetScrollCallback(window_, onScroll);   // set before ImGui so ImGui chains to it

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 6.0f; st.FrameRounding = 4.0f; st.GrabRounding = 4.0f;
    st.Colors[ImGuiCol_WindowBg] = ImVec4(0.043f, 0.063f, 0.149f, 0.94f);   // deep-space navy
    st.Colors[ImGuiCol_SliderGrab] = ImVec4(0.91f, 0.69f, 0.29f, 1.0f);      // low-Sun gold
    st.Colors[ImGuiCol_CheckMark] = ImVec4(0.91f, 0.69f, 0.29f, 1.0f);
    st.Colors[ImGuiCol_Header] = ImVec4(0.20f, 0.26f, 0.45f, 0.8f);
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 410");

    glEnable(GL_MULTISAMPLE);
}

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
    controlPerSide_ = std::min(controlPerSide_, std::max(grid_.width, grid_.height));
    renderer_->setRawGrid(grid_, kUnitScale);
    refit();
    camera_.frame(renderer_->boundsMin(), renderer_->boundsMax());
    status_ = "Loaded " + fs::path(basePath).filename().string();
}

void App::refit() {
    // Keep control points roughly square on the ground: scale the count with the grid's aspect ratio.
    const double aspect = double(grid_.height) / double(grid_.width);
    fitOpt_.numU = std::clamp(controlPerSide_, 4, grid_.width);
    fitOpt_.numV = std::clamp(int(std::lround(controlPerSide_ * aspect)), 4, grid_.height);
    fitOpt_.unitScale = kUnitScale;
    surface_ = fitHeightGrid(grid_, fitOpt_, &fitStats_);
    retessellate();
}

void App::retessellate() {
    renderer_->setSurface(surface_, tessRes_, &grid_, kUnitScale);
}

void App::handleInput() {
    double x, y;
    glfwGetCursorPos(window_, &x, &y);
    const float dx = float(x - lastX_), dy = float(y - lastY_);
    lastX_ = x; lastY_ = y;
    if (ImGui::GetIO().WantCaptureMouse) { pendingScroll_ = 0; return; }
    int w, h;
    glfwGetWindowSize(window_, &w, &h);
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) camera_.rotate(dx, dy);
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ||
        glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS) camera_.pan(dx, dy, float(h));
    if (pendingScroll_ != 0.0f) { camera_.zoom(pendingScroll_); pendingScroll_ = 0.0f; }
}

void App::drawUI() {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("Project Selene");
    ImGui::TextColored(ImVec4(0.91f, 0.69f, 0.29f, 1), "Lunar Site Modeler");
    ImGui::TextDisabled("Tier 1: terrain as a B-spline surface");
    ImGui::Separator();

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
    }

    // ---- View ---------------------------------------------------------------
    if (ImGui::CollapsingHeader("View", ImGuiTreeNodeFlags_DefaultOpen)) {
        int v = int(settings_.view);
        ImGui::RadioButton("Raw data", &v, 0); ImGui::SameLine();
        ImGui::RadioButton("Fitted surface", &v, 1); ImGui::SameLine();
        ImGui::RadioButton("Fit error", &v, 2);
        settings_.view = TerrainView(v);
        ImGui::Checkbox("Control net", &settings_.showControlNet); ImGui::SameLine();
        ImGui::Checkbox("Wireframe", &settings_.wireframe); ImGui::SameLine();
        ImGui::Checkbox("Height colours", &settings_.heightTint);
        ImGui::SliderFloat("Vertical scale", &settings_.exaggeration, 1.0f, 5.0f, "%.1fx");
        if (settings_.view == TerrainView::FitError)
            ImGui::SliderFloat("Error colour scale", &settings_.errorScaleM, 5.0f, 500.0f, "%.0f m");
        if (ImGui::Button("Reset camera")) camera_.frame(renderer_->boundsMin(), renderer_->boundsMax());
        ImGui::SameLine();
        ImGui::TextDisabled("L-drag rotate, R-drag pan, wheel zoom");
    }

    // ---- Fit ----------------------------------------------------------------
    if (ImGui::CollapsingHeader("B-spline fit", ImGuiTreeNodeFlags_DefaultOpen)) {
        const int maxCtrl = std::min(256, std::max(grid_.width, grid_.height));
        ImGui::SliderInt("Control points", &controlPerSide_, 4, maxCtrl);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            try { refit(); } catch (const std::exception& e) { status_ = e.what(); }
        }
        ImGui::SliderInt("Tessellation", &tessRes_, 32, 768);
        if (ImGui::IsItemDeactivatedAfterEdit()) retessellate();
        ImGui::Text("Control net: %d x %d (bicubic)", surface_.numU(), surface_.numV());
        ImGui::Text("RMS error: %.2f m   max: %.1f m", fitStats_.rmsError, fitStats_.maxError);
        ImGui::Text("Fit time: %.1f ms   triangles: %zu", fitStats_.seconds * 1000.0, renderer_->surfaceTriangles());
    }

    // ---- Sun ----------------------------------------------------------------
    if (ImGui::CollapsingHeader("Sun", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Azimuth", &settings_.sunAzimuthDeg, 0.0f, 360.0f, "%.0f deg");
        ImGui::SliderFloat("Elevation", &settings_.sunElevationDeg, -2.0f, 90.0f, "%.1f deg");
        ImGui::SliderFloat("Ambient", &settings_.ambient, 0.0f, 0.3f, "%.2f");
        if (ImGui::Button("Polar Sun (1.5 deg)")) settings_.sunElevationDeg = 1.5f;
        ImGui::SameLine();
        if (ImGui::Button("High Sun (45 deg)")) settings_.sunElevationDeg = 45.0f;
        ImGui::TextDisabled("Cast shadows arrive in Tier 2 (shadow mapping).");
    }

    ImGui::Separator();
    ImGui::Text("%.0f fps", ImGui::GetIO().Framerate);
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
    ImGui::End();
}

void App::run(const std::string& initialDataset) {
    initWindow();
    renderer_ = std::make_unique<TerrainRenderer>();
    renderer_->init(root_ + "/shaders");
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
        glViewport(0, 0, fbw, fbh);
        glClearColor(0.027f, 0.039f, 0.098f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (fbw > 0 && fbh > 0)
            renderer_->render(camera_.view(), camera_.projection(float(fbw) / float(fbh)), camera_.eye(), settings_);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_);
    }
}

} // namespace selene
