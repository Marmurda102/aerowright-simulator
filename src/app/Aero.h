#pragma once
// The lift and drag of the whole design. It builds the wing calculation (Vlm.h) from the design's
// parts, and keeps it until the shape changes.

#include <map>
#include <memory>
#include <string>

#include "app/Project.h"
#include "solvers/aero/Vlm.h"

namespace aw {

class AeroModel {
public:
    // Builds it again, if the shape has changed.
    void prepare(const Project& project);
    // The wind for the design's settings. The other values replace them (NaN = leave it).
    [[nodiscard]] aero::FlowConditions conditions(const Project& project, const ProjectResults& results) const;
    // The lift and drag of the wings, tails and fins, plus the drag and twist of the bodies.
    // cores: how many of the computer's cores may share the work.
    [[nodiscard]] aero::AeroResult solve(const aero::FlowConditions& flow, int cores = 1) const;
    // The airfoil of one part, for drawing the air around it.
    [[nodiscard]] std::shared_ptr<const aero::PanelAirfoil> section(const Naca4Params& airfoil);
    // A new number whenever the shape changes.
    [[nodiscard]] const std::string& shapeKey() const { return shapeKey_; }

private:
    std::map<std::string, std::shared_ptr<aero::PanelAirfoil>> sections_;
    struct Body {
        BodyParams shape;
        glm::dvec3 position{0.0};
        double wettedArea = 0.0, frontalArea = 0.0;
        double count = 1.0;  // 2 for an engine with a twin
    };
    std::string shapeKey_;
    bool built_ = false;
    bool hasSurfaces_ = false;
    // How hard the air turns this body's nose up [m^3], for a wind push of 1.
    [[nodiscard]] double bodyMoment(const Body& body, const aero::AeroResult& wings, double alpha) const;
    std::vector<Body> bodies_;
    struct Chord {  // a wing or tail, seen from the body: where it starts and ends
        WingParams wing;
        glm::dvec3 origin{0.0};
    };
    std::vector<Chord> chords_;
    std::vector<int> surfacePart_;  // which part of the design each wing belongs to
    aero::VortexLattice lattice_;
};

// The lift and drag at another pitch, speed or height, for tests.
aero::FlowConditions flowAt(const aero::FlowConditions& base, double alphaDeg, double airspeed, double altitude,
                            double temperatureOffset);

}  // namespace aw
