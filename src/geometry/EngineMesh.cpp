#include "geometry/EngineMesh.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/geometric.hpp>

#include "geometry/WingMesh.h"

namespace aw {

void clampEngine(EngineParams& e) {
    const auto fix = [](double& v, double lo, double hi, double fallback) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
    fix(e.power, 1.0, 2.0e7, 100000.0);
    fix(e.propDiameter, 0.05, 8.0, 1.8);
    fix(e.thrust, 0.1, 1.0e6, 20000.0);
    fix(e.length, 0.02, 15.0, 1.2);
    fix(e.diameter, 0.01, 5.0, 0.6);
}

BodyParams nacelleShape(const EngineParams& e) {
    BodyParams b;
    b.length = e.length;
    b.width = e.diameter;
    b.height = e.diameter;
    b.tailUp = 0.0;
    if (e.type == EngineType::Propeller) {
        b.nose = 0.25;  // the spinner
        b.tail = 0.55;
        b.tailSize = 0.25;
    } else {
        b.nose = 0.04;  // a blunt, open-looking inlet
        b.tail = 0.30;
        b.tailSize = 0.60;
    }
    clampBody(b);
    return b;
}

Mesh buildEngineMesh(const EngineParams& engine, const glm::dvec3& position) {
    EngineParams e = engine;
    clampEngine(e);
    Mesh m = buildBodyMesh(nacelleShape(e), position);
    if (e.type != EngineType::Propeller) return m;
    // Three thin blades just in front of the spinner.
    const double r = 0.5 * e.propDiameter, hub = 0.12 * e.diameter, chord = std::max(0.06 * r, 0.01), thick = 0.25 * chord;
    const glm::dvec3 centre = position + glm::dvec3(-0.02 * e.length, 0.0, 0.0);
    for (int k = 0; k < 3; ++k) {
        const double a = 2.0 * std::numbers::pi * k / 3.0 + 0.3;
        const glm::dvec3 out(0.0, std::cos(a), std::sin(a));
        const glm::dvec3 side(0.0, -std::sin(a), std::cos(a));
        // A flat box from the hub to the tip, its chord twisted towards the air.
        const glm::dvec3 c0 = centre + hub * out, c1 = centre + r * out;
        const glm::dvec3 w = 0.5 * chord * glm::normalize(side * 0.8 + glm::dvec3(0.6, 0.0, 0.0));
        const glm::dvec3 t = glm::dvec3(0.5 * thick, 0.0, 0.0);
        const glm::dvec3 corners[8] = {c0 - w - t, c0 + w - t, c1 + w * 0.6 - t, c1 - w * 0.6 - t,
                                       c0 - w + t, c0 + w + t, c1 + w * 0.6 + t, c1 - w * 0.6 + t};
        const auto base = static_cast<std::uint32_t>(m.positions.size());
        for (const auto& c : corners) m.positions.emplace_back(c);
        static const std::uint32_t kFaces[12][3] = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                                                    {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7}};
        for (const auto& f : kFaces) m.indices.insert(m.indices.end(), {base + f[0], base + f[1], base + f[2]});
        for (int q = 0; q < 8; ++q) m.normals.emplace_back(glm::vec3(glm::normalize(corners[q] - centre)));
    }
    return m;
}

}  // namespace aw
