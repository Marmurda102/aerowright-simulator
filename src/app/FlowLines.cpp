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

// If p is inside a body, moves it out to the skin, so that air lines slide around the body.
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

// Makes the air curve around bodies. Where a body gets wider it pushes air out, and where it gets
// narrower it pulls air in. This also keeps lines next to each other apart.
// (Kept as separate lists of plain numbers, so the computer can work on several at once.)
struct Sources {
    std::vector<float> x, y, z;
    std::vector<float> strength;  // how much air it pushes out (wind = 1) [m^2], over 4 pi
    std::vector<float> core2;     // no sudden jump closer than this [m], squared
};

Sources bodySources(const std::vector<BodyAt>& bodies) {
    Sources out;
    constexpr int kSlices = 60;
    for (const BodyAt& b : bodies) {
        const auto area = [&](double t) {
            const double sz = bodySection(b.shape, t).size;
            return 0.25 * kPi * b.shape.width * b.shape.height * sz * sz;
        };
        double before = area(0.0);
        const double core = 0.6 * b.shape.length / kSlices;
        for (int i = 0; i < kSlices; ++i) {
            const double t1 = (i + 1.0) / kSlices, tm = (i + 0.5) / kSlices;
            const double after = area(t1);
            const glm::dvec3 at = b.position + glm::dvec3(tm * b.shape.length, 0.0, bodySection(b.shape, tm).centreZ);
            out.x.push_back(static_cast<float>(at.x));
            out.y.push_back(static_cast<float>(at.y));
            out.z.push_back(static_cast<float>(at.z));
            out.strength.push_back(static_cast<float>((after - before) / (4.0 * kPi)));
            out.core2.push_back(static_cast<float>(core * core));
            before = after;
        }
    }
    return out;
}

glm::dvec3 sourceVelocity(const Sources& s, const glm::dvec3& p) {
    const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), pz = static_cast<float>(p.z);
    const float *x = s.x.data(), *y = s.y.data(), *z = s.z.data(), *strength = s.strength.data(), *core2 = s.core2.data();
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    const std::size_t n = s.x.size();
    for (std::size_t i = 0; i < n; ++i) {
        const float dx = px - x[i], dy = py - y[i], dz = pz - z[i];
        const float d2 = dx * dx + dy * dy + dz * dz + core2[i];
        const float k = strength[i] / (d2 * std::sqrt(d2));
        vx += k * dx;
        vy += k * dy;
        vz += k * dz;
    }
    return glm::dvec3(vx, vy, vz);
}

}  // namespace

std::vector<LiftingVortex> liftingVortices(const aero::AeroResult& result) {
    std::vector<LiftingVortex> v;
    v.reserve(result.strips.size());
    for (const auto& st : result.strips) v.push_back({st.edgeA, st.edgeB, st.circulation, st.surface, st.chord, st.attached});
    return v;
}

namespace {

// The air around the wings, set up so that it is quick to ask for its speed at many places.
// Strips beside each other share an edge, so their two trailing lines become one.
// (Kept as separate lists of plain numbers, so the computer can work on several at once.)
class WingAir {
public:
    WingAir(const std::vector<LiftingVortex>& vortices, double alphaDeg) {
        const double a = alphaDeg * kPi / 180.0;
        wind_ = glm::dvec3(std::cos(a), 0.0, std::sin(a));
        for (const LiftingVortex& h : vortices) {
            if (h.circulation == 0.0) continue;
            const auto add = [](std::vector<float>& list, double v) { list.push_back(static_cast<float>(v)); };
            add(ax_, h.a.x), add(ay_, h.a.y), add(az_, h.a.z);
            add(bx_, h.b.x), add(by_, h.b.y), add(bz_, h.b.z);
            add(spin_, h.circulation / (4.0 * kPi));
            add(chord_, h.chord);
            trail(h.a, h.circulation);
            trail(h.b, -h.circulation);
        }
    }

    [[nodiscard]] glm::dvec3 speedAt(const glm::dvec3& p, double core) const {
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), pz = static_cast<float>(p.z);
        const float core2 = static_cast<float>(core * core);
        glm::vec3 v(0.0f);
        addStrips(v, px, py, pz, core2, 0, spin_.size());
        return wind_ + fromTrails(px, py, pz, core2) + glm::dvec3(v);
    }

    // The same, but better close to a wing. There, the lift is spread over the chord, as on a real
    // wing, so the air speeds up over the top and slows down underneath.
    [[nodiscard]] glm::dvec3 speedNearWings(const glm::dvec3& p, double core, bool quick) const {
        const int pieces = quick ? 4 : 7;
        float weight[8], total = 0.0f;
        for (int i = 0; i < pieces; ++i) {
            const float x = (static_cast<float>(i) + 0.5f) / static_cast<float>(pieces);
            weight[i] = std::sqrt((1.0f - x) / x);
            total += weight[i];
        }
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), pz = static_cast<float>(p.z);
        const float core2 = static_cast<float>(core * core);
        glm::vec3 v(0.0f);
        // Runs of strips that are far away are added as they are, the others piece by piece.
        std::size_t from = 0;
        const std::size_t n = spin_.size();
        for (std::size_t i = 0; i < n; ++i) {
            const float dx = px - 0.5f * (ax_[i] + bx_[i]), dy = py - 0.5f * (ay_[i] + by_[i]), dz = pz - 0.5f * (az_[i] + bz_[i]);
            if (dx * dx + dy * dy + dz * dz > 9.0f * chord_[i] * chord_[i]) continue;
            addStrips(v, px, py, pz, core2, from, i);
            from = i + 1;
            const float soft = std::max(static_cast<float>(core), 0.7f * chord_[i] / static_cast<float>(pieces));
            for (int k = 0; k < pieces; ++k) {
                const float back = ((static_cast<float>(k) + 0.5f) / static_cast<float>(pieces) - 0.25f) * chord_[i];
                glm::vec3 piece(0.0f);
                addStrips(piece, px - back, py, pz, soft * soft, i, i + 1);
                v += weight[k] / total * piece;
            }
        }
        addStrips(v, px, py, pz, core2, from, n);
        return wind_ + fromTrails(px, py, pz, core2) + glm::dvec3(v);
    }

private:
    void trail(const glm::dvec3& from, double spin) {
        const float x = static_cast<float>(from.x), y = static_cast<float>(from.y), z = static_cast<float>(from.z);
        const float s = static_cast<float>(spin / (4.0 * kPi));
        for (std::size_t i = 0; i < tx_.size(); ++i) {
            if (tx_[i] == x && ty_[i] == y && tz_[i] == z) {
                tspin_[i] += s;
                return;
            }
        }
        tx_.push_back(x), ty_.push_back(y), tz_.push_back(z), tspin_.push_back(s);
    }
    // The air moved by the lines along strips first to last - 1. (Biot-Savart, as segmentVelocity
    // in Vlm.cpp)
    void addStrips(glm::vec3& v, float px, float py, float pz, float core2, std::size_t first, std::size_t last) const {
        const float *ax = ax_.data(), *ay = ay_.data(), *az = az_.data(), *bx = bx_.data(), *by = by_.data(), *bz = bz_.data(), *spin = spin_.data();
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        for (std::size_t i = first; i < last; ++i) {
            const float ux = px - ax[i], uy = py - ay[i], uz = pz - az[i];  // from a to the point
            const float wx = px - bx[i], wy = py - by[i], wz = pz - bz[i];  // from b
            const float lx = bx[i] - ax[i], ly = by[i] - ay[i], lz = bz[i] - az[i];
            const float cx = uy * wz - uz * wy, cy = uz * wx - ux * wz, cz = ux * wy - uy * wx;
            const float du = 1.0f / std::sqrt(ux * ux + uy * uy + uz * uz + 1e-18f), dw = 1.0f / std::sqrt(wx * wx + wy * wy + wz * wz + 1e-18f);
            const float ends = lx * (ux * du - wx * dw) + ly * (uy * du - wy * dw) + lz * (uz * du - wz * dw);
            const float k = spin[i] * ends / (cx * cx + cy * cy + cz * cz + core2 * (lx * lx + ly * ly + lz * lz) + 1e-30f);
            vx += k * cx;
            vy += k * cy;
            vz += k * cz;
        }
        v += glm::vec3(vx, vy, vz);
    }
    // The air moved by all the trailing lines. Each runs straight back without end.
    [[nodiscard]] glm::dvec3 fromTrails(float px, float py, float pz, float core2) const {
        const float *x = tx_.data(), *y = ty_.data(), *z = tz_.data(), *spin = tspin_.data();
        float vy = 0.0f, vz = 0.0f;
        const std::size_t n = tx_.size();
        for (std::size_t i = 0; i < n; ++i) {
            const float dx = px - x[i], dy = py - y[i], dz = pz - z[i];
            const float r2 = dy * dy + dz * dz;
            const float k = spin[i] * (1.0f + dx / std::sqrt(dx * dx + r2 + 1e-18f)) / (r2 + core2);
            vy += k * dz;
            vz -= k * dy;
        }
        return glm::dvec3(0.0, vy, vz);
    }

    glm::dvec3 wind_{1.0, 0.0, 0.0};
    std::vector<float> ax_, ay_, az_, bx_, by_, bz_, spin_, chord_;  // the strips
    std::vector<float> tx_, ty_, tz_, tspin_;                        // the trailing lines
};

}  // namespace

glm::dvec3 airVelocity(const std::vector<LiftingVortex>& vortices, double alphaDeg, const glm::dvec3& p, double core) {
    return WingAir(vortices, alphaDeg).speedAt(p, core);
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

// Which way the air is going, from -1 (down) to +1 (up). 2.5 degrees already gives full colour, so
// the strong colours stay close to the plane.
float turnOf(const glm::dvec3& d, const glm::dvec3& wind, const glm::dvec3& up) {
    return static_cast<float>(std::clamp(std::atan2(glm::dot(d, up), std::max(std::abs(glm::dot(d, wind)), 1e-12)) / 0.044, -1.0, 1.0));
}

// ---- The 3D view's sheet of air ----

// One half of a wing or tail. Fins stand upright, so they are left out.
struct WingHalf {
    const Part* part = nullptr;
    int index = 0;
    bool left = false;
    double y0 = 0.0, y1 = 0.0;  // the inner end and the tip
    std::vector<const LiftingVortex*> strips;

    [[nodiscard]] bool covers(double y) const { return (y - y0) * (y - y1) <= 0.0; }
    [[nodiscard]] SectionPose at(double y) const {
        return sectionPose(part->wing, std::clamp((y - y0) / (y1 - y0), 0.0, 1.0), left, part->position);
    }
    // How much of the chord the air follows at y. Less than 1 in a stall.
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

// Keeps a line on its own side of the wing, top or bottom. In a stall, the line on top leaves the
// skin and goes straight back over the dead air.
class WingSkins {
public:
    WingSkins(const std::vector<WingHalf>& halves, const glm::dvec3& wind) : halves_(halves), wind_(wind), side_(halves.size(), 0) {}

    void choose(std::size_t half, int side) { side_[half] = side; }

    // The chord of the wing that p is next to, or 0 if there is none.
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
            constexpr double kGap = 0.012;  // a little off the skin, so that the line can be seen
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
                                 double core, bool quick, const std::atomic<bool>* giveUp) {
    const glm::dvec3 lo = ext.lo, hi = ext.hi, centre = 0.5 * (lo + hi);
    const double length = std::max(hi.x - lo.x, 1e-3);
    const double size = std::max({length, hi.y - lo.y, hi.z - lo.z});
    const double halfWidth = std::max(std::max(hi.y, -lo.y), 0.05 * length);
    const double a = alphaDeg * kPi / 180.0;
    const glm::dvec3 wind(std::cos(a), 0.0, std::sin(a)), up(-std::sin(a), 0.0, std::cos(a));
    const Sources sources = bodySources(ext.bodies);
    const std::vector<WingHalf> halves = wingHalves(project, vortices);
    const WingAir air(vortices, alphaDeg);
    const auto flow = [&](const glm::dvec3& p) { return air.speedNearWings(p, core, quick) + std::cos(a) * sourceVelocity(sources, p); };
    // The wing the air meets first at y: the one with the longest chord, not the tail.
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
    // Long steps far away, short ones near a wing.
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
        for (int k = 0; k < 6000 && !stop(p) && !(giveUp && *giveUp); ++k) {
            const double step = stepAt(p, beside);
            const glm::dvec3 v1 = flow(p);
            if (glm::length(v1) < 1e-6) return;
            const glm::dvec3 v2 = flow(p + 0.5 * step * glm::normalize(v1));
            // Air slows down a lot under the nose. Keep it moving back.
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

    // Where a line has to start so that it hits the wing exactly at its front edge: guess, follow
    // it, and correct by how far it missed.
    constexpr int kCount = 38;  // an even number, so that no line hits the nose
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
    // The other lines, around the body and past the tips, stay level with the nearest one that
    // does meet the wing.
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
        // The line splits here: one half goes over the top, the other underneath.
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
                                      bool quick, const std::atomic<bool>* stop) {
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
    const Sources sources = bodySources(ext.bodies);
    const WingAir air(vortices, alphaDeg);
    const auto flow = [&](const glm::dvec3& p) { return air.speedAt(p, core) + std::cos(a) * sourceVelocity(sources, p); };

    if (view == TunnelView::Nose || view == TunnelView::Back) return lines;  // those show the swirl (swirlSlice)
    if (view == TunnelView::Sheet3d) return sheetLines(project, vortices, alphaDeg, ext, core, quick, stop);

    // Side, top and bottom: lines that start evenly spaced, and are followed from in front of the
    // plane to behind it.
    std::vector<glm::dvec3> through;  // points on the lines, near the plane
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
    // Short steps near the plane, long ones far away where the wind is even.
    const double fine = (quick ? 0.017 : 0.01) * size;
    const auto stepAt = [&](const glm::dvec3& p) {
        const glm::dvec3 out = glm::max(glm::max(lo - p, p - hi), glm::dvec3(0.0));
        return std::min(fine * (1.0 + 5.0 * glm::length(out) / size), 6.0 * fine);
    };
    lines.resize(through.size());
    parallelFor(static_cast<int>(through.size()), [&](int li) {
        const glm::dvec3& p0 = through[static_cast<std::size_t>(li)];
        // Start and end far enough away for the lines to reach the edges of the picture.
        const double margin = 0.7 * length + 1.6 * size;
        const double back = (p0.x - lo.x) + margin;
        glm::dvec3 p = p0 - back * wind;
        FlowLine line;
        line.points.push_back(p);
        line.time.push_back(0.0);
        line.speed.push_back(static_cast<float>(glm::length(flow(p))));
        const double travel = back + (hi.x - p0.x) + margin;
        for (double done = 0.0, step = stepAt(p); done < travel && !(stop && *stop); done += step, step = stepAt(p)) {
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
    // Just behind the wing tips, so the swirls sit where the tips are.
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
    // The middle of a real swirl is a few percent of the span wide.
    const double core = 0.035 * halfWidth;
    const Sources sources = bodySources(ext.bodies);
    const WingAir air(vortices, alphaDeg);
    parallelFor(s.nUp, [&](int j) {
        for (int i = 0; i < s.ny; ++i) {
            const glm::dvec3 p = s.place(static_cast<float>(i) / static_cast<float>(s.ny - 1), static_cast<float>(j) / static_cast<float>(s.nUp - 1));
            const std::size_t at = static_cast<std::size_t>(j * s.ny + i);
            glm::dvec3 q = p;
            keepOutside(ext.bodies, q);
            s.solid[at] = q != p ? 1 : 0;
            const glm::dvec3 v = air.speedAt(p, core) - wind + std::cos(a) * sourceVelocity(sources, p);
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
    const Sources sources = bodySources(ext.bodies);
    const double bodyCore = hasWing ? std::max(core, 0.35 * project.main().wing.rootChord) : core;

    // The pressure along each strip, top and bottom: how far back, and how much.
    struct StripCp {
        const aero::StripResult* strip = nullptr;
        glm::dvec3 up{0.0, 0.0, 1.0};
        std::vector<std::pair<double, double>> upper, lower;  // from front to back
    };
    std::vector<StripCp> tables(result.strips.size());
    parallelFor(static_cast<int>(result.strips.size()), [&](int si) {
        const aero::StripResult& st = result.strips[static_cast<std::size_t>(si)];
        if (st.surface < 0 || st.surface >= static_cast<int>(project.parts.size())) return;
        const auto& af = static_cast<std::size_t>(st.surface) < sections.size() ? sections[static_cast<std::size_t>(st.surface)] : nullptr;
        if (!af || st.flow.sigma.empty()) return;
        const std::vector<glm::dvec2> speed = af->skinVelocity(st.flow);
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
            const glm::dvec2 v = speed[i];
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

    const WingAir air(vortices, alphaDeg);
    // Share the triangles between the computer's cores.
    struct Chunk {
        std::size_t part;
        std::uint32_t from, to;  // which triangles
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
                // Blend with the next strip, so the strips can't be seen in the colours.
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
                // Bodies: from the speed of the air just outside the skin. The wing's swirl is
                // smoothed more here, so there is no hard edge where the wing meets the body.
                const glm::dvec3 p = c + 0.01 * size * n;
                const glm::dvec3 v = air.speedAt(p, bodyCore) + std::cos(a) * sourceVelocity(sources, p);
                value = 1.0 - glm::dot(v, v);
            }
            cp[k / 3] = static_cast<float>(std::clamp(value, -6.0, 1.0));
        }
    });
    return cp;
}

}  // namespace aw
