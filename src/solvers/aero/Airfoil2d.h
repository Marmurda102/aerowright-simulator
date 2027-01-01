#pragma once
// Works out the lift and drag of one airfoil, a slice of a wing.
//
// 1. Split its outline into small flat panels and find how the air flows around them with no
//    friction. (Hess-Smith panel method)
// 2. Follow the thin layer of slow air along the skin: smooth at first, then turbulent, and
//    sometimes it lets go. (boundary layer: Thwaites, Michel, Head)
// 3. That layer pushes the outer air away a little, so do step 1 again with it included, a few
//    times.
// 4. Get the drag from what the layer leaves behind (Squire-Young), and lose lift where the air
//    has let go: a stall. (Kirchhoff)
//
// Speeds are compared with the wind (1 = the same) and lengths with the chord.

#include <vector>

#include <glm/vec2.hpp>

#include "solvers/aero/DenseLu.h"

namespace aw::aero {

struct SectionResult {
    double cl = 0.0;
    double cd = 0.0;               // all of it: friction and pressure
    double cm = 0.0;               // twist about a point 25% back, nose up is positive
    double clInviscid = 0.0;       // lift with no friction
    double transitionUpper = 1.0;  // where the layer on top turns turbulent (0 = front, 1 = back)
    double transitionLower = 1.0;
    double separationUpper = 1.0;  // where the air on top lets go (1 = it doesn't)
    double separationLower = 1.0;
    double attached = 1.0;         // 1 = the air follows all of it, 0 = fully stalled
};

// The strength of every panel for one case, used to draw the air around it.
struct PanelSolution {
    std::vector<double> sigma;
    double gamma = 0.0;
    double alpha = 0.0;  // [rad]
};

class PanelAirfoil {
public:
    // outline: at least 20 points, from the back edge over the top to the front and back
    // underneath, with a chord of 1.
    explicit PanelAirfoil(const std::vector<glm::dvec2>& outline);

    [[nodiscard]] bool valid() const { return lu_.ok(); }

    // Lift and drag at this pitch and Reynolds number. solution, if given, gets the panel
    // strengths.
    SectionResult solve(double alphaDeg, double reynolds, PanelSolution* solution = nullptr) const;

    // The same with no friction.
    SectionResult solveInviscid(double alphaDeg, PanelSolution* solution = nullptr) const;

    // The speed of the air at a point (1 = the wind's speed).
    [[nodiscard]] glm::dvec2 velocity(const PanelSolution& s, glm::dvec2 p) const;
    // For pictures: a point very close to the skin, moved out a little. Right beside a panel, the air
    // shows that panel and not the smooth skin it stands for.
    [[nodiscard]] glm::dvec2 offSkin(glm::dvec2 p) const;
    // The speed of the air just off the skin, at every point of the outline.
    [[nodiscard]] std::vector<glm::dvec2> skinVelocity(const PanelSolution& s) const;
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
    std::vector<double> len_, arc_;  // length of each panel, and its place along the outline
    int n_panels_ = 0;
    double camberLift_ = 0.0;  // lift at 0 degrees with no friction: shows how curved it is
    double thickness_ = 0.0;   // how far back it is thickest
    DenseLu lu_;
    std::vector<double> atSource_;  // how much each panel's push moves the air along every other panel
    std::vector<double> atVortex_;  // the same for the spin
    // The air along every panel is a sum of three simple cases, which only depend on the shape: wind
    // straight from the front, wind straight from below, and a little air blown out of one panel.
    std::vector<double> alongFront_, alongBelow_;
    std::vector<double> alongBlown_;  // one row for each panel that blows
    std::vector<glm::dvec2> skinSource_, skinVortex_;  // how every panel moves the air just off the skin
};

}  // namespace aw::aero
