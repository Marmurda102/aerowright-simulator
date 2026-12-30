#pragma once
// A shader: a small program that runs on the graphics card and draws or calculates. Read from the
// files in the shaders folder.

#include <filesystem>
#include <initializer_list>
#include <string>
#include <unordered_map>

#include <glad/gl.h>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace aw {

class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Gets it ready to run. False if it has mistakes, which go to the Console.
    bool load(const std::filesystem::path& vertexFile, const std::filesystem::path& fragmentFile);
    bool loadCompute(const std::filesystem::path& computeFile);
    [[nodiscard]] bool valid() const { return program_ != 0; }
    void use() const { glUseProgram(program_); }

    void set(const char* name, const glm::mat4& value);
    void set(const char* name, const glm::vec2& value);
    void set(const char* name, const glm::vec3& value);
    void set(const char* name, const glm::vec4& value);
    void set(const char* name, float value);
    void set(const char* name, int value);
    void set(const char* name, unsigned int value);

private:
    bool link(std::initializer_list<GLuint> shaders);
    GLint location(const char* name);
    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> locations_;
};

}  // namespace aw
