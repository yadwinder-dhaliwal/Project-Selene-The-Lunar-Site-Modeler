#pragma once
#include "app/Camera.h"
#include "gfx/TerrainRenderer.h"
#include "spline/LeastSquaresFit.h"
#include "terrain/HeightGrid.h"

#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;

namespace selene {

class App {
public:
    explicit App(std::string rootDir);
    ~App();
    void run(const std::string& initialDataset);

private:
    void initWindow();
    void loadDataset(const std::string& basePath);
    void refit();
    void retessellate();
    void drawUI();
    void handleInput();
    void scanDatasets();

    static void onScroll(GLFWwindow* w, double dx, double dy);

    std::string root_;
    GLFWwindow* window_ = nullptr;

    HeightGrid grid_;
    std::string datasetPath_;
    std::vector<std::string> datasets_;      // base paths (without extension)
    BSplineSurface surface_;
    FitOptions fitOpt_;
    FitStats fitStats_;
    int controlPerSide_ = 32;
    int tessRes_ = 256;

    std::unique_ptr<TerrainRenderer> renderer_;   // owns GL objects; released before the context
    RenderSettings settings_;
    OrbitCamera camera_;

    double lastX_ = 0, lastY_ = 0;
    float pendingScroll_ = 0.0f;
    std::string status_;
};

} // namespace selene
