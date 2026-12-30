#include "app/Structure.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

#include "app/Mass.h"

namespace aw {
namespace {

constexpr double kG = 9.80665;
constexpr double kPi = 3.14159265358979323846;
constexpr int kSteps = 80;             // pieces of the beam
constexpr double kThinnestShare = 0.08;  // the strips never get smaller than this share of their size at the body

// Where the spar sits: a narrow one at the thickest point of the wing, a wide one a little further
// back.
double sparCentre(double width) { return 0.30 + 0.10 * std::clamp((width - 0.10) / 0.30, 0.0, 1.0); }

// How hard the wing is bent, from the body (1) to the tip (0).
double momentShape(double x) {
    x = std::clamp(x, 0.0, 1.0);
    const double r = std::sqrt(1.0 - x * x);
    return std::max(0.0, r * r * r - 1.5 * x * (std::acos(x) - x * r));
}

struct Section {
    double inertia = 0.0, depth = 0.0;
};
// The two strips of the spar, just inside the skin.
Section capsAt(const Naca4Params& airfoil, double chord, double width, double thick) {
    constexpr int n = 9;
    Section s;
    const double centre = sparCentre(width);
    for (int i = 0; i < n; ++i) {
        const double x = centre + width * ((i + 0.5) / n - 0.5);
        const double skin = chord * naca4Thickness(airfoil, x);
        const double t = std::min(thick, 0.9 * skin);
        const double in = skin - t;
        s.inertia += 2.0 / 3.0 * (skin * skin * skin - in * in * in) * width * chord / n;
        s.depth = std::max(s.depth, skin);
    }
    return s;
}

glm::dvec3 tipOf(const Part& p) {
    const SectionPose a = sectionPose(p.wing, 1.0, false, p.position);
    return a.leadingEdge;
}

std::size_t segmentAt(const WingSpar& spar, double along) {
    const auto it = std::upper_bound(spar.along.begin(), spar.along.end(), along);
    const auto i = static_cast<std::ptrdiff_t>(it - spar.along.begin()) - 1;
    return static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(i, 0, static_cast<std::ptrdiff_t>(spar.along.size()) - 2));
}

const WingSpar::Piece* pieceOf(const WingSpar& spar, int part) {
    for (const WingSpar::Piece& p : spar.pieces) {
        if (p.part == part) return &p;
    }
    return nullptr;
}

// Moves points with the bent wing.
struct Bender {
    const WingSpar& spar;
    structure::BeamShape shape;
    glm::dvec3 rootShift{0.0};

    Bender(const WingSpar& s, const WingBend& bend, double scale) : spar(s), shape(structure::shapeFrom(s.beam, bend.shape.angle, scale)) {
        rootShift = shift(s.bodySide);
    }
    [[nodiscard]] glm::dvec3 shift(double along) const {
        const std::size_t i = segmentAt(spar, along);
        const double f = std::clamp((along - spar.along[i]) / (spar.along[i + 1] - spar.along[i]), 0.0, 1.0);
        return glm::mix(shape.at[i] - spar.beam.at[i], shape.at[i + 1] - spar.beam.at[i + 1], f);
    }
    // place: on the right half. normal: turned with the wing.
    void move(double along, glm::dvec3& place, glm::dvec3* normal) const {
        if (along <= spar.bodySide) return;
        const std::size_t i = segmentAt(spar, along);
        const double f = std::clamp((along - spar.along[i]) / (spar.along[i + 1] - spar.along[i]), 0.0, 1.0);
        const glm::dvec3 axis = glm::mix(spar.beam.at[i], spar.beam.at[i + 1], f);
        const glm::dvec3 arm = place - axis;
        const glm::dvec3 turned = glm::mix(shape.turn[i] * arm, shape.turn[i + 1] * arm, f);
        place = axis + shift(along) - rootShift + turned;
        if (normal) *normal = glm::normalize(glm::mix(shape.turn[i] * *normal, shape.turn[i + 1] * *normal, f));
    }
};

// Which piece of the wing each point belongs to.
template <class F>
void forWing(const ProjectResults& results, const Project& project, const WingSpar& spar, F&& f) {
    for (std::size_t p = 0; p < project.parts.size() && p < results.partTriangles.size(); ++p) {
        const Part& part = project.parts[p];
        if (const WingSpar::Piece* piece = pieceOf(spar, static_cast<int>(p))) {
            f(p, *piece, -1.0);
        } else if (part.isEngine() && part.mirror && part.mountedOn >= 0) {
            if (const WingSpar::Piece* on = pieceOf(spar, part.mountedOn)) f(p, *on, on->start + std::clamp(part.mountShare, 0.0, 1.0) * on->length);
        }
    }
}

}  // namespace

double MaterialData::allowed() const { return yield > 0.0 ? std::min(yield, ultimate / 1.5) : ultimate / 1.5; }

const MaterialData& materialData(WingMaterial material) {
    static const MaterialData kMaterials[] = {
        {"Aluminium", 72.4e9, 324e6, 441e6, 2780.0},    // 2024-T3 sheet, from MIL-HDBK-5J
        {"Carbon fibre", 70.0e9, 0.0, 350e6, 1600.0},   // a normal carbon layup for wings, kept to a stretch of 0.5%
        {"Wood", 10.8e9, 0.0, 38.7e6, 450.0},           // Sitka spruce, pressed along the grain, from the Wood Handbook
        {"Steel", 200.0e9, 517e6, 655e6, 7850.0},       // 4130 sheet, from MIL-HDBK-5J
    };
    return kMaterials[std::clamp(static_cast<int>(material), 0, 3)];
}

WingSpar wingSpar(const Project& project) {
    WingSpar w;
    const int n = static_cast<int>(project.parts.size());
    const auto isWing = [&](int i) { return project.parts[static_cast<std::size_t>(i)].kind == PartKind::Wing && project.parts[static_cast<std::size_t>(i)].halfSpan() > 0.0; };
    // Pieces that start where another one ends are one wing.
    const auto next = [&](int i) {
        const Part& p = project.parts[static_cast<std::size_t>(i)];
        const glm::dvec3 tip = tipOf(p);
        for (int j = 0; j < n; ++j) {
            if (j == i || !isWing(j)) continue;
            const Part& q = project.parts[static_cast<std::size_t>(j)];
            const glm::dvec3 gap = sectionPose(q.wing, 0.0, false, q.position).leadingEdge - tip;
            if (q.mirror == p.mirror && std::hypot(gap.y, gap.z) < 0.03 * p.halfSpan() + 0.002 && std::abs(gap.x) < p.wing.tipChord) return j;
        }
        return -1;
    };
    double best = 0.0;
    for (int i = 0; i < n; ++i) {
        if (!isWing(i)) continue;
        std::vector<WingSpar::Piece> pieces;
        double along = std::max(0.0, project.parts[static_cast<std::size_t>(i)].position.y);  // from the middle
        const double first = along;
        for (int j = i; j >= 0 && pieces.size() < 12; j = next(j)) {
            const double len = project.parts[static_cast<std::size_t>(j)].halfSpan();
            pieces.push_back({j, along - first, len});
            along += len;
        }
        if (along - first > best) {
            best = along - first;
            w.pieces = std::move(pieces);
        }
    }
    if (w.pieces.empty()) return w;
    w.length = best;
    const Part& root = project.parts[static_cast<std::size_t>(w.pieces.front().part)];
    if (const Part* body = project.firstBody()) {
        const double at = (root.position.x + 0.4 * root.wing.rootChord - body->position.x) / std::max(body->body.length, 1e-9);
        if (at > 0.0 && at < 1.0) w.bodySide = 0.5 * body->body.width * bodySection(body->body, at).size - std::max(0.0, root.position.y);
        w.bodySide = std::clamp(w.bodySide, 0.0, 0.3 * w.length);
    }

    // The points of the beam: evenly spaced, plus one at every joint.
    for (int i = 0; i <= kSteps; ++i) w.along.push_back(w.length * i / kSteps);
    for (const WingSpar::Piece& p : w.pieces) {
        for (const double at : {p.start, w.bodySide}) {
            const auto near = std::min_element(w.along.begin() + 1, w.along.end() - 1, [&](double a, double b) { return std::abs(a - at) < std::abs(b - at); });
            if (at > 0.5 * w.length / kSteps) *near = at;
        }
    }
    const double share = std::clamp(project.spar.width, 0.02, 0.60);
    const double cap = std::max(project.spar.cap, 0.0);
    const MaterialData& m = materialData(project.spar.material);
    const auto pieceAt = [&](double along) -> const WingSpar::Piece& {
        std::size_t k = 0;
        while (k + 1 < w.pieces.size() && along >= w.pieces[k + 1].start - 1e-9) ++k;
        return w.pieces[k];
    };
    const auto place = [&](const WingSpar::Piece& piece, double along) {
        const Part& p = project.parts[static_cast<std::size_t>(piece.part)];
        const SectionPose pose = sectionPose(p.wing, (along - piece.start) / piece.length, false, p.position);
        const double x = sparCentre(share);
        return pose.point(x, naca4Camber(p.airfoil, x));
    };
    w.beam.at.push_back(place(w.pieces.front(), 0.0));
    double rootDepth = 0.0, rootArea = 0.0;
    {
        const WingSpar::Piece& piece = pieceAt(w.bodySide);
        const Part& p = project.parts[static_cast<std::size_t>(piece.part)];
        const double chord = sectionPose(p.wing, (w.bodySide - piece.start) / piece.length, false, p.position).chord;
        rootDepth = capsAt(p.airfoil, chord, share, cap).depth;
        rootArea = share * chord * cap;
    }
    for (std::size_t i = 0; i + 1 < w.along.size(); ++i) {
        const double middle = 0.5 * (w.along[i] + w.along[i + 1]);
        const WingSpar::Piece& piece = pieceAt(middle);
        const Part& p = project.parts[static_cast<std::size_t>(piece.part)];
        const SectionPose pose = sectionPose(p.wing, (middle - piece.start) / piece.length, false, p.position);
        w.beam.at.push_back(place(piece, w.along[i + 1]));
        // The line it bends about: across the beam, flat with the wing.
        const glm::dvec3 run = glm::normalize(place(piece, w.along[i + 1]) - place(piece, w.along[i]));
        const glm::dvec3 flat(0.0, -pose.spanDir.z, pose.spanDir.y);  // up, as the piece is tilted
        w.beam.axis.push_back(glm::normalize(glm::cross(run, flat)));
        // The strips get thinner towards the tip, where the wing is bent less.
        const double out = (middle - w.bodySide) / std::max(w.length - w.bodySide, 1e-9);
        const double depth = capsAt(p.airfoil, pose.chord, share, 0.0).depth;
        const double area = rootArea * std::max(kThinnestShare, out <= 0.0 ? 1.0 : momentShape(out) * rootDepth / std::max(depth, 1e-9));
        const double thick = std::clamp(area / (share * pose.chord), std::min(kThinnestCap, cap), std::max(cap, kThinnestCap) * 3.0);
        const Section s = capsAt(p.airfoil, pose.chord, share, thick);
        w.chord.push_back(pose.chord);
        w.depth.push_back(s.depth);
        w.inertia.push_back(s.inertia);
        w.capThickness.push_back(thick);
        w.capArea.push_back(share * pose.chord * thick);
        w.beam.stiffness.push_back(m.stiffness * s.inertia);
        w.mass += (p.mirror ? 4.0 : 2.0) * m.density * w.capArea.back() * glm::length(w.beam.at[i + 1] - w.beam.at[i]);
    }
    w.ok = cap > 0.0;
    return w;
}

std::vector<glm::dvec3> wingForces(const WingSpar& spar, const Project& project, const aero::AeroResult& air, double lift, double load) {
    std::vector<glm::dvec3> force(spar.along.size(), glm::dvec3(0.0));
    // Shared between the two nearest points.
    const auto add = [&](double along, const glm::dvec3& f) {
        if (along <= spar.bodySide) return;  // the body carries it
        const std::size_t i = segmentAt(spar, along);
        const double t = std::clamp((along - spar.along[i]) / (spar.along[i + 1] - spar.along[i]), 0.0, 1.0);
        force[i] += (1.0 - t) * f;
        force[i + 1] += t * f;
    };
    for (const aero::StripResult& s : air.strips) {
        const WingSpar::Piece* piece = s.left ? nullptr : pieceOf(spar, s.surface);
        if (!piece) continue;
        const glm::dvec3 out = sectionPose(project.parts[static_cast<std::size_t>(s.surface)].wing, 0.0, false).spanDir;
        add(piece->start + s.spanPosition, lift * air.dynamicPressure * s.cl * s.chord * s.width * glm::dvec3(0.0, -out.z, out.y));
    }
    // The weight of the wing and of the engines on it. It pulls down, so it bends the wing less.
    double room = 0.0;
    std::vector<double> share(spar.chord.size());
    for (std::size_t i = 0; i < share.size(); ++i) room += share[i] = spar.chord[i] * spar.depth[i] * (spar.along[i + 1] - spar.along[i]);
    const bool pair = project.parts[static_cast<std::size_t>(spar.pieces.front().part)].mirror;
    const double wing = kWingShare * project.mass * (pair ? 0.5 : 1.0);
    for (std::size_t i = 0; i < share.size(); ++i) {
        add(0.5 * (spar.along[i] + spar.along[i + 1]), glm::dvec3(0.0, 0.0, -load * kG * wing * share[i] / room));
    }
    for (const Part& p : project.parts) {
        if (!p.isEngine() || !p.mirror || p.mountedOn < 0) continue;
        const WingSpar::Piece* on = pieceOf(spar, p.mountedOn);
        if (on) add(on->start + std::clamp(p.mountShare, 0.0, 1.0) * on->length, glm::dvec3(0.0, 0.0, -load * kG * 0.5 * partMass(p, project.massScale)));
    }
    return force;
}

namespace {

std::vector<double> stressUnder(const WingSpar& spar, const std::vector<glm::dvec3>& force) {
    std::vector<double> s = structure::beamMoments(spar.beam, force);
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = std::abs(s[i]) * spar.depth[i] / spar.inertia[i];
    return s;
}
std::size_t highest(const std::vector<double>& s) { return static_cast<std::size_t>(std::max_element(s.begin(), s.end()) - s.begin()); }
double shareAlong(const WingSpar& spar, std::size_t i) { return 0.5 * (spar.along[i] + spar.along[i + 1]) / spar.length; }

// The lift of the wings only [N].
double liftOfWings(const Project& project, const aero::AeroResult& air) {
    double lift = 0.0;
    for (const aero::StripResult& strip : air.strips) {
        const auto part = static_cast<std::size_t>(strip.surface);  // the design may have changed since
        if (part < project.parts.size() && project.parts[part].kind == PartKind::Wing) lift += air.dynamicPressure * strip.cl * strip.chord * strip.width;
    }
    return lift;
}

}  // namespace

WingStrength wingStrength(const WingSpar& spar, const Project& project, const aero::AeroResult& air) {
    WingStrength w;
    if (!spar.ok || !air.ok || air.lift <= 0.0 || project.mass <= 0.0) return w;
    // At 1 g. This wing carries the whole plane, because a tail lifts very little.
    const double lift = liftOfWings(project, air);
    if (lift <= 0.0) return w;
    const std::vector<double> s = stressUnder(spar, wingForces(spar, project, air, project.mass * kG / lift, 1.0));
    const std::size_t i = highest(s);
    if (!(s[i] > 0.0)) return w;
    const MaterialData& m = materialData(project.spar.material);
    w.ok = true;
    w.limit = m.allowed() / s[i];
    w.breaks = m.ultimate / s[i];
    w.weakest = shareAlong(spar, i);
    w.stress = s;
    return w;
}

double thickestCap(const Project& project) {
    Project p = project;
    p.spar.cap = kThinnestCap;
    const WingSpar w = wingSpar(p);
    return w.ok ? std::max(kThinnestCap, 0.9 * w.depth[segmentAt(w, w.bodySide + 1e-9)]) : 0.0;
}

double fittingCap(const Project& project, const aero::AeroResult& air) {
    Project p = project;
    const double need = loadLimits(project.strength).up;
    const auto holds = [&](double cap) {
        p.spar.cap = cap;
        const WingStrength w = wingStrength(wingSpar(p), p, air);
        return w.ok && w.limit >= need;
    };
    // Try the middle again and again, and keep the half with the answer in it.
    double lo = kThinnestCap, hi = thickestCap(project);
    if (hi <= lo || !holds(hi)) return 0.0;
    if (holds(lo)) return lo;
    while (hi - lo > 1e-5) {
        const double middle = 0.5 * (lo + hi);
        (holds(middle) ? hi : lo) = middle;
    }
    return std::ceil(hi * 1e4 - 1e-6) / 1e4;
}

WingBend bendWing(const WingSpar& spar, const Project& project, const aero::AeroResult& air) {
    WingBend b;
    if (!spar.ok || !air.ok || project.mass <= 0.0) return b;
    b.load = liftOfWings(project, air) / (project.mass * kG);
    const std::vector<glm::dvec3> force = wingForces(spar, project, air, 1.0, air.lift / (project.mass * kG));
    b.stress = stressUnder(spar, force);
    const std::size_t i = highest(b.stress);
    b.highest = b.stress[i];
    b.highestAt = shareAlong(spar, i);
    const MaterialData& m = materialData(project.spar.material);
    b.state = b.highest >= m.ultimate ? WingState::Broken : m.yield > 0.0 && b.highest >= m.yield ? WingState::Bent : WingState::Holds;
    // If it breaks, only bend it as far as the moment it breaks.
    const double most = std::min(1.0, m.ultimate / std::max(b.highest, 1e-9));
    std::vector<glm::dvec3> pull = force;
    for (glm::dvec3& f : pull) f *= most;
    b.shape = structure::bendBeam(spar.beam, pull);
    if (!b.shape.ok) return b;
    b.tip = Bender(spar, b, 1.0).shift(spar.length).z - Bender(spar, b, 1.0).shift(spar.bodySide).z;
    b.ok = true;
    return b;
}

Mesh bentMesh(const ProjectResults& results, const Project& project, const WingSpar& spar, const WingBend& bend, double scale) {
    Mesh mesh = results.wingMesh;
    if (!bend.ok) return mesh;
    const Bender bender(spar, bend, scale);
    forWing(results, project, spar, [&](std::size_t p, const WingSpar::Piece& piece, double engineAt) {
        const Part& part = project.parts[static_cast<std::size_t>(piece.part)];
        const glm::dvec3 out = sectionPose(part.wing, 0.0, false).spanDir;
        // Points on the left are flipped to the right, moved, and flipped back.
        const auto move = [&](glm::vec3& place, glm::vec3* normal) {
            const bool left = part.mirror && place.y < 0.0f;
            const glm::dvec3 flip(1.0, left ? -1.0 : 1.0, 1.0);
            glm::dvec3 q = glm::dvec3(place) * flip;
            glm::dvec3 n = normal ? glm::dvec3(*normal) * flip : glm::dvec3(0.0);
            bender.move(engineAt >= 0.0 ? engineAt : piece.start + glm::dot(q - part.position, out), q, normal ? &n : nullptr);
            place = glm::vec3(q * flip);
            if (normal) *normal = glm::vec3(n * flip);
        };
        // The points that belong to a part are the ones its triangles use.
        const auto [first, count] = results.partTriangles[p];
        if (count > 0) {
            const auto [lo, hi] = std::minmax_element(mesh.indices.begin() + first, mesh.indices.begin() + first + count);
            for (std::uint32_t v = *lo; v <= *hi; ++v) move(mesh.positions[v], &mesh.normals[v]);
        }
        const auto [edge, edges] = results.partEdges[p];
        for (std::uint32_t v = edge; v < edge + edges; ++v) move(mesh.edgeLines[v], nullptr);
    });
    return mesh;
}

std::vector<float> stressColours(const ProjectResults& results, const Project& project, const WingSpar& spar, const WingBend& bend) {
    std::vector<float> colour(results.wingMesh.positions.size(), -1.0f);
    if (!bend.ok) return colour;
    const double most = materialData(project.spar.material).ultimate;
    forWing(results, project, spar, [&](std::size_t p, const WingSpar::Piece& piece, double engineAt) {
        if (engineAt >= 0.0) return;
        const Part& part = project.parts[p];
        const glm::dvec3 out = sectionPose(part.wing, 0.0, false).spanDir;
        const auto [first, count] = results.partTriangles[p];
        if (count == 0) return;
        const auto& index = results.wingMesh.indices;
        const auto [lo, hi] = std::minmax_element(index.begin() + first, index.begin() + first + count);
        for (std::uint32_t v = *lo; v <= *hi; ++v) {
            glm::dvec3 q(results.wingMesh.positions[v]);
            if (part.mirror) q.y = std::abs(q.y);
            const double along = std::max(piece.start + glm::dot(q - part.position, out), spar.bodySide + 1e-9);
            // Blend between the pieces of the beam.
            const std::size_t i = segmentAt(spar, along);
            const auto middle = [&](std::size_t k) { return 0.5 * (spar.along[k] + spar.along[k + 1]); };
            const std::size_t a = along < middle(i) && i > 0 ? i - 1 : i, b = std::min(a + 1, bend.stress.size() - 1);
            const double t = b > a ? std::clamp((along - middle(a)) / (middle(b) - middle(a)), 0.0, 1.0) : 0.0;
            colour[v] = static_cast<float>(std::min(1.0, glm::mix(bend.stress[a], bend.stress[b], t) / most));
        }
    });
    return colour;
}

}  // namespace aw
