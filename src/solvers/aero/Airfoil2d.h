#pragma once
// Airfoil section aerodynamics at a real Reynolds number.
//
// Inviscid flow: Hess-Smith panel method (constant-strength source panels
// plus one uniform vortex, Kutta condition at the trailing edge).
// Boundary layer, marched from the stagnation point along both surfaces:
//   laminar: Thwaites' method with the Cebeci-Bradshaw correlations,
//   transition: Michel's criterion, or at laminar separation (a bubble),
//   turbulent: Head's entrainment method with Ludwieg-Tillmann skin friction,
//   separation: H > 2.4 (turbulent) or lambda < -0.09 (laminar).
// The boundary layer's displacement thickness is fed back into the panel
// method as blowing (transpiration), a few times, which thins the lift slope
// the way real air does. Drag: Squire-Young at the trailing edge. Stall:
// Kirchhoff's flat-plate model of a separated wake, with the separation point
// from the boundary layer (the "f" of the Beddoes-Leishman model).
//
// Speeds are in units of the free stream, lengths in chords.

#include <vector>

#include <glm/vec2.hpp>

#include "solvers/aero/DenseLu.h"

namespace aw::aero {

struct SectionResult {
    double cl = 0.0;
    double cd = 0.0;               // total: skin friction + pressure (form) drag
    double cm = 0.0;               // about the quarter chord, nose-up positive
    double clInviscid = 0.0;       // panel method alone, no boundary layer
    double transitionUpper = 1.0;  // x/c where the upper surface turns turbulent
    double transitionLower = 1.0;
    double separationUpper = 1.0;  // x/c where the flow leaves the surface (1 = stays on)
    double separationLower = 1.0;
    double attached = 1.0;         // f: 1 fully attached, 0 fully separated
};

// Panel strengths for one solved case (for drawing the flow around it).
struct PanelSolution {
    std::vector<double> sigma;
    double gamma = 0.0;
    double alpha = 0.0;  // [rad]
};

class PanelAirfoil {
public:
    // outline: unit chord, Selig order (trailing edge, upper surface, leading
    // edge, lower surface, trailing edge), at least 20 points.
    explicit PanelAirfoil(const std::vector<glm::dvec2>& outline);

    [[nodiscard]] bool valid() const { return lu_.ok(); }

    // Section at angle alphaDeg and chord Reynolds number. solution (if given)
    // receives the final panel strengths.
    SectionResult solve(double alphaDeg, double reynolds, PanelSolution* solution = nullptr) const;

    // Inviscid only (no boundary layer).
    SectionResult solveInviscid(double alphaDeg, PanelSolution* solution = nullptr) const;

    // Air velocity (free stream = 1) at a point, for a solved case.
    [[nodiscard]] glm::dvec2 velocity(const PanelSolution& s, glm::dvec2 p) const;
    [[nodiscard]] bool inside(glm::dvec2 p) const;
    [[nodiscard]] const std::vector<glm::dvec2>& nodes() const { return nodes_; }

private:
    struct Influence {
        glm::dvec2 source, vortex;
    };
    [[nodiscard]] Influence influence(int j, glm::dvec2 p, bool self) const;
    void strengths(double alpha, const std::vector<double>& blowing, PanelSolution& out) const;
    [[nodiscard]] std::vector<double> tangential(const PanelSolution& s) const;
    void forces(const PanelSolution& s, const std::vector<double>& vt, double& cl, double& cm) const;

    std::vector<glm::dvec2> nodes_;
    std::vector<glm::dvec2> mid_, t_, n_;
    std::vector<double> len_, arc_;  // panel lengths; arc position of each control point
    int n_panels_ = 0;
    double camberLift_ = 0.0;  // lift coefficient at zero degrees with no friction: how curved it is
    double thickness_ = 0.0;   // thickest point, share of the chord
    DenseLu lu_;
    std::vector<double> atSource_;  // n x n: tangential velocity at i from unit source on j
    std::vector<double> atVortex_;  // n: tangential velocity at i from the unit vortex on every panel
};

}  // namespace aw::aero
