#include "gfx/Mesh.h"

#include <glad/gl.h>
#include <cstddef>

namespace selene {

Mesh::~Mesh() { release(); }

void Mesh::release() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
    vertexCount_ = indexCount_ = 0;
}

void Mesh::upload(const std::vector<Vertex>& verts, const std::vector<unsigned>& indices) {
    release();
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts.size() * sizeof(Vertex)), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, scalar));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    if (!indices.empty()) {
        glGenBuffers(1, &ebo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size() * sizeof(unsigned)), indices.data(), GL_STATIC_DRAW);
    }
    glBindVertexArray(0);
    vertexCount_ = int(verts.size());
    indexCount_ = int(indices.size());
}

void Mesh::draw(unsigned mode) const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    if (indexCount_ > 0) glDrawElements(mode, indexCount_, GL_UNSIGNED_INT, nullptr);
    else glDrawArrays(mode, 0, vertexCount_);
    glBindVertexArray(0);
}

void Mesh::drawArrays(unsigned mode) const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    glDrawArrays(mode, 0, vertexCount_);
    glBindVertexArray(0);
}

} // namespace selene
