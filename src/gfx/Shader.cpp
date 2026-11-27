#include "gfx/Shader.h"

#include <glad/gl.h>
#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace selene {

std::string readTextFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static unsigned compile(GLenum type, const std::string& src, const std::string& label) {
    const unsigned s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        glDeleteShader(s);
        throw std::runtime_error("shader compile error in " + label + ":\n" + log);
    }
    return s;
}

Shader::~Shader() {
    if (prog_) glDeleteProgram(prog_);
}

void Shader::build(const std::string& vertSrc, const std::string& fragSrc, const std::string& name) {
    const unsigned vs = compile(GL_VERTEX_SHADER, vertSrc, name + ".vert");
    const unsigned fs = compile(GL_FRAGMENT_SHADER, fragSrc, name + ".frag");
    const unsigned prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    int ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        glDeleteProgram(prog);
        throw std::runtime_error("shader link error in " + name + ":\n" + log);
    }
    if (prog_) glDeleteProgram(prog_);
    prog_ = prog;
}

void Shader::load(const std::string& dir, const std::string& name) {
    build(readTextFile(dir + "/" + name + ".vert"), readTextFile(dir + "/" + name + ".frag"), name);
}

void Shader::use() const { glUseProgram(prog_); }
void Shader::set(const char* n, float v) const { glUniform1f(glGetUniformLocation(prog_, n), v); }
void Shader::set(const char* n, int v) const { glUniform1i(glGetUniformLocation(prog_, n), v); }
void Shader::set(const char* n, const glm::vec3& v) const { glUniform3fv(glGetUniformLocation(prog_, n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::vec4& v) const { glUniform4fv(glGetUniformLocation(prog_, n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::mat4& m) const { glUniformMatrix4fv(glGetUniformLocation(prog_, n), 1, GL_FALSE, glm::value_ptr(m)); }

} // namespace selene
