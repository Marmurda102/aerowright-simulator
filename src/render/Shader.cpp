#include "render/Shader.h"

#include <fstream>
#include <sstream>

#include <glm/gtc/type_ptr.hpp>

#include "app/Log.h"
#include "platform/Paths.h"

namespace aw {
namespace {

bool readFile(const std::filesystem::path& file, std::string& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

GLuint compile(GLenum type, const std::string& source, const std::filesystem::path& file) {
    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char info[2048];
        glGetShaderInfoLog(shader, sizeof(info), nullptr, info);
        logError("Shader " + paths::toUtf8(file.filename()) + " failed to compile: " + info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

}  // namespace

Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

bool Shader::load(const std::filesystem::path& vertexFile, const std::filesystem::path& fragmentFile) {
    std::string vs, fs;
    if (!readFile(vertexFile, vs) || !readFile(fragmentFile, fs)) {
        logError("Missing shader file next to Aerowright.exe: " + paths::toUtf8(vertexFile.filename()) + " / " +
                 paths::toUtf8(fragmentFile.filename()));
        return false;
    }
    const GLuint v = compile(GL_VERTEX_SHADER, vs, vertexFile);
    const GLuint f = compile(GL_FRAGMENT_SHADER, fs, fragmentFile);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return false;
    }
    return link({v, f});
}

bool Shader::loadCompute(const std::filesystem::path& computeFile) {
    std::string cs;
    if (!readFile(computeFile, cs)) {
        logError("Missing shader file next to Aerowright.exe: " + paths::toUtf8(computeFile.filename()));
        return false;
    }
    const GLuint c = compile(GL_COMPUTE_SHADER, cs, computeFile);
    if (!c) return false;
    return link({c});
}

bool Shader::link(std::initializer_list<GLuint> shaders) {
    const GLuint program = glCreateProgram();
    for (GLuint sh : shaders) glAttachShader(program, sh);
    glLinkProgram(program);
    for (GLuint sh : shaders) glDeleteShader(sh);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char info[2048];
        glGetProgramInfoLog(program, sizeof(info), nullptr, info);
        logError(std::string("Shader link failed: ") + info);
        glDeleteProgram(program);
        return false;
    }
    if (program_) glDeleteProgram(program_);
    program_ = program;
    locations_.clear();
    return true;
}

GLint Shader::location(const char* name) {
    auto it = locations_.find(name);
    if (it != locations_.end()) return it->second;
    const GLint loc = glGetUniformLocation(program_, name);
    locations_.emplace(name, loc);
    return loc;
}

void Shader::set(const char* name, const glm::mat4& value) { glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::vec2& value) {
    glUniform2f(location(name), value.x, value.y);
}

void Shader::set(const char* name, const glm::vec3& value) { glUniform3fv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::vec4& value) { glUniform4fv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, float value) { glUniform1f(location(name), value); }
void Shader::set(const char* name, int value) { glUniform1i(location(name), value); }
void Shader::set(const char* name, unsigned int value) { glUniform1ui(location(name), value); }

}  // namespace aw
