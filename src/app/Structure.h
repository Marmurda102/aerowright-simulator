#pragma once
// Checks whether the main wing holds. Its spar is treated as a beam: the lift bends it up, and the
// weight of the wing and its engines pulls it back down.

#include <vector>

#include <glm/vec3.hpp>

#include "app/Aero.h"
#include "app/Envelope.h"
#include "app/Project.h"
#include "solvers/structure/Beam.h"

namespace aw {

struct MaterialData {
    const char* name;
    double stiffness;  // how stiff it is (Young's modulus) [Pa]
    double yield;      // above this it stays bent [Pa] (0 = it breaks first)
    double ultimate;   // above this it breaks [Pa]
    double density;    // [kg/m^3]
    // The most stress allowed at the load limit. It may not stay bent there, or break at 1.5 times
    // that load. (US rules 14 CFR 23.303, 23.305, 25.303 and 25.305)
    [[nodiscard]] double allowed() const;
};
const MaterialData& materialData(WingMaterial material);

// How much of the plane's mass is the wing itself. 10% for a Cessna 172, 12% for a Boeing 747.
inline constexpr double kWingShare = 0.10;
inline constexpr double kThinnestCap = 0.0005;  // [m]

// The right half of the main wing, and the pieces it is made of.
struct WingSpar {
    bool ok = false;  // false: no wing to work out
    struct Piece {
        int part = 0;
        double start = 0.0, length = 0.0;  // along the wing [m]
    };
    std::vector<Piece> pieces;
    double length = 0.0;    // from the middle to the tip, along the wing [m]
    double bodySide = 0.0;  // where it comes out of the body [m]
    std::vector<double> along;  // the points of the beam [m]
    structure::Beam beam;
    // Between each point and the next:
    std::vector<double> chord, depth, inertia, capThickness, capArea;  // depth: from the middle of the wing to the outside of the strips [m]
    double mass = 0.0;  // the strips, both halves [kg]
};
WingSpar wingSpar(const Project& project);

// The force on each point of the beam [N]: the lift, less the weight there. lift: makes the lift
// this many times bigger.
std::vector<glm::dvec3> wingForces(const WingSpar& spar, const Project& project, const aero::AeroResult& air, double lift, double load);

struct WingStrength {
    bool ok = false;
    double limit = 0.0;   // the highest load it is allowed [g]
    double breaks = 0.0;  // [g]
    double weakest = 0.0; // where it breaks (0 = middle, 1 = tip)
    std::vector<double> stress;  // at 1 g, for each piece [Pa]
};
// air: how the lift is spread along the wing (DragPolar::wingLoad).
WingStrength wingStrength(const WingSpar& spar, const Project& project, const aero::AeroResult& air);

// The thinnest strips that hold the load this kind of plane must take [m], or 0 if none that fit
// are strong enough.
double fittingCap(const Project& project, const aero::AeroResult& air);
// The thickest that fit in the wing [m].
double thickestCap(const Project& project);

enum class WingState { Holds, Bent, Broken };  // Bent: it stays bent
struct WingBend {
    bool ok = false;
    double load = 0.0;             // the wing's lift / the plane's weight [g]
    std::vector<double> stress;    // in the strips, for each piece [Pa]
    double highest = 0.0;          // [Pa]
    double highestAt = 0.0;        // 0 = root, 1 = tip
    double tip = 0.0;              // how far the tip rises [m]
    WingState state = WingState::Holds;
    structure::BeamShape shape;
};
// With the lift it makes now. If it breaks, this is its shape at that moment.
WingBend bendWing(const WingSpar& spar, const Project& project, const aero::AeroResult& air);

// The design drawn with its wing bent. scale makes the bend look bigger.
Mesh bentMesh(const ProjectResults& results, const Project& project, const WingSpar& spar, const WingBend& bend, double scale);
// For each point: how close it is to breaking (1 = breaks), or -1 if it isn't on the wing.
std::vector<float> stressColours(const ProjectResults& results, const Project& project, const WingSpar& spar, const WingBend& bend);

}  // namespace aw
