#include "Accuracy.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "app/Aero.h"
#include "app/Flight.h"
#include "app/Structure.h"

namespace aw::accuracy {

namespace {
constexpr double kDeg = 3.14159265358979 / 180.0;
constexpr double kViscosity = 1.46e-5;  // how thick the air is [m^2/s]; any value works, because the speed follows from the Reynolds number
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
    // A straight line through the points with little lift.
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
    constexpr int kPieces = 6;  // on each half. Each piece has one airfoil, so the wing gets thinner in steps
    const double half = 1.0;
    const double area = 4.0 * half * half / aspectRatio;
    const double root = area / (half * (1.0 + 1.0 / taper));
    const double tip = root / taper;
    const auto chordAt = [&](double e) { return root + (tip - root) * e; };
    // The surface runs in straight lines from the inner end to the tip, so the thickness and the
    // twist change evenly.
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

namespace {
constexpr double kFoot = 0.3048, kInch = 0.0254;

Part surface(PartKind kind, const Naca4Params& airfoil, glm::dvec3 at, double span, double root, double tip, double sweep, double dihedral = 0.0,
             double incidence = 0.0, double twist = 0.0) {
    Part p;
    p.kind = kind;
    p.airfoil = airfoil;
    p.position = at;
    p.wing.span = span;
    p.wing.rootChord = root;
    p.wing.tipChord = tip;
    p.wing.sweep = sweep;
    p.wing.dihedral = dihedral;
    p.wing.incidence = incidence;
    p.wing.twist = twist;
    p.mirror = kind != PartKind::Fin;
    return p;
}

Part fin(const Naca4Params& airfoil, glm::dvec3 at, double height, double root, double tip, double sweep) {
    return surface(PartKind::Fin, airfoil, at, 2.0 * height, root, tip, sweep, 90.0);
}

Part body(glm::dvec3 at, double length, double width, double height, double nose, double tail, double tailSize, double tailUp) {
    Part p;
    p.kind = PartKind::Body;
    p.mirror = false;
    p.position = at;
    p.body.length = length;
    p.body.width = width;
    p.body.height = height;
    p.body.nose = nose;
    p.body.tail = tail;
    p.body.tailSize = tailSize;
    p.body.tailUp = tailUp;
    return p;
}

constexpr Naca4Params kThinTail{0.0, 0.0, 0.10, true};
}  // namespace

std::vector<AircraftPoint> aircraftCurve(const Aircraft& a, const std::vector<double>& angles) {
    AeroModel model;
    model.prepare(a.project);
    aero::FlowConditions f;
    f.kinematicViscosity = kViscosity;
    f.speed = a.reynolds * kViscosity / a.chord;
    f.referenceArea = a.area;
    f.referenceChord = a.chord;
    f.referencePoint = a.momentPoint;
    std::vector<AircraftPoint> out;
    for (const double angle : angles) {
        f.alphaDeg = angle;
        const aero::AeroResult r = model.solve(f);
        out.push_back({angle, r.cl, r.cd, r.cm});
    }
    return out;
}

double momentSlope(const std::vector<AircraftPoint>& curve, double from, double to) {
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (const AircraftPoint& p : curve) {
        if (p.angle < from - 1e-9 || p.angle > to + 1e-9) continue;
        n += 1.0;
        sx += p.angle;
        sy += p.cm;
        sxx += p.angle * p.angle;
        sxy += p.angle * p.cm;
    }
    return (n * sxy - sx * sy) / (n * sxx - sx * sx);
}

// In feet. x from the front of the engine cover, z from the middle of the propeller.
Aircraft lightSingle(bool tail, double tailAngle) {
    Aircraft a;
    a.area = 180.0 * kFoot * kFoot;
    a.chord = 5.67 * kFoot;
    a.reynolds = 3.37e6;
    constexpr double half = 16.69, root = 7.05, tip = 3.74, front = 5.30, sweep = 2.9, dihedral = 7.5;
    a.momentPoint = glm::dvec3(7.10, 0.0, -1.0) * kFoot;
    a.project = presetBlank(DesignKind::Airframe);
    // NACA 4415 at the body to 6410 at the tip, turned 2 degrees up at the body and 3 less at the
    // tip. Made of four pieces a side.
    constexpr int kPieces = 4;
    const auto chordAt = [&](double e) { return root + (tip - root) * e; };
    for (int i = 0; i < kPieces; ++i) {
        const double e0 = static_cast<double>(i) / kPieces, e1 = static_cast<double>(i + 1) / kPieces, m = 0.5 * (e0 + e1);
        const glm::dvec3 at(front + half * e0 * std::tan(sweep * kDeg), half * e0 * std::cos(dihedral * kDeg), -2.0 + half * e0 * std::sin(dihedral * kDeg));
        a.project.parts.push_back(surface(PartKind::Wing, {0.04 + 0.02 * m, 0.4, 0.15 - 0.05 * m, true}, at * kFoot, 2.0 * half * (e1 - e0) * kFoot,
                                          chordAt(e0) * kFoot, chordAt(e1) * kFoot, sweep, dihedral, 2.0 - 3.0 * e0, -3.0 * (e1 - e0)));
    }
    a.project.parts.push_back(body(glm::dvec3(0.0, 0.0, -0.3) * kFoot, 27.0 * kFoot, 3.9 * kFoot, 4.6 * kFoot, 0.15, 0.50, 0.12, 0.3));
    a.project.parts.push_back(fin(kThinTail, glm::dvec3(22.6, 0.0, 0.8) * kFoot, 3.7 * kFoot, 4.2 * kFoot, 2.0 * kFoot, 22.0));
    if (tail) a.project.parts.push_back(surface(PartKind::Tail, kThinTail, glm::dvec3(21.8, 0.0, 0.3) * kFoot, 13.16 * kFoot, 3.95 * kFoot, 2.57 * kFoot, 6.5, 0.0, tailAngle));
    return a;
}

// In feet. x from the nose, z from the body's own zero line.
Aircraft lightTwin(bool tail) {
    Aircraft a;
    a.area = 178.0 * kFoot * kFoot;
    a.chord = 5.0 * kFoot;
    a.reynolds = 2.96e6;
    a.momentPoint = glm::dvec3(8.25, 0.0, -1.0) * kFoot;
    a.project = presetBlank(DesignKind::Airframe);
    // The real airfoil (NACA 64(2)A215) can't be made in the app, so this uses the four-digit one
    // with the same zero-lift pitch and twist.
    // The front edge steps forward between the engines: 0.42 at the engine, 1.16 at the body.
    struct Station {
        double y, front, chord;
    };
    const auto plain = [](double y) { return 6.645 - (6.645 - 3.25) * y / 17.99; };
    const std::array<Station, 5> stations{{{0.0, 1.16, plain(0.0) + 1.16}, {1.94, 1.16, plain(1.94) + 1.16}, {4.40, 0.42, plain(4.40) + 0.42}, {5.75, 0.0, plain(5.75)}, {17.99, 0.0, 3.25}}};
    constexpr double dihedral = 5.0;
    for (std::size_t i = 0; i + 1 < stations.size(); ++i) {
        const Station &in = stations[i], &out = stations[i + 1];
        const glm::dvec3 at(7.75 - in.front, in.y * std::cos(dihedral * kDeg), -1.6 + in.y * std::sin(dihedral * kDeg));
        a.project.parts.push_back(surface(PartKind::Wing, {0.0131, 0.5, 0.15, true}, at * kFoot, 2.0 * (out.y - in.y) * kFoot, in.chord * kFoot, out.chord * kFoot,
                                          std::atan((in.front - out.front) / (out.y - in.y)) / kDeg, dihedral, 2.0));
    }
    a.project.parts.push_back(body(glm::dvec3(0.0, 0.0, 0.1) * kFoot, 24.0 * kFoot, 3.9 * kFoot, 4.5 * kFoot, 0.30, 0.50, 0.10, 0.3));
    for (const double side : {-5.75, 5.75}) {
        a.project.parts.push_back(body(glm::dvec3(1.95, side, -0.9) * kFoot, 9.95 * kFoot, 2.9 * kFoot, 2.2 * kFoot, 0.20, 0.35, 0.10, 0.3));
    }
    a.project.parts.push_back(fin(kThinTail, glm::dvec3(19.8, 0.0, 1.2) * kFoot, 4.4 * kFoot, 4.25 * kFoot, 2.0 * kFoot, 35.0));
    if (tail) a.project.parts.push_back(surface(PartKind::Tail, kThinTail, glm::dvec3(21.5, 0.0, 0.7) * kFoot, 12.5 * kFoot, 3.35 * kFoot, 1.75 * kFoot, 11.0));
    return a;
}

// In inches. x from the point the twist is measured about.
Aircraft sweptModel(double bodyLength, double tailArea, double tailHeight, double tailLength) {
    Aircraft a;
    a.area = 324.0 * kInch * kInch;
    a.chord = 9.19 * kInch;
    a.reynolds = 0.71e6;
    a.project = presetBlank(DesignKind::Airframe);
    const Naca4Params thin{0.0, 0.0, 0.08, true};
    // Aspect ratio 4, the tip 0.6 of the inner end, swept back 45 degrees.
    const auto put = [&](PartKind kind, double span, double quarterAt, double z) {
        const double root = span / 3.2, tip = 0.6 * root;
        const double mean = span * (1.0 + 1.2) / (6.0 * 1.6);  // out to the average chord
        const double front = quarterAt - mean - 0.25 * root;   // the line 25% back on the wing runs at 45 degrees
        const double sweep = std::atan((0.5 * span + 0.25 * (root - tip)) / (0.5 * span)) / kDeg;
        a.project.parts.push_back(surface(kind, thin, glm::dvec3(front, 0.0, z) * kInch, span * kInch, root * kInch, tip * kInch, sweep));
    };
    put(PartKind::Wing, 36.0, 0.0, 0.0);
    a.project.parts.push_back(body(glm::dvec3(-0.5 * bodyLength, 0.0, 0.0) * kInch, bodyLength * kInch, 6.0 * kInch, 6.0 * kInch, 0.5, 0.45, 0.0, 0.0));
    if (tailArea > 0.0) {
        put(PartKind::Tail, 36.0 * std::sqrt(tailArea), tailLength * 9.19, tailHeight);
        a.project.parts.push_back(fin(thin, glm::dvec3(0.5 * bodyLength - 3.32 - 3.2 - 0.25 * 8.71, 0.0, 0.0) * kInch, 6.97 * kInch, 8.71 * kInch, 5.23 * kInch, 48.4));
    }
    return a;
}

double pazyTip(double weight) {
    constexpr int n = 200;
    constexpr double length = 0.550, width = 0.060, thick = 0.00225;  // the metal plate inside it [m]; the ribs make it a little stiffer
    structure::Beam beam;
    for (int i = 0; i <= n; ++i) beam.at.push_back({0.0, length * i / n, 0.0});
    beam.axis.assign(n, {1.0, 0.0, 0.0});
    beam.stiffness.assign(n, 71.7e9 * width * thick * thick * thick / 12.0);  // aluminium 7075
    std::vector<glm::dvec3> force(n + 1, glm::dvec3(0.0));
    force.back().z = 9.80665 * weight;
    return structure::bendBeam(beam, force).at.back().z / length;
}

std::vector<TestedWing> testedWings() {
    // The span, area, mass and body width are the makers' own numbers. The rest isn't published,
    // so it is typical: a wing 11% thick, swept 35 degrees, with a tip a fifth of the inner end
    // and a spar 40% of the chord wide. The spar's strips are the thinnest that hold.
    struct Plane {
        const char* name;
        double span, area, mass, body;
        WingMaterial material;
        double load, measured;
    };
    const Plane planes[] = {
        {"Boeing 787-8", 60.12, 377.0, 227.9e3, 5.77, WingMaterial::CarbonFibre, 1.50, 7.6},
        {"Airbus A350-900", 64.75, 442.0, 283.0e3, 5.96, WingMaterial::CarbonFibre, 1.50, 5.0},
        {"Airbus A380", 79.75, 845.0, 575.0e3, 7.14, WingMaterial::Aluminium, 1.45, 7.4},
    };
    std::vector<TestedWing> out;
    for (const Plane& plane : planes) {
        Project p = presetBlank(DesignKind::Airframe);
        Part body = makePart(PartKind::Body, p.main());
        body.body.length = 60.0;
        body.body.width = body.body.height = plane.body;
        body.position = {0.0, 0.0, 0.0};
        Part wing;
        wing.airfoil = {0.01, 0.4, 0.11, true};
        wing.wing.span = plane.span;
        wing.wing.rootChord = 2.0 * plane.area / plane.span / 1.2;
        wing.wing.tipChord = 0.2 * wing.wing.rootChord;
        wing.wing.sweep = 35.0;
        wing.wing.dihedral = 5.0;
        wing.wing.twist = -3.0;
        wing.wing.incidence = 0.0;
        wing.position = {20.0, 0.0, -1.0};
        p.parts = {body, wing};
        p.massAuto = false;
        p.mass = plane.mass;
        p.strength = StrengthClass::Airliner;
        p.conditions.airspeed = 120.0;
        p.spar.width = 0.40;
        p.spar.material = plane.material;
        AeroModel model;
        model.prepare(p);
        const DragPolar polar = computePolar(model, model.conditions(p, evaluate(p)));
        p.spar.cap = fittingCap(p, polar.wingLoad);
        aero::AeroResult air = polar.wingLoad;  // the same lift, scaled to the load in the test
        const double k = plane.load * loadLimits(p.strength).up * p.mass * 9.80665 / air.lift;
        air.dynamicPressure *= k;
        air.lift *= k;
        out.push_back({plane.name, plane.load, plane.measured, bendWing(wingSpar(p), p, air).tip});
    }
    return out;
}

}  // namespace aw::accuracy
