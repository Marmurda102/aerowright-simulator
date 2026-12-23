#pragma once
// Engines and flying: thrust, and the plain answers a pilot would ask
// (can it fly, how slow, how fast, how fast it climbs), from the design's
// lift and drag and its mass.

#include <string>

#include "app/Aero.h"
#include "app/Project.h"

namespace aw {

// Thrust of one engine [N] at this airspeed and air density.
// Propeller: the engine's power pushes air back through the propeller disc
// (momentum theory with 80% efficiency): most thrust standing still, less as
// the plane goes faster. Jet: falls slowly with speed (a quarter less by
// Mach 0.45), and less in thin air.
double engineThrust(const EngineParams& engine, double speed, double density, double speedOfSound = 340.3);
// All engines (a mirrored engine counts twice).
double totalThrust(const Project& project, double speed, double density, double speedOfSound = 340.3);
int engineCount(const Project& project);

// The design's lift and drag summed up as a few numbers (a "drag polar"),
// measured at one speed and air: CD = cd0 + k CL^2 while the air flows
// smoothly, the most lift it can make (clMax), and how lift grows with angle.
struct DragPolar {
    bool ok = false;
    double cd0 = 0.0, k = 0.0;
    double clMax = 0.0;
    double cl0 = 0.0, clPerDeg = 0.0;  // CL = cl0 + clPerDeg * angle [deg]
    double referenceArea = 0.0;        // [m^2]
};
DragPolar computePolar(const AeroModel& model, const aero::FlowConditions& flow);

struct FlightNumbers {
    bool ok = false;              // false: no mass set, or nothing that makes lift
    double weight = 0.0;          // [N]
    double stallSpeed = 0.0;      // slowest it can fly level [m/s]
    bool canHoldUp = false;       // at the current speed
    double angleNeeded = 0.0;     // to fly level at the current speed [deg]
    double thrust = 0.0, drag = 0.0;  // in level flight at the current speed [N]
    double climbRate = 0.0;       // at the current speed [m/s]; negative = sinking
    bool hasEngines = false;
    bool canFlyLevel = false;     // enough thrust at some speed
    double topSpeed = 0.0;        // [m/s]
    bool topSpeedLimited = false; // still speeding up at Mach 0.85 (beyond what this simulator handles)
    double bestClimb = 0.0, bestClimbSpeed = 0.0;
    double bestGlide = 0.0, bestGlideSpeed = 0.0, sinkRate = 0.0;  // engines off
};
FlightNumbers flightNumbers(const Project& project, const DragPolar& polar, double speed, double density, double speedOfSound);

}  // namespace aw
