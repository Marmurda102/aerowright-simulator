#include "render/SceneRenderer.h"

#include <cmath>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "app/Log.h"
#include "render/Camera.h"

namespace aw {
namespace {

constexpr float kGridHalfExtent = 3.0f;  // [m]
constexpr float kGridMinorStep = 0.1f;   // [m]
constexpr int kMajorEvery = 5;           // a heavier line every 0.5 m

void pushLine(std::vector<float>& out, const glm::vec3& a, const glm::vec3& b, const glm::vec4& c) {
    out.insert(out.end(), {a.x, a.y, a.z, c.r, c.g, c.b, c.a, b.x, b.y, b.z, c.r, c.g, c.b, c.a});
}

}  // namespace

SceneRenderer::~SceneRenderer() {
    for (LineBuffer* b : {&edges_, &grid_, &axes_, &wind_}) {
        if (b->vbo) glDeleteBuffers(1, &b->vbo);
        if (b->vao) glDeleteVertexArrays(1, &b->vao);
    }
    if (meshEbo_) glDeleteBuffers(1, &meshEbo_);
    if (meshVbo_) glDeleteBuffers(1, &meshVbo_);
    if (meshVao_) glDeleteVertexArrays(1, &meshVao_);
}

bool SceneRenderer::init(const std::filesystem::path& shaderDir) {
    const bool ok = meshShader_.load(shaderDir / "mesh.vert", shaderDir / "mesh.frag") &&
                    lineShader_.load(shaderDir / "line.vert", shaderDir / "line.frag");
    if (!ok) return false;
    buildAxes();
    return true;
}

void SceneRenderer::uploadLines(LineBuffer& buffer, const std::vector<float>& data) {
    if (!buffer.vao) {
        glGenVertexArrays(1, &buffer.vao);
        glGenBuffers(1, &buffer.vbo);
        glBindVertexArray(buffer.vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer.vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    }
    glBindVertexArray(buffer.vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
    buffer.count = static_cast<GLsizei>(data.size() / 7);
    glBindVertexArray(0);
}

void SceneRenderer::buildGrid(const SceneStyle& style) {
    std::vector<float> data;
    const int n = static_cast<int>(std::lround(kGridHalfExtent / kGridMinorStep));
    for (int i = -n; i <= n; ++i) {
        const float t = static_cast<float>(i) * kGridMinorStep;
        const glm::vec4& c = (i % kMajorEvery == 0) ? style.gridMajor : style.gridMinor;
        pushLine(data, {t, -kGridHalfExtent, 0.0f}, {t, kGridHalfExtent, 0.0f}, c);
        pushLine(data, {-kGridHalfExtent, t, 0.0f}, {kGridHalfExtent, t, 0.0f}, c);
    }
    uploadLines(grid_, data);
    gridBuiltMinor_ = style.gridMinor;
    gridBuiltMajor_ = style.gridMajor;
}

void SceneRenderer::buildAxes() {
    std::vector<float> data;
    const float l = 0.12f;
    pushLine(data, {0, 0, 0}, {l, 0, 0}, {0.86f, 0.30f, 0.30f, 1.0f});  // x: red, downstream
    pushLine(data, {0, 0, 0}, {0, l, 0}, {0.35f, 0.75f, 0.35f, 1.0f});  // y: green, left tip
    pushLine(data, {0, 0, 0}, {0, 0, l}, {0.35f, 0.55f, 0.95f, 1.0f});  // z: blue, up
    uploadLines(axes_, data);
}

void SceneRenderer::buildWindArrow(const SceneStyle& style) {
    // Upstream of the model, pointing the way the air moves (+x).
    std::vector<float> data;
    const glm::vec4 c = style.windArrow;
    // Drawn at a size of 1, and made bigger to suit the design.
    for (float y : {-0.25f, 0.0f, 0.25f}) {
        const glm::vec3 tail(-0.45f, y, 0.0f), tip(-0.15f, y, 0.0f);
        pushLine(data, tail, tip, c);
        pushLine(data, tip, tip + glm::vec3(-0.04f, 0.02f, 0.0f), c);
        pushLine(data, tip, tip + glm::vec3(-0.04f, -0.02f, 0.0f), c);
    }
    uploadLines(wind_, data);
    windBuiltColor_ = c;
}

void SceneRenderer::setMesh(const Mesh& mesh, const std::vector<float>* stress) {
    if (!meshVao_) {
        glGenVertexArrays(1, &meshVao_);
        glGenBuffers(1, &meshVbo_);
        glGenBuffers(1, &meshEbo_);
    }
    std::vector<float> interleaved;
    interleaved.reserve(mesh.positions.size() * 7);
    const bool coloured = stress && stress->size() == mesh.positions.size();
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const auto& p = mesh.positions[i];
        const auto& n = mesh.normals[i];
        interleaved.insert(interleaved.end(), {p.x, p.y, p.z, n.x, n.y, n.z, coloured ? (*stress)[i] : -1.0f});
    }
    glBindVertexArray(meshVao_);
    glBindBuffer(GL_ARRAY_BUFFER, meshVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)), interleaved.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, meshEbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                 mesh.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(6 * sizeof(float)));
    glBindVertexArray(0);
    meshIndexCount_ = static_cast<GLsizei>(mesh.indices.size());

    std::vector<float> edgeData;
    edgeData.reserve(mesh.edgeLines.size() * 7);
    for (const auto& p : mesh.edgeLines) edgeData.insert(edgeData.end(), {p.x, p.y, p.z, 1.0f, 1.0f, 1.0f, 1.0f});
    uploadLines(edges_, edgeData);
}

void SceneRenderer::render(const OrbitCamera& camera, int width, int height, const glm::mat4& model, float floorZ,
                           float modelSize, float halfWidth, const SceneStyle& style, const SceneOptions& options) {
    if (!meshShader_.valid() || !lineShader_.valid()) {
        glClearColor(0.4f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    if (style.gridMinor != gridBuiltMinor_ || style.gridMajor != gridBuiltMajor_) buildGrid(style);
    if (style.windArrow != windBuiltColor_) buildWindArrow(style);

    const float aspect = static_cast<float>(width) / static_cast<float>(std::max(height, 1));
    const glm::mat4 view = camera.view();
    const glm::mat4 proj = camera.projection(aspect);
    const glm::mat4 viewProj = proj * view;

    glClearColor(style.background.r, style.background.g, style.background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // The view that is cut open: take away the side nearer the viewer.
    const glm::vec3 toViewer = glm::normalize(camera.position() - camera.target);
    const float cutY = options.sectionAt * halfWidth;
    const glm::vec4 noCut(0.0f);
    const glm::vec4 cut = !options.section ? noCut : toViewer.y > 0.0f ? glm::vec4(0.0f, 1.0f, 0.0f, cutY) : glm::vec4(0.0f, -1.0f, 0.0f, -cutY);

    lineShader_.use();
    lineShader_.set("uCut", noCut);
    lineShader_.set("uUseVertexColor", 1);
    lineShader_.set("uColor", glm::vec4(1.0f));
    if (options.showGrid && grid_.count > 0) {
        // The squares are ten times bigger for a plane.
        const float grow = std::pow(10.0f, std::max(0.0f, std::floor(std::log10(std::max(modelSize, 1e-3f) / 2.0f)) + 1.0f));
        const glm::mat4 floor = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, floorZ)), glm::vec3(grow, grow, 1.0f));
        lineShader_.set("uMvp", viewProj * floor);
        lineShader_.set("uModel", floor);
        lineShader_.set("uFadeCentre", glm::vec3(camera.target.x, camera.target.y, floorZ));
        lineShader_.set("uFadeRadius", kGridHalfExtent * 0.9f * grow);
        glDepthMask(GL_FALSE);
        glBindVertexArray(grid_.vao);
        glDrawArrays(GL_LINES, 0, grid_.count);
        glDepthMask(GL_TRUE);
    }
    lineShader_.set("uFadeRadius", 0.0f);  // no fade for the rest
    if (options.showWind && wind_.count > 0) {
        const glm::mat4 m = glm::scale(glm::mat4(1.0f), glm::vec3(modelSize));
        lineShader_.set("uMvp", viewProj * m);
        lineShader_.set("uModel", m);
        glBindVertexArray(wind_.vao);
        glDrawArrays(GL_LINES, 0, wind_.count);
    }

    if (meshIndexCount_ > 0) {
        const bool flat = options.style == DrawStyle::HiddenRemoved;
        if (options.style != DrawStyle::Wireframe) {
            meshShader_.use();
            meshShader_.set("uMvp", viewProj * model);
            meshShader_.set("uModel", model);
            meshShader_.set("uCameraPos", camera.position());
            meshShader_.set("uViewDir", toViewer);
            meshShader_.set("uPerspective", camera.perspective ? 1 : 0);
            meshShader_.set("uSurfaceColor", flat ? glm::vec3(style.background) : style.surface);
            meshShader_.set("uFlat", flat ? 1 : 0);
            meshShader_.set("uCut", cut);
            meshShader_.set("uCutColor", style.cut);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(1.0f, 1.0f);
            glBindVertexArray(meshVao_);
            glDrawElements(GL_TRIANGLES, meshIndexCount_, GL_UNSIGNED_INT, nullptr);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }

        if (options.style != DrawStyle::Shaded && edges_.count > 0) {
            lineShader_.use();
            lineShader_.set("uCut", cut);
            lineShader_.set("uMvp", viewProj * model);
            lineShader_.set("uModel", model);
            lineShader_.set("uUseVertexColor", 0);
            lineShader_.set("uColor", style.edges);
            glBindVertexArray(edges_.vao);
            glDrawArrays(GL_LINES, 0, edges_.count);
            lineShader_.set("uUseVertexColor", 1);
            lineShader_.set("uCut", noCut);
        }
    }

    if (options.showAxes && axes_.count > 0) {
        lineShader_.use();
        const glm::mat4 m = glm::scale(glm::mat4(1.0f), glm::vec3(std::max(1.0f, modelSize)));
        lineShader_.set("uMvp", viewProj * m);
        lineShader_.set("uModel", m);
        glDisable(GL_DEPTH_TEST);  // always visible
        glBindVertexArray(axes_.vao);
        glDrawArrays(GL_LINES, 0, axes_.count);
        glEnable(GL_DEPTH_TEST);
    }
    glBindVertexArray(0);
}

}  // namespace aw
