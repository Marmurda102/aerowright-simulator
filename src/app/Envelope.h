#pragma once
// The flight envelope: how hard the plane can pull at each speed before it stalls or gets too much
// load.

#include <optional>
#include <vector>

#include <glm/vec2.hpp>

#include "app/Flight.h"
#include "app/Project.h"

namespace aw {

// The loads each kind of plane must be able to take [g]. From the US rules 14 CFR 23.337 and
// 25.337.
struct LoadLimits {
    double up = 0.0, down = 0.0;  // down is negative
};
LoadLimits loadLimits(StrengthClass strength);

struct FlightEnvelope {
    bool ok = false;  // false: it has no mass, or nothing that makes lift
    LoadLimits limits;
    double stallSpeed = 0.0;                   // at 1 g [m/s]
    std::optional<double> stallSpeedInverted;  // upside down
    // Where the stall line meets the load limit. Empty if it can't fly that fast.
    std::optional<double> manoeuvringSpeed;
    std::optional<double> topSpeed;  // in level flight; empty without enough thrust
    bool topSpeedLimited = false;    // still speeding up at Mach 0.85
    double fastest = 0.0;            // how far the lines go [m/s]
    std::vector<glm::dvec2> up, down;  // the edges: speed [m/s], load [g]
};
FlightEnvelope flightEnvelope(const Project& project, const DragPolar& polar, double speed, double density, double speedOfSound);

enum class EnvelopePlace { Inside, Stalled, Overloaded, TooFast };
// One moment of flight: pitch [deg], speed [m/s], load [g].
EnvelopePlace placeIn(const FlightEnvelope& envelope, const DragPolar& polar, double pitch, double speed, double load);

}  // namespace aw
