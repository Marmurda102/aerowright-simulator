#include "app/Flight.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>
#include <vector>

#include "core/Parallel.h"

namespace aw {
namespace {

constexpr double kSeaLevelDensity = 1.225;
constexpr double kG = 9.80665;
constexpr double kPi = 3.14159265358979323846;

// Some of the computer's cores stay free, so the window stays smooth.
int coresToUse() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 3, 1, 6); }

// The lift and drag at each pitch, in order, until `next` says stop. The cores work on a few at once.
void solveEach(const AeroModel& model, const aero::FlowConditions& flow, const std::vector<double>& pitches,
               const std::function<bool(double, const aero::AeroResult&)>& next) {
    const int atOnce = coresToUse();
    for (std::size_t from = 0; from < pitches.size(); from += static_cast<std::size_t>(atOnce)) {
        const int n = std::min(atOnce, static_cast<int>(pitches.size() - from));
        std::vector<aero::AeroResult> results(static_cast<std::size_t>(n));
        parallelFor(n, [&](int i) {
            aero::FlowConditions f = flow;
            f.alphaDeg = pitches[from + static_cast<std::size_t>(i)];
            results[static_cast<std::size_t>(i)] = model.solve(f);
        }, atOnce);
        for (int i = 0; i < n; ++i) {
            if (!next(pitches[from + static_cast<std::size_t>(i)], results[static_cast<std::size_t>(i)])) return;
        }
    }
}

std::vector<double> steps(double from, double to, double step) {
    std::vector<double> out;
    for (double a = from; step > 0.0 ? a <= to : a >= to; a += step) out.push_back(a);
    return out;
}

}  // namespace

double engineThrust(const EngineParams& engine, double speed, double density, double speedOfSound) {
    EngineParams e = engine;
    clampEngine(e);
    const double sigma = std::max(density, 1e-6) / kSeaLevelDensity;
    speed = std::max(speed, 0.0);
    if (e.type == EngineType::Jet) {
        const double mach = speed / std::max(speedOfSound, 1.0);
        // A modern jet engine loses about a quarter of its thrust by Mach 0.45.
        return e.thrust * std::pow(sigma, 0.75) * std::max(0.0, 1.0 - 0.75 * mach + 0.4 * mach * mach);
    }
    // A propeller pushes air back, and the engine's power sets how much. The faster the plane
    // goes, the less thrust it gives. (momentum theory)
    const double power = 0.8 * e.power * sigma;  // 80% of the engine's power is used; thin air gives less
    const double area = kPi * 0.25 * e.propDiameter * e.propDiameter;
    const double rho = std::max(density, 1e-6);
    const auto powerFor = [&](double t) {
        const double v = 0.5 * (-speed + std::sqrt(speed * speed + 2.0 * t / (rho * area)));
        return t * (speed + v);
    };
    double lo = 0.0, hi = std::cbrt(2.0 * rho * area * power * power) * 1.01 + 1e-9;
    for (int i = 0; i < 80; ++i) {
        const double mid = 0.5 * (lo + hi);
        (powerFor(mid) < power ? lo : hi) = mid;
    }
    return 0.5 * (lo + hi);
}

int engineCount(const Project& project) {
    int n = 0;
    for (const Part& p : project.parts) {
        if (p.isEngine()) n += p.mirror ? 2 : 1;
    }
    return n;
}

double totalThrust(const Project& project, double speed, double density, double speedOfSound) {
    double t = 0.0;
    for (const Part& p : project.parts) {
        if (p.isEngine()) t += (p.mirror ? 2.0 : 1.0) * engineThrust(p.engine, speed, density, speedOfSound);
    }
    return t;
}

DragPolar computePolar(const AeroModel& model, const aero::FlowConditions& flow) {
    DragPolar polar;
    polar.referenceArea = flow.referenceArea;
    polar.referenceChord = flow.referenceChord;
    polar.momentPoint = flow.referencePoint;
    std::vector<PolarPoint> pts;
    double best = -1e9;
    int falling = 0;
    bool ok = true;
    solveEach(model, flow, steps(-4.0, 24.0, 1.0), [&](double a, const aero::AeroResult& r) {
        ok = r.ok;
        if (!ok) return false;
        pts.push_back({a, r.cl, r.cd, r.cm});
        if (r.cl > best) {
            best = r.cl;
            falling = 0;
            return true;
        }
        return ++falling < 2;  // stop past the stall
    });
    if (!ok || pts.size() < 5 || best <= 0.0) return polar;
    polar.clMax = best;
    const PolarPoint& typical = *std::min_element(pts.begin(), pts.end(), [&](const PolarPoint& a, const PolarPoint& b) {
        return std::abs(a.cl - 0.7 * best) < std::abs(b.cl - 0.7 * best);
    });
    {
        aero::FlowConditions f = flow;
        f.alphaDeg = typical.alpha;
        polar.wingLoad = model.solve(f, coresToUse());
        for (aero::StripResult& s : polar.wingLoad.strips) s.flow = {};  // only for drawing, and large
    }
    solveEach(model, flow, {-8.0, -6.0}, [&](double a, const aero::AeroResult& r) {  // fast flight: only for the balance
        if (r.ok) polar.points.push_back({a, r.cl, r.cd, r.cm});
        return true;
    });
    polar.points.insert(polar.points.end(), pts.begin(), pts.end());
    // Fit simple curves to the part before the stall.
    double n = 0, sa = 0, sl = 0, saa = 0, sal = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (const PolarPoint& p : pts) {
        if (p.cl > 0.75 * best) continue;
        n += 1.0;
        sa += p.alpha;
        sl += p.cl;
        saa += p.alpha * p.alpha;
        sal += p.alpha * p.cl;
        const double x = p.cl * p.cl;
        sx += x;
        sy += p.cd;
        sxx += x * x;
        sxy += x * p.cd;
    }
    const double da = n * saa - sa * sa, dx = n * sxx - sx * sx;
    if (n < 3 || std::abs(da) < 1e-12 || std::abs(dx) < 1e-12) return polar;
    polar.clPerDeg = (n * sal - sa * sl) / da;
    polar.cl0 = (sl - polar.clPerDeg * sa) / n;
    polar.k = std::max((n * sxy - sx * sy) / dx, 1e-4);
    polar.cd0 = std::max((sy - polar.k * sx) / n, 1e-5);
    polar.ok = polar.clPerDeg > 1e-4;
    return polar;
}

void addLowestLift(DragPolar& polar, const AeroModel& model, const aero::FlowConditions& flow) {
    polar.clMin = polar.alphaMin = 0.0;
    if (!polar.ok) return;
    double stalled = 0.0;
    const auto lower = [&](double alpha, const aero::AeroResult& r) {
        if (!r.ok) return false;
        stalled = r.stalledShare;
        if (r.cl >= polar.clMin) return false;
        polar.clMin = r.cl;
        polar.alphaMin = alpha;
        return true;
    };
    // Go two steps past the most lift, or until three quarters of the wing has stalled. Some
    // twisted wings still gain a little lift after that.
    int rising = 0;
    solveEach(model, flow, steps(-6.0, -30.0, -2.0), [&](double a, const aero::AeroResult& r) {
        rising = lower(a, r) || polar.clMin == 0.0 ? 0 : rising + 1;
        return rising < 2 && stalled < 0.75;
    });
    if (stalled >= 0.75) return;
    const double best = polar.alphaMin;
    if (best < 0.0) {
        solveEach(model, flow, {best - 1.0, best + 1.0}, [&](double a, const aero::AeroResult& r) {
            lower(a, r);
            return true;
        });
    }
}

FlightNumbers flightNumbers(const Project& project, const DragPolar& polar, double speed, double density, double speedOfSound) {
    FlightNumbers f;
    bool hasWing = false;
    for (const Part& p : project.parts) hasWing = hasWing || p.kind == PartKind::Wing;
    if (!hasWing || !polar.ok || project.mass <= 0.0 || polar.referenceArea <= 0.0 || density <= 0.0) return f;
    f.ok = true;
    f.weight = project.mass * kG;
    const double s = polar.referenceArea;
    const auto clFor = [&](double v) { return f.weight / (0.5 * density * v * v * s); };
    const auto dragAt = [&](double v) {
        const double cl = clFor(v);
        return 0.5 * density * v * v * s * (polar.cd0 + polar.k * cl * cl);
    };
    f.stallSpeed = std::sqrt(2.0 * f.weight / (density * s * polar.clMax));
    f.hasEngines = engineCount(project) > 0;
    f.canHoldUp = speed >= f.stallSpeed;
    f.thrust = totalThrust(project, speed, density, speedOfSound);
    if (f.canHoldUp) {
        const double cl = clFor(speed);
        f.angleNeeded = (cl - polar.cl0) / polar.clPerDeg;
        f.drag = dragAt(speed);
        f.climbRate = (f.thrust - f.drag) * speed / f.weight;
    }
    // Engines off: the best glide.
    const double clBest = std::min(std::sqrt(polar.cd0 / polar.k), polar.clMax);
    f.bestGlide = clBest / (polar.cd0 + polar.k * clBest * clBest);
    f.bestGlideSpeed = std::sqrt(2.0 * f.weight / (density * s * clBest));
    f.sinkRate = f.bestGlideSpeed / f.bestGlide;
    // Look for the top speed and the best climb, from the stall speed up to Mach 0.85.
    if (f.hasEngines) {
        const double vMax = 0.85 * speedOfSound;
        double lastOk = -1.0;
        constexpr int kSteps = 400;
        for (int i = 0; i <= kSteps; ++i) {
            const double v = f.stallSpeed + (vMax - f.stallSpeed) * i / kSteps;
            if (v <= 0.0) continue;
            const double excess = totalThrust(project, v, density, speedOfSound) - dragAt(v);
            if (excess >= 0.0) lastOk = v;
            const double climb = excess * v / f.weight;
            if (climb > f.bestClimb) {
                f.bestClimb = climb;
                f.bestClimbSpeed = v;
            }
        }
        f.canFlyLevel = lastOk > 0.0;
        f.topSpeed = std::max(lastOk, 0.0);
        f.topSpeedLimited = lastOk >= vMax - 1e-9;
    }
    return f;
}

}  // namespace aw
