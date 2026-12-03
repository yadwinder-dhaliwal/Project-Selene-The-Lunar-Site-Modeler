#pragma once
// A sunlit regolith plain around the terrain tile, out to a soft horizon. Its inner edge follows the
// terrain's border exactly (same heights), then slopes to one flat level, so there is never a gap
// between the two. The terrain's border fades into the same colour, so the crater sits in a landscape.

#include "gfx/Shader.h"
#include <vector>
#include <glm/glm.hpp>

namespace selene {

struct RenderSettings;

class Ground {
public:
    Ground() = default;
    ~Ground();
    Ground(const Ground&) = delete;
    Ground& operator=(const Ground&) = delete;

    void init();
    // `border`: the terrain's border as a closed loop of world points (z before vertical exaggeration),
    // going once around the tile. `level`: height of the flat plain.
    void setBorder(const std::vector<glm::vec3>& border, const glm::vec2& center, float tileSize, float level);
    void render(const glm::mat4& view, const glm::mat4& proj, const RenderSettings& rs) const;

private:
    Shader shader_;
    unsigned vao_ = 0, vbo_ = 0;
    int count_ = 0;
    glm::vec2 center_{0.0f};
    float size_ = 1.0f;
};

} // namespace selene
