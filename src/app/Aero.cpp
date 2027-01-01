#include "app/Aero.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace aw {
namespace {

std::string airfoilKey(const Naca4Params& a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%.9g/%.9g/%.9g/%d", a.maxCamber, a.maxCamberPosition, a.thickness, a.closedTrailingEdge ? 1 : 0);
    return buf;
}

std::string designShapeKey(const Project& p) {
    std::string key;
    char buf[320];
    for (const Part& part : p.parts) {
        if (part.bodyLike()) {
            const BodyParams b = part.bodyShape();
            std::snprintf(buf, sizeof(buf), part.mirror && part.isEngine() ? "nacelle2|" : "body|");
            key += buf;
            std::snprintf(buf, sizeof(buf), "|%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g|%.9g,%.9g,%.9g;", b.length, b.width, b.height, b.nose, b.tail,
                          b.tailSize, b.tailUp, part.position.x, part.position.y, part.position.z);
            key += buf;
            continue;
        }
        const WingParams& w = part.wing;
        std::snprintf(buf, sizeof(buf), "%s|%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g|%.9g,%.9g,%.9g|%d;", airfoilKey(part.airfoil).c_str(), w.span,
                      w.rootChord, w.tipChord, w.sweep, w.dihedral, w.twist, w.incidence, part.position.x, part.position.y, part.position.z,
                      part.mirror ? 1 : 0);
        key += buf;
    }
    return key;
}

}  // namespace

std::shared_ptr<const aero::PanelAirfoil> AeroModel::section(const Naca4Params& airfoil) {
    const std::string key = airfoilKey(airfoil);
    auto& slot = sections_[key];
    if (!slot) slot = std::make_shared<aero::PanelAirfoil>(naca4Outline(airfoil, 61));
    return slot;
}

void AeroModel::prepare(const Project& project) {
    const std::string key = designShapeKey(project);
    if (built_ && key == shapeKey_) return;
    shapeKey_ = key;
    built_ = true;
    std::vector<aero::SurfaceInput> surfaces;
    bodies_.clear();
    surfacePart_.clear();
    chords_.clear();
    for (const Part& part : project.parts) {
        if (part.lifts()) surfacePart_.push_back(static_cast<int>(&part - project.parts.data()));
        if (part.bodyLike()) {  // bodies and engines
            const BodyParams b = part.bodyShape();
            bodies_.push_back({b, part.position, bodyWettedArea(b), bodyFrontalArea(b), part.isEngine() && part.mirror ? 2.0 : 1.0});
            continue;
        }
        aero::SurfaceInput s;
        s.wing = part.wing;
        s.origin = part.position;
        s.mirror = part.mirror;
        s.airfoil = part.airfoil;
        s.section = section(part.airfoil);
        surfaces.push_back(std::move(s));
        if (std::abs(part.wing.dihedral) < 60.0) chords_.push_back({part.wing, part.position});
    }
    // Smaller parts need fewer strips. This keeps big designs fast.
    const std::size_t n = surfaces.size();
    const int perHalf = n <= 3 ? 20 : n <= 8 ? 12 : 6;
    hasSurfaces_ = n > 0;
    lattice_.build(surfaces, perHalf, 4);
}

// How a body turns the nose up or down. Each slice of the body meets the air at its own angle and
// gives a small push. The wings bend the air up in front of them and down behind them, which
// changes those angles. Where a wing runs through the body, the slice adds nothing. (Multhopp,
// 1941)
double AeroModel::bodyMoment(const Body& b, const aero::AeroResult& wings, double alpha) const {
    constexpr double kPi = 3.14159265358979323846;
    const int steps = b.shape.length > 6.0 * b.shape.width ? 24 : 8;  // a long body; an engine is short and small
    const glm::dvec3 far(1.0e4, 0.0, 0.0);
    const double core = 0.1 * b.shape.width;
    double sum = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double t = (i + 0.5) / steps;
        const BodySection s = bodySection(b.shape, t);
        const glm::dvec3 at = b.position + glm::dvec3(t * b.shape.length, 0.0, s.centreZ);
        bool insideWing = false;
        for (const Chord& c : chords_) {
            const double out = std::abs(at.y - c.origin.y) / std::max(0.5 * c.wing.span, 1e-9);
            if (out > 1.0) continue;
            const SectionPose pose = sectionPose(c.wing, out, false, c.origin);
            insideWing |= at.x > pose.leadingEdge.x && at.x < pose.leadingEdge.x + pose.chord;
        }
        if (insideWing) continue;
        double up = 0.0;  // how fast the wings push the air up here (wind = 1)
        for (const aero::StripResult& st : wings.strips) {
            if (st.circulation == 0.0) continue;
            const glm::dvec3 back(st.centre.x - 0.5 * (st.edgeA.x + st.edgeB.x), 0.0, 0.0);  // its lift pulls 25% back
            const glm::dvec3 a = st.edgeA + back, e = st.edgeB + back;
            up += st.circulation * (aero::segmentVelocity(a + far, a, at, core) + aero::segmentVelocity(a, e, at, core) +
                                    aero::segmentVelocity(e, e + far, at, core)).z;
        }
        const double width = b.shape.width * s.size;
        sum += 0.5 * kPi * width * width * (alpha + up) * b.shape.length / steps;
    }
    return sum;
}

aero::AeroResult AeroModel::solve(const aero::FlowConditions& flow, int cores) const {
    aero::AeroResult res = hasSurfaces_ ? lattice_.solve(flow, cores) : aero::AeroResult{};
    for (auto& st : res.strips) {  // from here on, a strip says which part of the design it is on
        if (st.surface >= 0 && st.surface < static_cast<int>(surfacePart_.size())) st.surface = surfacePart_[static_cast<std::size_t>(st.surface)];
    }
    if (bodies_.empty()) return res;
    if (!hasSurfaces_) res.ok = flow.speed > 0.0 && flow.density > 0.0;
    if (!res.ok) return res;
    // The drag of each body: friction on its skin (more for a short fat one), a little from a
    // blunt tail, and the push of air blowing across it when it is tilted.
    const double q = 0.5 * flow.density * flow.speed * flow.speed;
    const double alpha = flow.alphaDeg * 3.14159265358979323846 / 180.0;
    const double sa = std::sin(alpha), ca = std::cos(alpha);
    double lift = 0.0, drag = 0.0, moment = 0.0;
    for (const Body& b : bodies_) {
        const double re = flow.speed * b.shape.length / std::max(flow.kinematicViscosity, 1e-12);
        const double turbulent = 0.455 / std::pow(std::log10(std::max(re, 1e4)), 2.58) - 1700.0 / std::max(re, 1e4);
        const double cf = std::max(turbulent, 1.328 / std::sqrt(std::max(re, 1e3)));
        const double fineness = b.shape.length / std::max(std::sqrt(b.shape.width * b.shape.height), 1e-9);
        const double formFactor = 1.0 + 60.0 / (fineness * fineness * fineness) + fineness / 400.0;
        const double base = 0.13 * b.frontalArea * b.shape.tailSize * b.shape.tailSize;
        const double crossflow = q * 1.2 * sa * std::abs(sa) * 0.85 * b.shape.length * b.shape.width;  // force across the body [N]
        const double friction = q * (cf * formFactor * b.wettedArea + base);
        lift += b.count * crossflow * ca;
        drag += b.count * (friction + crossflow * sa);
        const glm::dvec3 arm = b.position + glm::dvec3(0.5 * b.shape.length, 0.0, 0.0) - flow.referencePoint;
        moment += b.count * (q * bodyMoment(b, res, alpha) + arm.z * friction - arm.x * crossflow);
    }
    res.bodyDrag = drag;
    res.lift += lift;
    res.drag += drag;
    res.profileDrag += drag;
    const double qs = q * std::max(flow.referenceArea, 1e-12);
    res.cl = res.lift / qs;
    res.cd = res.drag / qs;
    res.cdp = res.profileDrag / qs;
    res.pitchingMoment += moment;
    res.cm = res.pitchingMoment / (qs * std::max(flow.referenceChord, 1e-12));
    return res;
}

aero::FlowConditions AeroModel::conditions(const Project& project, const ProjectResults& results) const {
    aero::FlowConditions f;
    f.alphaDeg = project.conditions.angleOfAttack;
    f.speed = project.conditions.airspeed;
    f.density = results.air.density;
    f.kinematicViscosity = results.air.kinematicViscosity;
    f.referenceArea = results.referenceArea;
    f.referenceChord = results.geometry.meanAeroChord;
    f.referencePoint = project.main().position + glm::dvec3(0.25 * project.main().wing.rootChord, 0.0, 0.0);
    return f;
}

aero::FlowConditions flowAt(const aero::FlowConditions& base, double alphaDeg, double airspeed, double altitude, double temperatureOffset) {
    aero::FlowConditions f = base;
    f.alphaDeg = alphaDeg;
    f.speed = airspeed;
    const AirState air = standardAtmosphere(altitude, temperatureOffset);
    f.density = air.density;
    f.kinematicViscosity = air.kinematicViscosity;
    return f;
}

}  // namespace aw
