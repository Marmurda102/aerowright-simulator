#pragma once
// Aerowright's lift and drag for the exact shapes that were measured in real
// wind tunnels. Shared by the accuracy tests and the validation report, so
// the page always shows the numbers the tests check. The measured values are
// in tests/data, each file with its source.

#include <memory>
#include <string>
#include <vector>

#include "solvers/aero/Airfoil2d.h"
#include "solvers/aero/Vlm.h"

namespace aw::accuracy {

// A data file's rows of numbers (lines starting with # are notes).
std::vector<std::vector<double>> loadData(const std::string& name);

struct Point {
    double angle = 0.0, cl = 0.0, cd = 0.0;
};

// An airfoil's lift and drag at each angle.
std::vector<Point> sectionCurve(const aero::PanelAirfoil& af, double reynolds, double from, double to, double step);

struct Summary {
    double zeroLiftAngle = 0.0;  // [deg]
    double liftSlope = 0.0;      // [per deg], between lift coefficients of about 0 and 0.5
    double mostLift = 0.0, mostLiftAngle = 0.0;
    double leastDrag = 0.0;
    double bestLiftDrag = 0.0;
};
Summary summarise(const std::vector<Point>& curve);

// Lift or drag between the points of a curve.
double liftAt(const std::vector<Point>& curve, double angle);
double dragAtLift(const std::vector<Point>& curve, double cl);

// A whole wing, solved at each angle.
struct Wing {
    std::vector<aero::SurfaceInput> pieces;
    double area = 0.0, chord = 0.0;  // [m^2], mean aerodynamic chord [m]
};
std::vector<Point> wingCurve(const Wing& wing, double reynolds, double from, double to, double step);

// NACA Report 460: a rectangular wing of aspect ratio 6. code: the four digits as a number.
Wing rectangularWing(int code);

// NACA TN 1270: straight taper, no sweep of the quarter-chord line, NACA 44xx
// thinning from root to tip, twisted down towards the tip. taper: root / tip chord.
Wing taperedWing(double taper, double aspectRatio, double rootThickness, double tipThickness, double washoutDeg);

std::shared_ptr<const aero::PanelAirfoil> sectionFor(const Naca4Params& airfoil);
Naca4Params airfoilFor(int code);

}  // namespace aw::accuracy
