// Particle wind tunnel (lattice Boltzmann) on the CPU: checks against exact
// solutions. The GPU solver is checked against this one in --validate lbm.

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#include <catch2/generators/catch_generators.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "solvers/lbm/CylinderBenchmark.h"
#include "solvers/lbm/LbmCpu.h"
#include "solvers/lbm/LbmDomain.h"
#include "solvers/lbm/MeshShape.h"

#include <glm/geometric.hpp>

using namespace aw::lbm;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

double totalMass(LbmCpu& solver, const LbmDomain& d) {
    double m = 0.0;
    for (int z = 0; z < d.nz(); ++z)
        for (int y = 0; y < d.ny(); ++y)
            for (int x = 0; x < d.nx(); ++x) m += solver.cell(x, y, z).density;
    return m;
}

// Steps until the velocity at one cell stops changing.
void runToSteady(LbmCpu& solver, int x, int y, int z, int maxSteps) {
    double last = solver.cell(x, y, z).velocity.x;
    for (int s = 0; s < maxSteps; s += 500) {
        solver.step(500);
        const double now = solver.cell(x, y, z).velocity.x;
        if (std::abs(now - last) <= 1e-9 * std::abs(now) + 1e-15) return;
        last = now;
    }
}

}  // namespace

TEST_CASE("still and uniformly moving air stays as it is and keeps its mass", "[lbm]") {
    LbmConfig c;
    c.nx = 8;
    c.ny = 6;
    c.nz = 4;
    c.edgeX = EdgeX::Periodic;
    c.edgeY = Edge::Periodic;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.7;
    LbmDomain d(c);
    d.setInitialVelocity([](double, double, double) { return glm::dvec3(0.05, -0.02, 0.01); });
    d.finalize();
    LbmCpu solver(d);
    const double mass0 = totalMass(solver, d);
    solver.step(200);
    CHECK_THAT(totalMass(solver, d), WithinRel(mass0, 1e-6));
    for (int z = 0; z < c.nz; ++z)
        for (int y = 0; y < c.ny; ++y)
            for (int x = 0; x < c.nx; ++x) {
                const auto s = solver.cell(x, y, z);
                CHECK_THAT(s.velocity.x, WithinAbs(0.05, 1e-6));
                CHECK_THAT(s.velocity.y, WithinAbs(-0.02, 1e-6));
                CHECK_THAT(s.velocity.z, WithinAbs(0.01, 1e-6));
                CHECK_THAT(s.density, WithinAbs(1.0, 1e-6));
            }
}

TEST_CASE("flow between two plates matches the exact parabola", "[lbm]") {
    // Walls at y = -0.5 and y = ny - 0.5, pushed along x by a body force.
    LbmConfig c;
    c.nx = 4;
    c.ny = 16;
    c.nz = 1;
    c.edgeX = EdgeX::Periodic;
    c.edgeY = Edge::Wall;
    c.edgeZ = Edge::Periodic;
    c.tau = 1.0;
    c.bodyForce = glm::dvec3(1e-6, 0.0, 0.0);
    LbmDomain d(c);
    d.finalize();
    LbmCpu solver(d);
    runToSteady(solver, 0, c.ny / 2, 0, 60000);

    const double nu = (c.tau - 0.5) / 3.0;
    const double H = c.ny;
    const double umax = c.bodyForce.x / (2.0 * nu) * (H / 2) * (H / 2);
    double worst = 0.0;
    for (int y = 0; y < c.ny; ++y) {
        const double s = y + 0.5;
        const double exact = c.bodyForce.x / (2.0 * nu) * s * (H - s);
        worst = std::max(worst, std::abs(solver.cell(1, y, 0).velocity.x - exact) / umax);
    }
    CHECK(worst < 1e-3);
}

TEST_CASE("walls that sit between cells still give the right flow, and it gets better with a finer grid", "[lbm]") {
    // Plates as solid shapes at y = 0.7 and y = 0.7 + W: they cut the links at
    // 0.3 and 0.7 of a cell, so the solver has to place them inside the cell.
    auto errorFor = [](int width) {
        LbmConfig c;
        c.nx = 4;
        c.ny = width + 3;
        c.nz = 1;
        c.edgeX = EdgeX::Periodic;
        c.edgeY = Edge::Periodic;
        c.edgeZ = Edge::Periodic;
        c.tau = 1.0;
        c.bodyForce = glm::dvec3(1e-6, 0.0, 0.0);
        const double bottom = 0.7, top = 0.7 + width;
        LbmDomain d(c);
        d.addShape(std::make_shared<HalfSpace>(glm::dvec3(0, 1, 0), bottom));
        d.addShape(std::make_shared<HalfSpace>(glm::dvec3(0, -1, 0), -top));
        d.finalize();
        LbmCpu solver(d);
        runToSteady(solver, 0, (c.ny) / 2, 0, 200000);
        const double nu = (c.tau - 0.5) / 3.0;
        const double umax = c.bodyForce.x / (2.0 * nu) * (width / 2.0) * (width / 2.0);
        double worst = 0.0;
        for (int y = 0; y < c.ny; ++y) {
            if (y <= bottom || y >= top) continue;
            const double s = y - bottom;
            const double exact = c.bodyForce.x / (2.0 * nu) * s * (width - s);
            worst = std::max(worst, std::abs(solver.cell(1, y, 0).velocity.x - exact) / umax);
        }
        return worst;
    };
    const double coarse = errorFor(16);
    const double fine = errorFor(32);
    INFO("error 16 cells: " << coarse << ", 32 cells: " << fine);
    CHECK(coarse < 0.01);
    CHECK(fine < coarse / 3.0);  // second order: about 4x smaller
}

TEST_CASE("air sticks to walls between cells in thin air too, wherever the wall sits", "[lbm]") {
    // The app's live air runs at tau 0.505 with magic 1/4.
    const double wallAt = GENERATE(0.05, 0.3, 0.5, 0.7, 0.95);  // distance from the first cell to the wall
    const bool regularize = GENERATE(false, true);
    const int width = 16;
    LbmConfig c;
    c.nx = 4;
    c.ny = width + 3;
    c.nz = 1;
    c.edgeX = EdgeX::Periodic;
    c.edgeY = Edge::Periodic;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.505;
    c.magic = 0.25;
    c.regularize = regularize;
    c.bodyForce = glm::dvec3(1e-6, 0.0, 0.0);
    const double bottom = 1.0 - wallAt, top = bottom + width;
    LbmDomain d(c);
    d.addShape(std::make_shared<HalfSpace>(glm::dvec3(0, 1, 0), bottom));
    d.addShape(std::make_shared<HalfSpace>(glm::dvec3(0, -1, 0), -top));
    d.finalize();
    LbmCpu solver(d);
    solver.step(90000);
    const double nu = (c.tau - 0.5) / 3.0;
    const double umax = c.bodyForce.x / (2.0 * nu) * (width / 2.0) * (width / 2.0);
    double worst = 0.0;
    for (int y = 1; y < c.ny; ++y) {
        if (y >= top) continue;
        const double s = y - bottom;
        const double exact = c.bodyForce.x / (2.0 * nu) * s * (width - s);
        worst = std::max(worst, std::abs(solver.cell(1, y, 0).velocity.x - exact) / umax);
    }
    INFO((regularize ? "regularized, wall " : "wall ") << wallAt << " cells away, worst error " << worst << " of the middle speed");
    CHECK(worst < 0.02);
}

TEST_CASE("a decaying vortex fades at the rate the viscosity predicts", "[lbm]") {
    // Taylor-Green vortex: kinetic energy falls as exp(-4 nu k^2 t).
    const int n = 64;
    LbmConfig c;
    c.nx = n;
    c.ny = n;
    c.nz = 1;
    c.edgeX = EdgeX::Periodic;
    c.edgeY = Edge::Periodic;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.8;
    const double k = 2.0 * std::numbers::pi / n;
    const double u0 = 0.01;
    LbmDomain d(c);
    d.setInitialVelocity([&](double x, double y, double) {
        return glm::dvec3(-u0 * std::cos(k * x) * std::sin(k * y), u0 * std::sin(k * x) * std::cos(k * y), 0.0);
    });
    d.finalize();
    LbmCpu solver(d);
    auto energy = [&] {
        double e = 0.0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const auto u = solver.cell(x, y, 0).velocity;
                e += u.x * u.x + u.y * u.y;
            }
        return e;
    };
    solver.step(200);
    const double e1 = energy();
    solver.step(800);
    const double e2 = energy();
    const double nuMeasured = -std::log(e2 / e1) / (4.0 * k * k * 800.0);
    const double nuExact = (c.tau - 0.5) / 3.0;
    INFO("measured viscosity " << nuMeasured << ", expected " << nuExact);
    CHECK_THAT(nuMeasured, WithinRel(nuExact, 0.01));
}

namespace {

LbmDomain smallCylinderTunnel(double cy) {
    LbmConfig c;
    c.nx = 60;
    c.ny = 24;
    c.nz = 1;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Wall;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.8;
    LbmDomain d(c);
    const double H = c.ny;
    d.setInletProfile([H](double y, double) {
        const double s = y + 0.5;
        return glm::dvec3(4.0 * 0.05 * s * (H - s) / (H * H), 0.0, 0.0);
    });
    d.setInitialVelocity([H](double, double y, double) {
        const double s = y + 0.5;
        return glm::dvec3(4.0 * 0.05 * s * (H - s) / (H * H), 0.0, 0.0);
    });
    d.addShape(std::make_shared<CylinderZ>(15.0, cy, 4.0));
    d.finalize();
    return d;
}

}  // namespace

TEST_CASE("cylinder in a small tunnel: drag pushes downstream, a centred one has no lift", "[lbm]") {
    const double centre = (24 - 1) / 2.0;  // channel centre line in cell coordinates
    LbmDomain d = smallCylinderTunnel(centre);
    REQUIRE(d.boundaryCellCount() > 0);
    LbmCpu solver(d);
    solver.step(3000);
    const glm::dvec3 f = solver.surfaceForce();
    CHECK(std::isfinite(f.x));
    CHECK(f.x > 0.0);
    CHECK(std::abs(f.y) < 1e-3 * f.x);
}

TEST_CASE("moving the cylinder by a tenth of a cell changes the force; the same input gives the same answer", "[lbm]") {
    const double centre = (24 - 1) / 2.0;
    auto forceFor = [](double cy) {
        LbmDomain d = smallCylinderTunnel(cy);
        LbmCpu solver(d);
        solver.step(1500);
        return solver.surfaceForce();
    };
    const glm::dvec3 a = forceFor(centre + 0.3);
    const glm::dvec3 b = forceFor(centre + 0.4);
    const glm::dvec3 again = forceFor(centre + 0.3);
    CHECK(a.x == again.x);
    CHECK(a.y == again.y);
    CHECK(std::abs(a.x - b.x) > 1e-4 * std::abs(a.x));
    CHECK(std::abs(a.y - b.y) > 1e-3 * std::abs(a.x));  // further off centre: more sideways push
}

TEST_CASE("period finder gets the period, peak and mean of a steady oscillation", "[lbm]") {
    PeriodAnalyzer a;
    const double f = 3.0, amp = 1.2, offset = 0.1;
    const double dt = 1.0 / (f * 97.0);  // not a whole number of samples per period
    for (int i = 0; i < 97 * 12; ++i) {
        const double t = i * dt;
        a.add(t, offset + amp * std::sin(2.0 * std::numbers::pi * f * t));
    }
    REQUIRE(a.periods().size() >= 8);
    const auto& p = a.periods().back();
    CHECK_THAT(p.length, WithinRel(1.0 / f, 1e-6));
    CHECK_THAT(p.max, WithinAbs(offset + amp, 2e-4));
    CHECK_THAT(p.min, WithinAbs(offset - amp, 2e-4));
    CHECK_THAT(p.mean, WithinAbs(offset, 1e-3));
    CHECK(a.settled(3, 1e-4, 1e-3));
}

TEST_CASE("cylinder benchmark tunnels match the paper's geometry", "[lbm]") {
    const CylinderRun r = buildCylinderRun({CylinderCase::Dfg2D1, 10, 0.04, 0.0});
    CHECK(r.domain.nx() == 221);  // 2.2 m in 1 cm cells, plus the outlet cell
    CHECK(r.domain.ny() == 41);   // 0.41 m
    CHECK(r.domain.nz() == 1);
    CHECK_THAT(r.reynolds, WithinRel(20.0, 1e-12));
    CHECK_THAT(r.tau, WithinRel(0.56, 1e-12));
    CHECK_THAT(r.dt, WithinRel(0.002, 1e-12));
    CHECK_THAT(r.cx, WithinRel(20.0, 1e-12));
    CHECK_THAT(r.cy, WithinRel(19.5, 1e-12));
    CHECK(r.domain.boundaryCellCount() > 20);

    const CylinderRun r3 = buildCylinderRun({CylinderCase::Dfg3D1Z, 10, 0.04, 0.0});
    CHECK(r3.domain.nx() == 251);
    CHECK(r3.domain.ny() == 41);
    CHECK(r3.domain.nz() == 41);
    CHECK_THAT(r3.spanLu, WithinRel(41.0, 1e-12));
    CHECK_THAT(r3.cx, WithinRel(50.0, 1e-12));

    const CylinderRun r2 = buildCylinderRun({CylinderCase::Dfg2D2, 20, 0.04, 0.0});
    CHECK_THAT(r2.reynolds, WithinRel(100.0, 1e-12));
    CHECK(r2.tau > 0.5);
}

// ---------------------------------------------------------------------------
// Any shape: triangle meshes
// ---------------------------------------------------------------------------

TEST_CASE("mesh sphere: inside test and wall positions match the exact sphere", "[lbm][mesh]") {
    const glm::dvec3 c(12.3, 11.7, 12.1);
    const double R = 8.3;
    std::vector<glm::dvec3> v;
    std::vector<std::uint32_t> idx;
    makeSphereMesh(c, R, 256, v, idx);
    const MeshShape mesh(v, idx);
    int checked = 0, wrong = 0;
    double worstQ = 0.0, sumQ = 0.0;
    int links = 0;
    for (int z = 0; z < 25; ++z)
        for (int y = 0; y < 25; ++y)
            for (int x = 0; x < 25; ++x) {
                const glm::dvec3 p(x, y, z);
                const double r = glm::length(p - c);
                if (std::abs(r - R) < 0.05) continue;  // facets differ from the true sphere by < 0.01
                ++checked;
                if (mesh.inside(p) != (r < R)) ++wrong;
                if (r < R) continue;
                for (int i = 1; i < kQ; ++i) {
                    const glm::dvec3 b(x - kCx[i], y - kCy[i], z - kCz[i]);
                    if (glm::length(b - c) >= R - 0.05) continue;
                    // Exact entry along a -> b.
                    const glm::dvec3 d = b - p, m = p - c;
                    const double A = glm::dot(d, d), B = glm::dot(m, d), C = glm::dot(m, m) - R * R;
                    const double exact = (-B - std::sqrt(B * B - A * C)) / A;
                    const double err = std::abs(mesh.entry(p, b) - exact);
                    worstQ = std::max(worstQ, err);
                    sumQ += err;
                    ++links;
                }
            }
    CHECK(checked > 10000);
    CHECK(wrong == 0);
    CHECK(links > 1000);
    CHECK(sumQ / links < 0.0015);  // typical link: wall within 0.15% of a cell (facets: drops 4x per doubling)
    CHECK(worstQ < 0.012);        // links that only graze the sphere feel the flat facets most
}

TEST_CASE("mesh inside test survives rays along edges and through corners", "[lbm][mesh]") {
    // Cube with corners on whole-number lattice lines: a ray at y = z = 3
    // runs exactly along the diagonal edge of the end faces.
    const std::vector<glm::dvec3> v = {{2, 2, 2}, {6, 2, 2}, {6, 6, 2}, {2, 6, 2}, {2, 2, 6}, {6, 2, 6}, {6, 6, 6}, {2, 6, 6}};
    const std::vector<std::uint32_t> idx = {0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
                                            2, 3, 7, 2, 7, 6, 1, 2, 6, 1, 6, 5, 3, 0, 4, 3, 4, 7};
    const MeshShape cube(v, idx);
    for (int z = 0; z <= 8; ++z)
        for (int y = 0; y <= 8; ++y)
            for (int x = 0; x <= 8; ++x) {
                const bool in = x > 2 && x < 6 && y > 2 && y < 6 && z > 2 && z < 6;
                const bool out = x < 2 || x > 6 || y < 2 || y > 6 || z < 2 || z > 6;
                if (in) CHECK(cube.inside(glm::dvec3(x, y, z)));
                if (out) CHECK_FALSE(cube.inside(glm::dvec3(x, y, z)));
            }
    CHECK_THAT(cube.entry({0.5, 4, 4}, {3.5, 4, 4}), Catch::Matchers::WithinAbs(0.5, 1e-12));
}

namespace {

glm::dvec3 meshSphereForce(double cy, int steps) {
    LbmConfig c;
    c.nx = 40;
    c.ny = 20;
    c.nz = 20;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Periodic;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.7;
    LbmDomain d(c);
    d.setInletProfile([](double, double) { return glm::dvec3(0.04, 0.0, 0.0); });
    d.setInitialVelocity([](double, double, double) { return glm::dvec3(0.04, 0.0, 0.0); });
    std::vector<glm::dvec3> v;
    std::vector<std::uint32_t> idx;
    makeSphereMesh({12.0, cy, 9.5}, 4.0, 48, v, idx);
    d.addShape(std::make_shared<MeshShape>(v, idx));
    d.finalize();
    LbmCpu solver(d);
    solver.step(steps);
    return solver.surfaceForce();
}

}  // namespace

TEST_CASE("moving a mesh by a tenth of a cell changes the force; the same input gives the same answer", "[lbm][mesh]") {
    const glm::dvec3 a = meshSphereForce(9.5, 300);
    const glm::dvec3 b = meshSphereForce(9.6, 300);
    const glm::dvec3 again = meshSphereForce(9.5, 300);
    CHECK(std::isfinite(a.x));
    CHECK(a.x > 0.0);                              // drag pushes downstream
    CHECK(std::abs(a.y) < 1e-3 * a.x);             // centred: no sideways push
    CHECK(a.x == again.x);
    CHECK(std::abs(a.x - b.x) > 1e-5 * a.x);  // (sides wrap around, so a sideways move can't make a sideways push)
}

TEST_CASE("a half tunnel with a mirror gives the same flow as the full tunnel", "[lbm][mirror]") {
    // Full tunnel: periodic in y with period 2m and a cylinder centred on the
    // plane between rows m-1 and m, so the flow is mirror-symmetric about that
    // plane and about y = -1/2. The half tunnel holds rows m..2m-1 between two
    // mirrors and must match those rows.
    const int m = 10;
    const auto make = [&](bool half) {
        LbmConfig c;
        c.nx = 48;
        c.ny = half ? m : 2 * m;
        c.nz = 6;
        c.edgeX = EdgeX::InletOutlet;
        c.edgeY = half ? Edge::Mirror : Edge::Periodic;
        c.edgeZ = Edge::Periodic;
        c.tau = 0.6;
        c.smagorinsky = 0.15;
        LbmDomain d(c);
        d.setInletProfile([](double, double) { return glm::dvec3(0.05, 0.0, 0.0); });
        d.setInitialVelocity([](double, double, double) { return glm::dvec3(0.05, 0.0, 0.0); });
        d.addShape(std::make_shared<CylinderZ>(14.3, half ? -0.5 : m - 0.5, 4.2));
        d.finalize();
        return d;
    };
    const LbmDomain full = make(false), half = make(true);
    LbmCpu a(full), b(half);
    a.step(300);
    b.step(300);
    std::vector<float> fa, fb;
    a.readDistributions(fa);
    b.readDistributions(fb);
    const std::size_t na = full.cellCount(), nb = half.cellCount();
    double worst = 0.0;
    for (int z = 0; z < 6; ++z)
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < 48; ++x)
                for (int i = 0; i < kQ; ++i) {
                    const std::size_t ca = static_cast<std::size_t>(x) + 48u * (static_cast<std::size_t>(y + m) + static_cast<std::size_t>(2 * m) * z);
                    const std::size_t cb = static_cast<std::size_t>(x) + 48u * (static_cast<std::size_t>(y) + static_cast<std::size_t>(m) * z);
                    worst = std::max(worst, static_cast<double>(std::abs(fa[i * na + ca] - fb[i * nb + cb])));
                }
    CHECK(worst < 1e-6);
    // Drag on the full cylinder is twice the half's; no sideways force on either.
    const glm::dvec3 ff = a.surfaceForce(), fh = b.surfaceForce();
    CHECK_THAT(ff.x, WithinRel(2.0 * fh.x, 1e-4));
    CHECK(std::abs(ff.y) < 1e-4 * ff.x);
}

