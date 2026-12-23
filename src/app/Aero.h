#pragma once
// Lift and drag of the whole design at the real speed: builds the vortex
// lattice and the airfoil section models from the project, and keeps them
// until the shape changes.

#include <map>
#include <memory>
#include <string>

#include "app/Project.h"
#include "solvers/aero/Vlm.h"

namespace aw {

class AeroModel {
public:
    // Rebuilds what the shape needs (only when the shape changed).
    void prepare(const Project& project);
    // Flow for the project's conditions; the arguments override them (NaN = keep).
    [[nodiscard]] aero::FlowConditions conditions(const Project& project, const ProjectResults& results) const;
    // Lift and drag of the wings, tails and fins (vortex lattice + airfoil sections)
    // plus the bodies' drag.
    [[nodiscard]] aero::AeroResult solve(const aero::FlowConditions& flow) const;
    // Section model for a part's airfoil (for drawing the flow around it).
    [[nodiscard]] std::shared_ptr<const aero::PanelAirfoil> section(const Naca4Params& airfoil);
    // Changes whenever the shape does (for caching things worked out from it).
    [[nodiscard]] const std::string& shapeKey() const { return shapeKey_; }

private:
    std::map<std::string, std::shared_ptr<aero::PanelAirfoil>> sections_;
    struct Body {
        BodyParams shape;
        double wettedArea = 0.0, frontalArea = 0.0;
        double count = 1.0;  // a mirrored engine's nacelle counts twice
    };
    std::string shapeKey_;
    bool built_ = false;
    bool hasSurfaces_ = false;
    std::vector<Body> bodies_;
    std::vector<int> surfacePart_;  // lattice surface -> project part index
    aero::VortexLattice lattice_;
};

// A design's lift and drag at another angle, speed or height (for tests and sweeps).
aero::FlowConditions flowAt(const aero::FlowConditions& base, double alphaDeg, double airspeed, double altitude,
                            double temperatureOffset);

}  // namespace aw
