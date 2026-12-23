#pragma once
// Draws the 3D scene: tunnel floor grid, axis marker, wind arrow, and the
// model (shaded surfaces with dark outline edges, CAD style).

#include <filesystem>

#include <glad/gl.h>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "geometry/Mesh.h"
#include "render/Shader.h"

namespace aw {

class OrbitCamera;

struct SceneStyle {
    glm::vec4 background{0.13f, 0.135f, 0.15f, 1.0f};
    glm::vec4 gridMinor{0.30f, 0.31f, 0.34f, 1.0f};
    glm::vec4 gridMajor{0.42f, 0.43f, 0.47f, 1.0f};
    glm::vec3 surface{0.78f, 0.79f, 0.81f};
    glm::vec4 edges{0.08f, 0.08f, 0.09f, 1.0f};
    glm::vec4 windArrow{0.45f, 0.62f, 0.95f, 1.0f};
    glm::vec3 cut{0.80f, 0.52f, 0.30f};  // the inside, in the section view
};

enum class DrawStyle { ShadedEdges, Shaded, HiddenRemoved, Wireframe };

struct SceneOptions {
    DrawStyle style = DrawStyle::ShadedEdges;
    bool highQuality = true;  // smoother edges (8 samples a pixel instead of 4)
    bool section = false;     // cut open along the length, the near side taken away
    float sectionAt = 0.0f;   // where: -1 = left tip, 0 = the middle, 1 = right tip
    bool showGrid = true;
    bool showAxes = true;
    bool showWind = true;
};

class SceneRenderer {
public:
    SceneRenderer() = default;
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    bool init(const std::filesystem::path& shaderDir);
    void setMesh(const Mesh& mesh);
    // floorZ: height of the tunnel floor grid [m]. modelSize: overall model size [m] (scales the wind arrows).
    // halfWidth: from the middle to a wing tip [m] (for the section view).
    void render(const OrbitCamera& camera, int width, int height, const glm::mat4& model, float floorZ, float modelSize,
                float halfWidth, const SceneStyle& style, const SceneOptions& options);

private:
    struct LineBuffer {
        GLuint vao = 0, vbo = 0;
        GLsizei count = 0;
    };
    void uploadLines(LineBuffer& buffer, const std::vector<float>& data);  // x y z r g b a per vertex
    void buildGrid(const SceneStyle& style);
    void buildAxes();
    void buildWindArrow(const SceneStyle& style);

    Shader meshShader_, lineShader_;
    GLuint meshVao_ = 0, meshVbo_ = 0, meshEbo_ = 0;
    GLsizei meshIndexCount_ = 0;
    LineBuffer edges_, grid_, axes_, wind_;
    glm::vec4 gridBuiltMinor_{-1.0f}, gridBuiltMajor_{-1.0f}, windBuiltColor_{-1.0f};
};

}  // namespace aw
