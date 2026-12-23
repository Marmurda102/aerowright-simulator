#include "geometry/BodyMesh.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/geometric.hpp>

namespace aw {
namespace {

constexpr int kRings = 64;   // along the length
constexpr int kAround = 32;  // around each ring

double smoothstep(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}

// Ring positions along the length: closer together at the nose and the tail end.
double ringT(int i) {
    const double u = static_cast<double>(i) / kRings;
    return 0.6 * (0.5 - 0.5 * std::cos(std::numbers::pi * u)) + 0.4 * u;
}

// Perimeter of an ellipse with semi-axes a, b (Ramanujan).
double ellipsePerimeter(double a, double b) {
    const double h = (a - b) * (a - b) / std::max((a + b) * (a + b), 1e-30);
    return std::numbers::pi * (a + b) * (1.0 + 3.0 * h / (10.0 + std::sqrt(std::max(4.0 - 3.0 * h, 0.0))));
}

}  // namespace

void clampBody(BodyParams& b) {
    const auto fix = [](double& v, double lo, double hi, double fallback) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
    fix(b.length, 0.05, 100.0, 1.0);
    fix(b.width, 0.005, 20.0, 0.12);
    fix(b.height, 0.005, 20.0, 0.14);
    fix(b.nose, 0.02, 0.6, 0.15);
    fix(b.tail, 0.02, 0.8, 0.4);
    if (b.nose + b.tail > 0.95) b.tail = 0.95 - b.nose;
    fix(b.tailSize, 0.0, 1.0, 0.15);
    fix(b.tailUp, 0.0, 1.0, 0.6);
    fix(b.wingAt, 0.0, 1.0, 0.35);
    fix(b.wingHeight, -1.0, 1.0, -0.5);
    fix(b.wingSpan, 0.0, 120.0, 0.0);
    fix(b.wingSweep, -10.0, 60.0, 0.0);
    fix(b.wingAspect, 2.0, 40.0, 8.0);
}

BodySection bodySection(const BodyParams& b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    BodySection s;
    const double tailStart = 1.0 - b.tail;
    if (t < b.nose) {
        const double u = t / std::max(b.nose, 1e-9);
        s.size = std::sqrt(std::max(0.0, 1.0 - (1.0 - u) * (1.0 - u)));  // a rounded (elliptic) nose
    } else if (t <= tailStart) {
        s.size = 1.0;
    } else {
        const double u = smoothstep((t - tailStart) / std::max(b.tail, 1e-9));
        s.size = 1.0 - (1.0 - b.tailSize) * u;
        s.centreZ = b.tailUp * 0.5 * b.height * (1.0 - b.tailSize) * u;  // the tail end rises; tailUp = 1 keeps the top straight
    }
    return s;
}

Mesh buildBodyMesh(const BodyParams& body, const glm::dvec3& position) {
    BodyParams b = body;
    clampBody(b);
    Mesh m;
    // Ring 0 is the nose point; ring kRings is the tail end (closed with a cap).
    for (int i = 0; i <= kRings; ++i) {
        const double t = ringT(i);
        const BodySection s = bodySection(b, t);
        for (int j = 0; j < kAround; ++j) {
            const double phi = 2.0 * std::numbers::pi * j / kAround;
            const glm::dvec3 p = position + glm::dvec3(t * b.length, 0.5 * b.width * s.size * std::cos(phi), s.centreZ + 0.5 * b.height * s.size * std::sin(phi));
            m.positions.emplace_back(p);
        }
    }
    const auto at = [](int i, int j) { return static_cast<std::uint32_t>(i * kAround + (j % kAround)); };
    for (int i = 0; i < kRings; ++i) {
        for (int j = 0; j < kAround; ++j) {
            // Outward-facing triangles (x back, y right, z up; phi runs y -> z).
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j)});
            m.indices.insert(m.indices.end(), {at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)});
        }
    }
    // Tail cap: a fan to the centre of the last ring.
    const BodySection end = bodySection(b, 1.0);
    if (end.size > 1e-6) {
        const auto centre = static_cast<std::uint32_t>(m.positions.size());
        m.positions.emplace_back(position + glm::dvec3(b.length, 0.0, end.centreZ));
        for (int j = 0; j < kAround; ++j) m.indices.insert(m.indices.end(), {at(kRings, j), at(kRings, j + 1), centre});
    }
    // Smooth normals.
    m.normals.assign(m.positions.size(), glm::vec3(0.0f));
    for (std::size_t k = 0; k + 2 < m.indices.size(); k += 3) {
        const glm::vec3 a = m.positions[m.indices[k]], c1 = m.positions[m.indices[k + 1]], c2 = m.positions[m.indices[k + 2]];
        const glm::vec3 n = glm::cross(c1 - a, c2 - a);
        for (int q = 0; q < 3; ++q) m.normals[m.indices[k + static_cast<std::size_t>(q)]] += n;
    }
    for (auto& n : m.normals) {
        const float len = glm::length(n);
        n = len > 1e-12f ? n / len : glm::vec3(1.0f, 0.0f, 0.0f);
    }
    // Outline edges: the side and top profile lines.
    for (int i = 0; i < kRings; ++i) {
        for (int j : {0, kAround / 4, kAround / 2, 3 * kAround / 4}) {
            m.edgeLines.push_back(m.positions[at(i, j)]);
            m.edgeLines.push_back(m.positions[at(i + 1, j)]);
        }
    }
    return m;
}

double bodyWettedArea(const BodyParams& body) {
    BodyParams b = body;
    clampBody(b);
    double area = 0.0;
    constexpr int kSteps = 400;
    for (int i = 0; i < kSteps; ++i) {
        const double t0 = static_cast<double>(i) / kSteps, t1 = static_cast<double>(i + 1) / kSteps;
        const double s0 = bodySection(b, t0).size, s1 = bodySection(b, t1).size;
        const double p = ellipsePerimeter(0.25 * b.width * (s0 + s1), 0.25 * b.height * (s0 + s1));
        const double dx = (t1 - t0) * b.length;
        const double dr = 0.25 * (b.width + b.height) * (s1 - s0);
        area += p * std::sqrt(dx * dx + dr * dr);
    }
    const double end = bodySection(b, 1.0).size;
    return area + std::numbers::pi * 0.25 * b.width * b.height * end * end;
}

double bodyFrontalArea(const BodyParams& body) { return std::numbers::pi * 0.25 * body.width * body.height; }

}  // namespace aw
