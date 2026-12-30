#include "app/Balance.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "app/Mass.h"

namespace aw {
namespace {

constexpr double kG = 9.80665;
constexpr double kMaxTilt = 15.0;  // a tail tilted more than this would stall [deg]

double rad(double deg) { return deg * 3.14159265358979323846 / 180.0; }

// The middle of a part's own mass.
glm::dvec3 partCentre(const Part& part) {
    constexpr int kSteps = 60;
    glm::dvec3 sum(0.0);
    double total = 0.0;
    if (part.bodyLike()) {
        const BodyParams b = part.bodyShape();
        for (int i = 0; i < kSteps; ++i) {
            const double t = (i + 0.5) / kSteps;
            const BodySection s = bodySection(b, t);
            sum += s.size * s.size * glm::dvec3(t * b.length, 0.0, s.centreZ);
            total += s.size * s.size;
        }
        glm::dvec3 centre = part.position + sum / std::max(total, 1e-12);
        if (part.mirror) centre.y = 0.0;
        return centre;
    }
    // A wing's weight sits about 40% back from its front edge.
    for (int i = 0; i < kSteps; ++i) {
        const SectionPose pose = sectionPose(part.wing, (i + 0.5) / kSteps, false, part.position);
        sum += pose.chord * pose.point(0.4, 0.0);
        total += pose.chord;
    }
    glm::dvec3 centre = sum / std::max(total, 1e-12);
    if (part.mirror) centre.y = 0.0;
    return centre;
}

// The lift and twist at a pitch between two measured ones.
struct AtPitch {
    double cl = 0.0, cm = 0.0;
};

}  // namespace

LoadSpace loadSpace(const Project& project) {
    if (const Part* body = project.firstBody()) return {body->position, body->body.length};
    return {project.main().position, project.main().wing.rootChord};
}

MassBalance massBalance(const Project& project) {
    MassBalance out;
    if (project.kind != DesignKind::Airframe || project.mass <= 0.0 || project.empty()) return out;
    // As heavy as the plane is, with the engines at their own weight.
    double shell = 0.0, engines = 0.0;
    for (const Part& part : project.parts) {
        const double bare = partMass(part, 0.0);
        engines += bare;
        shell += partMass(part, 1.0) - bare;
    }
    const double scale = shell > 0.0 ? std::max((project.mass - engines) / shell, 0.1) : 1.0;

    const LoadSpace space = loadSpace(project);
    const Part* carrier = project.firstBody() ? project.firstBody() : &project.main();
    const double at = std::clamp(project.loadAt, 0.0, 1.0);
    out.loadAt = space.front + glm::dvec3(at * space.length, 0.0, 0.0);
    if (carrier->isBody()) out.loadAt.z += bodySection(carrier->body, at).centreZ;
    if (carrier->mirror) out.loadAt.y = 0.0;

    glm::dvec3 sum(0.0);
    double total = 0.0, load = 0.0;
    for (const Part& part : project.parts) {
        double m = partMass(part, scale);
        if (&part == carrier) {
            load = kLoadShare * m;
            sum += load * out.loadAt;
            total += load;
            m -= load;
        }
        sum += m * partCentre(part);
        total += m;
    }
    if (total <= 0.0) return out;
    out.centre = sum / total;
    out.load = load * project.mass / total;
    out.ok = true;
    return out;
}

std::optional<double> tailTilt(const Project& project) {
    for (const Part& p : project.parts) {
        if (p.kind == PartKind::Tail) return p.wing.incidence;
    }
    return std::nullopt;
}

void setTailTilt(Project& project, double degrees) {
    const std::optional<double> now = tailTilt(project);
    if (!now) return;
    for (Part& p : project.parts) {
        if (p.kind == PartKind::Tail) p.wing.incidence += degrees - *now;
    }
}

TailEffect tailEffect(const Project& project, const aero::FlowConditions& flow) {
    TailEffect out;
    const std::optional<double> tilt = tailTilt(project);
    if (!tilt || project.kind != DesignKind::Airframe) return out;
    // Two degrees each way, at a gentle pitch.
    constexpr double kStep = 2.0;
    aero::AeroResult r[2];
    for (int i = 0; i < 2; ++i) {
        Project p = project;
        setTailTilt(p, *tilt + (i == 0 ? -kStep : kStep));
        AeroModel model;
        model.prepare(p);
        aero::FlowConditions f = flow;
        f.alphaDeg = 2.0;
        r[i] = model.solve(f);
        if (!r[i].ok) return out;
    }
    out.clPerDeg = (r[1].cl - r[0].cl) / (2.0 * kStep);
    out.cmPerDeg = (r[1].cm - r[0].cm) / (2.0 * kStep);
    out.ok = true;
    return out;
}

double momentAbout(const PolarPoint& p, const DragPolar& polar, const MassBalance& mass, double chord) {
    // The twist, measured about the balance point instead.
    const double a = rad(p.alpha);
    const double along = p.cd * std::cos(a) - p.cl * std::sin(a), up = p.cl * std::cos(a) + p.cd * std::sin(a);
    const glm::dvec3 d = polar.momentPoint - mass.centre;
    return (p.cm * polar.referenceChord + d.z * along - d.x * up) / chord;
}

Stability stability(const Project& project, const DragPolar& polar, double speed, double density) {
    Stability out;
    if (!polar.ok || polar.points.size() < 4 || polar.referenceArea <= 0.0 || density <= 0.0) return out;
    out.mass = massBalance(project);
    if (!out.mass.ok) return out;
    double area = 0.0;
    for (const Part& p : project.parts) {
        if (p.kind != PartKind::Wing) continue;
        const WingGeometry g = wingGeometry(p.wing);
        const double s = (p.mirror ? 1.0 : 0.5) * g.area;
        out.chord += s * g.meanAeroChord;
        area += s;
    }
    out.chord = area > 0.0 ? out.chord / area : polar.referenceChord;
    if (out.chord <= 0.0) return out;

    // The straight part of the curve, before the stall.
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    std::vector<AtPitch> curve;
    for (const PolarPoint& p : polar.points) {
        curve.push_back({p.cl, momentAbout(p, polar, out.mass, out.chord)});
        if (p.alpha < -4.5 || p.cl > 0.75 * polar.clMax) continue;
        const double cl = curve.back().cl, cm = curve.back().cm;
        n += 1.0;
        sx += cl;
        sy += cm;
        sxx += cl * cl;
        sxy += cl * cm;
    }
    const double d = n * sxx - sx * sx;
    if (n < 3 || std::abs(d) < 1e-12) return out;
    out.margin = -(n * sxy - sx * sy) / d;
    out.neutralX = out.mass.centre.x + out.margin * out.chord;
    out.ok = true;

    // The pitch where a value crosses zero, between two measured ones.
    const auto crossing = [&](const auto& value) -> std::optional<std::pair<double, AtPitch>> {
        for (std::size_t i = 0; i + 1 < curve.size(); ++i) {
            const double a = value(curve[i]), b = value(curve[i + 1]);
            if ((a > 0.0) == (b > 0.0) || a == b) continue;
            const double t = a / (a - b);
            const AtPitch at{curve[i].cl + t * (curve[i + 1].cl - curve[i].cl), curve[i].cm + t * (curve[i + 1].cm - curve[i].cm)};
            return std::pair{polar.points[i].alpha + t * (polar.points[i + 1].alpha - polar.points[i].alpha), at};
        }
        return std::nullopt;
    };

    const double pressureArea = 0.5 * density * polar.referenceArea;
    if (out.margin > 0.0) {  // an unstable plane never settles
        if (const auto t = crossing([](const AtPitch& c) { return c.cm; })) {
            if (t->second.cl > 0.02 && t->second.cl < 0.98 * polar.clMax) {
                out.trimPitch = t->first;
                out.trimSpeed = std::sqrt(project.mass * kG / (pressureArea * t->second.cl));
            }
        }
    }
    // To fly level, the lift has to hold the weight and the tail has to stop the nose from
    // turning. Tilting the tail changes both, so they are solved together.
    const std::optional<double> tilt = tailTilt(project);
    if (!tilt || !polar.tail.ok || speed <= 0.0) return out;
    const double needed = project.mass * kG / (pressureArea * speed * speed);
    const glm::dvec3 arm = polar.momentPoint - out.mass.centre;
    const double cmTail = (polar.tail.cmPerDeg * polar.referenceChord - arm.x * polar.tail.clPerDeg) / out.chord;
    if (needed > polar.clMax || std::abs(cmTail) < 1e-6) return out;
    const auto level = crossing([&](const AtPitch& c) { return c.cl - c.cm / cmTail * polar.tail.clPerDeg - needed; });
    if (!level) return out;
    const double change = -level->second.cm / cmTail;
    if (std::abs(*tilt + change) > kMaxTilt) return out;
    out.levelPitch = level->first;
    out.tailTilt = *tilt + change;
    return out;
}

}  // namespace aw
