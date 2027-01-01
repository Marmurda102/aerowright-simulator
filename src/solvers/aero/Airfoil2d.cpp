#include "solvers/aero/Airfoil2d.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

namespace aw::aero {
namespace {

constexpr double kPi = 3.14159265358979323846;

// x to the power of p, for x above 0. Quicker than std::pow.
double power(double x, double p) { return std::exp(p * std::log(x)); }
double fifthPower(double x) { return x * x * x * x * x; }

// The thin layer of slow air along the skin --------------------------------------

// Measured rules for the smooth part of the layer (Thwaites, Cebeci and Bradshaw).
double thwaitesH(double lam) {
    if (lam >= 0.0) return 2.61 - 3.75 * lam + 5.24 * lam * lam;
    return 2.088 + 0.0731 / (lam + 0.14);
}
// Measured rules for the rough, turbulent part (Head).
double headH1(double h) {
    if (h <= 1.6) return 3.3 + 0.8234 * power(h - 1.1, -1.287);
    return 3.3 + 1.5501 * power(h - 0.6778, -3.064);
}
double headH(double h1) {
    h1 = std::max(h1, 3.3001);
    if (h1 >= 5.3) return 1.1 + 0.86 * power(h1 - 3.3, -0.777);
    return 0.6778 + 1.1536 * power(h1 - 3.3, -0.326);
}
double headF(double h1) { return 0.0306 * power(std::max(h1 - 3.0, 1e-3), -0.6169); }

// Extra lift lost in a stall. The basic stall formula lets curved airfoils keep climbing long
// after a real one has stalled: a real NACA 4412 peaks near 15 degrees, ours was still rising at
// 24.
// This part is fitted to real measurements of the NACA 0012, 2412, 2415 and 4412 (Abbott and von
// Doenhoff, 1959), so it is a correction and not a prediction.
// f is how much of the airfoil the air still follows, from the front. At the low speeds of model
// aircraft the correction fades out, because the stall already comes at the right time.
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
    // When the air has let go completely, the airfoil acts like a flat plate and the basic formula
    // is right again.
    return (creeping + drop) * byRe * smoothStep(0.02, 0.25, f);
}

constexpr double kTurbulentSeparationH = 2.0;
constexpr double kLaminarSeparationLambda = -0.09;

struct Station {
    double s = 0.0;   // distance along the skin from where the air splits
    double ue = 0.0;  // speed of the air just outside the layer
    double x = 0.0;   // how far back
    int panel = 0;
};

struct SideResult {
    double theta = 0.0, h = 2.0, ue = 1.0;  // the layer where it leaves the airfoil
    double transition = 1.0, separation = 1.0;
    std::vector<double> dstar;  // how far the layer pushes the air away, at each point
    int separatedFrom = -1;     // the point where the air lets go (-1 = it doesn't)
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

    // The smooth part, starting where the air splits at the front.
    double integral = fifthPower(st[0].ue) * st[0].s / 6.0;  // the speed grows evenly from 0 there
    double theta = 0.0, h = 2.6;
    int i = 0;
    bool turbulent = false;
    for (; i < n; ++i) {
        if (i > 0) integral += 0.5 * (fifthPower(st[i - 1].ue) + fifthPower(st[i].ue)) * (st[i].s - st[i - 1].s);
        const double ue = std::max(st[i].ue, 1e-6);
        const double theta2 = 0.45 / re * integral / (fifthPower(ue) * ue);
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

    // The turbulent part, in small steps.
    h = 1.4;
    double h1 = headH1(h);
    constexpr double kLn10 = 2.302585092994045684;
    const auto rates = [&](double th, double hh1, double ue, double dUe, double& dTh, double& dH1) {
        const double hh = headH(hh1);
        const double reTh = std::max(re * ue * th, 50.0);
        const double cf = 0.246 * std::exp(-0.678 * kLn10 * hh - 0.268 * std::log(reTh));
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
            // The air lets go here. The layer keeps growing and pushing the outer air away, but it
            // no longer rubs on the skin. The drag of the dead air behind is added later.
            r.theta = theta;
            r.h = h;
            r.ue = st[i + 1].ue;
            double th = theta;
            for (int j = i + 1; j + 1 < n; ++j) {
                const double ds2 = st[j + 1].s - st[j].s;
                const double ueA = std::max(st[j].ue, 0.05), ueB = std::max(st[j + 1].ue, 0.05);
                th *= std::pow(ueA / ueB, h + 2.0);  // how the layer grows as the air slows down
                th = std::min(th, 0.05 + theta);    // but it can't grow by more than a few % of the chord in one step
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
        n_[j] = glm::dvec2(t_[j].y, -t_[j].x);  // points outwards
        mid_[j] = 0.5 * (a + b);
        arc_[j] = arc + 0.5 * l;
        arc += l;
    }

    // What we solve for: a strength for every panel, and one spin for the whole airfoil. The
    // rules: no air goes through the skin, and it leaves the back edge smoothly (the Kutta
    // condition).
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

    // The simple cases for solve().
    if (lu_.ok()) {
        PanelSolution s;
        std::vector<double> none(static_cast<std::size_t>(n), 0.0);
        strengths(0.0, none, s);
        alongFront_ = tangential(s);
        strengths(0.5 * kPi, none, s);
        alongBelow_ = tangential(s);
        alongBlown_.resize(static_cast<std::size_t>(n) * n);
        std::vector<double> b(static_cast<std::size_t>(m));
        for (int j = 0; j < n; ++j) {
            std::fill(b.begin(), b.end(), 0.0);
            b[static_cast<std::size_t>(j)] = 1.0;
            lu_.solve(b);
            double* row = &alongBlown_[static_cast<std::size_t>(j) * n];
            for (int i = 0; i < n; ++i) {
                double v = b[static_cast<std::size_t>(n)] * atVortex_[static_cast<std::size_t>(i)];
                const double* from = &atSource_[static_cast<std::size_t>(i) * n];
                for (int k = 0; k < n; ++k) v += from[k] * b[static_cast<std::size_t>(k)];
                row[i] = v;
            }
        }
        // And for skinVelocity().
        const int points = n + 1;
        skinSource_.assign(static_cast<std::size_t>(points) * n, glm::dvec2(0.0));
        skinVortex_.assign(static_cast<std::size_t>(points), glm::dvec2(0.0));
        for (int i = 1; i < n; ++i) {
            const glm::dvec2 along = nodes_[static_cast<std::size_t>(i + 1)] - nodes_[static_cast<std::size_t>(i - 1)];
            if (glm::length(along) < 1e-12) continue;
            const glm::dvec2 p = nodes_[static_cast<std::size_t>(i)] + 0.004 * glm::normalize(glm::dvec2(along.y, -along.x));
            for (int j = 0; j < n; ++j) {
                const Influence f = influence(j, p, false);
                skinSource_[static_cast<std::size_t>(i) * n + j] = f.source;
                skinVortex_[static_cast<std::size_t>(i)] += f.vortex;
            }
        }
    }

    camberLift_ = solveInviscid(0.0).cl;
    // Both sides have the same number of points, so each one has a partner straight across.
    for (std::size_t i = 0, j = nodes_.size() - 1; i < j; ++i, --j) thickness_ = std::max(thickness_, glm::length(nodes_[i] - nodes_[j]));
}

PanelAirfoil::Influence PanelAirfoil::influence(int j, glm::dvec2 p, bool self) const {
    // How one panel pushes the air around it: straight outwards (source) and in a circle (vortex).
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
    f.vortex = -ws * t + us * nn;  // the same push, turned by 90 degrees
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
        moment += r.x * df.y - r.y * df.x;
    }
    cl = glm::dot(force, glm::dvec2(-std::sin(s.alpha), std::cos(s.alpha)));
    cm = -moment;  // nose up is positive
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
    // In real tests, the stall hardly changes above a few million Reynolds, but our layer keeps
    // delaying it. So the layer stops at kStallReynolds, and the friction is then scaled to the
    // real speed.
    constexpr double kStallReynolds = 4.0e6;
    const double reActual = std::max(reynolds, 1e3);
    const double re = std::min(reActual, kStallReynolds);
    const double frictionScale = std::pow(re / reActual, 0.2);
    std::vector<double> blowing(static_cast<std::size_t>(n), 0.0);
    PanelSolution s;
    SideResult upper, lower;
    s.alpha = alpha;
    const double ca = std::cos(alpha), sa = std::sin(alpha);
    std::vector<double> vt(static_cast<std::size_t>(n));
    constexpr int kCouplingPasses = 6;
    for (int pass = 0; pass <= kCouplingPasses; ++pass) {
        for (int i = 0; i < n; ++i) vt[static_cast<std::size_t>(i)] = ca * alongFront_[static_cast<std::size_t>(i)] + sa * alongBelow_[static_cast<std::size_t>(i)];
        if (pass > 0) {
            for (int j = 0; j < n; ++j) {
                const double blown = blowing[static_cast<std::size_t>(j)];
                const double* row = &alongBlown_[static_cast<std::size_t>(j) * n];
                for (int i = 0; i < n; ++i) vt[static_cast<std::size_t>(i)] += blown * row[i];
            }
        }
        if (pass == 0) forces(s, vt, r.clInviscid, r.cm);

        // Find where the air splits at the front: some goes over the top, the rest underneath.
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

        // The layer pushes the outer air away from the skin. Blowing a little air out of the skin
        // has the same effect.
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

    // The drag each side leaves behind it (Squire and Young's formula).
    const auto squireYoung = [](const SideResult& sr) {
        const double h = std::clamp(sr.h, 1.3, 2.5);
        return 2.0 * sr.theta * std::pow(std::max(sr.ue, 0.0), 0.5 * (h + 5.0));
    };
    const double cdBoundaryLayer = frictionScale * (squireYoung(upper) + squireYoung(lower));

    // In a stall, only the front part still pulls on the wing. The rest sits in dead air
    // (Kirchhoff's model).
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
    if (solution) strengths(alpha, blowing, *solution);
    return r;
}

glm::dvec2 PanelAirfoil::velocity(const PanelSolution& s, glm::dvec2 p) const {
    glm::dvec2 v(std::cos(s.alpha), std::sin(s.alpha));
    if (s.sigma.size() != static_cast<std::size_t>(n_panels_)) return v;
    // The same as influence(), but neighbours share the distance to the point between them, and the
    // angle each panel fills is found in one go.
    glm::dvec2 d = p - nodes_[0];
    double far = std::log(std::max(glm::dot(d, d), 1e-30));
    for (int j = 0; j < n_panels_; ++j) {
        const std::size_t k = static_cast<std::size_t>(j);
        const double l = len_[k], x = glm::dot(d, t_[k]), z = glm::dot(d, n_[k]);
        const glm::dvec2 next = p - nodes_[k + 1];
        const double nextFar = std::log(std::max(glm::dot(next, next), 1e-30));
        const double us = (far - nextFar) / (4.0 * kPi), ws = std::atan2(z * l, x * (x - l) + z * z) / (2.0 * kPi);
        v += (s.sigma[k] * us - s.gamma * ws) * t_[k] + (s.sigma[k] * ws + s.gamma * us) * n_[k];
        d = next;
        far = nextFar;
    }
    return v;
}

glm::dvec2 PanelAirfoil::offSkin(glm::dvec2 p) const {
    double nearest = 1e30, along = 0.0;
    std::size_t panel = 0;
    for (std::size_t j = 0; j < len_.size(); ++j) {
        const double x = std::clamp(glm::dot(p - nodes_[j], t_[j]), 0.0, len_[j]);
        const glm::dvec2 d = p - (nodes_[j] + x * t_[j]);
        if (glm::dot(d, d) < nearest) {
            nearest = glm::dot(d, d);
            along = x;
            panel = j;
        }
    }
    const double away = 1.2 * len_[panel];
    return nearest >= away * away ? p : nodes_[panel] + along * t_[panel] + away * n_[panel];
}

std::vector<glm::dvec2> PanelAirfoil::skinVelocity(const PanelSolution& s) const {
    std::vector<glm::dvec2> out(nodes_.size(), glm::dvec2(std::cos(s.alpha), std::sin(s.alpha)));
    if (s.sigma.size() != static_cast<std::size_t>(n_panels_) || skinVortex_.size() != nodes_.size()) return out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const glm::dvec2* row = &skinSource_[i * s.sigma.size()];
        glm::dvec2 v = s.gamma * skinVortex_[i];
        for (std::size_t j = 0; j < s.sigma.size(); ++j) v += s.sigma[j] * row[j];
        out[i] += v;
    }
    return out;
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
