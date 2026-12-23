#include "app/Flight.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace aw {
namespace {

constexpr double kSeaLevelDensity = 1.225;
constexpr double kG = 9.80665;
constexpr double kPi = 3.14159265358979323846;

}  // namespace

double engineThrust(const EngineParams& engine, double speed, double density, double speedOfSound) {
    EngineParams e = engine;
    clampEngine(e);
    const double sigma = std::max(density, 1e-6) / kSeaLevelDensity;
    speed = std::max(speed, 0.0);
    if (e.type == EngineType::Jet) {
        const double mach = speed / std::max(speedOfSound, 1.0);
        // A modern big-fan jet loses about a quarter of its thrust by Mach 0.45.
        return e.thrust * std::pow(sigma, 0.75) * std::max(0.0, 1.0 - 0.75 * mach + 0.4 * mach * mach);
    }
    // Propeller: power P = T (V + v), with v the extra speed the disc gives the
    // air, v = (-V + sqrt(V^2 + 2T / (rho A))) / 2. Solved for T.
    const double power = 0.8 * e.power * sigma;  // 80% of the shaft power becomes thrust power; less in thin air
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
    struct Point {
        double alpha, cl, cd;
    };
    std::vector<Point> pts;
    double best = -1e9;
    int falling = 0;
    for (double a = -4.0; a <= 24.0; a += 1.0) {
        aero::FlowConditions f = flow;
        f.alphaDeg = a;
        const aero::AeroResult r = model.solve(f);
        if (!r.ok) return polar;
        pts.push_back({a, r.cl, r.cd});
        if (r.cl > best) {
            best = r.cl;
            falling = 0;
        } else if (++falling >= 2) {
            break;  // past the stall
        }
    }
    if (pts.size() < 5 || best <= 0.0) return polar;
    polar.clMax = best;
    // Straight-line fits over the smooth-flow part (lift below 75% of its most).
    double n = 0, sa = 0, sl = 0, saa = 0, sal = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (const Point& p : pts) {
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
    // Top speed and best climb: scan from the stall speed to Mach 0.85.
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
