#include "solvers/lbm/WingTunnel.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include <glm/common.hpp>

#include "solvers/lbm/MeshShape.h"

namespace aw::lbm {

ShapeTunnelRun buildShapeTunnel(const Mesh& mesh, const ShapeTunnelSetup& setup) {
    // Tilt to the angle of attack: rotating about +y by +alpha lowers the
    // trailing edge (+x side), i.e. nose up.
    const double a = setup.angleOfAttack * std::numbers::pi / 180.0;
    const double ca = std::cos(a), sa = std::sin(a);
    std::vector<glm::dvec3> world(mesh.positions.size());
    glm::dvec3 lo(1e300), hi(-1e300);
    for (std::size_t i = 0; i < world.size(); ++i) {
        const glm::dvec3 p = glm::dvec3(mesh.positions[i]) - setup.pivot;
        world[i] = setup.pivot + glm::dvec3(ca * p.x + sa * p.z, p.y, -sa * p.x + ca * p.z);
        lo = glm::min(lo, world[i]);
        hi = glm::max(hi, world[i]);
    }
    const glm::dvec3 size = hi - lo;
    const double chord = std::max(size.x, 1e-6);
    const double span = std::max(size.y, 1e-6);
    const double length = std::max(chord, span);
    // Room around the shape: upstream, downstream (the wake), past the tips, above and below.
    const double up = std::max(1.5 * chord, 0.3 * length);
    const double down = std::max(3.0 * chord, 0.6 * length);
    const double side = std::max(1.0 * chord, 0.25 * span);
    const double vert = std::max(1.5 * chord, 0.25 * length);
    // Half model: the mirror sits at y = 0 (the shape must reach across it).
    const bool half = setup.halfModel && lo.y < 0.0 && hi.y > 0.0;
    glm::dvec3 boxLo = lo - glm::dvec3(up, side, vert);
    const glm::dvec3 boxHi = hi + glm::dvec3(down, side, vert);
    if (half) boxLo.y = 0.0;
    const glm::dvec3 box = boxHi - boxLo;
    const double dx = std::cbrt(box.x * box.y * box.z / static_cast<double>(std::max<std::size_t>(setup.cellBudget, 1000)));

    LbmConfig c;
    c.nx = std::max(16, static_cast<int>(std::ceil(box.x / dx)));
    c.ny = std::max(8, static_cast<int>(std::ceil(box.y / dx)));
    c.nz = std::max(8, static_cast<int>(std::ceil(box.z / dx)));
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = half ? Edge::Mirror : Edge::Periodic;  // far side of a half model is a slip wall too
    c.edgeZ = Edge::Periodic;
    const double u = setup.latticeSpeed;
    const double dt = u * dx / setup.airspeed;
    const double nuLu = setup.kinematicViscosity * dt / (dx * dx);
    c.tau = std::max(0.5 + 3.0 * nuLu, setup.minTau);
    c.smagorinsky = setup.smagorinsky;
    c.magic = setup.magic;
    // Sponge over the last part of the wake region, ending at tau 1 (thick, calm air).
    const double behind = (boxHi.x - hi.x) / dx;
    c.spongeCells = std::max(0, static_cast<int>(setup.spongeFraction * behind));
    c.spongeTau = 1.0;
    c.inletSpongeCells = std::max(4, static_cast<int>(0.3 * (lo.x - boxLo.x) / dx));
    c.absorb = setup.absorb;
    c.regularize = setup.regularize;
    c.spongeVelocity = glm::dvec3(setup.latticeSpeed, 0.0, 0.0);

    ShapeTunnelRun run{LbmDomain(c)};
    run.dx = dx;
    run.dt = dt;
    run.origin = boxLo + glm::dvec3(0.5 * dx);  // cell centres
    run.latticeSpeed = u;
    run.airspeed = setup.airspeed;
    run.density = setup.density;
    run.referenceArea = setup.referenceArea;
    run.halfModel = half;
    run.tau = c.tau;
    run.realReynoldsPerMetre = setup.airspeed / setup.kinematicViscosity;
    const double nuSim = (c.tau - 0.5) / 3.0 * dx * dx / dt;
    run.tunnelReynoldsPerMetre = setup.airspeed / nuSim;

    std::vector<glm::dvec3> lattice(world.size());
    for (std::size_t i = 0; i < world.size(); ++i) lattice[i] = (world[i] - run.origin) / dx;
    auto shape = std::make_shared<MeshShape>(lattice, mesh.indices);
    run.latticeVertices = lattice;
    run.indices = mesh.indices;
    run.shapeLo = shape->lo();
    run.shapeHi = shape->hi();
    run.triangles = shape->triangleCount();
    run.rampSteps = setup.rampChords > 0.0 ? setup.rampChords * std::max(run.shapeHi.x - run.shapeLo.x, 1.0) / u : 0.0;

    run.domain.setInletProfile([u](double, double) { return glm::dvec3(u, 0.0, 0.0); });
    if (setup.rampChords <= 0.0) run.domain.setInitialVelocity([u](double, double, double) { return glm::dvec3(u, 0.0, 0.0); });
    run.domain.addShape(shape);
    run.domain.finalize();
    return run;
}

}  // namespace aw::lbm
