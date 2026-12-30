#pragma once
// Draws the 3D view: the grid on the floor, the axes, the wind arrow and the design with its dark
// outline.

#include <filesystem>
#include <vector>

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
    bool highQuality = true;  // smoother edges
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
    // stress: for each point, how close it is to breaking (below 0 = plain).
    void setMesh(const Mesh& mesh, const std::vector<float>* stress = nullptr);
    // floorZ: height of the grid [m]. modelSize: size of the design [m], for the arrows.
    // halfWidth: from the middle to a wing tip [m].
    void render(const OrbitCamera& camera, int width, int height, const glm::mat4& model, float floorZ, float modelSize,
                float halfWidth, const SceneStyle& style, const SceneOptions& options);

private:
    struct LineBuffer {
        GLuint vao = 0, vbo = 0;
        GLsizei count = 0;
    };
    void uploadLines(LineBuffer& buffer, const std::vector<float>& data);  // each point is x y z and a colour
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
