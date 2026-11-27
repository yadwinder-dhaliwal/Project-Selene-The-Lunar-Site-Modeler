#pragma once
#include <string>
#include <glm/glm.hpp>

namespace selene {

// A linked vertex + fragment shader program.
class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Compile from source strings. Throws std::runtime_error with the GL info log on failure.
    void build(const std::string& vertSrc, const std::string& fragSrc, const std::string& name);
    // Convenience: read "<dir>/<name>.vert" and "<dir>/<name>.frag".
    void load(const std::string& dir, const std::string& name);

    void use() const;
    unsigned id() const { return prog_; }

    void set(const char* name, float v) const;
    void set(const char* name, int v) const;
    void set(const char* name, const glm::vec3& v) const;
    void set(const char* name, const glm::vec4& v) const;
    void set(const char* name, const glm::mat4& m) const;

private:
    unsigned prog_ = 0;
};

std::string readTextFile(const std::string& path);

} // namespace selene
