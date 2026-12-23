#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>

#include "geometry/Naca.h"
#include "geometry/WingMesh.h"

using Catch::Approx;
using namespace aw;

TEST_CASE("Planform numbers for a tapered wing", "[wing]") {
    WingParams p;
    p.span = 1.2;
    p.rootChord = 0.25;
    p.tipChord = 0.15;
    const auto g = wingGeometry(p);
    CHECK(g.area == Approx(0.24));
    CHECK(g.aspectRatio == Approx(6.0));
    CHECK(g.taperRatio == Approx(0.6));
    CHECK(g.meanAeroChord == Approx(0.204167).epsilon(1e-4));
}

TEST_CASE("Wing mesh has the right size and outward normals", "[wing]") {
    WingParams p;
    p.sweep = 0.0;
    p.dihedral = 0.0;
    p.twist = 0.0;
    const auto airfoil = naca4Outline(*parseNaca4("2412"), 41);
    const Mesh mesh = buildWingMesh(p, airfoil);
    REQUIRE(mesh.triangleCount() > 0);
    REQUIRE(mesh.normals.size() == mesh.positions.size());

    float minY = 1e9f, maxY = -1e9f, maxX = -1e9f;
    for (const auto& v : mesh.positions) {
        minY = std::min(minY, v.y);
        maxY = std::max(maxY, v.y);
        maxX = std::max(maxX, v.x);
    }
    CHECK(maxY - minY == Approx(1.2f));
    CHECK(maxX == Approx(0.25f));  // root trailing edge

    // Every triangle's winding agrees with the stored normals, which must point
    // away from the inside of the wing.
    int bad = 0;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        const auto& a = mesh.positions[mesh.indices[t]];
        const auto& b = mesh.positions[mesh.indices[t + 1]];
        const auto& c = mesh.positions[mesh.indices[t + 2]];
        const glm::vec3 face = glm::cross(b - a, c - a);
        const glm::vec3 stored = mesh.normals[mesh.indices[t]] + mesh.normals[mesh.indices[t + 1]] +
                                 mesh.normals[mesh.indices[t + 2]];
        if (glm::length(face) > 1e-12f && glm::dot(face, stored) <= 0.0f) ++bad;
    }
    CHECK(bad == 0);

    // A vertex on the upper surface at mid-chord must face up.
    const int perStation = static_cast<int>(airfoil.size());
    const int rootStation = p.spanStations / 2;
    const auto& upperMid = mesh.normals[rootStation * perStation + 10];
    CHECK(upperMid.z > 0.5f);
}

TEST_CASE("One millimetre more span moves the tips", "[wing][sensitivity]") {
    WingParams a;
    WingParams b = a;
    b.span += 0.001;
    const auto airfoil = naca4Outline(*parseNaca4("2412"), 41);
    const auto ma = buildWingMesh(a, airfoil);
    const auto mb = buildWingMesh(b, airfoil);
    CHECK(mb.positions.back().y > ma.positions.back().y);
    CHECK(wingGeometry(b).area > wingGeometry(a).area);
}
