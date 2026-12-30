#include "app/Project.h"

#include "app/Mass.h"

#include <algorithm>
#include <cmath>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace aw {

const char* partKindName(PartKind kind) {
    switch (kind) {
        case PartKind::Tail: return "Tail";
        case PartKind::Fin: return "Fin";
        case PartKind::Body: return "Body";
        case PartKind::Engine: return "Engine";
        default: return "Wing";
    }
}

Part makePart(PartKind kind, const Part& mainWing) {
    Part p;
    p.kind = kind;
    const double c = mainWing.wing.rootChord;
    const double b = mainWing.wing.span;
    switch (kind) {
        case PartKind::Wing:
            p = mainWing;
            p.name = "Wing";
            p.position.z += 0.6 * c;  // a second wing above, like a biplane
            break;
        case PartKind::Tail:
            p.name = "Tail";
            p.airfoil = {0.0, 0.0, 0.09, true};  // NACA 0009
            p.wing.span = 0.35 * b;
            p.wing.rootChord = 0.55 * c;
            p.wing.tipChord = 0.40 * c;
            p.wing.sweep = 10.0;
            p.wing.dihedral = 0.0;
            p.wing.twist = 0.0;
            p.wing.incidence = -2.0;
            p.wing.spanStations = 16;
            p.position = mainWing.position + glm::dvec3(2.6 * c, 0.0, 0.0);
            break;
        case PartKind::Fin:
            p.name = "Fin";
            p.mirror = false;
            p.airfoil = {0.0, 0.0, 0.09, true};
            p.wing.span = 0.36 * b;  // half of it is the fin's height
            p.wing.rootChord = 0.6 * c;
            p.wing.tipChord = 0.35 * c;
            p.wing.sweep = 30.0;
            p.wing.dihedral = 90.0;
            p.wing.twist = 0.0;
            p.wing.incidence = 0.0;
            p.wing.spanStations = 12;
            p.position = mainWing.position + glm::dvec3(2.55 * c, 0.0, 0.0);
            break;
        case PartKind::Body:
            // A plain body as long as the wing is wide, its nose ahead of the wing.
            p.name = "Body";
            p.mirror = false;
            p.body.length = 0.8 * b;
            p.body.width = 0.09 * b;
            p.body.height = 0.11 * b;
            p.position = mainWing.position + glm::dvec3(-0.30 * p.body.length, 0.0, 0.0);
            break;
        case PartKind::Engine:
            // A propeller in front of the wing's root, sized to the wing.
            p.name = "Engine";
            p.mirror = false;
            p.engine.type = EngineType::Propeller;
            p.engine.propDiameter = 0.15 * b;
            p.engine.length = 0.12 * b;
            p.engine.diameter = 0.05 * b;
            p.engine.power = 100000.0 * std::pow(b / 11.0, 2.0);  // about 100 kW for a light plane with an 11 m wing
            p.position = mainWing.position + glm::dvec3(-0.6 * c - p.engine.length, 0.0, 0.0);
            break;
    }
    return p;
}

Project presetSampleWing() { return Project{}; }

Project presetGlider() {
    Project p;
    p.name = "Glider";
    Part& w = p.parts.front();
    w.wing.span = 1.8;
    w.wing.rootChord = 0.22;
    w.wing.tipChord = 0.12;
    w.wing.sweep = 2.0;
    w.wing.dihedral = 4.0;
    w.wing.twist = -2.0;
    w.wing.incidence = 2.0;
    w.airfoil = {0.03, 0.4, 0.10, true};  // NACA 3410
    const Part wing = w;  // a copy: adding parts can move the list, and w with it
    p.parts.push_back(makePart(PartKind::Tail, wing));
    p.parts.push_back(makePart(PartKind::Fin, wing));
    p.conditions.airspeed = 12.0;
    p.conditions.angleOfAttack = 2.0;
    return p;
}

Project presetFlyingWing() {
    // A flying wing with a straight front edge and a zig-zag back edge. It is made of three
    // pieces: middle, inner and outer.
    Project p;
    p.name = "Flying wing";
    p.parts.clear();
    const double sweep = 33.0;
    const double t = std::tan(sweep * 3.14159265358979323846 / 180.0);
    struct Panel { const char* name; double length, rootChord, tipChord; Naca4Params airfoil; double twist; int stations; };
    const Panel panels[] = {
        {"Centre body", 0.16, 0.78, 0.50, {0.01, 0.3, 0.16, true}, -0.5, 8},
        {"Inner wing", 0.22, 0.50, 0.30, {0.015, 0.3, 0.12, true}, -1.0, 10},
        {"Outer wing", 0.52, 0.30, 0.07, {0.01, 0.3, 0.10, true}, -3.0, 18},
    };
    const double dihedral = 1.5, kDeg = 3.14159265358979323846 / 180.0;
    glm::dvec3 root(0.0);
    double incidence = 0.0;
    for (const Panel& pn : panels) {
        Part part;
        part.name = pn.name;
        part.kind = PartKind::Wing;
        part.airfoil = pn.airfoil;
        part.wing.span = 2.0 * pn.length;
        part.wing.rootChord = pn.rootChord;
        part.wing.tipChord = pn.tipChord;
        part.wing.sweep = sweep;
        part.wing.dihedral = dihedral;
        part.wing.incidence = incidence;  // carries on the twist of the panel inside it
        part.wing.twist = pn.twist;
        part.wing.spanStations = pn.stations;
        part.position = root;
        p.parts.push_back(part);
        root += glm::dvec3(pn.length * t, pn.length * std::cos(dihedral * kDeg), pn.length * std::sin(dihedral * kDeg));
        incidence += pn.twist;
    }
    p.conditions.airspeed = 15.0;
    p.conditions.angleOfAttack = 4.0;
    return p;
}

glm::dvec3 pointOnBody(const Part& body, double alongShare, double heightShare) {
    const BodySection s = bodySection(body.body, alongShare);
    return body.position + glm::dvec3(alongShare * body.body.length, 0.0, s.centreZ + heightShare * 0.5 * body.body.height * s.size);
}

// Where an engine hangs under a wing: `share` of the way to the tip, mostly in front of the wing,
// with its top just below it.
glm::dvec3 underWing(const glm::dvec3& root, double halfSpan, double sweepDeg, double dihedralDeg, double share, double length, double diameter) {
    const double y = share * halfSpan;
    return root + glm::dvec3(y * std::tan(glm::radians(sweepDeg)) - 0.6 * length, y, y * std::tan(glm::radians(dihedralDeg)) - 0.75 * diameter);
}

glm::dvec3 jetSpot(const Part& wing, const Part& engine, double share) {
    const double L = engine.engine.length, d = engine.engine.diameter, half = wing.halfSpan();
    if (half <= 1e-9 || L <= 0.0 || d <= 0.0) return wing.position;
    const auto poseAt = [&](double s) { return sectionPose(wing.wing, std::clamp(s, 0.0, 1.0), false, wing.position); };
    const SectionPose here = poseAt(share);
    // The back of the engine goes under the front of the wing, but not past the thick part.
    const double front = here.leadingEdge.x + std::min(0.4 * L, 0.6 * here.chord) - L;
    // As high as it can go under the wing.
    const BodyParams casing = nacelleShape(engine.engine);
    double top = 1e300;
    for (int j = -3; j <= 3; ++j) {
        const double side = 0.1 * j * d;  // the middle 60% of its width
        const double s = share + side / half;
        if (s < 0.0 || s > 1.0) continue;
        const SectionPose pose = poseAt(s);
        for (int i = 0; i <= 40; ++i) {
            const double x = i / 40.0;
            const double under = naca4Camber(wing.airfoil, x) - naca4Thickness(wing.airfoil, x);
            const glm::dvec3 p = pose.leadingEdge + pose.chord * (x * pose.chordDir + under * pose.upDir);
            const double along = (p.x - front) / L;
            if (along < 0.0 || along > 1.0) continue;
            const BodySection section = bodySection(casing, along);
            const double r = 0.5 * d * section.size;
            if (r <= std::abs(side)) continue;
            top = std::min(top, p.z - section.centreZ - std::sqrt(r * r - side * side));
        }
    }
    if (top > 1e299) top = here.leadingEdge.z - 0.5 * d;
    // Push it into the wing a little, so it looks fixed to it, but never through the top.
    const double sink = std::min(0.06 * d, 0.35 * wing.airfoil.thickness * here.chord);
    return {front, wing.position.y + share * half, top + sink};
}

double jetShare(const Project& project, const Part& wing, const Part& engine, double beyond) {
    const double half = wing.halfSpan(), d = engine.engine.diameter;
    if (half <= 1e-9) return -1.0;
    // On a wing that gets narrower, the lift sits further in. Jets hang a little inside that:
    // about a third of the way out on an airliner.
    const double taper = std::clamp(wing.wing.tipChord / std::max(wing.wing.rootChord, 1e-9), 0.0, 1.0);
    double share = 0.8 * (1.0 + 2.0 * taper) / (3.0 * (1.0 + taper));
    // A heavy engine bends the wing more and turns the plane more if it fails, so it goes further
    // in.
    if (project.mass > 0.0) {
        const double part = engineMass(engine.engine) / (0.5 * project.mass);
        share *= std::clamp(1.0 - (part - 0.06), 0.8, 1.05);
    }
    if (beyond > 0.0) share = std::max(share, beyond + std::max(0.26, 1.6 * d / half));
    // Keep it away from the body, if the wing is long enough.
    double hull = 0.0;
    if (const Part* body = project.firstBody()) hull = std::max(0.0, body->position.y + 0.5 * body->body.width - wing.position.y);
    const double least = (hull + 0.6 * d) / half, clear = (hull + 1.1 * d) / half;
    const double most = std::max(0.0, 1.0 - 0.5 * d / half);  // all of it under the wing
    if (least > most) return -1.0;
    return std::clamp(share, std::min(clear, most), most);
}

glm::dvec2 placeOnBody(const Part& body, const glm::dvec3& point) {
    const double L = std::max(body.body.length, 1e-6);
    const double along = std::clamp((point.x - body.position.x) / L, 0.0, 1.0);
    const BodySection s = bodySection(body.body, along);
    const double half = std::max(0.5 * body.body.height * s.size, 1e-6);
    return {along, (point.z - body.position.z - s.centreZ) / half};
}

Part scaledToSpan(const Part& wing, double span) {
    Part w = wing;
    if (wing.wing.span <= 0.0 || span <= 0.0) return w;
    const double k = span / wing.wing.span;
    w.wing.span = span;
    w.wing.rootChord *= k;
    w.wing.tipChord *= k;
    return w;
}

void useAsMainWing(Project& project, Part wing, bool resize) {
    wing.kind = PartKind::Wing;
    wing.mountedOn = -1;
    syncMounts(project);  // hang the engines from the old wing first, so they move onto the new one
    for (Part& old : project.parts) {
        if (old.kind != PartKind::Wing) continue;
        if (resize) wing = scaledToSpan(wing, old.wing.span);
        wing.position = old.position;
        wing.mirror = old.mirror;
        old = wing;  // same place in the list, so its engines stay hung from it
        fitJetsToWing(project, static_cast<int>(&old - project.parts.data()));
        syncMounts(project);
        return;
    }
    if (resize && project.firstBody()) wing = scaledToSpan(wing, makeWingFor(project).wing.span);
    wing.position = project.firstBody() ? makeWingFor(project).position : glm::dvec3(0.0);
    project.parts.push_back(wing);
    fitJetsToWing(project, static_cast<int>(project.parts.size()) - 1);
    syncMounts(project);
}

void fitJetsToWing(Project& project, int wingIndex) {
    if (wingIndex < 0 || wingIndex >= static_cast<int>(project.parts.size())) return;
    updateMass(project);  // with this wing on
    const Part wing = project.parts[static_cast<std::size_t>(wingIndex)];
    const Part* body = project.firstBody();
    // Engines on this wing, or beside the body with no wing to hold them.
    std::vector<Part*> jets;
    for (Part& q : project.parts) {
        if (!q.isEngine() || q.engine.type != EngineType::Jet) continue;
        const bool hung = q.mountedOn == wingIndex;
        const bool onOther = !hung && q.mountedOn >= 0 && q.mountedOn < static_cast<int>(project.parts.size()) &&
                             project.parts[static_cast<std::size_t>(q.mountedOn)].kind == PartKind::Wing;
        const double gap = body ? std::abs(q.position.y - body->position.y) - 0.5 * (body->body.width + q.engine.diameter) : q.position.y;
        if (hung || (!onOther && gap > 0.5 * q.engine.diameter)) jets.push_back(&q);
    }
    std::sort(jets.begin(), jets.end(), [](const Part* a, const Part* b) { return a->position.y < b->position.y; });
    double beyond = 0.0;
    for (Part* jet : jets) {
        const double share = jetShare(project, wing, *jet, beyond);
        if (share < 0.0) continue;  // the wing is too short: leave it where it is
        jet->mountedOn = wingIndex;
        jet->mountShare = beyond = share;
        jet->mountOffset = glm::dvec3(0.0);
        jet->position = jet->placedAt = jetSpot(wing, *jet, share);
    }
}

namespace {

// Where an engine would sit under the wing, `share` of the way out.
glm::dvec3 engineSpot(const Part& wing, const Part& engine, double share) {
    if (engine.engine.type == EngineType::Jet) return jetSpot(wing, engine, share);
    return underWing(wing.position, wing.halfSpan(), wing.wing.sweep, wing.wing.dihedral, share, engine.engine.length, engine.engine.diameter);
}

// Finds the wing this engine hangs under, if any.
bool hangFromNearestWing(const Project& project, Part& engine) {
    engine.mountedOn = -1;
    double best = 1e300;
    for (std::size_t j = 0; j < project.parts.size(); ++j) {
        const Part& w = project.parts[j];
        if (w.kind != PartKind::Wing || w.halfSpan() <= 1e-9) continue;
        const double share = (engine.position.y - w.position.y) / w.halfSpan();
        // How far out. An engine in the middle belongs to the body, like a propeller on the nose.
        if (share < 0.04 || share > 1.02) continue;
        const double sh = std::clamp(share, 0.0, 1.0);
        const glm::dvec3 offset = engine.position - engineSpot(w, engine, sh);
        const double chord = w.wing.rootChord + sh * (w.wing.tipChord - w.wing.rootChord);
        // Close enough to be hanging from it.
        if (std::abs(offset.x) > 0.6 * chord + 0.4 * engine.engine.length) continue;
        if (std::abs(offset.z) > std::max(1.2 * engine.engine.diameter, 0.35 * chord)) continue;
        const double d = glm::length(offset);
        if (d < best) {
            best = d;
            engine.mountedOn = static_cast<int>(j);
            engine.mountShare = sh;
            engine.mountOffset = offset;
            engine.mountOffset.y = 0.0;
        }
    }
    return engine.mountedOn >= 0;
}

// Finds the body this part sits on, if any.
void fixToBody(const Project& project, Part& part) {
    part.mountedOn = -1;
    for (std::size_t j = 0; j < project.parts.size(); ++j) {
        const Part& b = project.parts[j];
        if (!b.isBody() || b.body.length <= 1e-9) continue;
        const double L = b.body.length;
        const double along = (part.position.x - b.position.x) / L;
        if (along < -0.08 || along > 1.08) continue;
        const BodySection s = bodySection(b.body, std::clamp(along, 0.0, 1.0));
        const double half = std::max(0.5 * b.body.height * s.size, 0.02 * L);
        const double height = (part.position.z - b.position.z - s.centreZ) / half;
        const double side = part.position.y - b.position.y;
        if (std::abs(height) > 2.5 || std::abs(side) > 1.5 * b.body.width + 0.1 * L) continue;
        part.mountedOn = static_cast<int>(j);
        part.mountShare = along;
        part.mountOffset = glm::dvec3(0.0, side, height);
        return;
    }
}

glm::dvec3 spotOnBody(const Part& body, const Part& part) {
    const double along = part.mountShare;
    const BodySection s = bodySection(body.body, std::clamp(along, 0.0, 1.0));
    const double half = std::max(0.5 * body.body.height * s.size, 0.02 * body.body.length);
    return body.position + glm::dvec3(along * body.body.length, part.mountOffset.y, s.centreZ + part.mountOffset.z * half);
}

}  // namespace

bool syncMounts(Project& project) {
    const int n = static_cast<int>(project.parts.size());
    const auto kindOf = [&](int i) { return i >= 0 && i < n ? project.parts[static_cast<std::size_t>(i)].kind : PartKind::Body; };
    const auto validParent = [&](const Part& q) {
        if (q.mountedOn < 0 || q.mountedOn >= n || &project.parts[static_cast<std::size_t>(q.mountedOn)] == &q) return false;
        const PartKind k = kindOf(q.mountedOn);
        return k == PartKind::Body || (q.isEngine() && k == PartKind::Wing);
    };
    // Fix the parts again that are new or were moved by hand.
    for (Part& q : project.parts) {
        if (q.isBody()) continue;
        if (validParent(q) && glm::length(q.position - q.placedAt) <= 1e-9) continue;
        if (q.isEngine() && hangFromNearestWing(project, q)) continue;
        fixToBody(project, q);
    }
    // Put every part back in its place: first the ones on bodies, then the engines on wings, so
    // they follow a wing that has just moved.
    bool moved = false;
    for (int pass = 0; pass < 2; ++pass) {
        for (Part& q : project.parts) {
            if (q.isBody()) continue;
            const bool onWing = q.mountedOn >= 0 && kindOf(q.mountedOn) == PartKind::Wing;
            if ((pass == 0) == onWing) continue;
            if (q.mountedOn >= 0) {
                const Part& parent = project.parts[static_cast<std::size_t>(q.mountedOn)];
                const glm::dvec3 at = onWing ? engineSpot(parent, q, q.mountShare) + q.mountOffset : spotOnBody(parent, q);
                if (glm::length(at - q.position) > 1e-9) moved = true;
                q.position = at;
            }
            q.placedAt = q.position;
        }
    }
    return moved;
}

int pasteParts(Project& project, const std::vector<Part>& from) {
    std::vector<Part> added;
    std::vector<int> place(from.size(), -1);  // where each one ends up in the design
    for (std::size_t i = 0; i < from.size(); ++i) {
        if (project.kind != DesignKind::Airframe && from[i].kind != PartKind::Wing) continue;
        place[i] = static_cast<int>(project.parts.size() + added.size());
        added.push_back(from[i]);
    }
    if (added.empty() || project.parts.size() + added.size() > kMaxParts) return 0;
    const auto taken = [&](const Part& p) {
        return std::any_of(project.parts.begin(), project.parts.end(),
                           [&](const Part& q) { return q.kind == p.kind && glm::length(q.position - p.position) < 1e-6; });
    };
    // Keep out of the way of the parts that are there already. The copies all move together.
    glm::dvec3 step(0.0);
    if (added.size() == 1) {
        const Part& p = added.front();
        if (p.bodyLike()) step.y = 1.5 * std::max(p.bodyShape().width, p.isEngine() ? p.engine.propDiameter : 0.0);
        else step.x = 1.2 * p.wing.rootChord;
    } else {
        for (const Part& p : added) step.x = std::max(step.x, 1.2 * (p.bodyLike() ? p.bodyShape().length : p.wing.rootChord));
    }
    step.x = step.y > 0.0 ? 0.0 : std::max(step.x, 1e-3);
    glm::dvec3 shift(0.0);
    if (project.empty() && project.kind == DesignKind::Airfoil) shift = -added.front().position;  // a wing on its own starts at the middle
    for (Part& p : added) p.position += shift;
    // Stop after a sensible number of tries.
    for (std::size_t tries = 0; tries < kMaxParts * kMaxParts && std::any_of(added.begin(), added.end(), taken); ++tries) {
        for (Part& p : added) p.position += step;
    }
    for (Part& p : added) {
        // A whole design keeps its own parts together. A single part is fixed to whatever it now
        // sits on.
        const bool together = from.size() > 1 && p.mountedOn >= 0 && p.mountedOn < static_cast<int>(from.size());
        p.mountedOn = together ? place[static_cast<std::size_t>(p.mountedOn)] : -1;
        p.placedAt = p.position;
        if (std::any_of(project.parts.begin(), project.parts.end(), [&](const Part& q) { return q.name == p.name; })) p.name += " copy";
    }
    project.parts.insert(project.parts.end(), added.begin(), added.end());
    return static_cast<int>(added.size());
}

double nudgeStep(const ProjectResults& results) {
    const glm::dvec3 size = designSize(results);
    const double raw = std::max({size.x, size.y, size.z, 0.02}) / 200.0;
    const double unit = std::pow(10.0, std::floor(std::log10(raw)));
    return raw / unit < 1.5 ? unit : raw / unit < 3.5 ? 2.0 * unit : raw / unit < 7.5 ? 5.0 * unit : 10.0 * unit;
}

void nudgePart(Part& part, const glm::dvec3& by) {
    part.position += by;
    if (part.mirror) part.position.y = std::max(0.0, part.position.y);
}

Part makeWingFor(const Project& project) {
    for (const Part& p : project.parts) {
        if (p.kind == PartKind::Wing) return makePart(PartKind::Wing, p);
    }
    Part w;
    w.name = "Wing";
    w.kind = PartKind::Wing;
    const Part* body = project.firstBody();
    if (!body) return w;
    const BodyParams& b = body->body;
    const double span = b.wingSpan > 0.0 ? b.wingSpan : 1.1 * b.length;
    const double taper = b.wingSweep > 15.0 ? 0.30 : 0.60;
    const double meanChord = span / b.wingAspect;
    w.wing.span = span;
    w.wing.rootChord = 2.0 * meanChord / (1.0 + taper);
    w.wing.tipChord = taper * w.wing.rootChord;
    w.wing.sweep = b.wingSweep;
    w.wing.dihedral = b.wingHeight > 0.5 ? 1.5 : b.wingHeight < -0.3 ? 5.0 : 3.0;
    w.wing.twist = -2.0;
    w.wing.incidence = 2.0;
    w.position = pointOnBody(*body, b.wingAt, b.wingHeight);
    return w;
}

namespace {

// One wing, mirrored, with the given shape.
Project wingOnly(const char* name, double span, double root, double tip, double sweep, double dihedral, double twist, Naca4Params af,
                 double speed) {
    Project p;
    p.name = name;
    Part& w = p.parts.front();
    w.wing.span = span;
    w.wing.rootChord = root;
    w.wing.tipChord = tip;
    w.wing.sweep = sweep;
    w.wing.dihedral = dihedral;
    w.wing.twist = twist;
    w.airfoil = af;
    p.conditions.airspeed = speed;
    return p;
}

Project airframe(Project p) {
    p.kind = DesignKind::Airframe;
    return p;
}

struct Tails {
    double tailSpan, tailRoot, tailTip, tailSweep;  // horizontal tail [m, deg]
    double finHeight, finRoot, finTip, finSweep;    // vertical fin
    bool tTail = false;                             // tail on top of the fin
    bool vTail = false;                             // two slanted tails instead (fin numbers unused)
};

// A body with its tails and no wing: the start of an airframe.
Project bodyDesign(const char* name, BodyParams b, const Tails& t, double speed) {
    clampBody(b);
    Project p;
    p.name = name;
    p.kind = DesignKind::Airframe;
    p.parts.clear();
    Part body;
    body.name = "Body";
    body.kind = PartKind::Body;
    body.mirror = false;
    body.body = b;
    p.parts.push_back(body);
    const auto fit = [](Part& part, const char* partName, PartKind kind, double span, double root, double tip, double sweep, double dihedral) {
        part.name = partName;
        part.kind = kind;
        part.airfoil = {0.0, 0.0, 0.10, true};  // NACA 0010
        part.wing.span = span;
        part.wing.rootChord = root;
        part.wing.tipChord = tip;
        part.wing.sweep = sweep;
        part.wing.dihedral = dihedral;
        part.wing.twist = 0.0;
        part.wing.incidence = 0.0;
        part.wing.spanStations = 12;
    };
    if (t.vTail) {
        Part v;
        fit(v, "V-tail", PartKind::Tail, t.tailSpan, t.tailRoot, t.tailTip, t.tailSweep, 35.0);
        const double along = 1.0 - 1.08 * t.tailRoot / b.length;
        v.position = pointOnBody(body, along, 0.6);
        p.parts.push_back(v);
    } else {
        Part fin;
        fit(fin, "Fin", PartKind::Fin, 2.0 * t.finHeight, t.finRoot, t.finTip, t.finSweep, 90.0);
        fin.mirror = false;
        const double finAlong = 1.0 - 1.04 * t.finRoot / b.length;
        fin.position = pointOnBody(body, finAlong, 0.85);
        p.parts.push_back(fin);
        Part tail;
        fit(tail, "Tail", PartKind::Tail, t.tailSpan, t.tailRoot, t.tailTip, t.tailSweep, t.tTail ? 0.0 : 4.0);
        if (t.tTail) {  // on the fin's tip, at its leading edge
            tail.position = fin.position + glm::dvec3(t.finHeight * std::tan(glm::radians(t.finSweep)) + 0.05 * t.finTip, 0.0, 0.97 * t.finHeight);
        } else {
            tail.position = pointOnBody(body, 1.0 - 1.08 * t.tailRoot / b.length, 0.0);
        }
        p.parts.push_back(tail);
    }
    p.conditions.airspeed = speed;
    p.conditions.angleOfAttack = 2.0;
    return p;
}

// Engines for the ready-made bodies. They go where the wing will be, even though the user adds the
// wing later.
Part engineAt(const char* name, EngineType type, double length, double diameter, glm::dvec3 position, bool mirror) {
    Part e;
    e.name = name;
    e.kind = PartKind::Engine;
    e.mirror = mirror;
    e.engine.type = type;
    e.engine.length = length;
    e.engine.diameter = diameter;
    e.position = position;
    return e;
}

Project withNoseProp(Project p, double power, double propDiameter, double mass) {
    const Part& body = *p.firstBody();
    const double d = 0.8 * std::min(body.body.width, body.body.height);
    Part e = engineAt("Engine", EngineType::Propeller, 2.0 * d, d, body.position - glm::dvec3(0.04 * 2.0 * d, 0.0, 0.0), false);
    e.engine.power = power;
    e.engine.propDiameter = propDiameter;
    p.parts.push_back(e);
    p.mass = mass;
    return p;
}

Project withWingJets(Project p, double thrustEach, double length, double diameter, double mass) {
    p.mass = mass;
    Part e = engineAt("Jets", EngineType::Jet, length, diameter, glm::dvec3(0.0), true);
    e.engine.thrust = thrustEach;
    const Part wing = makeWingFor(p);  // where the body's own wing will hold them
    e.position = jetSpot(wing, e, jetShare(p, wing, e));
    p.parts.push_back(e);
    return p;
}

Project withRearJets(Project p, double thrustEach, double length, double diameter, double mass) {
    const Part& body = *p.firstBody();
    const BodyParams& b = body.body;
    const glm::dvec3 at = pointOnBody(body, 0.68, 0.45) + glm::dvec3(0.0, 0.5 * b.width + 0.6 * diameter, 0.0);
    Part e = engineAt("Jets", EngineType::Jet, length, diameter, at, true);
    e.engine.thrust = thrustEach;
    p.parts.push_back(e);
    p.mass = mass;
    return p;
}

Project withWingProps(Project p, double power, double propDiameter, double length, double diameter, std::initializer_list<double> shares,
                      double mass) {
    const Part body = *p.firstBody();  // a copy: adding engines can move the list
    const BodyParams& b = body.body;
    const double span = b.wingSpan > 0.0 ? b.wingSpan : 1.1 * b.length;
    const glm::dvec3 root = pointOnBody(body, b.wingAt, b.wingHeight);
    int n = 0;
    for (double share : shares) {
        const double dihedral = b.wingHeight > 0.5 ? 1.5 : b.wingHeight < -0.3 ? 5.0 : 3.0;
        Part e = engineAt(++n == 1 ? "Inner engines" : "Outer engines", EngineType::Propeller, length, diameter,
                          underWing(root, 0.5 * span, b.wingSweep, dihedral, share, length, diameter) + glm::dvec3(0.0, 0.0, 0.35 * diameter), true);
        e.engine.power = power;
        e.engine.propDiameter = propDiameter;
        p.parts.push_back(e);
    }
    p.mass = mass;
    return p;
}

Project withPusherProp(Project p, double power, double propDiameter, double mass) {
    const Part& body = *p.firstBody();
    const BodySection end = bodySection(body.body, 1.0);
    const double d = std::max(0.5 * body.body.height * end.size * 2.0, 0.3 * body.body.height);
    Part e = engineAt("Engine", EngineType::Propeller, 1.5 * d, d, body.position + glm::dvec3(body.body.length + 0.05 * d, 0.0, end.centreZ), false);
    e.engine.power = power;
    e.engine.propDiameter = propDiameter;
    p.parts.push_back(e);
    p.mass = mass;
    return p;
}

// A jet inside the back of the body.
Project withTailJet(Project p, double thrust, double mass) {
    const Part& body = *p.firstBody();
    const BodySection end = bodySection(body.body, 1.0);
    const double d = std::max(body.body.height * end.size, 0.35 * body.body.height);
    Part e = engineAt("Jet", EngineType::Jet, 1.6 * d, d, body.position + glm::dvec3(body.body.length - 1.2 * d, 0.0, end.centreZ), false);
    e.engine.thrust = thrust;
    p.parts.push_back(e);
    p.mass = mass;
    return p;
}

// A shorter way to write a body's shape.
BodyParams shape(double length, double width, double height, double nose, double tail, double tailSize, double tailUp, double wingAt,
                 double wingHeight, double wingSpan, double wingSweep, double wingAspect) {
    BodyParams b;
    b.length = length;
    b.width = width;
    b.height = height;
    b.nose = nose;
    b.tail = tail;
    b.tailSize = tailSize;
    b.tailUp = tailUp;
    b.wingAt = wingAt;
    b.wingHeight = wingHeight;
    b.wingSpan = wingSpan;
    b.wingSweep = wingSweep;
    b.wingAspect = wingAspect;
    return b;
}

}  // namespace

const std::vector<DesignTemplate>& designTemplates() {
    static const std::vector<DesignTemplate> kTemplates = {
        {"Tapered wing", "A basic wing, narrower at the tips.", DesignKind::Airfoil, &presetSampleWing},
        {"Rectangular wing", "A straight wing, same width all along.", DesignKind::Airfoil,
         [] { return wingOnly("Rectangular wing", 1.2, 0.20, 0.20, 0.0, 2.0, 0.0, {0.04, 0.4, 0.12, true}, 15.0); }},
        {"Glider wing", "A long, thin wing.", DesignKind::Airfoil,
         [] { return wingOnly("Glider wing", 2.4, 0.20, 0.09, 1.0, 4.0, -2.0, {0.03, 0.4, 0.10, true}, 12.0); }},
        {"Swept wing", "A swept-back jet wing.", DesignKind::Airfoil,
         [] { return wingOnly("Swept wing", 1.0, 0.30, 0.12, 30.0, 0.0, -3.0, {0.01, 0.4, 0.10, true}, 30.0); }},
        {"Delta wing", "A triangle wing.", DesignKind::Airfoil,
         [] { return wingOnly("Delta wing", 0.8, 0.70, 0.04, 55.0, 0.0, 0.0, {0.0, 0.0, 0.08, true}, 25.0); }},
        {"Stubby wing", "A short, wide wing.", DesignKind::Airfoil,
         [] { return wingOnly("Stubby wing", 0.7, 0.28, 0.20, 0.0, 0.0, 0.0, {0.02, 0.4, 0.15, true}, 18.0); }},
        // Airframes: bodies with their tails, ready for wings (real sizes).
        {"Airliner", "A 37 m passenger jet.", DesignKind::Airframe,
         [] {
             return withWingJets(bodyDesign("Airliner", shape(37.0, 3.9, 4.1, 0.10, 0.28, 0.08, 0.8, 0.34, -0.7, 34.0, 25.0, 9.5),
                               {14.0, 4.5, 1.6, 32.0, 7.5, 6.0, 2.0, 38.0}, 80.0), 120000.0, 4.5, 2.0, 65000.0);
         }, 0.50, StrengthClass::Airliner},
        {"Wide-body airliner", "A 63 m long-haul jet.", DesignKind::Airframe,
         [] {
             return withWingJets(bodyDesign("Wide-body airliner", shape(63.0, 6.2, 6.6, 0.09, 0.25, 0.07, 0.8, 0.33, -0.7, 61.0, 30.0, 9.0),
                               {21.0, 6.5, 2.2, 33.0, 10.0, 9.0, 3.0, 40.0}, 85.0), 340000.0, 6.5, 3.4, 230000.0);
         }, 0.49, StrengthClass::Airliner},
        {"Regional jet", "A small passenger jet with a T-tail.", DesignKind::Airframe,
         [] {
             Tails t{8.0, 2.4, 1.3, 28.0, 4.5, 4.2, 2.4, 40.0};
             t.tTail = true;
             return withRearJets(bodyDesign("Regional jet", shape(26.0, 2.7, 2.9, 0.10, 0.30, 0.10, 0.8, 0.36, -0.7, 24.0, 22.0, 8.5), t, 80.0), 60000.0, 3.5, 1.4, 36000.0);
         }, 0.44, StrengthClass::Airliner},
        {"Business jet", "A small private jet.", DesignKind::Airframe,
         [] {
             Tails t{6.5, 1.8, 0.9, 30.0, 3.0, 3.0, 1.4, 45.0};
             t.tTail = true;
             return withRearJets(bodyDesign("Business jet", shape(15.0, 1.9, 2.0, 0.16, 0.35, 0.10, 0.7, 0.40, -0.8, 14.0, 25.0, 7.5), t, 70.0), 20000.0, 2.6, 0.9, 11000.0);
         }, 0.57, StrengthClass::Airliner},
        {"Cargo plane", "A wide freight plane with a T-tail.", DesignKind::Airframe,
         [] {
             Tails t{16.0, 4.0, 2.0, 15.0, 7.0, 6.0, 3.0, 30.0};
             t.tTail = true;
             return withWingProps(bodyDesign("Cargo plane", shape(30.0, 4.2, 4.6, 0.12, 0.30, 0.18, 1.0, 0.36, 0.9, 40.0, 5.0, 10.0), t, 70.0), 3.4e6, 4.1, 4.0, 1.1, {0.20, 0.38}, 70000.0);
         }, 0.47, StrengthClass::Airliner},
        {"Light plane, high wing", "A four-seat plane. Its wing goes on top.", DesignKind::Airframe,
         [] {
             return withNoseProp(bodyDesign("Light plane, high wing", shape(8.3, 1.1, 1.35, 0.14, 0.50, 0.12, 0.7, 0.30, 1.0, 11.0, 0.0, 7.5),
                               {3.4, 1.2, 0.8, 5.0, 1.6, 1.5, 0.7, 35.0}, 55.0), 120000.0, 1.9, 1100.0);
         }, 0.38},
        {"Light plane, low wing", "A small plane. Its wing goes underneath.", DesignKind::Airframe,
         [] {
             return withNoseProp(bodyDesign("Light plane, low wing", shape(7.3, 1.15, 1.3, 0.15, 0.50, 0.12, 0.7, 0.30, -0.8, 10.7, 0.0, 7.3),
                               {3.9, 0.8, 0.8, 0.0, 1.4, 1.3, 0.6, 30.0}, 50.0), 135000.0, 1.9, 1150.0);
         }, 0.36},
        {"Aerobatic plane", "A small stunt plane.", DesignKind::Airframe,
         [] {
             return withNoseProp(bodyDesign("Aerobatic plane", shape(6.5, 1.0, 1.2, 0.20, 0.45, 0.12, 0.6, 0.30, -0.6, 7.5, 0.0, 5.5),
                               {3.0, 1.0, 0.7, 5.0, 1.3, 1.2, 0.7, 20.0}, 60.0), 250000.0, 2.0, 750.0);
         }, 0.50, StrengthClass::Aerobatic},
        {"Glider", "A slim glider with no engine.", DesignKind::Airframe,
         [] {
             Tails t{2.6, 0.65, 0.40, 5.0, 1.2, 1.0, 0.5, 20.0};
             t.tTail = true;
             Project p = bodyDesign("Glider", shape(7.0, 0.65, 0.85, 0.12, 0.65, 0.25, 0.7, 0.30, 0.6, 15.0, 0.0, 20.0), t, 25.0);
             p.mass = 450.0;
             return p;
         }, 0.28, StrengthClass::Normal, WingMaterial::CarbonFibre},
        {"Drone", "A small drone with a V-tail.", DesignKind::Airframe,
         [] {
             Tails t{1.1, 0.30, 0.18, 20.0, 0.0, 0.0, 0.0, 0.0};
             t.vTail = true;
             return withPusherProp(bodyDesign("Drone", shape(2.2, 0.25, 0.25, 0.20, 0.45, 0.20, 0.5, 0.35, 0.5, 3.0, 0.0, 10.0), t, 25.0), 2000.0, 0.45, 15.0);
         }, 0.05, StrengthClass::Normal, WingMaterial::CarbonFibre},
        {"RC model", "A 1.1 m radio-control plane.", DesignKind::Airframe,
         [] {
             return withNoseProp(bodyDesign("RC model", shape(1.1, 0.12, 0.14, 0.15, 0.50, 0.15, 0.7, 0.28, 1.0, 1.4, 0.0, 6.5),
                               {0.45, 0.15, 0.12, 5.0, 0.18, 0.18, 0.10, 30.0}, 15.0), 400.0, 0.28, 1.6);
         }, 0.52, StrengthClass::Normal, WingMaterial::CarbonFibre},
        {"Flying wing", "One big wing, no body or tail.", DesignKind::Airframe,
         [] { return airframe(presetFlyingWing()); }, 0.06, StrengthClass::Normal, WingMaterial::CarbonFibre},
        // New ones go at the end, so the numbers above stay the same.
        {"High-lift wing", "A thick, curved wing for low speeds.", DesignKind::Airfoil,
         [] { return wingOnly("High-lift wing", 1.4, 0.26, 0.20, 0.0, 2.0, -1.0, {0.04, 0.4, 0.15, true}, 12.0); }},
        {"Aerobatic wing", "The same shape top and bottom.", DesignKind::Airfoil,
         [] { return wingOnly("Aerobatic wing", 1.1, 0.26, 0.18, 0.0, 0.0, 0.0, {0.0, 0.0, 0.15, true}, 20.0); }},
        {"Turboprop airliner", "A 27 m passenger plane with two propellers.", DesignKind::Airframe,
         [] {
             Tails t{7.3, 2.2, 1.4, 10.0, 4.5, 4.0, 2.4, 35.0};
             t.tTail = true;
             return withWingProps(bodyDesign("Turboprop airliner", shape(27.0, 2.8, 2.9, 0.11, 0.30, 0.10, 0.85, 0.40, 0.9, 27.0, 3.0, 12.0), t, 70.0),
                                  2.0e6, 3.9, 4.0, 1.1, {0.30}, 22000.0);
         }, 0.46, StrengthClass::Airliner},
        {"Twin light plane", "A six-seat plane with two propellers.", DesignKind::Airframe,
         [] {
             return withWingProps(bodyDesign("Twin light plane", shape(8.7, 1.2, 1.3, 0.14, 0.48, 0.12, 0.7, 0.32, -0.8, 11.8, 0.0, 7.4),
                                             {4.0, 0.9, 0.8, 0.0, 1.6, 1.4, 0.7, 35.0}, 55.0),
                                  150000.0, 1.9, 1.8, 0.75, {0.28}, 2000.0);
         }, 0.31},
        {"Jet trainer", "A two-seat training jet.", DesignKind::Airframe,
         [] {
             return withTailJet(bodyDesign("Jet trainer", shape(12.0, 1.4, 1.7, 0.22, 0.32, 0.28, 0.6, 0.46, -0.4, 9.5, 28.0, 5.0),
                                           {4.6, 1.6, 0.7, 32.0, 2.3, 2.4, 0.9, 45.0}, 90.0),
                                17000.0, 4700.0);
         }, 0.50, StrengthClass::Aerobatic},
        {"Long-endurance drone", "A long-range drone with a rear propeller.", DesignKind::Airframe,
         [] {
             Tails t{3.4, 0.8, 0.45, 15.0, 0.0, 0.0, 0.0, 0.0};
             t.vTail = true;
             return withPusherProp(bodyDesign("Long-endurance drone", shape(8.5, 0.8, 0.9, 0.18, 0.45, 0.25, 0.6, 0.40, 0.6, 17.0, 0.0, 19.0), t, 45.0),
                                   85000.0, 1.8, 1100.0);
         }, 0.18, StrengthClass::Normal, WingMaterial::CarbonFibre},
    };
    return kTemplates;
}

Project makeDesign(int templateIndex) {
    const auto& t = designTemplates();
    if (templateIndex >= 0 && templateIndex < static_cast<int>(t.size())) {
        Project p = t[static_cast<std::size_t>(templateIndex)].make();
        p.kind = t[static_cast<std::size_t>(templateIndex)].kind;
        if (p.kind == DesignKind::Airframe) setAutoMass(p, p.mass, true);
        p.loadAt = t[static_cast<std::size_t>(templateIndex)].loadAt;
        p.strength = t[static_cast<std::size_t>(templateIndex)].strength;
        p.spar.material = t[static_cast<std::size_t>(templateIndex)].material;
        if (p.strength == StrengthClass::Airliner) p.spar.width = 0.40;  // a wide box, as airliners have
        // A speed test that suits the design: from about a third of its normal speed to twice it.
        const double v = p.conditions.airspeed;
        if (v > 0.0) {
            p.tunnel.testFrom[1] = std::max(5.0, 5.0 * std::round(0.3 * v / 5.0));
            p.tunnel.testTo[1] = std::max(40.0, 10.0 * std::round(2.0 * v / 10.0));
        }
        return p;
    }
    return presetBlank(templateIndex == -2 ? DesignKind::Airframe : DesignKind::Airfoil);
}

void scalePart(Part& part, double sx, double sy, double sz) {
    if (!(sx > 0.0 && sy > 0.0 && sz > 0.0)) return;
    if (part.isEngine()) {
        const double across = std::sqrt(sy * sz);
        part.engine.length *= sx;
        part.engine.diameter *= across;
        part.engine.propDiameter *= across;
        clampEngine(part.engine);
        part.position *= glm::dvec3(sx, sy, sz);
        return;
    }
    if (part.isBody()) {
        part.body.length *= sx;
        part.body.width *= sy;
        part.body.height *= sz;
        part.body.wingSpan *= sy;
        clampBody(part.body);
        part.position *= glm::dvec3(sx, sy, sz);
        return;
    }
    WingParams& w = part.wing;
    const double gamma = glm::radians(w.dihedral);
    const double along = std::hypot(sy * std::cos(gamma), sz * std::sin(gamma));    // how much longer it gets along the wing
    const double across = std::hypot(sy * std::sin(gamma), sz * std::cos(gamma));   // ... and through its thickness
    w.dihedral = glm::degrees(std::atan2(sz * std::sin(gamma), sy * std::cos(gamma)));
    w.sweep = glm::degrees(std::atan(std::tan(glm::radians(w.sweep)) * sx / along));
    w.span *= along;
    w.rootChord *= sx;
    w.tipChord *= sx;
    part.airfoil.thickness = std::clamp(part.airfoil.thickness * across / sx, 0.01, 0.40);
    part.airfoil.maxCamber = std::clamp(part.airfoil.maxCamber * across / sx, 0.0, 0.095);
    part.position *= glm::dvec3(sx, sy, sz);
}

void scaleDesign(Project& project, double sx, double sy, double sz) {
    for (Part& part : project.parts) scalePart(part, sx, sy, sz);
}

glm::dvec3 designSize(const ProjectResults& results) {
    if (results.wingMesh.positions.empty()) return glm::dvec3(0.0);
    glm::dvec3 lo(1e30), hi(-1e30);
    for (const auto& p : results.wingMesh.positions) {
        lo = glm::min(lo, glm::dvec3(p));
        hi = glm::max(hi, glm::dvec3(p));
    }
    return hi - lo;
}

Project presetBlank(DesignKind kind) {
    Project p;
    p.name = kind == DesignKind::Airframe ? "New airframe" : "New wing";
    p.kind = kind;
    p.parts.clear();
    p.massAuto = kind == DesignKind::Airframe;
    return p;
}

ProjectResults evaluate(const Project& project) {
    ProjectResults r;
    const Part& mainPart = project.main();
    r.outline = naca4Outline(mainPart.airfoil, project.airfoilPointsPerSide);
    for (const Part& part : project.parts) {
        Mesh m;
        if (part.isBody()) {
            m = buildBodyMesh(part.body, part.position);
        } else if (part.isEngine()) {
            m = buildEngineMesh(part.engine, part.position);
            if (part.mirror) appendMesh(m, buildEngineMesh(part.engine, part.position * glm::dvec3(1.0, -1.0, 1.0)));
        } else {
            const auto outline = &part == &mainPart ? r.outline : naca4Outline(part.airfoil, project.airfoilPointsPerSide);
            m = buildWingMesh(part.wing, outline, part.mirror, part.position);
        }
        r.partTriangles.emplace_back(static_cast<std::uint32_t>(r.wingMesh.indices.size()), static_cast<std::uint32_t>(m.indices.size()));
        r.partEdges.emplace_back(static_cast<std::uint32_t>(r.wingMesh.edgeLines.size()), static_cast<std::uint32_t>(m.edgeLines.size()));
        appendMesh(r.wingMesh, m);
    }
    r.geometry = wingGeometry(mainPart.wing);
    if (project.hasLiftingPart()) {
        r.referenceArea = mainPart.mirror ? r.geometry.area : 0.5 * r.geometry.area;
    } else if (const Part* b = project.firstBody()) {
        r.referenceArea = bodyFrontalArea(b->body);  // a body alone is measured by its front area
        r.geometry.meanAeroChord = b->body.length;
    }

    const auto& c = project.conditions;
    r.air = standardAtmosphere(c.altitude, c.temperatureOffset);
    r.dynamicPressure = dynamicPressure(r.air.density, c.airspeed);
    r.reynoldsMac = reynoldsNumber(r.air.density, c.airspeed, r.geometry.meanAeroChord, r.air.viscosity);
    r.reynoldsRoot = reynoldsNumber(r.air.density, c.airspeed, mainPart.wing.rootChord, r.air.viscosity);
    r.reynoldsTip = reynoldsNumber(r.air.density, c.airspeed, mainPart.wing.tipChord, r.air.viscosity);
    r.mach = machNumber(c.airspeed, r.air.speedOfSound);
    return r;
}

}  // namespace aw
