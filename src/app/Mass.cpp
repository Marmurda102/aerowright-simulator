#include "app/Mass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aw {
namespace {

// Loaded planes from a 1 m model to a 60 m airliner come out close to their
// real mass with these; massScale takes up the rest for each design.
constexpr double kBody = 85.0;   // a body, per volume [kg/m^3]
constexpr double kCasing = 50.0; // an engine's casing, per volume [kg/m^3]
constexpr double kWing = 8.0;    // a wing, per area^1.5 [kg/m^3]
constexpr double kTail = 4.0;    // tails and fins carry no fuel and less lift
constexpr double kMaxMass = 1.0e6;

double bodyVolume(const BodyParams& b) {
    constexpr int kSteps = 100;
    double sum = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        const double s = bodySection(b, (i + 0.5) / kSteps).size;
        sum += s * s;
    }
    return std::numbers::pi * 0.25 * b.width * b.height * b.length * sum / kSteps;
}

// Everything but the engines themselves (those are known from their thrust).
double shellMass(const Part& part) {
    if (part.isBody()) return kBody * bodyVolume(part.body);
    if (part.isEngine()) return (part.mirror ? 2.0 : 1.0) * kCasing * bodyVolume(nacelleShape(part.engine));
    // Half goes with the skin, half with what fits inside (spars and fuel).
    const double area = wingGeometry(part.wing).area;
    const double fill = 0.5 + 0.5 * part.airfoil.thickness / 0.12;
    return (part.mirror ? 1.0 : 0.5) * (part.kind == PartKind::Wing ? kWing : kTail) * area * std::sqrt(area) * fill;
}

double enginesMass(const Part& part) { return part.isEngine() ? (part.mirror ? 2.0 : 1.0) * engineMass(part.engine) : 0.0; }

}  // namespace

double engineMass(const EngineParams& engine) {
    if (engine.type == EngineType::Jet) return engine.thrust / (5.5 * 9.80665);  // a jet pushes about 5.5 times its weight
    // About 1 kg per kW up to a light plane's engine; turboprops do better.
    const double kW = engine.power / 1000.0;
    return kW <= 150.0 ? kW : 150.0 * std::pow(kW / 150.0, 0.55);
}

double partMass(const Part& part, double scale) { return scale * shellMass(part) + enginesMass(part); }

double partsMass(const Project& project) {
    double sum = 0.0;
    for (const Part& part : project.parts) sum += partMass(part, project.massScale);
    return sum;
}

void updateMass(Project& project) {
    if (project.kind == DesignKind::Airframe && project.massAuto) project.mass = std::min(partsMass(project), kMaxMass);
}

void setAutoMass(Project& project, double mass, bool withWing) {
    project.massAuto = true;
    double shell = 0.0, engines = 0.0;
    bool wing = false;
    for (const Part& part : project.parts) {
        shell += shellMass(part);
        engines += enginesMass(part);
        wing |= part.kind == PartKind::Wing;
    }
    if (withWing && !wing && project.firstBody()) shell += shellMass(makeWingFor(project));
    project.massScale = mass > 0.0 && shell > 0.0 ? std::clamp((mass - engines) / shell, kMinMassScale, kMaxMassScale) : 1.0;
    updateMass(project);
}

}  // namespace aw
