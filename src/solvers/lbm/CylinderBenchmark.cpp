#include "solvers/lbm/CylinderBenchmark.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace aw::lbm {
namespace {

constexpr double kNu = 1e-3;        // kinematic viscosity [m^2/s]
constexpr double kDiameter = 0.1;   // [m]
constexpr double kHeight = 0.41;    // channel height (and width in 3D) [m]

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), f, v);
    return buf;
}

}  // namespace

const char* cylinderCaseName(CylinderCase which) {
    switch (which) {
        case CylinderCase::Dfg2D1: return "2D-1 (Re 20, steady)";
        case CylinderCase::Dfg2D2: return "2D-2 (Re 100, shedding)";
        case CylinderCase::Dfg3D1Z: return "3D-1Z (Re 20, steady, 3D duct)";
    }
    return "?";
}

CylinderRun buildCylinderRun(const CylinderSetup& setup) {
    const int n = setup.cellsPerDiameter;
    if (n < 10 || n % 10 != 0) throw std::invalid_argument("cells per diameter must be a multiple of 10");
    const bool is3d = setup.which == CylinderCase::Dfg3D1Z;
    const double meanSpeed = setup.which == CylinderCase::Dfg2D2 ? 1.0 : 0.2;  // [m/s]
    const double reynolds = meanSpeed * kDiameter / kNu;

    const double dx = kDiameter / n;
    const double u = setup.meanLatticeSpeed;
    const double nuLu = u * n / reynolds;
    const int height = static_cast<int>(std::lround(kHeight / dx));  // 4.1 n

    LbmConfig c;
    c.nx = (is3d ? 25 * n : 22 * n) + 1;  // inlet cell at x = 0, outlet cell at the channel end
    c.ny = height;
    c.nz = is3d ? height : 1;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Wall;
    c.edgeZ = is3d ? Edge::Wall : Edge::Periodic;
    c.tau = 3.0 * nuLu + 0.5;
    c.smagorinsky = setup.smagorinsky;

    CylinderRun run{.setup = setup, .domain = LbmDomain(c)};
    run.reynolds = reynolds;
    run.dx = dx;
    run.dt = u * dx / meanSpeed;
    run.meanSpeedPhys = meanSpeed;
    run.meanSpeedLu = u;
    run.diameterLu = n;
    run.spanLu = is3d ? height : 1.0;
    run.tau = c.tau;
    // Cells sit at the centres of the grid squares: cell j covers y in [j dx, (j+1) dx],
    // so physical y is (j + 0.5) dx. In x the inlet cell sits on x = 0.
    run.cx = (is3d ? 0.5 : 0.2) / dx;
    run.cy = 0.2 / dx - 0.5;
    run.zMid = is3d ? 0.5 * kHeight / dx - 0.5 : 0.0;

    const double H = height;
    std::function<glm::dvec3(double, double)> profile;
    if (is3d) {
        const double peak = 2.25 * u;  // mean = 4/9 of the peak for this profile
        profile = [peak, H](double y, double z) {
            const double s = y + 0.5, t = z + 0.5;
            return glm::dvec3(16.0 * peak * s * t * (H - s) * (H - t) / (H * H * H * H), 0.0, 0.0);
        };
    } else {
        const double peak = 1.5 * u;  // mean = 2/3 of the peak
        profile = [peak, H](double y, double) {
            const double s = y + 0.5;
            return glm::dvec3(4.0 * peak * s * (H - s) / (H * H), 0.0, 0.0);
        };
    }
    run.domain.setInletProfile(profile);
    run.domain.setInitialVelocity([&profile](double, double y, double z) { return profile(y, z); });
    run.domain.addShape(std::make_shared<CylinderZ>(run.cx, run.cy, 0.5 * n));
    run.domain.finalize();
    return run;
}

// --- Signal analysis -------------------------------------------------------

double parabolicPeak(double a, double b, double c) {
    const double denom = a - 2.0 * b + c;
    if (denom >= 0.0) return b;  // not a peak shape; keep the sample
    const double off = 0.5 * (a - c) / denom;
    return b - 0.25 * (a - c) * off;
}

void PeriodAnalyzer::add(double t, double value) {
    t_.push_back(t);
    v_.push_back(value);
    const std::size_t k = v_.size() - 1;
    if (k == 0) return;
    const double ref = periods_.empty() ? 0.0 : periods_.back().mean;
    const double a = v_[k - 1] - ref, b = v_[k] - ref;
    if (!(a < 0.0 && b >= 0.0)) return;
    const double crossing = t_[k - 1] + (-a) / (b - a) * (t_[k] - t_[k - 1]);
    if (lastCrossing_ >= 0.0) {
        Period p;
        p.start = lastCrossing_;
        p.length = crossing - lastCrossing_;
        const std::size_t i0 = lastCrossingIndex_, i1 = k;  // samples i0..i1 span the period
        std::size_t imax = i0, imin = i0;
        double area = 0.0;
        for (std::size_t i = i0; i <= i1; ++i) {
            if (v_[i] > v_[imax]) imax = i;
            if (v_[i] < v_[imin]) imin = i;
            if (i > i0) area += 0.5 * (v_[i] + v_[i - 1]) * (t_[i] - t_[i - 1]);
        }
        p.max = (imax > 0 && imax + 1 < v_.size()) ? parabolicPeak(v_[imax - 1], v_[imax], v_[imax + 1]) : v_[imax];
        p.min = (imin > 0 && imin + 1 < v_.size()) ? -parabolicPeak(-v_[imin - 1], -v_[imin], -v_[imin + 1]) : v_[imin];
        const double span = t_[i1] - t_[i0];
        p.mean = span > 0.0 ? area / span : 0.0;
        periods_.push_back(p);
    }
    lastCrossing_ = crossing;
    lastCrossingIndex_ = k - 1;
}

bool PeriodAnalyzer::settled(int count, double periodTolerance, double peakTolerance) const {
    if (static_cast<int>(periods_.size()) < count + 2) return false;  // skip the start-up periods
    const auto first = periods_.end() - count;
    double lmin = 1e300, lmax = -1e300, pmin = 1e300, pmax = -1e300, amp = 0.0;
    for (auto it = first; it != periods_.end(); ++it) {
        lmin = std::min(lmin, it->length);
        lmax = std::max(lmax, it->length);
        pmin = std::min(pmin, it->max);
        pmax = std::max(pmax, it->max);
        amp = std::max(amp, it->max - it->min);
    }
    if (amp <= 1e-6) return false;
    return (lmax - lmin) <= periodTolerance * lmax && (pmax - pmin) <= peakTolerance * amp;
}

// --- Running ---------------------------------------------------------------

namespace {

// Density on the cylinder's front or back point (on the line y = cy, z = zMid),
// extrapolated from the two nearest fluid cells outside it.
double surfaceDensity(LbmSolver& solver, const CylinderRun& run, bool front) {
    const int y0 = static_cast<int>(std::floor(run.cy));
    const int z0 = static_cast<int>(std::floor(run.zMid));
    const bool twoZ = run.spanLu > 1.0 && run.zMid > z0;
    const double r = 0.5 * run.diameterLu;
    const double xs = front ? run.cx - r : run.cx + r;
    const auto rho = [&](int x) {
        double sum = 0.0;
        int count = 0;
        for (int dy = 0; dy <= 1; ++dy)
            for (int dz = 0; dz <= (twoZ ? 1 : 0); ++dz) {
                sum += solver.cell(x, y0 + dy, z0 + dz).density;
                ++count;
            }
        return sum / count;
    };
    // The nearest cell centres outside the cylinder on that line.
    int xa = front ? static_cast<int>(std::floor(xs)) : static_cast<int>(std::ceil(xs));
    const double dy = run.cy - y0;  // 0.5: rows sit half a cell either side
    const auto outside = [&](int x) { const double ddx = x - run.cx; return ddx * ddx + dy * dy >= r * r; };
    while (!outside(xa)) xa += front ? -1 : 1;
    const int xb = front ? xa - 1 : xa + 1;
    const double ra = rho(xa), rb = rho(xb);
    return ra + (xs - xa) / (xa - xb) * (ra - rb);
}

double peakInWindow(const std::vector<CylinderSample>& s, double t0, double t1, double CylinderSample::*field) {
    double best = -1e300;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
        if (s[i].t < t0 || s[i].t > t1) continue;
        const double v = s[i].*field;
        if (v >= s[i - 1].*field && v >= s[i + 1].*field)
            best = std::max(best, parabolicPeak(s[i - 1].*field, v, s[i + 1].*field));
    }
    return best;
}

}  // namespace

CylinderResult runCylinder(LbmSolver& solver, const CylinderRun& run, const std::function<void(const std::string&)>& progress) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    CylinderResult res;
    const double u = run.meanSpeedLu;
    const double coef = 2.0 / (u * u * run.diameterLu * run.spanLu);
    const bool shedding = run.setup.which == CylinderCase::Dfg2D2;
    const int nx = run.domain.nx();

    auto sample = [&] {
        const glm::dvec3 f = solver.surfaceForce();
        CylinderSample s;
        s.t = static_cast<double>(solver.steps()) * run.dt;
        s.cd = coef * f.x;
        s.cl = coef * f.y;
        res.samples.push_back(s);
        return s;
    };
    const auto say = [&](const std::string& text) { if (progress) progress(text); };

    if (!shedding) {
        // Steady: run until drag stops changing over a few sound crossings of the tunnel.
        const int every = 50;
        const int window = std::max(20, static_cast<int>(3.5 * nx / every));
        // Slower lattice speeds need proportionally more steps for the same simulated time.
        const double slower = std::max(1.0, 0.04 / u);
        const auto maxSteps = static_cast<std::uint64_t>((run.setup.which == CylinderCase::Dfg3D1Z ? 120000 : 200000) * slower);
        std::uint64_t nextReport = 20000;
        while (solver.steps() < maxSteps) {
            solver.step(every);
            const CylinderSample s = sample();
            if (!std::isfinite(s.cd)) {
                res.note = "solver blew up (not a number)";
                break;
            }
            if (solver.steps() >= nextReport) {
                say("t = " + fmt("%.2f", s.t) + " s, Cd = " + fmt("%.5f", s.cd));
                nextReport += 20000;
            }
            if (static_cast<int>(res.samples.size()) >= window && solver.steps() >= 5000) {
                double lo = 1e300, hi = -1e300, sum = 0.0;
                for (auto it = res.samples.end() - window; it != res.samples.end(); ++it) {
                    lo = std::min(lo, it->cd);
                    hi = std::max(hi, it->cd);
                    sum += it->cd;
                }
                if (hi - lo <= 1e-4 * std::abs(sum / window)) {
                    res.finished = true;
                    break;
                }
            }
        }
        if (!res.finished && res.note.empty()) res.note = "did not settle within the step limit";
        double cd = 0.0, cl = 0.0;
        const int k = std::min<int>(static_cast<int>(res.samples.size()), window);
        for (auto it = res.samples.end() - k; it != res.samples.end(); ++it) {
            cd += it->cd;
            cl += it->cl;
        }
        res.cd = cd / k;
        res.cl = cl / k;
        const double rhoFront = surfaceDensity(solver, run, true);
        const double rhoBack = surfaceDensity(solver, run, false);
        const double c = run.dx / run.dt;  // lattice speed [m/s]
        res.deltaP = (rhoFront - rhoBack) / 3.0 * c * c;  // rho = 1 kg/m^3
    } else {
        // Shedding: sample ~100 times per period until the lift settles into a repeating pattern.
        const double periodSteps = run.diameterLu / (0.3 * u);
        const int every = std::max(1, static_cast<int>(std::lround(periodSteps / 100.0)));
        const auto maxSteps = static_cast<std::uint64_t>(40.0 / run.dt);  // 40 s of simulated time
        PeriodAnalyzer lift;
        std::size_t lastReported = 0;
        while (solver.steps() < maxSteps) {
            solver.step(every);
            const CylinderSample s = sample();
            if (!std::isfinite(s.cl)) {
                res.note = "solver blew up (not a number)";
                break;
            }
            lift.add(s.t, s.cl);
            if (lift.periods().size() >= lastReported + 10) {
                lastReported = lift.periods().size();
                say("t = " + fmt("%.2f", s.t) + " s, " + std::to_string(lastReported) + " periods, Cl max " +
                    fmt("%.4f", lift.periods().back().max));
            }
            if (lift.periods().size() >= 8 && lift.settled(3, 1e-3, 2e-3)) {
                res.finished = true;
                break;
            }
        }
        if (!res.finished && res.note.empty()) res.note = "lift did not settle into a repeating pattern within 40 s";
        const auto& ps = lift.periods();
        if (ps.size() >= 3) {
            double len = 0.0, clMax = 0.0;
            for (auto it = ps.end() - 3; it != ps.end(); ++it) {
                len += it->length;
                clMax += it->max;
            }
            len /= 3.0;
            res.cl = clMax / 3.0;
            res.strouhal = kDiameter / (len * run.meanSpeedPhys);
            const double t0 = (ps.end() - 3)->start;
            const double t1 = ps.back().start + ps.back().length;
            res.cd = peakInWindow(res.samples, t0, t1, &CylinderSample::cd);
            double area = 0.0, span = 0.0;
            for (std::size_t i = 1; i < res.samples.size(); ++i) {
                if (res.samples[i - 1].t < t0 || res.samples[i].t > t1) continue;
                const double dt = res.samples[i].t - res.samples[i - 1].t;
                area += 0.5 * (res.samples[i].cd + res.samples[i - 1].cd) * dt;
                span += dt;
            }
            res.cdMean = span > 0.0 ? area / span : 0.0;
        }
    }
    res.steps = solver.steps();
    res.simulatedSeconds = static_cast<double>(solver.steps()) * run.dt;
    res.wallSeconds = std::chrono::duration<double>(Clock::now() - start).count();
    return res;
}

}  // namespace aw::lbm
