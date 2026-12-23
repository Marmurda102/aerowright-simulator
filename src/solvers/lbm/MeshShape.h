#pragma once
// Any closed triangle mesh as a solid in the particle wind tunnel.
// Inside test: count how many times a ray along +x crosses the surface
// (odd = inside). Surface position on each link: exact segment-triangle hit,
// so the wall sits between cells and sub-millimetre moves still change the
// forces. Triangles are sorted into 1-cell bins over (y, z) to keep it fast.

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

#include "solvers/lbm/LbmDomain.h"

namespace aw::lbm {

class MeshShape final : public LbmShape {
public:
    // vertices already in lattice coordinates; 3 indices per triangle.
    MeshShape(const std::vector<glm::dvec3>& vertices, const std::vector<std::uint32_t>& indices);

    bool inside(const glm::dvec3& p) const override;
    double entry(const glm::dvec3& a, const glm::dvec3& b) const override;

    [[nodiscard]] glm::dvec3 lo() const { return lo_; }
    [[nodiscard]] glm::dvec3 hi() const { return hi_; }
    [[nodiscard]] std::size_t triangleCount() const { return tris_.size(); }

private:
    struct Tri {
        glm::dvec3 a, b, c;
        glm::dvec3 lo, hi;
    };
    [[nodiscard]] const std::vector<std::uint32_t>* bin(int by, int bz) const;

    std::vector<Tri> tris_;
    glm::dvec3 lo_{0.0}, hi_{0.0};
    int by0_ = 0, bz0_ = 0, nby_ = 0, nbz_ = 0;
    std::vector<std::vector<std::uint32_t>> bins_;
};

// Closed sphere mesh (latitude/longitude), for tests and the sphere check.
void makeSphereMesh(const glm::dvec3& centre, double radius, int segments, std::vector<glm::dvec3>& vertices,
                    std::vector<std::uint32_t>& indices);

}  // namespace aw::lbm
