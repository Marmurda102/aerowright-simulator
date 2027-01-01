#pragma once
// Draws a design on a see-through background. Used by the Airframe wind tunnel, with colours for
// pressure, and by the wing on the home screen.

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
    enum class Look { Grey = 0, Pressure = 1, Stealth = 2, Stress = 3 };

    ModelPicture() = default;
    ~ModelPicture();
    ModelPicture(const ModelPicture&) = delete;
    ModelPicture& operator=(const ModelPicture&) = delete;

    bool init(const std::filesystem::path& shaderDir);
    void setMesh(const Mesh& mesh);
    // One pressure for each point (or how close it is to breaking; below 0 = plain).
    void setPressure(const std::vector<float>& perVertex);
    // The air lines around it. Dots ride along them, `spacing` apart in time and `phase` further
    // on.
    struct AirPiece {
        glm::vec4 from{0.0f}, to{0.0f};  // where it is, and when the air gets there
        glm::vec2 tint{0.0f};            // colour at each end: -1 slower than the wind, 0 the same, 1 faster
        glm::vec2 show{1.0f};            // 0 = see-through, 1 = solid, at each end
    };
    void setAirLines(const std::vector<AirPiece>& pieces);
    struct AirDots {
        float lineWidth = 1.5f, dotSize = 3.2f;  // [px]
        float spacing = 1.0f, phase = 0.0f;
        float distance = 1.0f;  // to the design: dots shrink beyond it
    };
    // mvp and model place the shape in the picture. eye: a direction for Grey and Pressure, a
    // place for Stealth.
    void render(int width, int height, const glm::mat4& mvp, const glm::mat4& model, const glm::vec3& light, const glm::vec3& eye, Look look,
                float lowestPressure = -1.0f, const AirDots* air = nullptr);  // air: draw the lines too, on the tunnel's grey background
    [[nodiscard]] GLuint texture() const { return buffer_.texture(); }
    [[nodiscard]] bool ready() const { return shader_.valid() && indexCount_ > 0; }

private:
    Shader shader_, airShader_, backShader_;
    Framebuffer buffer_;
    GLuint vao_ = 0, vbo_ = 0, pressureVbo_ = 0, ebo_ = 0;
    GLuint airVao_ = 0, airVbo_ = 0;
    GLsizei indexCount_ = 0, airCount_ = 0;
    std::size_t vertexCount_ = 0;
};

}  // namespace aw
