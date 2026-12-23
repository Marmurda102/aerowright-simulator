#pragma once
// Whole-aircraft lift and drag: a vortex lattice for the 3D flow (how the
// wings, tail and fin affect each other, the downwash and induced drag),
// with each spanwise strip's lift and drag taken from the viscous airfoil
// section at the angle the lattice says the strip really sees (its
// "effective angle"). That gives stall and profile drag at the real
// Reynolds number.
//
// Body axes: x back (the air flows along +x at zero angle), y right, z up.
// The aircraft stays put; the oncoming air is tilted by the angle of attack.

#include <memory>
#include <vector>

#include <glm/vec3.hpp>

#include "geometry/Naca.h"
#include "geometry/WingMesh.h"
#include "solvers/aero/Airfoil2d.h"
#include "solvers/aero/DenseLu.h"

namespace aw::aero {

struct SurfaceInput {
    WingParams wing;
    glm::dvec3 origin{0.0};  // root leading edge
    bool mirror = true;
    Naca4Params airfoil;
    std::shared_ptr<const PanelAirfoil> section;  // viscous section model for this airfoil
};

struct FlowConditions {
    double alphaDeg = 0.0;
    double speed = 20.0;                // [m/s]
    double density = 1.225;             // [kg/m^3]
    double kinematicViscosity = 1.46e-5;  // [m^2/s]
    double referenceArea = 1.0;         // [m^2]
    double referenceChord = 1.0;        // [m] (for the pitching moment)
    glm::dvec3 referencePoint{0.0};     // moments are taken about this point
};

// The most lift a swept wing can make, as a share of the same wing unswept.
// From the USAF DATCOM (1978), figure 4.1.3.4-21 (method 2, long wings, up to
// Mach 0.2): leading-edge sweep against how blunt the nose is. A rounded
// airfoil loses lift with sweep; a thin sharp one gains a little.
double sweepLiftFactor(double leadingEdgeSweepDeg, double thickness);

struct StripResult {
    int surface = 0;
    bool left = false;
    double spanPosition = 0.0;  // distance from the root along the half [m]
    glm::dvec3 centre{0.0};     // quarter-chord point
    double chord = 0.0, width = 0.0;
    double alphaEffective = 0.0;  // [deg]
    double reynolds = 0.0;
    double cl = 0.0, cd = 0.0;
    double attached = 1.0;      // 1 = flow on, lower = separating (stalling)
    double sweepLift = 1.0;     // the most lift it can make, as a share of an unswept strip's (sweepLiftFactor)
    PanelSolution flow;         // the section's flow, for drawing
    // The strip as one horseshoe vortex (for drawing the air around the whole
    // design): bound vortex edgeA -> edgeB, trailing legs along +x, strength
    // per unit free-stream speed, scaled to the strip's real lift.
    glm::dvec3 edgeA{0.0}, edgeB{0.0};
    double circulation = 0.0;
};

struct AeroResult {
    bool ok = false;
    double lift = 0.0, drag = 0.0;        // [N]
    double inducedDrag = 0.0, profileDrag = 0.0;  // [N]; profileDrag includes bodyDrag
    double bodyDrag = 0.0;                // the bodies' share of the drag [N]
    double pitchingMoment = 0.0;          // [N m], nose-up positive
    double cl = 0.0, cd = 0.0, cdi = 0.0, cdp = 0.0, cm = 0.0;
    double stalledShare = 0.0;            // share of the lifting span that is separating (0..1)
    std::vector<StripResult> strips;
};

class VortexLattice {
public:
    // Builds the lattice and factors its matrix (depends only on the shape).
    void build(const std::vector<SurfaceInput>& surfaces, int spanPanelsPerHalf = 20, int chordPanels = 4);
    [[nodiscard]] bool ready() const { return lu_.ok(); }
    [[nodiscard]] AeroResult solve(const FlowConditions& flow) const;

private:
    struct Panel {
        glm::dvec3 a, b;        // bound vortex, a -> b
        glm::dvec3 control, normal;
        int strip = 0;
    };
    struct Strip {
        int surface = 0;
        bool left = false;
        int twin = -1;           // the mirrored strip with the same flow (evaluated once)
        double spanPosition = 0.0, chord = 0.0;
        double width = 0.0;      // straight across the stream, so chord * width is planform area
        double sweepLift = 1.0;  // at full-size Reynolds numbers
        glm::dvec3 centre{0.0}, chordDir{1, 0, 0}, upDir{0, 0, 1};
        double zeroLiftAngle = 0.0;  // thin-airfoil zero-lift angle [rad]
        glm::dvec3 edgeA{0.0}, edgeB{0.0};  // where its trailing vortices leave (bound vortex ends)
    };
    [[nodiscard]] glm::dvec3 horseshoe(const Panel& p, const glm::dvec3& at) const;

    std::vector<SurfaceInput> surfaces_;
    std::vector<Panel> panels_;
    std::vector<Strip> strips_;
    double farDistance_ = 100.0;
    double core_ = 1e-3;
    DenseLu lu_;
};

// Biot-Savart: velocity at p from a straight vortex segment a -> b of unit
// strength. core: distance [m] inside which the speed fades to zero.
glm::dvec3 segmentVelocity(const glm::dvec3& a, const glm::dvec3& b, const glm::dvec3& p, double core);

}  // namespace aw::aero
