#pragma once
// A triangle mesh plus the outline edges drawn on top of it (CAD look).
// Positions in metres, world axes: +x downstream (the wind blows along +x),
// +y to the left wing tip, +z up.

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

namespace aw {

struct Mesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<std::uint32_t> indices;    // triangles, 3 per face
    std::vector<glm::vec3> edgeLines;      // pairs of points: feature edges to outline

    void clear() {
        positions.clear();
        normals.clear();
        indices.clear();
        edgeLines.clear();
    }
    [[nodiscard]] std::size_t triangleCount() const { return indices.size() / 3; }
};

}  // namespace aw
