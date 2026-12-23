#include "solvers/aero/Airfoil2d.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

namespace aw::aero {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Boundary layer correlations ------------------------------------------------

// Thwaites / Cebeci-Bradshaw: shape factor H and shear l from lambda.
double thwaitesH(double lam) {
    if (lam >= 0.0) return 2.61 - 3.75 * lam + 5.24 * lam * lam;
    return 2.088 + 0.0731 / (lam + 0.14);
}
// Head's method: H1 = G(H) and its inverse, and the entrainment F(H1).
double headH1(double h) {
    if (h <= 1.6) return 3.3 + 0.8234 * std::pow(h - 1.1, -1.287);
    return 3.3 + 1.5501 * std::pow(h - 0.6778, -3.064);
}
double headH(double h1) {
    h1 = std::max(h1, 3.3001);
    if (h1 >= 5.3) return 1.1 + 0.86 * std::pow(h1 - 3.3, -0.777);
    return 0.6778 + 1.1536 * std::pow(h1 - 3.3, -0.326);
}
double headF(double h1) { return 0.0306 * std::pow(std::max(h1 - 3.0, 1e-3), -0.6169); }

// Lift lost to separation beyond the Kirchhoff formula. That formula keeps the
// lift climbing on curved airfoils long after a real one has stalled (a real
// NACA 4412 peaks near 14-15 degrees; without this ours was still rising at
// 24), because it leaves out how the thick wake straightens the airfoil's
// curve as the outer air sees it. Fitted to the measured lift curves of the
// NACA 0012, 2412, 2415 and 4412 at Re 3 to 9 million in Abbott & von
// Doenhoff, "Theory of Wing Sections" (1959), so it is a correction from
// experiments, not a prediction:
//   - every airfoil: a drop once the air has left the rear quarter;
//   - curved (camberLift = its lift at zero degrees) and thick ones: a loss
//     that builds up as the separation creeps forward from the trailing edge.
// f is the share of the chord still attached. At model-aircraft Reynolds
// numbers the boundary layer alone already stalls a gently curved airfoil on
// time, so it fades out there (to half for strongly curved ones).
double smoothStep(double e0, double e1, double x) {
    const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
double stallLoss(double f, double cl, double camberLift, double thickness, double re) {
    const double withCamber = cl * camberLift > 0.0 ? smoothStep(0.0, 0.3, std::abs(cl)) : 0.0;
    const double curve = std::min(0.11 * std::pow(std::abs(camberLift) / 0.5, 1.5), 0.25) * withCamber;
    const double thick = std::clamp(thickness - 0.12, 0.0, 0.06);
    const double creeping = (curve + thick) * (1.0 - smoothStep(0.76, 0.99, f));
    const double shifted = f - 0.3 * creeping;
    const double drop = 0.23 * (1.0 - smoothStep(0.42, 0.80, shifted));
    const double byRe = std::max(smoothStep(5.5, 6.3, std::log10(std::max(re, 1.0))), std::min(0.5, 4.5 * curve));
    // Fully separated (f near 0) the Kirchhoff formula is right again: a flat plate.
    return (creeping + drop) * byRe * smoothStep(0.02, 0.25, f);
}

constexpr double kTurbulentSeparationH = 2.0;
constexpr double kLaminarSeparationLambda = -0.09;

struct Station {
    double s = 0.0;   // distance from the stagnation point
    double ue = 0.0;  // edge speed
    double x = 0.0;   // x/c of the point
    int panel = 0;
};

struct SideResult {
    double theta = 0.0, h = 2.0, ue = 1.0;  // at the trailing edge (or where the flow left)
    double transition = 1.0, separation = 1.0;
    std::vector<double> dstar;  // displacement thickness per station
    int separatedFrom = -1;     // station index (or -1)
};

SideResult march(const std::vector<Station>& st, double re) {
    SideResult r;
    const int n = static_cast<int>(st.size());
    r.dstar.assign(static_cast<std::size_t>(n), 0.0);
    if (n < 2) return r;
    const auto due = [&](int i) {
        const int a = std::max(i - 1, 0), b = std::min(i + 1, n - 1);
        const double ds = st[b].s - st[a].s;
        return ds > 1e-12 ? (st[b].ue - st[a].ue) / ds : 0.0;
    };

    // Laminar (Thwaites), from the stagnation point.
    double integral = std::pow(st[0].ue, 5) * st[0].s / 6.0;  // Ue rises linearly from 0 at the stagnation point
    double theta = 0.0, h = 2.6;
    int i = 0;
    bool turbulent = false;
    for (; i < n; ++i) {
        if (i > 0) integral += 0.5 * (std::pow(st[i - 1].ue, 5) + std::pow(st[i].ue, 5)) * (st[i].s - st[i - 1].s);
        const double ue = std::max(st[i].ue, 1e-6);
        const double theta2 = 0.45 / re * integral / std::pow(ue, 6);
        theta = std::sqrt(std::max(theta2, 1e-20));
        const double lam = std::min(theta2 * re * due(i), 0.25);
        h = thwaitesH(std::max(lam, kLaminarSeparationLambda));
        r.dstar[static_cast<std::size_t>(i)] = h * theta;
        const double reTheta = re * ue * theta;
        const double reX = re * ue * st[i].s;
        const bool michel = reX > 1e4 && reTheta > 1.174 * (1.0 + 22400.0 / reX) * std::pow(reX, 0.46);
        if (lam < kLaminarSeparationLambda || michel) {
            r.transition = st[i].x;
            turbulent = true;
            break;
        }
    }
    if (!turbulent) {
        r.theta = theta;
        r.h = h;
        r.ue = st[n - 1].ue;
        return r;
    }

    // Turbulent (Head), RK2 with sub-steps between stations.
    h = 1.4;
    double h1 = headH1(h);
    const auto rates = [&](double th, double hh1, double ue, double dUe, double& dTh, double& dH1) {
        const double hh = headH(hh1);
        const double reTh = std::max(re * ue * th, 50.0);
        const double cf = 0.246 * std::pow(10.0, -0.678 * hh) * std::pow(reTh, -0.268);
        dTh = 0.5 * cf - (hh + 2.0) * th / ue * dUe;
        dH1 = (ue * headF(hh1) - hh1 * (th * dUe + ue * dTh)) / (ue * th);
    };
    for (; i + 1 < n; ++i) {
        const double ds = st[i + 1].s - st[i].s;
        const double dUe = ds > 1e-12 ? (st[i + 1].ue - st[i].ue) / ds : 0.0;
        constexpr int kSub = 6;
        for (int k = 0; k < kSub; ++k) {
            const double f0 = static_cast<double>(k) / kSub;
            const double ue0 = std::max(st[i].ue + dUe * ds * f0, 1e-4);
            const double ueM = std::max(st[i].ue + dUe * ds * (f0 + 0.5 / kSub), 1e-4);
            const double hs = ds / kSub;
            double a1 = 0.0, b1 = 0.0, a2 = 0.0, b2 = 0.0;
            rates(theta, h1, ue0, dUe, a1, b1);
            rates(std::max(theta + 0.5 * hs * a1, 1e-9), std::max(h1 + 0.5 * hs * b1, 3.31), ueM, dUe, a2, b2);
            theta = std::max(theta + hs * a2, 1e-9);
            h1 = std::clamp(h1 + hs * b2, 3.31, 50.0);
        }
        h = headH(h1);
        r.dstar[static_cast<std::size_t>(i + 1)] = h * theta;
        if (h >= kTurbulentSeparationH) {
            r.separation = st[i + 1].x;
            r.separatedFrom = i + 1;
            // Drag is taken here (the dead air behind adds pressure drag, see
            // Kirchhoff below). The separated layer still thickens with the
            // slowing flow, and that thickness pushes the outer flow away from
            // the surface: no skin friction, shape held.
            r.theta = theta;
            r.h = h;
            r.ue = st[i + 1].ue;
            double th = theta;
            for (int j = i + 1; j + 1 < n; ++j) {
                const double ds2 = st[j + 1].s - st[j].s;
                const double ueA = std::max(st[j].ue, 0.05), ueB = std::max(st[j + 1].ue, 0.05);
                th *= std::pow(ueA / ueB, h + 2.0);  // d(theta)/ds = -(H+2) theta/Ue dUe/ds, solved exactly over the step
                th = std::min(th, 0.05 + theta);    // a wake can't get thicker than a few % of chord per step
                (void)ds2;
                r.dstar[static_cast<std::size_t>(j + 1)] = h * th;
            }
            return r;
        }
    }
    r.theta = theta;
    r.h = h;
    r.ue = st[n - 1].ue;
    return r;
}

}  // namespace

PanelAirfoil::PanelAirfoil(const std::vector<glm::dvec2>& outline) : nodes_(outline) {
    if (nodes_.size() < 20) return;
    n_panels_ = static_cast<int>(nodes_.size()) - 1;
    const int n = n_panels_;
    mid_.resize(n);
    t_.resize(n);
    n_.resize(n);
    len_.resize(n);
    arc_.resize(n);
    double arc = 0.0;
    for (int j = 0; j < n; ++j) {
        const glm::dvec2 a = nodes_[j], b = nodes_[j + 1];
        const double l = glm::length(b - a);
        len_[j] = l;
        t_[j] = l > 0.0 ? (b - a) / l : glm::dvec2(1.0, 0.0);
        n_[j] = glm::dvec2(t_[j].y, -t_[j].x);  // outward for this (counterclockwise) order
        mid_[j] = 0.5 * (a + b);
        arc_[j] = arc + 0.5 * l;
        arc += l;
    }

    // Unknowns: sigma_0..sigma_{n-1}, gamma. Rows: no flow through each panel,
    // then the Kutta condition (equal speeds leaving the trailing edge).
    const int m = n + 1;
    std::vector<double> a(static_cast<std::size_t>(m) * m, 0.0);
    atSource_.assign(static_cast<std::size_t>(n) * n, 0.0);
    atVortex_.assign(static_cast<std::size_t>(n), 0.0);
    for (int i = 0; i < n; ++i) {
        double vortexNormal = 0.0;
        for (int j = 0; j < n; ++j) {
            const Influence f = influence(j, mid_[i], i == j);
            a[static_cast<std::size_t>(i) * m + j] = glm::dot(f.source, n_[i]);
            vortexNormal += glm::dot(f.vortex, n_[i]);
            atSource_[static_cast<std::size_t>(i) * n + j] = glm::dot(f.source, t_[i]);
            atVortex_[static_cast<std::size_t>(i)] += glm::dot(f.vortex, t_[i]);
        }
        a[static_cast<std::size_t>(i) * m + n] = vortexNormal;
    }
    for (int j = 0; j < n; ++j) {
        a[static_cast<std::size_t>(n) * m + j] = atSource_[static_cast<std::size_t>(0) * n + j] + atSource_[static_cast<std::size_t>(n - 1) * n + j];
    }
    a[static_cast<std::size_t>(n) * m + n] = atVortex_[0] + atVortex_[static_cast<std::size_t>(n - 1)];
    lu_.factor(std::move(a), m);

    camberLift_ = solveInviscid(0.0).cl;
    // The outline runs from the trailing edge over the top and back underneath
    // with as many points each side, so opposite points sit across from each other.
    for (std::size_t i = 0, j = nodes_.size() - 1; i < j; ++i, --j) thickness_ = std::max(thickness_, glm::length(nodes_[i] - nodes_[j]));
}

PanelAirfoil::Influence PanelAirfoil::influence(int j, glm::dvec2 p, bool self) const {
    // Unit-strength source and (counterclockwise) vortex spread evenly along
    // panel j, in the panel's own frame, then turned to x-y.
    const glm::dvec2 d = p - nodes_[static_cast<std::size_t>(j)];
    const double l = len_[static_cast<std::size_t>(j)];
    const glm::dvec2 t = t_[static_cast<std::size_t>(j)], nn = n_[static_cast<std::size_t>(j)];
    const double x = glm::dot(d, t), z = glm::dot(d, nn);
    double us = 0.0, ws = 0.5;
    if (!self) {
        const double r1 = x * x + z * z, r2 = (x - l) * (x - l) + z * z;
        us = std::log(std::max(r1, 1e-30) / std::max(r2, 1e-30)) / (4.0 * kPi);
        ws = (std::atan2(z, x - l) - std::atan2(z, x)) / (2.0 * kPi);
    }
    Influence f;
    f.source = us * t + ws * nn;
    f.vortex = -ws * t + us * nn;  // the source field turned a quarter turn
    return f;
}

void PanelAirfoil::strengths(double alpha, const std::vector<double>& blowing, PanelSolution& out) const {
    const int n = n_panels_;
    const glm::dvec2 vinf(std::cos(alpha), std::sin(alpha));
    std::vector<double> b(static_cast<std::size_t>(n) + 1);
    for (int i = 0; i < n; ++i) b[static_cast<std::size_t>(i)] = -glm::dot(vinf, n_[i]) + (blowing.empty() ? 0.0 : blowing[static_cast<std::size_t>(i)]);
    b[static_cast<std::size_t>(n)] = -glm::dot(vinf, t_[0] + t_[static_cast<std::size_t>(n - 1)]);
    lu_.solve(b);
    out.sigma.assign(b.begin(), b.begin() + n);
    out.gamma = b[static_cast<std::size_t>(n)];
    out.alpha = alpha;
}

std::vector<double> PanelAirfoil::tangential(const PanelSolution& s) const {
    const int n = n_panels_;
    const glm::dvec2 vinf(std::cos(s.alpha), std::sin(s.alpha));
    std::vector<double> vt(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        double v = glm::dot(vinf, t_[i]) + s.gamma * atVortex_[static_cast<std::size_t>(i)];
        const double* row = &atSource_[static_cast<std::size_t>(i) * n];
        for (int j = 0; j < n; ++j) v += row[j] * s.sigma[static_cast<std::size_t>(j)];
        vt[static_cast<std::size_t>(i)] = v;
    }
    return vt;
}

void PanelAirfoil::forces(const PanelSolution& s, const std::vector<double>& vt, double& cl, double& cm) const {
    glm::dvec2 force(0.0);
    double moment = 0.0;
    for (int i = 0; i < n_panels_; ++i) {
        const double cp = 1.0 - vt[static_cast<std::size_t>(i)] * vt[static_cast<std::size_t>(i)];
        const glm::dvec2 df = -cp * len_[static_cast<std::size_t>(i)] * n_[i];
        force += df;
        const glm::dvec2 r = mid_[i] - glm::dvec2(0.25, 0.0);
        moment += r.x * df.y - r.y * df.x;  // counterclockwise positive
    }
    cl = glm::dot(force, glm::dvec2(-std::sin(s.alpha), std::cos(s.alpha)));
    cm = -moment;  // nose-up positive (clockwise in this view: the leading edge on the left rises)
}

SectionResult PanelAirfoil::solveInviscid(double alphaDeg, PanelSolution* solution) const {
    SectionResult r;
    if (!valid()) return r;
    PanelSolution s;
    strengths(alphaDeg * kPi / 180.0, {}, s);
    forces(s, tangential(s), r.cl, r.cm);
    r.clInviscid = r.cl;
    if (solution) *solution = std::move(s);
    return r;
}

SectionResult PanelAirfoil::solve(double alphaDeg, double reynolds, PanelSolution* solution) const {
    SectionResult r;
    if (!valid()) return r;
    const int n = n_panels_;
    const double alpha = alphaDeg * kPi / 180.0;
    // Above a few million the stall hardly moves with Reynolds number in real
    // tests (Abbott & von Doenhoff: NACA 2412 peaks near 16 degrees from
    // Re 3 to 9 million), but the boundary-layer march keeps putting it off,
    // so it runs at most at kStallReynolds. The skin-friction drag is then
    // scaled down to the real Reynolds number (turbulent friction ~ Re^-0.2).
    constexpr double kStallReynolds = 4.0e6;
    const double reActual = std::max(reynolds, 1e3);
    const double re = std::min(reActual, kStallReynolds);
    const double frictionScale = std::pow(re / reActual, 0.2);
    std::vector<double> blowing(static_cast<std::size_t>(n), 0.0);
    PanelSolution s;
    SideResult upper, lower;
    std::vector<double> vt;
    constexpr int kCouplingPasses = 6;
    for (int pass = 0; pass <= kCouplingPasses; ++pass) {
        strengths(alpha, blowing, s);
        vt = tangential(s);
        if (pass == 0) forces(s, vt, r.clInviscid, r.cm);

        // Stagnation point: where the surface speed changes sign (upper side
        // flows against the panel direction, lower side with it).
        int k = 0;
        for (int i = 0; i + 1 < n; ++i) {
            if (vt[static_cast<std::size_t>(i)] < 0.0 && vt[static_cast<std::size_t>(i + 1)] >= 0.0) k = i;
        }
        const double v0 = vt[static_cast<std::size_t>(k)], v1 = vt[static_cast<std::size_t>(k + 1)];
        const double frac = (v1 - v0) != 0.0 ? -v0 / (v1 - v0) : 0.5;
        const double sStag = arc_[static_cast<std::size_t>(k)] + frac * (arc_[static_cast<std::size_t>(k + 1)] - arc_[static_cast<std::size_t>(k)]);

        std::vector<Station> up, lo;
        for (int i = k; i >= 0; --i)
            up.push_back({sStag - arc_[static_cast<std::size_t>(i)], -vt[static_cast<std::size_t>(i)], mid_[i].x, i});
        for (int i = k + 1; i < n; ++i)
            lo.push_back({arc_[static_cast<std::size_t>(i)] - sStag, vt[static_cast<std::size_t>(i)], mid_[i].x, i});
        for (auto* side : {&up, &lo}) {
            for (auto& st : *side) st.s = std::max(st.s, 1e-6);
        }
        upper = march(up, re);
        lower = march(lo, re);
        if (pass == kCouplingPasses) break;

        // Blowing that stands in for the boundary layer pushing the flow out:
        // d(Ue delta*)/ds.
        std::vector<double> next(static_cast<std::size_t>(n), 0.0);
        const auto blow = [&](const std::vector<Station>& st, const SideResult& sr) {
            double mPrev = 0.0, sPrev = 0.0;
            for (std::size_t i = 0; i < st.size(); ++i) {
                const double m = st[i].ue * sr.dstar[i];
                double q = (m - mPrev) / std::max(st[i].s - sPrev, 1e-9);
                next[static_cast<std::size_t>(st[i].panel)] = std::clamp(q, -0.1, 0.1);
                mPrev = m;
                sPrev = st[i].s;
            }
        };
        blow(up, upper);
        blow(lo, lower);
        for (int i = 0; i < n; ++i) blowing[static_cast<std::size_t>(i)] = 0.5 * blowing[static_cast<std::size_t>(i)] + 0.5 * next[static_cast<std::size_t>(i)];
    }

    double clAttached = 0.0, cm = 0.0;
    forces(s, vt, clAttached, cm);

    // Drag of each surface's boundary layer, carried to far downstream (Squire-Young).
    const auto squireYoung = [](const SideResult& sr) {
        const double h = std::clamp(sr.h, 1.3, 2.5);
        return 2.0 * sr.theta * std::pow(std::max(sr.ue, 0.0), 0.5 * (h + 5.0));
    };
    const double cdBoundaryLayer = frictionScale * (squireYoung(upper) + squireYoung(lower));

    // Separated wake (Kirchhoff): only part of the chord carries attached-flow
    // pressure; the rest is dead air. Same model as Beddoes-Leishman's static f.
    r.separationUpper = upper.separation;
    r.separationLower = lower.separation;
    r.transitionUpper = upper.transition;
    r.transitionLower = lower.transition;
    const double f = std::clamp(std::min(upper.separation, lower.separation), 0.0, 1.0);
    r.attached = f;
    const double sf = std::sqrt(f);
    const double cnAttached = clAttached * std::cos(alpha);
    const double kirchhoff = 0.25 * (1.0 + sf) * (1.0 + sf);
    r.cl = cnAttached * (kirchhoff * std::cos(alpha) + sf * std::sin(alpha) * std::tan(alpha));
    r.cl *= 1.0 - stallLoss(f, r.cl, camberLift_, thickness_, reActual);
    r.cd = cdBoundaryLayer + std::abs(cnAttached * std::sin(alpha)) * 0.25 * (1.0 - sf) * (1.0 - sf);
    r.cm = cm * kirchhoff;
    if (solution) *solution = std::move(s);
    return r;
}

glm::dvec2 PanelAirfoil::velocity(const PanelSolution& s, glm::dvec2 p) const {
    glm::dvec2 v(std::cos(s.alpha), std::sin(s.alpha));
    if (s.sigma.size() != static_cast<std::size_t>(n_panels_)) return v;
    for (int j = 0; j < n_panels_; ++j) {
        const Influence f = influence(j, p, false);
        v += s.sigma[static_cast<std::size_t>(j)] * f.source + s.gamma * f.vortex;
    }
    return v;
}

bool PanelAirfoil::inside(glm::dvec2 p) const {
    bool in = false;
    for (std::size_t i = 0, j = nodes_.size() - 1; i < nodes_.size(); j = i++) {
        const glm::dvec2 a = nodes_[i], b = nodes_[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

}  // namespace aw::aero
