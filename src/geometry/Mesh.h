#pragma once
// A 3D shape made of triangles, plus the dark lines drawn along its edges. In metres: x points
// back (the way the wind blows), y to the right wing tip, z up.

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

namespace aw {

struct Mesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<std::uint32_t> indices;    // three points for each triangle
    std::vector<glm::vec3> edgeLines;      // two points for each line

    void clear() {
        positions.clear();
        normals.clear();
        indices.clear();
        edgeLines.clear();
    }
    [[nodiscard]] std::size_t triangleCount() const { return indices.size() / 3; }
};

}  // namespace aw
