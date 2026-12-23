#include "solvers/lbm/MeshShape.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace aw::lbm {

namespace {

// Tiny fixed offsets for the inside ray, so it never runs exactly along an
// edge or through a vertex that sits on a whole-number lattice line.
constexpr double kRayDy = 1.37e-7;
constexpr double kRayDz = 2.71e-7;

}  // namespace

MeshShape::MeshShape(const std::vector<glm::dvec3>& vertices, const std::vector<std::uint32_t>& indices) {
    lo_ = glm::dvec3(1e300);
    hi_ = glm::dvec3(-1e300);
    tris_.reserve(indices.size() / 3);
    for (std::size_t k = 0; k + 2 < indices.size(); k += 3) {
        Tri t{vertices[indices[k]], vertices[indices[k + 1]], vertices[indices[k + 2]], {}, {}};
        if (glm::length(glm::cross(t.b - t.a, t.c - t.a)) <= 1e-14) continue;  // degenerate
        t.lo = glm::min(t.a, glm::min(t.b, t.c));
        t.hi = glm::max(t.a, glm::max(t.b, t.c));
        lo_ = glm::min(lo_, t.lo);
        hi_ = glm::max(hi_, t.hi);
        tris_.push_back(t);
    }
    if (tris_.empty()) {
        lo_ = hi_ = glm::dvec3(0.0);
        return;
    }
    by0_ = static_cast<int>(std::floor(lo_.y)) - 1;
    bz0_ = static_cast<int>(std::floor(lo_.z)) - 1;
    nby_ = static_cast<int>(std::floor(hi_.y)) + 2 - by0_;
    nbz_ = static_cast<int>(std::floor(hi_.z)) + 2 - bz0_;
    bins_.assign(static_cast<std::size_t>(nby_) * nbz_, {});
    for (std::uint32_t i = 0; i < tris_.size(); ++i) {
        const Tri& t = tris_[i];
        const int y0 = static_cast<int>(std::floor(t.lo.y)) - by0_, y1 = static_cast<int>(std::floor(t.hi.y)) - by0_;
        const int z0 = static_cast<int>(std::floor(t.lo.z)) - bz0_, z1 = static_cast<int>(std::floor(t.hi.z)) - bz0_;
        for (int z = z0; z <= z1; ++z)
            for (int y = y0; y <= y1; ++y) bins_[static_cast<std::size_t>(z) * nby_ + y].push_back(i);
    }
}

const std::vector<std::uint32_t>* MeshShape::bin(int by, int bz) const {
    const int y = by - by0_, z = bz - bz0_;
    if (y < 0 || z < 0 || y >= nby_ || z >= nbz_) return nullptr;
    return &bins_[static_cast<std::size_t>(z) * nby_ + y];
}

bool MeshShape::inside(const glm::dvec3& p) const {
    if (tris_.empty() || p.x < lo_.x || p.y < lo_.y || p.z < lo_.z || p.x > hi_.x || p.y > hi_.y || p.z > hi_.z) return false;
    const double py = p.y + kRayDy, pz = p.z + kRayDz;
    const auto* list = bin(static_cast<int>(std::floor(py)), static_cast<int>(std::floor(pz)));
    if (!list) return false;
    int crossings = 0;
    for (const std::uint32_t i : *list) {
        const Tri& t = tris_[i];
        if (t.hi.x < p.x || py < t.lo.y || py > t.hi.y || pz < t.lo.z || pz > t.hi.z) continue;
        // Barycentric coordinates of (py, pz) in the triangle projected onto the y-z plane.
        const double d = (t.b.y - t.a.y) * (t.c.z - t.a.z) - (t.c.y - t.a.y) * (t.b.z - t.a.z);
        if (d == 0.0) continue;  // edge-on to the ray
        const double u = ((py - t.a.y) * (t.c.z - t.a.z) - (t.c.y - t.a.y) * (pz - t.a.z)) / d;
        const double v = ((t.b.y - t.a.y) * (pz - t.a.z) - (py - t.a.y) * (t.b.z - t.a.z)) / d;
        if (u < 0.0 || v < 0.0 || u + v > 1.0) continue;
        const double x = t.a.x + u * (t.b.x - t.a.x) + v * (t.c.x - t.a.x);
        if (x > p.x) ++crossings;
    }
    return (crossings & 1) != 0;
}

double MeshShape::entry(const glm::dvec3& a, const glm::dvec3& b) const {
    if (tris_.empty()) return -1.0;
    const glm::dvec3 slo = glm::min(a, b), shi = glm::max(a, b);
    if (shi.x < lo_.x || shi.y < lo_.y || shi.z < lo_.z || slo.x > hi_.x || slo.y > hi_.y || slo.z > hi_.z) return -1.0;
    const glm::dvec3 dir = b - a;
    double best = 2.0;
    for (int bz = static_cast<int>(std::floor(slo.z)); bz <= static_cast<int>(std::floor(shi.z)); ++bz)
        for (int by = static_cast<int>(std::floor(slo.y)); by <= static_cast<int>(std::floor(shi.y)); ++by) {
            const auto* list = bin(by, bz);
            if (!list) continue;
            for (const std::uint32_t i : *list) {
                const Tri& t = tris_[i];
                if (t.hi.x < slo.x || t.lo.x > shi.x || t.hi.y < slo.y || t.lo.y > shi.y || t.hi.z < slo.z || t.lo.z > shi.z) continue;
                // Moller-Trumbore, both faces.
                const glm::dvec3 e1 = t.b - t.a, e2 = t.c - t.a;
                const glm::dvec3 pv = glm::cross(dir, e2);
                const double det = glm::dot(e1, pv);
                if (std::abs(det) < 1e-15) continue;
                const double inv = 1.0 / det;
                const glm::dvec3 tv = a - t.a;
                const double u = glm::dot(tv, pv) * inv;
                if (u < -1e-12 || u > 1.0 + 1e-12) continue;
                const glm::dvec3 qv = glm::cross(tv, e1);
                const double v = glm::dot(dir, qv) * inv;
                if (v < -1e-12 || u + v > 1.0 + 1e-12) continue;
                const double s = glm::dot(e2, qv) * inv;
                if (s >= 0.0 && s <= 1.0) best = std::min(best, s);
            }
        }
    return best <= 1.0 ? std::max(best, 1e-6) : -1.0;
}

void makeSphereMesh(const glm::dvec3& centre, double radius, int segments, std::vector<glm::dvec3>& vertices,
                    std::vector<std::uint32_t>& indices) {
    vertices.clear();
    indices.clear();
    const int rings = std::max(segments / 2, 2);
    const double pi = std::numbers::pi;
    vertices.push_back(centre + glm::dvec3(0, 0, radius));
    for (int r = 1; r < rings; ++r) {
        const double th = pi * r / rings;
        for (int s = 0; s < segments; ++s) {
            const double ph = 2.0 * pi * s / segments;
            vertices.push_back(centre + radius * glm::dvec3(std::sin(th) * std::cos(ph), std::sin(th) * std::sin(ph), std::cos(th)));
        }
    }
    vertices.push_back(centre - glm::dvec3(0, 0, radius));
    const auto ring = [&](int r, int s) { return static_cast<std::uint32_t>(1 + (r - 1) * segments + (s % segments)); };
    const auto bottom = static_cast<std::uint32_t>(vertices.size() - 1);
    for (int s = 0; s < segments; ++s) indices.insert(indices.end(), {0u, ring(1, s), ring(1, s + 1)});
    for (int r = 1; r + 1 < rings; ++r)
        for (int s = 0; s < segments; ++s) {
            indices.insert(indices.end(), {ring(r, s), ring(r + 1, s), ring(r + 1, s + 1)});
            indices.insert(indices.end(), {ring(r, s), ring(r + 1, s + 1), ring(r, s + 1)});
        }
    for (int s = 0; s < segments; ++s) indices.insert(indices.end(), {bottom, ring(rings - 1, s + 1), ring(rings - 1, s)});
}

}  // namespace aw::lbm
