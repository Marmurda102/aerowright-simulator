#pragma once
// A smooth picture of a mesh on a see-through background, drawn by the graphics
// card with a depth buffer: parts that cross each other meet in a clean line,
// and colours blend across the surface. Used by the Airframe wind tunnel
// (coloured by pressure) and the wing on the home page.

#include <filesystem>
#include <vector>

#include <glad/gl.h>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "geometry/Mesh.h"
#include "render/Framebuffer.h"
#include "render/Shader.h"

namespace aw {

class ModelPicture {
public:
    enum class Look { Grey = 0, Pressure = 1, Stealth = 2 };

    ModelPicture() = default;
    ~ModelPicture();
    ModelPicture(const ModelPicture&) = delete;
    ModelPicture& operator=(const ModelPicture&) = delete;

    bool init(const std::filesystem::path& shaderDir);
    void setMesh(const Mesh& mesh);
    // One pressure coefficient per vertex of the mesh.
    void setPressure(const std::vector<float>& perVertex);
    // Air lines around it, in the mesh's axes, for pictures in perspective.
    // Dots ride along them: `spacing` apart in time, `phase` further on.
    struct AirPiece {
        glm::vec4 from{0.0f}, to{0.0f};  // place, and the time the air gets there
        glm::vec2 tint{0.0f};            // colour at each end: -1 slower than the wind, 0 the same, 1 faster
    };
    void setAirLines(const std::vector<AirPiece>& pieces);
    struct AirDots {
        float lineWidth = 1.5f, dotSize = 3.2f;  // [px]
        float spacing = 1.0f, phase = 0.0f;
        float distance = 1.0f;  // to the design: dots shrink beyond it
    };
    // mvp: mesh to clip space. model: mesh to the space `light` and `eye` are in
    // (eye: a direction for Grey and Pressure, a place for Stealth).
    void render(int width, int height, const glm::mat4& mvp, const glm::mat4& model, const glm::vec3& light, const glm::vec3& eye, Look look,
                float lowestPressure = -1.0f, const AirDots* air = nullptr);  // air: draw the lines too
    [[nodiscard]] GLuint texture() const { return buffer_.texture(); }
    [[nodiscard]] bool ready() const { return shader_.valid() && indexCount_ > 0; }

private:
    Shader shader_, airShader_;
    Framebuffer buffer_;
    GLuint vao_ = 0, vbo_ = 0, pressureVbo_ = 0, ebo_ = 0;
    GLuint airVao_ = 0, airVbo_ = 0;
    GLsizei indexCount_ = 0, airCount_ = 0;
    std::size_t vertexCount_ = 0;
};

}  // namespace aw
