#include "render/ModelPicture.h"

#include <algorithm>
#include <cstdint>

namespace aw {

ModelPicture::~ModelPicture() {
    for (GLuint a : {vao_, airVao_}) {
        if (a) glDeleteVertexArrays(1, &a);
    }
    for (GLuint b : {vbo_, pressureVbo_, ebo_, airVbo_}) {
        if (b) glDeleteBuffers(1, &b);
    }
}

bool ModelPicture::init(const std::filesystem::path& shaderDir) {
    return shader_.load(shaderDir / "picture.vert", shaderDir / "picture.frag") &&
           airShader_.load(shaderDir / "airlines.vert", shaderDir / "airlines.frag") &&
           backShader_.load(shaderDir / "backdrop.vert", shaderDir / "backdrop.frag");
}

void ModelPicture::setMesh(const Mesh& mesh) {
    if (!vao_) {
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glGenBuffers(1, &pressureVbo_);
        glGenBuffers(1, &ebo_);
    }
    std::vector<float> data;
    data.reserve(mesh.positions.size() * 6);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const auto &p = mesh.positions[i], &n = mesh.normals[i];
        data.insert(data.end(), {p.x, p.y, p.z, n.x, n.y, n.z});
    }
    vertexCount_ = mesh.positions.size();
    indexCount_ = static_cast<GLsizei>(mesh.indices.size());
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)), mesh.indices.data(),
                 GL_STATIC_DRAW);
    glDisableVertexAttribArray(2);  // no pressures for this shape yet
    glBindVertexArray(0);
}

void ModelPicture::setPressure(const std::vector<float>& perVertex) {
    if (!vao_ || perVertex.size() != vertexCount_) return;
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, pressureVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(perVertex.size() * sizeof(float)), perVertex.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(float), reinterpret_cast<void*>(0));
    glBindVertexArray(0);
}

void ModelPicture::setAirLines(const std::vector<AirPiece>& pieces) {
    if (!airVao_) {
        glGenVertexArrays(1, &airVao_);
        glGenBuffers(1, &airVbo_);
    }
    airCount_ = static_cast<GLsizei>(pieces.size());
    glBindVertexArray(airVao_);
    glBindBuffer(GL_ARRAY_BUFFER, airVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pieces.size() * sizeof(AirPiece)), pieces.data(), GL_DYNAMIC_DRAW);
    for (GLuint k = 0; k < 2; ++k) {
        glEnableVertexAttribArray(k);
        glVertexAttribPointer(k, 4, GL_FLOAT, GL_FALSE, sizeof(AirPiece), reinterpret_cast<void*>(k * sizeof(glm::vec4)));
        glVertexAttribDivisor(k, 1);  // one strip per piece
    }
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(AirPiece), reinterpret_cast<void*>(2 * sizeof(glm::vec4)));
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(AirPiece), reinterpret_cast<void*>(2 * sizeof(glm::vec4) + sizeof(glm::vec2)));
    glVertexAttribDivisor(3, 1);
    glBindVertexArray(0);
}

void ModelPicture::render(int width, int height, const glm::mat4& mvp, const glm::mat4& model, const glm::vec3& light, const glm::vec3& eye,
                          Look look, float lowestPressure, const AirDots* air) {
    if (!ready()) return;
    buffer_.resize(width, height, 8);
    buffer_.bind();
    glClearColor(0.22f, 0.24f, 0.28f, 0.0f);  // see-through; the grey only tints the smoothed outline
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    if (air) {  // the lines fade into the background, so it has to be there first
        glDisable(GL_DEPTH_TEST);
        backShader_.use();
        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    shader_.use();
    shader_.set("uMvp", mvp);
    shader_.set("uModel", model);
    shader_.set("uLight", light);
    shader_.set("uEye", eye);
    shader_.set("uMode", static_cast<int>(look));
    shader_.set("uLowest", lowestPressure);
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr);
    if (air && airCount_ > 0) {
        // Blended over the picture, so that the edges and the ends are smooth.
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        airShader_.use();
        airShader_.set("uMvp", mvp);
        airShader_.set("uHalfSize", 0.5f * glm::vec2(static_cast<float>(width), static_cast<float>(height)));
        airShader_.set("uReach", 0.6f * std::max(air->lineWidth, air->dotSize) + 1.0f);
        airShader_.set("uLine", 0.5f * air->lineWidth);
        airShader_.set("uDot", 0.5f * air->dotSize);
        airShader_.set("uSpacing", air->spacing);
        airShader_.set("uPhase", air->phase);
        airShader_.set("uDistance", air->distance);
        glBindVertexArray(airVao_);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, airCount_);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    glBindVertexArray(0);
    buffer_.resolve();
}

}  // namespace aw
