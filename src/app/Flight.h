#pragma once
// Engines and flying. Answers what a pilot would ask: can it fly, how slow, how fast, and how
// quickly does it climb?

#include <string>
#include <vector>

#include "app/Aero.h"
#include "app/Project.h"

namespace aw {

// The thrust of one engine [N] at this speed and air density.
// A propeller pushes hardest standing still, and less as the plane speeds up. A jet loses thrust
// slowly: a quarter less by Mach 0.45. Both give less in thin air.
double engineThrust(const EngineParams& engine, double speed, double density, double speedOfSound = 340.3);
// All engines together. One with a twin counts twice.
double totalThrust(const Project& project, double speed, double density, double speedOfSound = 340.3);
int engineCount(const Project& project);

// The design's lift and drag as a few numbers, for one speed. Drag is cd0 plus k times the lift
// squared, until the stall. This is known as a drag polar.
struct PolarPoint {
    double alpha = 0.0;  // [deg]
    double cl = 0.0, cd = 0.0, cm = 0.0;
};
// How much one degree of tilt on the tail changes the lift and the twist.
struct TailEffect {
    bool ok = false;  // false: no tail
    double clPerDeg = 0.0, cmPerDeg = 0.0;
};
struct DragPolar {
    bool ok = false;
    double cd0 = 0.0, k = 0.0;
    double clMax = 0.0;
    double clMin = 0.0, alphaMin = 0.0;  // the most lift downwards, and its pitch [deg]; 0 = not worked out
    double cl0 = 0.0, clPerDeg = 0.0;  // lift = cl0 + clPerDeg * pitch [deg]
    double referenceArea = 0.0;        // [m^2]
    // The points themselves, from -8 degrees to just past the stall, for the balance (Balance.h).
    // The twist is about momentPoint.
    std::vector<PolarPoint> points;
    double referenceChord = 0.0;       // [m]
    glm::dvec3 momentPoint{0.0};
    TailEffect tail;
    aero::AeroResult wingLoad;         // the lift along the wing near 70% of the most it makes (Structure.h)
};
DragPolar computePolar(const AeroModel& model, const aero::FlowConditions& flow);
// Goes on pitching down until the wing stalls upside down. For the flight envelope.
void addLowestLift(DragPolar& polar, const AeroModel& model, const aero::FlowConditions& flow);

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
    bool topSpeedLimited = false; // still speeding up at Mach 0.85, the fastest this app can handle
    double bestClimb = 0.0, bestClimbSpeed = 0.0;
    double bestGlide = 0.0, bestGlideSpeed = 0.0, sinkRate = 0.0;  // engines off
};
FlightNumbers flightNumbers(const Project& project, const DragPolar& polar, double speed, double density, double speedOfSound);

}  // namespace aw
