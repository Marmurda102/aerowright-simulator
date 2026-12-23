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
            std::snprintf(buf, sizeof(buf), "|%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g;", b.length, b.width, b.height, b.nose, b.tail, b.tailSize,
                          b.tailUp);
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
    for (const Part& part : project.parts) {
        if (part.lifts()) surfacePart_.push_back(static_cast<int>(&part - project.parts.data()));
        if (part.bodyLike()) {  // bodies and engine nacelles: drag only
            const BodyParams b = part.bodyShape();
            bodies_.push_back({b, bodyWettedArea(b), bodyFrontalArea(b), part.isEngine() && part.mirror ? 2.0 : 1.0});
            continue;
        }
        aero::SurfaceInput s;
        s.wing = part.wing;
        s.origin = part.position;
        s.mirror = part.mirror;
        s.airfoil = part.airfoil;
        s.section = section(part.airfoil);
        surfaces.push_back(std::move(s));
    }
    // Smaller parts need fewer strips; keep the total size in check for many-part designs.
    const std::size_t n = surfaces.size();
    const int perHalf = n <= 3 ? 20 : n <= 8 ? 12 : 6;
    hasSurfaces_ = n > 0;
    lattice_.build(surfaces, perHalf, 4);
}

aero::AeroResult AeroModel::solve(const aero::FlowConditions& flow) const {
    aero::AeroResult res = hasSurfaces_ ? lattice_.solve(flow) : aero::AeroResult{};
    for (auto& st : res.strips) {  // strips name project parts, not lattice surfaces
        if (st.surface >= 0 && st.surface < static_cast<int>(surfacePart_.size())) st.surface = surfacePart_[static_cast<std::size_t>(st.surface)];
    }
    if (bodies_.empty()) return res;
    if (!hasSurfaces_) res.ok = flow.speed > 0.0 && flow.density > 0.0;
    if (!res.ok) return res;
    // Each body: skin friction times a shape factor (a fat, short body pays more),
    // a little base drag from a blunt tail end, and the push of air flowing
    // across it when it meets the air at an angle.
    const double q = 0.5 * flow.density * flow.speed * flow.speed;
    const double alpha = flow.alphaDeg * 3.14159265358979323846 / 180.0;
    const double sa = std::sin(alpha), ca = std::cos(alpha);
    double lift = 0.0, drag = 0.0;
    for (const Body& b : bodies_) {
        const double re = flow.speed * b.shape.length / std::max(flow.kinematicViscosity, 1e-12);
        const double turbulent = 0.455 / std::pow(std::log10(std::max(re, 1e4)), 2.58) - 1700.0 / std::max(re, 1e4);
        const double cf = std::max(turbulent, 1.328 / std::sqrt(std::max(re, 1e3)));
        const double fineness = b.shape.length / std::max(std::sqrt(b.shape.width * b.shape.height), 1e-9);
        const double formFactor = 1.0 + 60.0 / (fineness * fineness * fineness) + fineness / 400.0;
        const double base = 0.13 * b.frontalArea * b.shape.tailSize * b.shape.tailSize;
        const double crossflow = q * 1.2 * sa * std::abs(sa) * 0.85 * b.shape.length * b.shape.width;  // normal force [N]
        lift += b.count * crossflow * ca;
        drag += b.count * (q * (cf * formFactor * b.wettedArea + base) + crossflow * sa);
    }
    res.bodyDrag = drag;
    res.lift += lift;
    res.drag += drag;
    res.profileDrag += drag;
    const double qs = q * std::max(flow.referenceArea, 1e-12);
    res.cl = res.lift / qs;
    res.cd = res.drag / qs;
    res.cdp = res.profileDrag / qs;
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
