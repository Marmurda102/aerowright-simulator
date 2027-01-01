#pragma once
// Works out the lift and drag of the whole aircraft.
//
// The wings, tail and fin are cut into strips. Each strip makes the air spin, and that spinning
// air changes the wind the others feel. All strips are solved together to find the angle the air
// really meets each one at. (vortex lattice method)
// Each strip then takes its lift and drag from its airfoil (Airfoil2d.h) at that angle, and that
// is where the stall and the friction come from.
//
// x points back, y right and z up. The aircraft stays still and the wind is tilted.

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
    glm::dvec3 origin{0.0};  // front of the inner end
    bool mirror = true;
    Naca4Params airfoil;
    std::shared_ptr<const PanelAirfoil> section;  // this wing's airfoil
};

struct FlowConditions {
    double alphaDeg = 0.0;
    double speed = 20.0;                // [m/s]
    double density = 1.225;             // [kg/m^3]
    double kinematicViscosity = 1.46e-5;  // [m^2/s]
    double referenceArea = 1.0;         // [m^2]
    double referenceChord = 1.0;        // [m], for the pitching moment
    glm::dvec3 referencePoint{0.0};     // the point the twist is measured about
};

// How much of its best lift a wing keeps when it is swept back. A wing with a rounded nose loses
// some, and one with a thin sharp nose gains a little. From the USAF DATCOM (1978), figure
// 4.1.3.4-21.
double sweepLiftFactor(double leadingEdgeSweepDeg, double thickness);

struct StripResult {
    int surface = 0;
    bool left = false;
    double spanPosition = 0.0;  // distance from the inner end [m]
    glm::dvec3 centre{0.0};     // 25% back from the front edge
    double chord = 0.0, width = 0.0;
    double alphaEffective = 0.0;  // the angle the air really meets it at [deg]
    double reynolds = 0.0;
    double cl = 0.0, cd = 0.0;
    double attached = 1.0;      // 1 = the air follows it, lower = stalling
    double sweepLift = 1.0;     // best lift compared with a wing that isn't swept
    PanelSolution flow;         // the air around it, for drawing
    // The spinning air this strip makes, for drawing: a line along the wing from edgeA to edgeB,
    // and one trailing back from each end.
    glm::dvec3 edgeA{0.0}, edgeB{0.0};
    double circulation = 0.0;
};

struct AeroResult {
    bool ok = false;
    double lift = 0.0, drag = 0.0;        // [N]
    double inducedDrag = 0.0, profileDrag = 0.0;  // [N]; the drag from lift, and the rest (bodies included)
    double bodyDrag = 0.0;                // the drag of the bodies [N]
    double pitchingMoment = 0.0;          // [N m], nose up is positive
    double cl = 0.0, cd = 0.0, cdi = 0.0, cdp = 0.0, cm = 0.0;
    double dynamicPressure = 0.0;         // [Pa]; the push of the wind
    double stalledShare = 0.0;            // how much of the wing is stalling (0 to 1)
    std::vector<StripResult> strips;
};

class VortexLattice {
public:
    // Prepares everything that only depends on the shape.
    void build(const std::vector<SurfaceInput>& surfaces, int spanPanelsPerHalf = 20, int chordPanels = 4);
    [[nodiscard]] bool ready() const { return lu_.ok(); }
    // cores: how many of the computer's cores may share the work.
    [[nodiscard]] AeroResult solve(const FlowConditions& flow, int cores = 1) const;

private:
    struct Panel {
        glm::dvec3 a, b;        // the spinning line along the strip, from a to b
        glm::dvec3 control, normal;
        int strip = 0;
    };
    struct Strip {
        int surface = 0;
        bool left = false;
        int twin = -1;           // its mirror image, which has the same flow, so it is worked out only once
        double spanPosition = 0.0, chord = 0.0;
        double width = 0.0;      // measured straight across the wind
        double sweepLift = 1.0;  // at the speed of full-size planes
        glm::dvec3 centre{0.0}, chordDir{1, 0, 0}, upDir{0, 0, 1};
        double zeroLiftAngle = 0.0;  // the angle with no lift [rad]
        glm::dvec3 edgeA{0.0}, edgeB{0.0};  // where its two trailing lines start
    };
    [[nodiscard]] glm::dvec3 horseshoe(const Panel& p, const glm::dvec3& at) const;

    std::vector<SurfaceInput> surfaces_;
    std::vector<Panel> panels_;
    std::vector<Strip> strips_;
    // The answer for any pitch is a mix of two: wind straight from the front (0) and straight from
    // below (1). Both only depend on the shape, so they are worked out once.
    struct Case {
        std::vector<double> spin;       // of every panel
        std::vector<glm::dvec3> speed;  // of the air at the middle of every panel
    };
    Case cases_[2];
    double farDistance_ = 100.0;
    double core_ = 1e-3;
    DenseLu lu_;
};

// The speed at p caused by a straight line of spinning air from a to b (Biot-Savart). Closer than
// core [m], it fades to zero.
glm::dvec3 segmentVelocity(const glm::dvec3& a, const glm::dvec3& b, const glm::dvec3& p, double core);

}  // namespace aw::aero
