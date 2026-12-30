#pragma once
// Works out the lift and drag of shapes that were measured in real wind tunnels. The tests and the
// validation page both use this, so they always show the same numbers. The measured values are in
// tests/data, with their sources.

#include <memory>
#include <string>
#include <vector>

#include "app/Project.h"
#include "solvers/aero/Airfoil2d.h"
#include "solvers/aero/Vlm.h"

namespace aw::accuracy {

// The numbers in a data file. Lines that start with # are notes.
std::vector<std::vector<double>> loadData(const std::string& name);

struct Point {
    double angle = 0.0, cl = 0.0, cd = 0.0;
};

// An airfoil's lift and drag at each angle.
std::vector<Point> sectionCurve(const aero::PanelAirfoil& af, double reynolds, double from, double to, double step);

struct Summary {
    double zeroLiftAngle = 0.0;  // [deg]
    double liftSlope = 0.0;      // [per deg], where the lift coefficient is about 0 to 0.5
    double mostLift = 0.0, mostLiftAngle = 0.0;
    double leastDrag = 0.0;
    double bestLiftDrag = 0.0;
};
Summary summarise(const std::vector<Point>& curve);

// The lift or drag between two points of a curve.
double liftAt(const std::vector<Point>& curve, double angle);
double dragAtLift(const std::vector<Point>& curve, double cl);

// A whole wing, worked out at each pitch.
struct Wing {
    std::vector<aero::SurfaceInput> pieces;
    double area = 0.0, chord = 0.0;  // [m^2], average chord [m]
};
std::vector<Point> wingCurve(const Wing& wing, double reynolds, double from, double to, double step);

// NACA Report 460: a straight wing with an aspect ratio of 6. code: the airfoil's four digits as
// one number.
Wing rectangularWing(int code);

// NACA TN 1270: a wing that gets narrower, thinner and more twisted towards the tip. taper: inner
// chord / tip chord.
Wing taperedWing(double taper, double aspectRatio, double rootThickness, double tipThickness, double washoutDeg);

// A whole aircraft, worked out by the same code as in the app.
struct Aircraft {
    Project project;
    double area = 0.0, chord = 0.0;  // what the report measures it by [m^2], [m]
    glm::dvec3 momentPoint{0.0};
    double reynolds = 0.0;  // with that chord
};
struct AircraftPoint {
    double angle = 0.0, cl = 0.0, cd = 0.0, cm = 0.0;
};
std::vector<AircraftPoint> aircraftCurve(const Aircraft& aircraft, const std::vector<double>& angles);
double momentSlope(const std::vector<AircraftPoint>& curve, double from, double to);  // per degree

// Made from the drawings in the reports. tail: with its tail.
Aircraft lightSingle(bool tail, double tailAngle = -5.0);  // NASA TN D-5857
Aircraft lightTwin(bool tail);                             // NASA TN D-4983
// NACA Report 1096. In inches. tailArea: a share of the wing's (0 = no tail). tailLength: in
// average chords.
Aircraft sweptModel(double bodyLength, double tailArea, double tailHeight, double tailLength);

std::shared_ptr<const aero::PanelAirfoil> sectionFor(const Naca4Params& airfoil);
Naca4Params airfoilFor(int code);

// The Pazy wing with a weight [kg] hung from its tip. Gives how far the tip moves, as a share of
// the wing's length.
double pazyTip(double weight);

// Airliners whose wing was bent in a test at the factory, made again from their published sizes.
struct TestedWing {
    const char* name;
    double load = 0.0;      // 1 = the highest load allowed in flight
    double measured = 0.0;  // how far the tip rises [m]
    double ours = 0.0;
};
std::vector<TestedWing> testedWings();

}  // namespace aw::accuracy
