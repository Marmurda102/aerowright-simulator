#pragma once
// Puts any closed mesh (the user's wing, later whole airframes) into a
// particle wind tunnel: sizes the tunnel around it, tilts it to the angle
// of attack, picks the cell size from a cell budget, and works out the
// lattice scaling so forces come back in newtons.
//
// The air is made thicker than real (minTau) to stay stable at laptop grid
// sizes, so the tunnel runs at a Reynolds number near 1,000 instead of the
// real wing's (often 100,000+). Its forces are right for that thick air
// (checked: NACA 0012 at Re 1000, --validate lbm-airfoil) but a real wing at
// real speed makes more lift and less drag; real-speed numbers come from the
// wing engine.

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "geometry/Mesh.h"
#include "solvers/lbm/LbmDomain.h"

namespace aw::lbm {

struct ShapeTunnelSetup {
    double angleOfAttack = 0.0;    // [deg], nose up, about the y axis through `pivot`
    glm::dvec3 pivot{0.0};         // [m]
    double airspeed = 20.0;        // [m/s]
    double density = 1.225;        // [kg/m^3]
    double kinematicViscosity = 1.46e-5;  // [m^2/s]
    std::size_t cellBudget = 4'000'000;
    double latticeSpeed = 0.05;    // inflow speed in lattice units (sets the time step)
    double smagorinsky = 0.0;      // turbulence model off: at Re ~1,000 the flow is laminar, and the model (no wall damping) thickened the wing's boundary layer
    double minTau = 0.505;         // floor for stability: about Re 1,000 at normal detail (0.502 and below blew up or swung)
    double magic = 0.25;           // TRT magic number: 1/4 is the most stable choice
    double rampChords = 2.0;       // start from still air and bring the wind up over this many chord lengths
    double spongeFraction = 0.3;   // share of the space behind the shape that is sponge (calms the wake before the outlet)
    double absorb = 0.02;          // absorbing layer in the sponges: stops the tunnel ringing (forces swung every chord without it; 0.1 was too strong)
    bool regularize = true;        // without it the tapered wing broke down at 6 deg (see LbmConfig::regularize)
    double referenceArea = 0.0;    // [m^2] for CL / CD (wing planform area)
    bool halfModel = true;         // shape is mirror-symmetric about y = 0: simulate the +y half against a mirror (twice the cells on it)
};

struct ShapeTunnelRun {
    LbmDomain domain;
    double dx = 0.0;               // cell size [m]
    double dt = 0.0;               // time step [s]
    glm::dvec3 origin{0.0};        // world position [m] of cell (0, 0, 0), after the tilt
    double latticeSpeed = 0.0;
    double airspeed = 0.0;
    double density = 0.0;
    std::vector<glm::dvec3> latticeVertices{};  // the shape's mesh in lattice coordinates (for drawing its outline)
    std::vector<std::uint32_t> indices{};
    bool halfModel = false;  // only y >= 0 is simulated, with a mirror at y = 0
    double referenceArea = 0.0;
    double tau = 0.0;
    double tunnelReynoldsPerMetre = 0.0;  // U / nu actually simulated (lower than real if minTau kicked in)
    double realReynoldsPerMetre = 0.0;
    glm::dvec3 shapeLo{0.0}, shapeHi{0.0};  // tilted shape's bounds in cells
    std::size_t triangles = 0;
    double rampSteps = 0.0;        // steps to bring the wind up to full speed (0 = starts at full speed)

    // Inlet speed fraction at a given step.
    [[nodiscard]] double inletScale(std::uint64_t step) const {
        if (rampSteps <= 0.0) return 1.0;
        const double x = std::min(1.0, static_cast<double>(step) / rampSteps);
        return x * x * (3.0 - 2.0 * x);  // smooth start and finish
    }

    // Lattice-unit force -> newtons.
    // Includes the mirrored half when only half the shape is simulated.
    [[nodiscard]] double forceScale() const {
        const double s = airspeed / latticeSpeed;
        return (halfModel ? 2.0 : 1.0) * density * dx * dx * s * s;
    }
};

// Tunnel around `mesh` (metres; +x downstream, +y left, +z up).
ShapeTunnelRun buildShapeTunnel(const Mesh& mesh, const ShapeTunnelSetup& setup);

}  // namespace aw::lbm
