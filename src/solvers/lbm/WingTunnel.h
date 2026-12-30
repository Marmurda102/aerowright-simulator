#pragma once
// Builds a live air tunnel around any shape: how big it is, how small its cells are, and how to
// turn the grid's forces into newtons.
//
// The air in it is thicker than real air, because a normal computer can't handle cells small
// enough for the real thing. It behaves like a very small, slow wing (Reynolds number about 1,000,
// a real one has 100,000 or more). The forces are right for that air, but not for a real plane, so
// the lift and drag the app shows come from Vlm.h instead.

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "geometry/Mesh.h"
#include "solvers/lbm/LbmDomain.h"

namespace aw::lbm {

struct ShapeTunnelSetup {
    double angleOfAttack = 0.0;    // nose up [deg], about `pivot`
    glm::dvec3 pivot{0.0};         // [m]
    double airspeed = 20.0;        // [m/s]
    double density = 1.225;        // [kg/m^3]
    double kinematicViscosity = 1.46e-5;  // how sticky the air is [m^2/s]
    std::size_t cellBudget = 4'000'000;
    double latticeSpeed = 0.05;    // speed of the wind on the grid
    double smagorinsky = 0.0;      // turbulence off: there is none in air this thick, and it made the slow layer on the wing too thick
    double minTau = 0.505;         // the thinnest air that stays stable. 0.502 and below broke down
    double magic = 0.25;           // 1/4 is the most stable
    double rampChords = 2.0;       // bring the wind up slowly, while the air moves this many chords
    double spongeFraction = 0.3;   // how much of the space behind is calm zone
    double absorb = 0.02;          // stops the tunnel ringing like a bell. The forces kept swinging without it, and 0.1 was too strong
    bool regularize = true;        // without it the tapered wing broke down at 6 degrees (see LbmConfig::regularize)
    double referenceArea = 0.0;    // area of the wing [m^2]
    bool halfModel = true;         // both halves are the same: run one half against a mirror, with twice the cells on it
};

struct ShapeTunnelRun {
    LbmDomain domain;
    double dx = 0.0;               // cell size [m]
    double dt = 0.0;               // time step [s]
    glm::dvec3 origin{0.0};        // where the first cell is, after the tilt [m]
    double latticeSpeed = 0.0;
    double airspeed = 0.0;
    double density = 0.0;
    std::vector<glm::dvec3> latticeVertices{};  // the shape on the grid, for drawing its outline
    std::vector<std::uint32_t> indices{};
    bool halfModel = false;  // only the right half is simulated
    double referenceArea = 0.0;
    double tau = 0.0;
    double tunnelReynoldsPerMetre = 0.0;  // how the speed and stickiness in the tunnel compare, per metre
    double realReynoldsPerMetre = 0.0;
    glm::dvec3 shapeLo{0.0}, shapeHi{0.0};  // the ends of the tilted shape, in cells
    std::size_t triangles = 0;
    double rampSteps = 0.0;        // steps until the wind is at full speed (0 = at once)

    // How far the wind is turned up at this step (0 to 1).
    [[nodiscard]] double inletScale(std::uint64_t step) const {
        if (rampSteps <= 0.0) return 1.0;
        const double x = std::min(1.0, static_cast<double>(step) / rampSteps);
        return x * x * (3.0 - 2.0 * x);  // starts and stops gently
    }

    // Turns a force on the grid into newtons, for both halves.
    [[nodiscard]] double forceScale() const {
        const double s = airspeed / latticeSpeed;
        return (halfModel ? 2.0 : 1.0) * density * dx * dx * s * s;
    }
};

// Builds the tunnel around `mesh` (in metres; x points back, y left, z up).
ShapeTunnelRun buildShapeTunnel(const Mesh& mesh, const ShapeTunnelSetup& setup);

}  // namespace aw::lbm
