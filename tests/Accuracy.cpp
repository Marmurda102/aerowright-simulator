#include "Accuracy.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace aw::accuracy {

namespace {
constexpr double kDeg = 3.14159265358979 / 180.0;
constexpr double kViscosity = 1.46e-5;  // [m^2/s]; any value does, the speed follows from the Reynolds number
}  // namespace

std::vector<std::vector<double>> loadData(const std::string& name) {
    std::ifstream in(std::string(AEROWRIGHT_TEST_DATA) + "/" + name);
    if (!in) throw std::runtime_error("Data file missing: " + name);
    std::vector<std::vector<double>> rows;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#' || line[0] == '\r') continue;
        std::vector<double> row;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) row.push_back(std::stod(cell));
        rows.push_back(row);
    }
    return rows;
}

std::vector<Point> sectionCurve(const aero::PanelAirfoil& af, double reynolds, double from, double to, double step) {
    std::vector<Point> out;
    const int n = static_cast<int>(std::lround((to - from) / step));
    for (int i = 0; i <= n; ++i) {
        const double a = from + step * i;
        const aero::SectionResult r = af.solve(a, reynolds);
        out.push_back({a, r.cl, r.cd});
    }
    return out;
}

Summary summarise(const std::vector<Point>& c) {
    Summary s;
    s.mostLift = -1e9;
    s.leastDrag = 1e9;
    for (const Point& p : c) {
        if (p.cl > s.mostLift) {
            s.mostLift = p.cl;
            s.mostLiftAngle = p.angle;
        }
        s.leastDrag = std::min(s.leastDrag, p.cd);
        s.bestLiftDrag = std::max(s.bestLiftDrag, p.cl / p.cd);
    }
    // Straight line through the points with little lift.
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (const Point& p : c) {
        if (p.cl < -0.05 || p.cl > 0.55 || p.angle > 10.0) continue;
        n += 1.0;
        sx += p.angle;
        sy += p.cl;
        sxx += p.angle * p.angle;
        sxy += p.angle * p.cl;
    }
    if (n >= 2.0) {
        s.liftSlope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
        s.zeroLiftAngle = (sx - sy / s.liftSlope) / n;
    }
    return s;
}

double liftAt(const std::vector<Point>& c, double angle) {
    for (std::size_t i = 1; i < c.size(); ++i) {
        if (angle > c[i].angle && i + 1 < c.size()) continue;
        const double t = (angle - c[i - 1].angle) / (c[i].angle - c[i - 1].angle);
        return c[i - 1].cl + t * (c[i].cl - c[i - 1].cl);
    }
    return 0.0;
}

double dragAtLift(const std::vector<Point>& c, double cl) {
    for (std::size_t i = 1; i < c.size(); ++i) {
        if (c[i].cl < cl && i + 1 < c.size()) continue;
        const double t = (cl - c[i - 1].cl) / (c[i].cl - c[i - 1].cl);
        return c[i - 1].cd + t * (c[i].cd - c[i - 1].cd);
    }
    return 0.0;
}

Naca4Params airfoilFor(int code) {
    return {(code / 1000) / 100.0, (code / 100 % 10) / 10.0, (code % 100) / 100.0, true};
}

std::shared_ptr<const aero::PanelAirfoil> sectionFor(const Naca4Params& airfoil) {
    return std::make_shared<aero::PanelAirfoil>(naca4Outline(airfoil, 61));  // as many points as the app uses
}

std::vector<Point> wingCurve(const Wing& wing, double reynolds, double from, double to, double step) {
    aero::VortexLattice vlm;
    vlm.build(wing.pieces, wing.pieces.size() > 1 ? 4 : 20);
    aero::FlowConditions fc;
    fc.kinematicViscosity = kViscosity;
    fc.speed = reynolds * kViscosity / wing.chord;
    fc.referenceArea = wing.area;
    fc.referenceChord = wing.chord;
    std::vector<Point> out;
    const int n = static_cast<int>(std::lround((to - from) / step));
    for (int i = 0; i <= n; ++i) {
        fc.alphaDeg = from + step * i;
        const aero::AeroResult r = vlm.solve(fc);
        out.push_back({fc.alphaDeg, r.cl, r.cd});
    }
    return out;
}

Wing rectangularWing(int code) {
    aero::SurfaceInput s;
    s.wing.span = 6.0;
    s.wing.rootChord = s.wing.tipChord = 1.0;
    s.wing.sweep = s.wing.dihedral = s.wing.twist = s.wing.incidence = 0.0;
    s.airfoil = airfoilFor(code);
    s.section = sectionFor(s.airfoil);
    return {{s}, 6.0, 1.0};
}

Wing taperedWing(double taper, double aspectRatio, double rootThickness, double tipThickness, double washoutDeg) {
    constexpr int kPieces = 6;  // per half: each has one airfoil, so the thinning goes in steps
    const double half = 1.0;
    const double area = 4.0 * half * half / aspectRatio;
    const double root = area / (half * (1.0 + 1.0 / taper));
    const double tip = root / taper;
    const auto chordAt = [&](double e) { return root + (tip - root) * e; };
    // Straight lines from the root's surface to the tip's, so the thickness itself (not its share of the chord) and
    // the height the twist adds change evenly.
    const auto thicknessAt = [&](double e) { return (rootThickness * root * (1.0 - e) + tipThickness * tip * e) / chordAt(e); };
    const auto twistAt = [&](double e) { return -washoutDeg * tip * e / chordAt(e); };
    Wing w;
    w.area = area;
    w.chord = 2.0 / 3.0 * root * (1.0 + 1.0 / taper + 1.0 / (taper * taper)) / (1.0 + 1.0 / taper);
    for (int i = 0; i < kPieces; ++i) {
        const double e0 = static_cast<double>(i) / kPieces, e1 = static_cast<double>(i + 1) / kPieces;
        aero::SurfaceInput s;
        s.wing.span = 2.0 * half * (e1 - e0);
        s.wing.rootChord = chordAt(e0);
        s.wing.tipChord = chordAt(e1);
        s.wing.sweep = std::atan2(0.25 * (chordAt(e0) - chordAt(e1)), half * (e1 - e0)) / kDeg;
        s.wing.dihedral = 0.0;
        s.wing.incidence = twistAt(e0);
        s.wing.twist = twistAt(e1) - twistAt(e0);
        s.origin = {0.25 * (root - chordAt(e0)), half * e0, 0.0};
        s.airfoil = {0.04, 0.4, thicknessAt(0.5 * (e0 + e1)), true};
        s.section = sectionFor(s.airfoil);
        w.pieces.push_back(s);
    }
    return w;
}

}  // namespace aw::accuracy
