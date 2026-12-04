#pragma once
#include "app/Camera.h"

#include <algorithm>
#include "gfx/ShadowMap.h"
#include "gfx/SiteRenderer.h"
#include "gfx/Sky.h"
#include "gfx/TerrainRenderer.h"
#include "gfx/Texture.h"
#include "site/Site.h"
#include "site/TerrainEdit.h"
#include "spline/LeastSquaresFit.h"
#include "spline/Multires.h"
#include "terrain/HeightGrid.h"
#include "site/RoadCheck.h"

#include <deque>
#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;

namespace selene {

enum class Tool { Navigate = 0, Sculpt, Road, Pad, Habitat, SolarArray, Erase, Antenna };

class App {
public:
    explicit App(std::string rootDir);
    ~App();
    void run(const std::string& initialDataset);

private:
    // Setup and data
    void initWindow();
    void scanDatasets();
    void loadDataset(const std::string& basePath);
    void rebuildHierarchy(bool reapplyEarthworks = true);   // refit every level (clears sculpt edits; by default re-applies site earthworks)
    void reapplySiteEarthworks();     // flatten pads and grade graded roads, in that order

    // Change propagation
    void terrainChanged(bool final);  // retessellate, recheck site; final = also recompute earthworks
    void siteChanged();               // recheck constraints and rebuild overlays
    const BSplineSurface& displaySurface() const;
    int displayLevel() const { return viewLevel_ < 0 ? ms_.finest() : std::min(viewLevel_, ms_.finest()); }
    int editLevel() const { return std::clamp(editLevel_, 0, ms_.finest()); }
    TerrainFrame frame() const { return {ms_.extentX(), ms_.extentY(), kUnitScale}; }

    // Undo / redo (terrain offsets + site plan)
    struct Snapshot { std::vector<std::vector<double>> offsets; Site site; };
    void pushUndo();
    void undo();
    void redo();

    // Input and tools
    void handleInput();
    bool pick(double mx, double my, glm::dvec2& uv) const;
    void toolClick(const glm::dvec2& uv);
    void finishRoad();
    void eraseAt(const glm::dvec2& uv);
    void drawRoadPreview();
    bool toScreen(const glm::dvec2& uv, glm::vec2& out) const;                  // surface (u, v) -> window pixels
    bool findRoadPoint(double mx, double my, int& road, int& point) const;     // road point under the mouse
    void updateCursor();
    void focusOn(const glm::dvec2& uv);

    // UI
    void drawUI();
    void drawTerrainPanel();
    void drawSitePanel();

    static void onScroll(GLFWwindow* w, double dx, double dy);
    static constexpr double kUnitScale = 1e-3;   // metres -> kilometres

    std::string root_;
    GLFWwindow* window_ = nullptr;

    // Terrain
    HeightGrid grid_;
    std::string datasetPath_;
    std::vector<std::string> datasets_;      // base paths (without extension)
    MultiresSurface ms_;
    BSplineSurface terrain_;                 // finest composed level: the terrain everything sits on
    BSplineSurface reference_;               // the unedited fit, for cut and fill
    BSplineSurface display_;                 // what is drawn (a coarser level when viewing one)
    FitStats fitStats_;
    int baseCtrl_ = 8;
    int numLevels_ = 7;
    int viewLevel_ = -1;                     // -1 = finest
    int editLevel_ = 2;
    int tessRes_ = 512;
    Earthworks earthworks_;
    Texture2D albedo_;

    // Site
    Site site_;
    SiteRules rules_;
    SiteReport report_;
    SiteVisualSettings vis_;
    std::vector<glm::dvec2> draft_;          // points of the road being drawn
    int focusViolation_ = -1;
    bool violationsWindow_ = false;          // the violations list in its own movable window
    bool presentation_ = false;              // H: hide every panel, show only the scene
    bool fullscreen_ = false;                // F11 toggles; the app starts in fullscreen
    bool menuOpen_ = false;                  // Esc menu: save, load, new site, fullscreen, quit
    int menuConfirm_ = 0;                    // 0 menu, 1 confirm new site, 2 confirm quit
    void drawMenu();
    void saveSite();
    void loadSite();
    void newSite();
    int winX_ = 100, winY_ = 100, winW_ = 1440, winH_ = 900;   // windowed placement to return to
    void setFullscreen(bool on);
    void drawViolationList();

    // Tools
    Tool tool_ = Tool::Navigate;
    float sculptRadius_ = 1.5f;              // in control spacings of the edit level
    float sculptRate_ = 1.0f;                // metres per pixel of drag, times the level's spacing / 100 m
    float roadWidth_ = 40.0f;
    bool autoGrade_ = true;
    GradeOptions grade_;
    float padRadius_ = 100.0f, padKeepOut_ = 500.0f, padFalloff_ = 250.0f;
    bool padLevel_ = true, padFlatten_ = true;
    float structureHeading_ = 0.0f;

    // Rendering
    std::unique_ptr<TerrainRenderer> renderer_;   // own GL objects; released before the context
    std::unique_ptr<SiteRenderer> siteRenderer_;
    std::unique_ptr<ShadowMap> shadow_;
    std::unique_ptr<Sky> sky_;
    int shadowSize_ = 4096;
    bool shadowFocus_ = true;
    RenderSettings settings_;
    OrbitCamera camera_;

    // Mouse state
    double lastX_ = 0, lastY_ = 0, pressX_ = 0, pressY_ = 0;
    bool leftDown_ = false, sculpting_ = false;
    glm::dvec2 sculptUv_{0.5};
    SegmentCheck hoverCheck_;
    bool hoverCheckValid_ = false;
    int dragRoad_ = -1;                      // road whose point is being dragged: -1 = the draft, else index into site_.roads
    int dragPoint_ = -1;                     // index of the dragged point, -1 = not dragging
    bool dragMoved_ = false;
    bool hoverValid_ = false;
    glm::dvec2 hoverUv_{0.5};
    float pendingScroll_ = 0.0f;
    std::string status_;

    std::deque<Snapshot> undo_, redo_;
};

} // namespace selene
