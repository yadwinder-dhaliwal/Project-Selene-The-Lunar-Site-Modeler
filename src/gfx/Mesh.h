#pragma once
#include <vector>
#include <glm/glm.hpp>

namespace selene {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    float scalar = 0.0f;   // per-vertex value for colouring (e.g. fit error in metres)
    glm::vec4 color{1.0f}; // per-vertex colour (site overlays and structures)
};

// A GPU triangle mesh (or line/point set) with interleaved Vertex data and optional indices.
class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void upload(const std::vector<Vertex>& verts, const std::vector<unsigned>& indices);
    void draw(unsigned glMode) const;            // GL_TRIANGLES, GL_LINES, GL_POINTS...
    void drawArrays(unsigned glMode) const;      // ignore indices
    bool empty() const { return vertexCount_ == 0; }
    size_t triangleCount() const { return indexCount_ / 3; }

private:
    void release();
    unsigned vao_ = 0, vbo_ = 0, ebo_ = 0;
    int vertexCount_ = 0, indexCount_ = 0;
};

} // namespace selene
