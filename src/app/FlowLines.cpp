#include "app/FlowLines.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

#include "core/Parallel.h"
#include "geometry/BodyMesh.h"
#include "geometry/EngineMesh.h"
#include "geometry/Naca.h"
#include "geometry/WingMesh.h"

namespace aw {
namespace {

constexpr double kPi = 3.14159265358979323846;

struct BodyAt {
    BodyParams shape;
    glm::dvec3 position{0.0};
};

// Pushes p out of any body it has entered, onto the body's surface (plus a
// little), so the line slides around the body instead of through it.
void keepOutside(const std::vector<BodyAt>& bodies, glm::dvec3& p) {
    for (const BodyAt& b : bodies) {
        const double t = (p.x - b.position.x) / std::max(b.shape.length, 1e-9);
        if (t < 0.0 || t > 1.0) continue;
        const BodySection s = bodySection(b.shape, t);
        const double ry = 0.5 * b.shape.width * s.size * 1.06, rz = 0.5 * b.shape.height * s.size * 1.06;
        if (ry < 1e-9 || rz < 1e-9) continue;
        double dy = p.y - b.position.y, dz = p.z - (b.position.z + s.centreZ);
        const double r = std::sqrt((dy / ry) * (dy / ry) + (dz / rz) * (dz / rz));
        if (r >= 1.0) continue;
        if (r < 1e-6) {
            dy = 0.0;
            dz = rz;
        } else {
            dy /= r;
            dz /= r;
        }
        p.y = b.position.y + dy;
        p.z = b.position.z + s.centreZ + dz;
    }
}

// Each body (and engine casing) as a row of small sources along its middle
// (slender-body theory): where the body gets fatter the source pushes air
// out, where it narrows a sink pulls it back in. The air then curves round
// the body smoothly instead of being pushed out of it at the last moment,
// so neighbouring lines stay apart.
struct Source {
    glm::dvec3 at{0.0};
    double strength = 0.0;  // volume per second for a wind of 1 m/s [m^2]
    double core = 0.0;
};

std::vector<Source> bodySources(const std::vector<BodyAt>& bodies) {
    std::vector<Source> out;
    constexpr int kSlices = 60;
    for (const BodyAt& b : bodies) {
        const auto area = [&](double t) {
            const double sz = bodySection(b.shape, t).size;
            return 0.25 * kPi * b.shape.width * b.shape.height * sz * sz;
        };
        double before = area(0.0);
        for (int i = 0; i < kSlices; ++i) {
            const double t1 = (i + 1.0) / kSlices, tm = (i + 0.5) / kSlices;
            const double after = area(t1);
            const BodySection s = bodySection(b.shape, tm);
            out.push_back({b.position + glm::dvec3(tm * b.shape.length, 0.0, s.centreZ), after - before, 0.6 * b.shape.length / kSlices});
            before = after;
        }
    }
    return out;
}

glm::dvec3 sourceVelocity(const std::vector<Source>& sources, const glm::dvec3& p) {
    glm::dvec3 v(0.0);
    for (const Source& s : sources) {
        const glm::dvec3 r = p - s.at;
        const double d2 = glm::dot(r, r) + s.core * s.core;
        v += (s.strength / (4.0 * kPi * d2 * std::sqrt(d2))) * r;
    }
    return v;
}

}  // namespace

std::vector<LiftingVortex> liftingVortices(const aero::AeroResult& result) {
    std::vector<LiftingVortex> v;
    v.reserve(result.strips.size());
    for (const auto& st : result.strips) v.push_back({st.edgeA, st.edgeB, st.circulation, st.surface, st.chord, st.attached});
    return v;
}

glm::dvec3 airVelocity(const std::vector<LiftingVortex>& vortices, double alphaDeg, const glm::dvec3& p, double core) {
    const double a = alphaDeg * kPi / 180.0;
    glm::dvec3 v(std::cos(a), 0.0, std::sin(a));
    const glm::dvec3 far(1.0e4, 0.0, 0.0);
    for (const LiftingVortex& h : vortices) {
        if (h.circulation == 0.0) continue;
        v += h.circulation * (aero::segmentVelocity(h.a + far, h.a, p, core) + aero::segmentVelocity(h.a, h.b, p, core) +
                              aero::segmentVelocity(h.b, h.b + far, p, core));
    }
    return v;
}

namespace {

struct Extent {
    glm::dvec3 lo{1e30}, hi{-1e30};
    std::vector<BodyAt> bodies;
};

Extent measure(const Project& project) {
    Extent e;
    for (const Part& part : project.parts) {
        if (part.bodyLike()) {
            const BodyParams b = part.bodyShape();
            for (int side = 0; side < (part.isEngine() && part.mirror ? 2 : 1); ++side) {
                const glm::dvec3 at = side == 1 ? part.position * glm::dvec3(1.0, -1.0, 1.0) : part.position;
                e.bodies.push_back({b, at});
                e.lo = glm::min(e.lo, at - glm::dvec3(0.0, 0.5 * b.width, 0.5 * b.height));
                e.hi = glm::max(e.hi, at + glm::dvec3(b.length, 0.5 * b.width, 0.5 * b.height));
            }
            continue;
        }
        for (int side = 0; side < (part.mirror ? 2 : 1); ++side) {
            for (double f : {0.0, 1.0}) {
                const SectionPose pose = sectionPose(part.wing, f, side == 1, part.position);
                for (double x : {0.0, 1.0}) {
                    const glm::dvec3 q = pose.point(x, 0.0);
                    e.lo = glm::min(e.lo, q);
                    e.hi = glm::max(e.hi, q);
                }
            }
        }
    }
    return e;
}

// Which way a step heads, from -1 (down) to +1 (up): full colour at 2.5
// degrees, so the strongest colours sit close to the plane.
float turnOf(const glm::dvec3& d, const glm::dvec3& wind, const glm::dvec3& up) {
    return static_cast<float>(std::clamp(std::atan2(glm::dot(d, up), std::max(std::abs(glm::dot(d, wind)), 1e-12)) / 0.044, -1.0, 1.0));
}

// ---- The 3D view's sheet of air ----

// One half of a wing, tail or foreplane (fins stand edge-on to the sheet, so
// they are left out).
struct WingHalf {
    const Part* part = nullptr;
    int index = 0;
    bool left = false;
    double y0 = 0.0, y1 = 0.0;  // root and tip
    std::vector<const LiftingVortex*> strips;

    [[nodiscard]] bool covers(double y) const { return (y - y0) * (y - y1) <= 0.0; }
    [[nodiscard]] SectionPose at(double y) const {
        return sectionPose(part->wing, std::clamp((y - y0) / (y1 - y0), 0.0, 1.0), left, part->position);
    }
    // How much of the chord the air follows at y (less than 1 past the stall).
    [[nodiscard]] double attachedAt(double y) const {
        const LiftingVortex *a = nullptr, *b = nullptr;  // the strips on each side of y
        double da = 1e30, db = 1e30;
        for (const LiftingVortex* v : strips) {
            const double d = 0.5 * (v->a.y + v->b.y) - y;
            if (d <= 0.0 && -d < da) { da = -d; a = v; }
            if (d > 0.0 && d < db) { db = d; b = v; }
        }
        if (!a || !b) return a ? a->attached : b ? b->attached : 1.0;
        return (a->attached * db + b->attached * da) / std::max(da + db, 1e-12);
    }
};

std::vector<WingHalf> wingHalves(const Project& project, const std::vector<LiftingVortex>& vortices) {
    std::vector<WingHalf> out;
    for (std::size_t i = 0; i < project.parts.size(); ++i) {
        const Part& part = project.parts[i];
        if (part.bodyLike()) continue;
        for (int side = 0; side < (part.mirror ? 2 : 1); ++side) {
            WingHalf h;
            h.part = &part;
            h.index = static_cast<int>(i);
            h.left = side == 1;
            const glm::dvec3 root = sectionPose(part.wing, 0.0, h.left, part.position).leadingEdge;
            const glm::dvec3 tip = sectionPose(part.wing, 1.0, h.left, part.position).leadingEdge;
            h.y0 = root.y;
            h.y1 = tip.y;
            if (std::abs(h.y1 - h.y0) < 1e-6 || std::abs(h.y1 - h.y0) < 0.5 * std::abs(tip.z - root.z)) continue;
            for (const LiftingVortex& v : vortices) {
                if (v.part == h.index && h.covers(0.5 * (v.a.y + v.b.y))) h.strips.push_back(&v);
            }
            out.push_back(std::move(h));
        }
    }
    return out;
}

// airVelocity, but close to a wing each strip's lift is spread along its chord
// the way a thin airfoil carries it (most near the front). One line of lift
// would swing the air round itself; spread out, the air speeds up over the
// top, slows underneath and follows the wing.
glm::dvec3 airNearWings(const std::vector<LiftingVortex>& vortices, double alphaDeg, const glm::dvec3& p, double core, bool quick) {
    const int pieces = quick ? 4 : 7;
    double weight[8], total = 0.0;
    for (int i = 0; i < pieces; ++i) {
        const double x = (i + 0.5) / pieces;
        weight[i] = std::sqrt((1.0 - x) / x);
        total += weight[i];
    }
    const double a = alphaDeg * kPi / 180.0;
    glm::dvec3 v(std::cos(a), 0.0, std::sin(a));
    const glm::dvec3 far(1.0e4, 0.0, 0.0);
    for (const LiftingVortex& h : vortices) {
        if (h.circulation == 0.0) continue;
        const glm::dvec3 d = p - 0.5 * (h.a + h.b);
        v += h.circulation * (aero::segmentVelocity(h.a + far, h.a, p, core) + aero::segmentVelocity(h.b, h.b + far, p, core));
        if (glm::dot(d, d) > 9.0 * h.chord * h.chord) {
            v += h.circulation * aero::segmentVelocity(h.a, h.b, p, core);
            continue;
        }
        const double soft = std::max(core, 0.7 * h.chord / pieces);
        for (int i = 0; i < pieces; ++i) {
            const glm::dvec3 back(((i + 0.5) / pieces - 0.25) * h.chord, 0.0, 0.0);
            v += h.circulation * weight[i] / total * aero::segmentVelocity(h.a + back, h.b + back, p, soft);
        }
    }
    return v;
}

// Keeps a line on the outside of the wings: on top if it arrived on top,
// underneath if it arrived there. Past the stall the top line leaves the skin
// where the air does and runs straight back over the dead air.
class WingSkins {
public:
    WingSkins(const std::vector<WingHalf>& halves, const glm::dvec3& wind) : halves_(halves), wind_(wind), side_(halves.size(), 0) {}

    void choose(std::size_t half, int side) { side_[half] = side; }

    // Returns the chord of the wing p is beside, or 0 when it is clear of them all.
    double slide(glm::dvec3& p) {
        double beside = 0.0;
        for (std::size_t i = 0; i < halves_.size(); ++i) {
            const WingHalf& h = halves_[i];
            if (!h.covers(p.y)) continue;
            const SectionPose pose = h.at(p.y);
            const double c = std::max(pose.chord, 1e-9);
            const glm::dvec3 d = p - pose.leadingEdge;
            const double x = glm::dot(d, pose.chordDir) / c, z = glm::dot(d, pose.upDir) / c;
            if (x > 1.0 || x < -0.3) side_[i] = 0;
            if (x < -0.15 || x > 1.1 || std::abs(z) > 0.6) continue;
            beside = std::max(beside, c);
            if (x <= 0.0 || x >= 1.0) continue;
            const Naca4Params& foil = h.part->airfoil;
            constexpr double kGap = 0.012;  // clear of the skin, so the line is seen
            double top = naca4Camber(foil, x) + naca4Thickness(foil, x) + kGap;
            const double bottom = naca4Camber(foil, x) - naca4Thickness(foil, x) - kGap;
            const double attached = h.attachedAt(p.y);
            if (attached < 0.9 && x > attached) {
                const double slope = glm::dot(wind_, pose.upDir) / std::max(glm::dot(wind_, pose.chordDir), 0.2);
                top = std::max(top, naca4Camber(foil, attached) + naca4Thickness(foil, attached) + kGap + 0.8 * slope * (x - attached));
            }
            if (side_[i] == 0) side_[i] = z >= naca4Camber(foil, x) ? 1 : -1;
            const double to = side_[i] > 0 ? std::max(z, top) : std::min(z, bottom);
            p += (to - z) * c * pose.upDir;
        }
        return beside;
    }

private:
    const std::vector<WingHalf>& halves_;
    glm::dvec3 wind_;
    std::vector<int> side_;
};

std::vector<FlowLine> sheetLines(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, const Extent& ext,
                                 double core, bool quick) {
    const glm::dvec3 lo = ext.lo, hi = ext.hi, centre = 0.5 * (lo + hi);
    const double length = std::max(hi.x - lo.x, 1e-3);
    const double size = std::max({length, hi.y - lo.y, hi.z - lo.z});
    const double halfWidth = std::max(std::max(hi.y, -lo.y), 0.05 * length);
    const double a = alphaDeg * kPi / 180.0;
    const glm::dvec3 wind(std::cos(a), 0.0, std::sin(a)), up(-std::sin(a), 0.0, std::cos(a));
    const std::vector<Source> sources = bodySources(ext.bodies);
    const std::vector<WingHalf> halves = wingHalves(project, vortices);
    const auto flow = [&](const glm::dvec3& p) {
        return airNearWings(vortices, alphaDeg, p, core, quick) + std::cos(a) * sourceVelocity(sources, p);
    };
    // The widest-chord wing at y is the one the sheet meets (the wing, not the tail).
    const auto wingAt = [&](double y) {
        int best = -1;
        double chord = 0.0;
        for (std::size_t i = 0; i < halves.size(); ++i) {
            if (!halves[i].covers(y)) continue;
            const double c = halves[i].at(y).chord;
            if (c > 1.0001 * chord) {
                chord = c;
                best = static_cast<int>(i);
            }
        }
        return best;
    };
    const bool hasWing = project.hasLiftingPart();
    const glm::dvec3 middle(hasWing ? project.main().position.x : centre.x, 0.0, hasWing ? project.main().position.z : centre.z);
    const double ahead = (middle.x - lo.x) + 0.45 * size, behind = (hi.x - middle.x) + 0.9 * size;
    const double fine = (quick ? 0.017 : 0.01) * size;
    // Longer steps far from the design, short ones beside a wing.
    const auto stepAt = [&](const glm::dvec3& p, double beside) {
        const glm::dvec3 out = glm::max(glm::max(lo - p, p - hi), glm::dvec3(0.0));
        const double step = std::min(fine * (1.0 + 5.0 * glm::length(out) / size), 6.0 * fine);
        return beside > 0.0 ? std::min(step, (quick ? 0.05 : 0.025) * beside) : step;
    };
    const auto begin = [&](const glm::dvec3& p, double time) {
        FlowLine line;
        line.points.push_back(p);
        line.time.push_back(time);
        line.speed.push_back(static_cast<float>(glm::length(flow(p))));
        return line;
    };
    // Follows the air from the line's last point until `stop` says so.
    const auto follow = [&](FlowLine& line, WingSkins* skins, const auto& stop) {
        glm::dvec3 p = line.points.back();
        double beside = 0.0;
        for (int k = 0; k < 6000 && !stop(p); ++k) {
            const double step = stepAt(p, beside);
            const glm::dvec3 v1 = flow(p);
            if (glm::length(v1) < 1e-6) return;
            const glm::dvec3 v2 = flow(p + 0.5 * step * glm::normalize(v1));
            // Air held still under the nose creeps along the skin; keep it going back.
            const double speed = std::max(glm::length(v2), 0.05);
            const glm::dvec3 before = p;
            p += step * (glm::dot(v2, wind) > 0.0 ? glm::normalize(v2) : wind);
            keepOutside(ext.bodies, p);
            if (skins) beside = skins->slide(p);
            line.time.push_back(line.time.back() + glm::length(p - before) / speed);
            line.points.push_back(p);
            line.turn.push_back(turnOf(p - before, wind, up));
            line.speed.push_back(static_cast<float>(speed));
        }
    };

    // Where each line has to start, upstream, to arrive exactly at the wing's
    // front edge: guess, follow it there, correct by the miss.
    constexpr int kCount = 38;  // even: no line meets the nose head-on
    const double reach = std::max(1.45 * halfWidth, 0.35 * length);
    struct Start {
        glm::dvec3 at{0.0};
        double height = 0.0;
        int half = -1;  // the wing it meets
    };
    std::vector<Start> starts(kCount);
    parallelFor(kCount, [&](int i) {
        Start& s = starts[static_cast<std::size_t>(i)];
        s.at = middle + glm::dvec3(0.0, -reach + 2.0 * reach * i / (kCount - 1), 0.0) - ahead * wind;
        if (int near = wingAt(s.at.y); near >= 0) s.height = glm::dot(halves[static_cast<std::size_t>(near)].at(s.at.y).leadingEdge - s.at, up);
        for (int tries = 0; tries < 6; ++tries) {
            int half = -1;
            FlowLine line = begin(s.at + s.height * up, 0.0);
            follow(line, nullptr, [&](const glm::dvec3& p) {
                half = wingAt(p.y);
                if (half >= 0 && p.x >= halves[static_cast<std::size_t>(half)].at(p.y).leadingEdge.x) return true;
                half = -1;
                return glm::dot(p - middle, wind) > behind;
            });
            if (half < 0) return;
            const glm::dvec3 p = line.points.back();
            const SectionPose pose = halves[static_cast<std::size_t>(half)].at(p.y);
            glm::dvec3 edge = pose.leadingEdge;
            keepOutside(ext.bodies, edge);
            if (glm::length(edge - pose.leadingEdge) > 1e-9) return;  // the front edge is inside the body here
            const double miss = glm::dot(pose.leadingEdge - p, up);
            if (std::abs(miss) < 0.004 * pose.chord) {
                s.half = half;
                return;
            }
            s.height += miss;
        }
    });
    // The others (round the body, past the tips) carry on level with the
    // nearest line that does meet the wing.
    const std::vector<Start> met = starts;
    for (int i = 0; i < kCount; ++i) {
        if (met[static_cast<std::size_t>(i)].half >= 0) continue;
        double height = 0.0;
        for (int d = 1, found = 0; d < kCount && !found; ++d) {
            double sum = 0.0;
            for (int j : {i - d, i + d}) {
                if (j < 0 || j >= kCount || met[static_cast<std::size_t>(j)].half < 0) continue;
                sum += met[static_cast<std::size_t>(j)].height;
                ++found;
            }
            if (found) height = sum / found;
        }
        starts[static_cast<std::size_t>(i)].height = height;
    }

    std::vector<std::vector<FlowLine>> made(kCount);
    parallelFor(kCount, [&](int i) {
        const Start& s = starts[static_cast<std::size_t>(i)];
        const auto past = [&](const glm::dvec3& p) { return glm::dot(p - middle, wind) > behind; };
        std::vector<FlowLine>& out = made[static_cast<std::size_t>(i)];
        FlowLine line = begin(s.at + s.height * up, 0.0);
        line.rake = i;
        if (s.half < 0) {
            WingSkins skins(halves, wind);
            follow(line, &skins, past);
            out.push_back(std::move(line));
            return;
        }
        const WingHalf& wing = halves[static_cast<std::size_t>(s.half)];
        follow(line, nullptr, [&](const glm::dvec3& p) { return past(p) || (wing.covers(p.y) && p.x >= wing.at(p.y).leadingEdge.x); });
        // The last step went a little past the front edge: end it on the edge.
        if (const std::size_t n = line.points.size(); n > 1) {
            const SectionPose pose = wing.at(line.points[n - 1].y);
            const glm::dvec3 edge = pose.leadingEdge - 0.003 * pose.chord * pose.chordDir;
            const double full = std::max(glm::length(line.points[n - 1] - line.points[n - 2]), 1e-12);
            line.time[n - 1] = line.time[n - 2] + (line.time[n - 1] - line.time[n - 2]) * std::min(glm::length(edge - line.points[n - 2]) / full, 1.0);
            line.points[n - 1] = edge;
        }
        // Parts here: one half over the top, the other underneath.
        FlowLine under = begin(line.points.back(), line.time.back());
        under.rake = i;
        WingSkins above(halves, wind), below(halves, wind);
        above.choose(static_cast<std::size_t>(s.half), 1);
        below.choose(static_cast<std::size_t>(s.half), -1);
        follow(line, &above, past);
        follow(under, &below, past);
        out.push_back(std::move(line));
        out.push_back(std::move(under));
    });
    std::vector<FlowLine> lines;
    for (auto& group : made) {
        for (FlowLine& line : group) lines.push_back(std::move(line));
    }
    return lines;
}

}  // namespace

std::vector<FlowLine> tunnelFlowLines(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, TunnelView view,
                                      bool quick) {
    std::vector<FlowLine> lines;
    if (project.parts.empty()) return lines;
    const Extent ext = measure(project);
    const glm::dvec3 lo = ext.lo, hi = ext.hi;
    const double length = std::max(hi.x - lo.x, 1e-3);
    const double size = std::max({length, hi.y - lo.y, hi.z - lo.z});
    const double halfWidth = std::max(std::max(hi.y, -lo.y), 0.05 * length);
    const double a = alphaDeg * kPi / 180.0;
    const glm::dvec3 wind(std::cos(a), 0.0, std::sin(a)), up(-std::sin(a), 0.0, std::cos(a));
    const glm::dvec3 centre = 0.5 * (lo + hi);
    const bool hasWing = project.hasLiftingPart();
    const Part& wing = project.main();
    double core = 0.02 * size;
    if (hasWing) core = std::max(0.08 * wing.wing.tipChord, 0.004 * size);
    // The wing's height and chord (or the body's middle, with no wing).
    const double wingZ = hasWing ? wing.position.z : centre.z;
    const double chord = hasWing ? wing.wing.rootChord : 0.1 * length;
    const std::vector<Source> sources = bodySources(ext.bodies);
    const auto flow = [&](const glm::dvec3& p) { return airVelocity(vortices, alphaDeg, p, core) + std::cos(a) * sourceVelocity(sources, p); };

    if (view == TunnelView::Nose || view == TunnelView::Back) return lines;  // those show the swirl (swirlSlice)
    if (view == TunnelView::Sheet3d) return sheetLines(project, vortices, alphaDeg, ext, core, quick);

    // Side, top and bottom: evenly spaced starting points, followed from
    // upstream of the design to behind it.
    std::vector<glm::dvec3> through;  // points the lines pass (before the upstream shift)
    if (view == TunnelView::LeftSide || view == TunnelView::RightSide) {
        const double tall = std::max(hi.z - lo.z, 0.12 * length);
        const double reach = 0.5 * tall + 0.18 * length;
        constexpr int kCount = 55;
        for (int i = 0; i < kCount; ++i) through.push_back(glm::dvec3(centre.x, 0.0, centre.z) + (-1.0 + 2.0 * i / (kCount - 1)) * reach * up);
    } else {
        // Just over (or under) the wing; with no wing, just over (under) the body.
        const double sign = view == TunnelView::Top ? 1.0 : -1.0;
        const double over = hasWing ? sign * 0.12 * chord : sign * (0.5 * (hi.z - lo.z) + 0.03 * length);
        constexpr int kCount = 57;
        const double reach = 1.35 * halfWidth;
        for (int i = 0; i < kCount; ++i) {
            through.push_back(glm::dvec3(hasWing ? wing.position.x : centre.x, -reach + 2.0 * reach * i / (kCount - 1), wingZ) + over * up);
        }
    }
    // Fine steps near the design; longer ones far from it, where the air is
    // nearly a straight, even wind.
    const double fine = (quick ? 0.017 : 0.01) * size;
    const auto stepAt = [&](const glm::dvec3& p) {
        const glm::dvec3 out = glm::max(glm::max(lo - p, p - hi), glm::dvec3(0.0));
        return std::min(fine * (1.0 + 5.0 * glm::length(out) / size), 6.0 * fine);
    };
    lines.resize(through.size());
    parallelFor(static_cast<int>(through.size()), [&](int li) {
        const glm::dvec3& p0 = through[static_cast<std::size_t>(li)];
        // Start far enough upstream (and end far enough behind) that the
        // lines run off both edges of the picture, which is wide for a top view.
        const double margin = 0.7 * length + 1.6 * size;
        const double back = (p0.x - lo.x) + margin;
        glm::dvec3 p = p0 - back * wind;
        FlowLine line;
        line.points.push_back(p);
        line.time.push_back(0.0);
        line.speed.push_back(static_cast<float>(glm::length(flow(p))));
        const double travel = back + (hi.x - p0.x) + margin;
        for (double done = 0.0, step = stepAt(p); done < travel; done += step, step = stepAt(p)) {
            const glm::dvec3 v1 = flow(p);
            if (glm::length(v1) < 1e-6) break;
            const glm::dvec3 mid = p + 0.5 * step * glm::normalize(v1);
            const glm::dvec3 v2 = flow(mid);
            if (glm::length(v2) < 1e-6) break;
            const glm::dvec3 before = p;
            p += step * glm::normalize(v2);
            keepOutside(ext.bodies, p);
            line.time.push_back(line.time.back() + glm::length(p - before) / std::max(glm::length(v2), 0.05));
            line.points.push_back(p);
            line.turn.push_back(turnOf(p - before, wind, up));
            line.speed.push_back(static_cast<float>(glm::length(v2)));
        }
        lines[static_cast<std::size_t>(li)] = std::move(line);
    });
    return lines;
}

glm::vec2 SwirlSlice::at(float u, float v) const {
    if (empty()) return glm::vec2(0.0f);
    const float x = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(ny - 1), y = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(nUp - 1);
    const int i = std::min(static_cast<int>(x), ny - 2), j = std::min(static_cast<int>(y), nUp - 2);
    const float fx = x - static_cast<float>(i), fy = y - static_cast<float>(j);
    const auto value = [&](int a, int b) { return flow[static_cast<std::size_t>(b * ny + a)]; };
    return (1.0f - fy) * ((1.0f - fx) * value(i, j) + fx * value(i + 1, j)) + fy * ((1.0f - fx) * value(i, j + 1) + fx * value(i + 1, j + 1));
}

bool SwirlSlice::isSolid(float u, float v) const {
    if (empty()) return false;
    const int i = static_cast<int>(std::lround(std::clamp(u, 0.0f, 1.0f) * static_cast<float>(ny - 1)));
    const int j = static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(nUp - 1)));
    return solid[static_cast<std::size_t>(j * ny + i)] != 0;
}

SwirlSlice swirlSlice(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, bool quick) {
    SwirlSlice s;
    if (project.parts.empty()) return s;
    const Extent ext = measure(project);
    const double length = std::max(ext.hi.x - ext.lo.x, 1e-3);
    const double halfWidth = std::max(std::max(ext.hi.y, -ext.lo.y), 0.05 * length);
    const double a = alphaDeg * kPi / 180.0;
    const glm::dvec3 wind(std::cos(a), 0.0, std::sin(a));
    s.up = glm::dvec3(-std::sin(a), 0.0, std::cos(a));
    // Just behind the back corner of the wing tip, at its height, so the swirls
    // sit where the tips are, however swept or raised the wing.
    if (project.hasLiftingPart()) {
        const Part& wing = project.main();
        const glm::dvec3 tip = sectionPose(wing.wing, 1.0, false, wing.position).point(1.0, 0.0);
        s.origin = glm::dvec3(tip.x, 0.0, tip.z) + 0.25 * std::max(wing.wing.tipChord, 0.02 * halfWidth) * wind;
    } else {
        s.origin = 0.5 * (ext.lo + ext.hi);
        s.origin.y = 0.0;
    }
    s.reachY = 1.3 * halfWidth;
    s.reachUp = 0.72 * halfWidth;
    s.ny = quick ? 71 : 121;
    s.nUp = quick ? 41 : 67;
    s.flow.assign(static_cast<std::size_t>(s.ny * s.nUp), glm::vec2(0.0f));
    s.solid.assign(s.flow.size(), 0);
    // A real tip swirl has a core a few percent of the span wide.
    const double core = 0.035 * halfWidth;
    const std::vector<Source> sources = bodySources(ext.bodies);
    parallelFor(s.nUp, [&](int j) {
        for (int i = 0; i < s.ny; ++i) {
            const glm::dvec3 p = s.place(static_cast<float>(i) / static_cast<float>(s.ny - 1), static_cast<float>(j) / static_cast<float>(s.nUp - 1));
            const std::size_t at = static_cast<std::size_t>(j * s.ny + i);
            glm::dvec3 q = p;
            keepOutside(ext.bodies, q);
            s.solid[at] = q != p ? 1 : 0;
            const glm::dvec3 v = airVelocity(vortices, alphaDeg, p, core) - wind + std::cos(a) * sourceVelocity(sources, p);
            s.flow[at] = glm::vec2(static_cast<float>(v.y), static_cast<float>(glm::dot(v, s.up)));
        }
    });
    std::vector<float> speeds;
    speeds.reserve(s.flow.size());
    for (std::size_t k = 0; k < s.flow.size(); ++k) {
        if (!s.solid[k]) speeds.push_back(glm::length(s.flow[k]));
    }
    if (!speeds.empty()) {
        const auto nth = speeds.begin() + static_cast<std::ptrdiff_t>(0.995 * static_cast<double>(speeds.size() - 1));
        std::nth_element(speeds.begin(), nth, speeds.end());
        s.fastest = *nth;
    }
    return s;
}

std::vector<float> smoothToVertices(const Mesh& mesh, const std::vector<float>& perTriangle) {
    std::vector<float> sum(mesh.positions.size(), 0.0f), weight(mesh.positions.size(), 0.0f);
    for (std::size_t t = 0; t < perTriangle.size() && 3 * t + 2 < mesh.indices.size(); ++t) {
        const std::uint32_t* i = &mesh.indices[3 * t];
        const float area = glm::length(glm::cross(mesh.positions[i[1]] - mesh.positions[i[0]], mesh.positions[i[2]] - mesh.positions[i[0]])) + 1e-12f;
        for (int k = 0; k < 3; ++k) {
            sum[i[k]] += area * perTriangle[t];
            weight[i[k]] += area;
        }
    }
    for (std::size_t v = 0; v < sum.size(); ++v) sum[v] = weight[v] > 0.0f ? sum[v] / weight[v] : 0.0f;
    return sum;
}

std::vector<float> surfacePressure(const Project& project, const aero::AeroResult& result,
                                   const std::vector<std::shared_ptr<const aero::PanelAirfoil>>& sections, const Mesh& mesh,
                                   const std::vector<std::pair<std::uint32_t, std::uint32_t>>& partTriangles, double alphaDeg) {
    std::vector<float> cp(mesh.indices.size() / 3, 0.0f);
    if (project.parts.empty() || mesh.indices.empty()) return cp;
    const Extent ext = measure(project);
    const double length = std::max(ext.hi.x - ext.lo.x, 1e-3);
    const double size = std::max({length, ext.hi.y - ext.lo.y, ext.hi.z - ext.lo.z});
    const double a = alphaDeg * kPi / 180.0;
    const std::vector<LiftingVortex> vortices = liftingVortices(result);
    const bool hasWing = project.hasLiftingPart();
    const double core = hasWing ? std::max(0.08 * project.main().wing.tipChord, 0.004 * size) : 0.02 * size;
    const std::vector<Source> sources = bodySources(ext.bodies);
    const double bodyCore = hasWing ? std::max(core, 0.35 * project.main().wing.rootChord) : core;

    // Each strip's surface pressure along its chord, top and bottom, as
    // (x / chord, Cp) pairs, from its own solved section flow.
    struct StripCp {
        const aero::StripResult* strip = nullptr;
        glm::dvec3 up{0.0, 0.0, 1.0};
        std::vector<std::pair<double, double>> upper, lower;  // by rising x / chord
    };
    std::vector<StripCp> tables(result.strips.size());
    parallelFor(static_cast<int>(result.strips.size()), [&](int si) {
        const aero::StripResult& st = result.strips[static_cast<std::size_t>(si)];
        if (st.surface < 0 || st.surface >= static_cast<int>(project.parts.size())) return;
        const auto& af = static_cast<std::size_t>(st.surface) < sections.size() ? sections[static_cast<std::size_t>(st.surface)] : nullptr;
        if (!af || st.flow.sigma.empty()) return;
        StripCp& s = tables[static_cast<std::size_t>(si)];
        s.strip = &st;
        const glm::dvec3 span = st.edgeB - st.edgeA;
        if (glm::length(span) > 1e-12) {
            s.up = glm::cross(glm::dvec3(1.0, 0.0, 0.0), glm::normalize(span));
            if (s.up.z < 0.0 || (std::abs(s.up.z) < 1e-9 && s.up.y < 0.0)) s.up = -s.up;
        }
        const auto& nodes = af->nodes();
        std::size_t le = 0;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].x < nodes[le].x) le = i;
        }
        for (std::size_t i = 1; i + 1 < nodes.size(); ++i) {
            const glm::dvec2 t = nodes[i + 1] - nodes[i - 1];
            if (glm::length(t) < 1e-12) continue;
            const glm::dvec2 out = glm::normalize(glm::dvec2(t.y, -t.x));  // outward (Selig order)
            const glm::dvec2 v = af->velocity(st.flow, nodes[i] + 0.004 * out);
            const double c = std::clamp(st.sweepLift * (1.0 - glm::dot(v, v)), -6.0, 1.0);
            (i <= le ? s.upper : s.lower).emplace_back(nodes[i].x, c);
        }
        std::sort(s.upper.begin(), s.upper.end());
        std::sort(s.lower.begin(), s.lower.end());
    });
    std::vector<std::vector<StripCp>> byPart(project.parts.size());
    for (StripCp& s : tables) {
        if (s.strip) byPart[static_cast<std::size_t>(s.strip->surface)].push_back(std::move(s));
    }
    const auto lookup = [](const std::vector<std::pair<double, double>>& table, double x) {
        if (table.empty()) return 0.0;
        if (x <= table.front().first) return table.front().second;
        if (x >= table.back().first) return table.back().second;
        const auto it = std::lower_bound(table.begin(), table.end(), std::pair<double, double>(x, -1e30));
        const auto& hi = *it;
        const auto& lo = *(it - 1);
        const double f = (x - lo.first) / std::max(hi.first - lo.first, 1e-12);
        return lo.second + f * (hi.second - lo.second);
    };

    // Work in chunks of triangles, spread over the cores.
    struct Chunk {
        std::size_t part;
        std::uint32_t from, to;  // index range
    };
    std::vector<Chunk> chunks;
    for (std::size_t pi = 0; pi < project.parts.size() && pi < partTriangles.size(); ++pi) {
        const auto [first, count] = partTriangles[pi];
        const std::uint32_t end = std::min<std::uint32_t>(first + count, static_cast<std::uint32_t>(mesh.indices.size()));
        for (std::uint32_t k = first; k < end; k += 3 * 512) chunks.push_back({pi, k, std::min<std::uint32_t>(k + 3 * 512, end)});
    }
    parallelFor(static_cast<int>(chunks.size()), [&](int ci) {
        const std::size_t pi = chunks[static_cast<std::size_t>(ci)].part;
        const Part& part = project.parts[pi];
        const std::uint32_t first = chunks[static_cast<std::size_t>(ci)].from, last = chunks[static_cast<std::size_t>(ci)].to;
        for (std::uint32_t k = first; k + 2 < last; k += 3) {
            const std::uint32_t i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
            const glm::dvec3 c = (glm::dvec3(mesh.positions[i0]) + glm::dvec3(mesh.positions[i1]) + glm::dvec3(mesh.positions[i2])) / 3.0;
            glm::dvec3 n = glm::dvec3(mesh.normals[i0]) + glm::dvec3(mesh.normals[i1]) + glm::dvec3(mesh.normals[i2]);
            n = glm::length(n) > 1e-12 ? glm::normalize(n) : glm::dvec3(0.0, 0.0, 1.0);
            double value = 0.0;
            if (!part.bodyLike() && !byPart[pi].empty()) {
                // The nearest strip across the span (ignoring how far back it is).
                const StripCp* best = nullptr;
                double bestD = 1e30;
                for (const StripCp& s : byPart[pi]) {
                    glm::dvec3 d = c - s.strip->centre;
                    d.x = 0.0;
                    const double dd = glm::dot(d, d);
                    if (dd < bestD) {
                        bestD = dd;
                        best = &s;
                    }
                }
                const auto read = [&](const StripCp& s) {
                    const double chord = std::max(s.strip->chord, 1e-9);
                    const double x = (c.x - (s.strip->centre.x - 0.25 * chord)) / chord;
                    return lookup(glm::dot(n, s.up) >= 0.0 ? s.upper : s.lower, std::clamp(x, 0.0, 1.0));
                };
                value = read(*best);
                // Blend towards the next strip on that side, so the strips don't show as bands.
                const StripCp* next = nullptr;
                double nextD = 1e30, share = 0.0;
                glm::dvec3 off = c - best->strip->centre;
                off.x = 0.0;
                for (const StripCp& s : byPart[pi]) {
                    glm::dvec3 d = s.strip->centre - best->strip->centre;
                    d.x = 0.0;
                    const double dd = glm::dot(d, d);
                    if (dd < 1e-12 || dd >= nextD || glm::dot(d, off) <= 0.0) continue;
                    nextD = dd;
                    next = &s;
                    share = glm::dot(d, off) / dd;
                }
                if (next) value += std::clamp(share, 0.0, 1.0) * (read(*next) - value);
            } else {
                // Bodies: the air just outside the skin. The wing's swirl is smoothed
                // over a bigger core here, so the body doesn't show a hard-edged
                // patch where it passes close to the wing's root.
                const glm::dvec3 p = c + 0.01 * size * n;
                const glm::dvec3 v = airVelocity(vortices, alphaDeg, p, bodyCore) + std::cos(a) * sourceVelocity(sources, p);
                value = 1.0 - glm::dot(v, v);
            }
            cp[k / 3] = static_cast<float>(std::clamp(value, -6.0, 1.0));
        }
    });
    return cp;
}

}  // namespace aw
