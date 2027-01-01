#include "solvers/aero/Vlm.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <glm/geometric.hpp>

#include "core/Parallel.h"

namespace aw::aero {
namespace {

constexpr double kPi = 3.14159265358979323846;

// The angle at which a curved airfoil makes no lift, from the shape of its middle line. (thin
// airfoil theory)
double zeroLiftAngle(const Naca4Params& af) {
    constexpr int kSteps = 400;
    double sum = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        const double th = (i + 0.5) * kPi / kSteps;
        const double x = 0.5 * (1.0 - std::cos(th));
        sum += naca4CamberSlope(af, x) * (std::cos(th) - 1.0);
    }
    return -sum / kSteps;
}

}  // namespace

double sweepLiftFactor(double leadingEdgeSweepDeg, double thickness) {
    // Read off a published chart: how much of its best lift a wing keeps at a sweep of 0, 10 ...
    // 60 degrees, for blunt to sharp noses. Every line starts at 0.90.
    constexpr int kLines = 7, kSweeps = 7;
    constexpr double kDy[kLines] = {1.4, 1.6, 1.8, 2.0, 2.2, 2.4, 2.5};
    constexpr double kLift[kLines][kSweeps] = {
        {0.90, 0.925, 0.965, 1.025, 1.10, 1.195, 1.30}, {0.90, 0.920, 0.960, 0.995, 1.05, 1.110, 1.19},
        {0.90, 0.915, 0.935, 0.950, 0.97, 0.995, 1.03}, {0.90, 0.900, 0.895, 0.890, 0.885, 0.880, 0.87},
        {0.90, 0.895, 0.870, 0.845, 0.815, 0.780, 0.735}, {0.90, 0.890, 0.850, 0.805, 0.755, 0.690, 0.60},
        {0.90, 0.870, 0.835, 0.795, 0.735, 0.655, 0.525},
    };
    const double dy = std::clamp(26.0 * thickness, kDy[0], kDy[kLines - 1]);  // how sharp the nose of a NACA airfoil is
    const double at = std::clamp(std::abs(leadingEdgeSweepDeg) / 10.0, 0.0, kSweeps - 1.0);
    const int j = std::min(static_cast<int>(at), kSweeps - 2);
    int i = 0;
    while (i < kLines - 2 && dy > kDy[i + 1]) ++i;
    const double u = (dy - kDy[i]) / (kDy[i + 1] - kDy[i]), v = at - j;
    const auto along = [&](int line) { return kLift[line][j] + v * (kLift[line][j + 1] - kLift[line][j]); };
    return (along(i) + u * (along(i + 1) - along(i))) / 0.90;
}

glm::dvec3 segmentVelocity(const glm::dvec3& a, const glm::dvec3& b, const glm::dvec3& p, double core) {
    const glm::dvec3 r1 = p - a, r2 = p - b, r0 = b - a;
    const glm::dvec3 c = glm::cross(r1, r2);
    const double c2 = glm::dot(c, c);
    const double l1 = glm::length(r1), l2 = glm::length(r2);
    if (l1 < 1e-12 || l2 < 1e-12) return glm::dvec3(0.0);
    const double r02 = glm::dot(r0, r0);
    const double k = glm::dot(r0, r1 / l1 - r2 / l2) / (4.0 * kPi * (c2 + core * core * r02));
    return k * c;
}

glm::dvec3 VortexLattice::horseshoe(const Panel& p, const glm::dvec3& at) const {
    const glm::dvec3 far(farDistance_, 0.0, 0.0);
    return segmentVelocity(p.a + far, p.a, at, core_) + segmentVelocity(p.a, p.b, at, core_) +
           segmentVelocity(p.b, p.b + far, at, core_);
}

void VortexLattice::build(const std::vector<SurfaceInput>& surfaces, int spanPanels, int chordPanels) {
    surfaces_ = surfaces;
    lu_ = DenseLu{};  // an empty design must forget the old shape
    panels_.clear();
    strips_.clear();
    double size = 0.0;
    for (const auto& s : surfaces_) size = std::max({size, s.wing.span, s.wing.rootChord, glm::length(s.origin)});
    farDistance_ = 200.0 * std::max(size, 0.1);

    for (int si = 0; si < static_cast<int>(surfaces_.size()); ++si) {
        const SurfaceInput& surf = surfaces_[static_cast<std::size_t>(si)];
        const int nSpan = std::max(4, spanPanels);
        const double alphaL0 = zeroLiftAngle(surf.airfoil);
        // Tilting a slice of a raised wing also slides it sideways a little. The two halves must
        // still meet exactly in the middle. If they miss each other by a hair, the drag from lift
        // comes out far too low.
        const bool meets = surf.mirror && std::abs(surf.origin.y) < 1e-6;
        for (int side = 0; side < (surf.mirror ? 2 : 1); ++side) {
            const bool left = side == 1;
            const int firstStrip = static_cast<int>(strips_.size());
            for (int k = 0; k < nSpan; ++k) {
                // Narrow strips at the middle and the tips, where the lift changes fastest.
                const double e0 = 0.5 * (1.0 - std::cos(kPi * k / nSpan));
                const double e1 = 0.5 * (1.0 - std::cos(kPi * (k + 1) / nSpan));
                const double em = 0.5 * (e0 + e1);
                const SectionPose p0 = sectionPose(surf.wing, e0, left, surf.origin);
                const SectionPose p1 = sectionPose(surf.wing, e1, left, surf.origin);
                const SectionPose pm = sectionPose(surf.wing, em, left, surf.origin);
                Strip strip;
                strip.surface = si;
                strip.left = left;
                strip.twin = left ? firstStrip - nSpan + k : -1;
                strip.spanPosition = pm.halfSpanPosition;
                strip.chord = pm.chord;
                glm::dvec3 across = p1.leadingEdge - p0.leadingEdge;
                const double back = across.x;
                across.x = 0.0;
                strip.width = glm::length(across);
                strip.sweepLift = sweepLiftFactor(std::atan2(std::abs(back), strip.width) * 180.0 / kPi, surf.airfoil.thickness);
                strip.centre = pm.point(0.25, 0.0);
                strip.chordDir = pm.chordDir;
                strip.upDir = pm.upDir;
                strip.zeroLiftAngle = alphaL0;
                const int stripIndex = static_cast<int>(strips_.size());
                strips_.push_back(strip);
                for (int m = 0; m < chordPanels; ++m) {
                    const double x0 = 0.5 * (1.0 - std::cos(kPi * m / chordPanels));
                    const double x1 = 0.5 * (1.0 - std::cos(kPi * (m + 1) / chordPanels));
                    const double xb = x0 + 0.25 * (x1 - x0), xc = x0 + 0.75 * (x1 - x0);
                    Panel pan;
                    pan.a = p0.point(xb, 0.0);
                    pan.b = p1.point(xb, 0.0);
                    if (meets && k == 0) pan.a.y = 0.0;
                    pan.control = pm.point(xc, 0.0);
                    const glm::dvec3 along = pm.point(x1, 0.0) - pm.point(x0, 0.0);
                    glm::dvec3 nrm = glm::normalize(glm::cross(along, pan.b - pan.a));
                    if (glm::dot(nrm, pm.upDir) < 0.0) {
                        std::swap(pan.a, pan.b);  // so that lift comes out pointing up
                        nrm = -nrm;
                    }
                    // The air has to follow the curve of the airfoil, not a flat plate.
                    const double slope = naca4CamberSlope(surf.airfoil, xc);
                    pan.normal = glm::normalize(nrm - slope * glm::normalize(along));
                    pan.strip = stripIndex;
                    if (m == 0) {
                        // The wake leaves from the same line whatever the tilt, so strips next to
                        // each other meet exactly.
                        Strip& st = strips_[static_cast<std::size_t>(stripIndex)];
                        const glm::dvec3 qa = p0.point(0.25, 0.0), qb = p1.point(0.25, 0.0);
                        const bool swapped = glm::dot(pan.b - pan.a, qb - qa) < 0.0;
                        const glm::dvec3 &ea = swapped ? qb : qa, &eb = swapped ? qa : qb;
                        st.edgeA = glm::dvec3(pan.a.x, ea.y, ea.z);
                        st.edgeB = glm::dvec3(pan.b.x, eb.y, eb.z);
                    }
                    panels_.push_back(pan);
                }
            }
        }
    }

    // Right beside a line of spinning air its speed would shoot up to infinity. Fading it out very
    // close by keeps the numbers sensible for a tail that sits in the wing's wake.
    core_ = surfaces_.empty() ? 1e-4 : 0.002 * surfaces_.front().wing.rootChord;

    const int n = static_cast<int>(panels_.size());
    std::vector<double> a(static_cast<std::size_t>(n) * n);
    parallelFor(n, [&](int i) {
        for (int j = 0; j < n; ++j) {
            a[static_cast<std::size_t>(i) * n + j] = glm::dot(horseshoe(panels_[static_cast<std::size_t>(j)], panels_[static_cast<std::size_t>(i)].control),
                                                             panels_[static_cast<std::size_t>(i)].normal);
        }
    });
    if (n > 0) lu_.factor(std::move(a), n);
    if (!lu_.ok()) return;

    for (int c = 0; c < 2; ++c) {
        const glm::dvec3 wind = c == 0 ? glm::dvec3(1.0, 0.0, 0.0) : glm::dvec3(0.0, 0.0, 1.0);
        cases_[c].spin.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) cases_[c].spin[static_cast<std::size_t>(i)] = -glm::dot(wind, panels_[static_cast<std::size_t>(i)].normal);
        lu_.solve(cases_[c].spin);
        cases_[c].speed.assign(static_cast<std::size_t>(n), wind);
    }
    parallelFor(n, [&](int i) {
        const Panel& p = panels_[static_cast<std::size_t>(i)];
        const glm::dvec3 mid = 0.5 * (p.a + p.b);
        for (int j = 0; j < n; ++j) {
            const glm::dvec3 v = horseshoe(panels_[static_cast<std::size_t>(j)], mid);
            for (Case& c : cases_) c.speed[static_cast<std::size_t>(i)] += c.spin[static_cast<std::size_t>(j)] * v;
        }
    });
}

AeroResult VortexLattice::solve(const FlowConditions& flow, int cores) const {
    AeroResult res;
    if (!ready()) return res;
    const int n = static_cast<int>(panels_.size());
    const double alpha = flow.alphaDeg * kPi / 180.0;
    const glm::dvec3 vinf(std::cos(alpha), 0.0, std::sin(alpha));
    std::vector<double> gam(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) gam[static_cast<std::size_t>(i)] = vinf.x * cases_[0].spin[static_cast<std::size_t>(i)] + vinf.z * cases_[1].spin[static_cast<std::size_t>(i)];

    // The force on each strip: its spin times the speed of the air across it. (Kutta-Joukowski)
    std::vector<glm::dvec3> stripForce(strips_.size(), glm::dvec3(0.0));
    std::vector<glm::dvec3> stripTwist(strips_.size(), glm::dvec3(0.0));  // twist of each strip about its own 25% point
    std::vector<double> stripGamma(strips_.size(), 0.0);
    for (int i = 0; i < n; ++i) {
        const Panel& p = panels_[static_cast<std::size_t>(i)];
        const glm::dvec3 mid = 0.5 * (p.a + p.b);
        const glm::dvec3 v = vinf.x * cases_[0].speed[static_cast<std::size_t>(i)] + vinf.z * cases_[1].speed[static_cast<std::size_t>(i)];
        const glm::dvec3 f = 2.0 * gam[static_cast<std::size_t>(i)] * glm::cross(v, p.b - p.a);
        stripForce[static_cast<std::size_t>(p.strip)] += f;
        stripTwist[static_cast<std::size_t>(p.strip)] += glm::cross(mid - strips_[static_cast<std::size_t>(p.strip)].centre, f);
        stripGamma[static_cast<std::size_t>(p.strip)] += gam[static_cast<std::size_t>(i)];
    }

    // The drag that comes from making lift. Every strip leaves spinning air behind it, which
    // pushes the air down. It is measured far behind the plane, where it is most accurate.
    // (Trefftz plane)
    std::vector<double> stripInduced(strips_.size(), 0.0);
    {
        const auto wake = [&](const glm::dvec3& c, const glm::dvec3& p) {
            const double ry = p.y - c.y, rz = p.z - c.z;
            const double r2 = ry * ry + rz * rz + 1e-12;
            return glm::dvec3(0.0, -rz, ry) / (2.0 * kPi * r2);  // the spin of one trailing line
        };
        for (std::size_t k = 0; k < strips_.size(); ++k) {
            const Strip& sk = strips_[k];
            const glm::dvec3 mid = 0.5 * (sk.edgeA + sk.edgeB);
            glm::dvec3 v(0.0);
            for (std::size_t j = 0; j < strips_.size(); ++j) {
                v += stripGamma[j] * (wake(strips_[j].edgeB, mid) - wake(strips_[j].edgeA, mid));
            }
            glm::dvec3 span = sk.edgeB - sk.edgeA;
            span.x = 0.0;
            const double ds = glm::length(span);
            if (ds < 1e-12) continue;
            const glm::dvec3 nrm = glm::cross(glm::dvec3(1.0, 0.0, 0.0), span / ds);
            stripInduced[k] = -stripGamma[k] * glm::dot(v, nrm) * ds;
        }
    }

    // The wing tells each strip what angle the air really meets it at. The airfoil then gives the
    // real lift and drag at that angle.
    const double q = 0.5 * flow.density * flow.speed * flow.speed;
    glm::dvec3 total(0.0), moment(0.0);
    double induced = 0.0, profile = 0.0, liftingSpan = 0.0, stalledSpan = 0.0;
    res.strips.resize(strips_.size());
    // First the airfoils, which take the most time. The cores share them.
    struct Pull {
        glm::dvec3 lift{0.0}, liftDir{0.0};
        double cl = 0.0;  // before the airfoil has its say
    };
    std::vector<Pull> pulls(strips_.size());
    parallelFor(static_cast<int>(strips_.size()), [&](int index) {
        const std::size_t k = static_cast<std::size_t>(index);
        const Strip& st = strips_[k];
        StripResult& out = res.strips[k];
        out.surface = st.surface;
        out.left = st.left;
        out.spanPosition = st.spanPosition;
        out.centre = st.centre;
        out.chord = st.chord;
        out.width = st.width;
        const double area = st.chord * st.width;
        const glm::dvec3 f = stripForce[k];
        const glm::dvec3 fLift = f - glm::dot(f, vinf) * vinf;
        // Which way lift points: across the wind, and up.
        glm::dvec3 liftDir = glm::cross(vinf, glm::cross(st.upDir, st.chordDir));
        if (glm::length(liftDir) < 1e-9) liftDir = st.upDir;
        liftDir = glm::normalize(liftDir);
        if (glm::dot(liftDir, st.upDir) < 0.0) liftDir = -liftDir;
        const double clLattice = glm::dot(fLift, liftDir) / area;
        const double alphaEff = st.zeroLiftAngle + clLattice / (2.0 * kPi);
        pulls[k] = {fLift, liftDir, clLattice};
        out.alphaEffective = alphaEff * 180.0 / kPi;
        out.reynolds = flow.speed * st.chord / flow.kinematicViscosity;

        const SurfaceInput& surf = surfaces_[static_cast<std::size_t>(st.surface)];
        if (st.twin >= 0) return;  // copied from its mirror image below
        if (surf.section && surf.section->valid()) {
            // A swept wing stalls earlier. Tests on small models don't show this (NACA RM L6L20a),
            // so it fades in between 1 and 4 million Reynolds.
            const double full = std::clamp(std::log(std::max(out.reynolds, 1.0) / 1e6) / std::log(4.0), 0.0, 1.0);
            out.sweepLift = 1.0 + full * (st.sweepLift - 1.0);
            const double alphaSection = st.zeroLiftAngle + clLattice / (2.0 * kPi * out.sweepLift);
            const SectionResult sec = surf.section->solve(alphaSection * 180.0 / kPi, out.reynolds, &out.flow);
            out.cl = out.sweepLift * sec.cl;
            out.cd = sec.cd;
            out.attached = sec.attached;
        } else {
            out.cl = clLattice;
        }
    }, cores);
    for (std::size_t k = 0; k < strips_.size(); ++k) {
        const Strip& st = strips_[k];
        StripResult& out = res.strips[k];
        const auto& [fLift, liftDir, clLattice] = pulls[k];
        const double area = st.chord * st.width;
        if (st.twin >= 0) {
            const StripResult& tw = res.strips[static_cast<std::size_t>(st.twin)];
            out.cl = tw.cl;
            out.cd = tw.cd;
            out.attached = tw.attached;
            out.sweepLift = tw.sweepLift;
            out.flow = tw.flow;
        }
        // Use the airfoil's real lift, and scale the drag from lift to match.
        const double ratio = std::abs(clLattice) > 0.05 ? std::clamp(out.cl / clLattice, -2.0, 2.0) : 1.0;
        out.edgeA = st.edgeA;
        out.edgeB = st.edgeB;
        out.circulation = ratio * stripGamma[k];
        const glm::dvec3 fFinal = fLift + (out.cl - clLattice) * area * liftDir + ratio * stripInduced[k] * vinf + out.cd * area * vinf;
        total += fFinal;
        // Lift doesn't pull exactly 25% back. A curved airfoil also turns its nose down, and short
        // or swept wings carry their lift somewhere else.
        moment += glm::cross(st.centre - flow.referencePoint, fFinal) + ratio * stripTwist[k];
        induced += ratio * stripInduced[k];
        profile += out.cd * area;
        if (std::abs(clLattice) > 0.05) {
            liftingSpan += st.width;
            if (out.attached < 0.8) stalledSpan += st.width;
        }
    }

    const glm::dvec3 liftAxis(-std::sin(alpha), 0.0, std::cos(alpha));
    const double s = std::max(flow.referenceArea, 1e-12);
    res.cl = glm::dot(total, liftAxis) / s;
    res.cd = glm::dot(total, vinf) / s;
    res.cdi = induced / s;
    res.cdp = profile / s;
    res.cm = moment.y / (s * std::max(flow.referenceChord, 1e-12));
    res.dynamicPressure = q;
    res.lift = res.cl * q * s;
    res.drag = res.cd * q * s;
    res.inducedDrag = res.cdi * q * s;
    res.profileDrag = res.cdp * q * s;
    res.pitchingMoment = res.cm * q * s * flow.referenceChord;
    res.stalledShare = liftingSpan > 0.0 ? stalledSpan / liftingSpan : 0.0;
    res.ok = std::isfinite(res.cl) && std::isfinite(res.cd);
    return res;
}

}  // namespace aw::aero
