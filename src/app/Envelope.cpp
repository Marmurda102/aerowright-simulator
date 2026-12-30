#include "app/Envelope.h"

#include <algorithm>
#include <cmath>

namespace aw {

LoadLimits loadLimits(StrengthClass strength) {
    switch (strength) {
        case StrengthClass::Aerobatic: return {6.0, -3.0};
        case StrengthClass::Airliner: return {2.5, -1.0};
        case StrengthClass::Normal: break;
    }
    return {3.8, -1.52};
}

FlightEnvelope flightEnvelope(const Project& project, const DragPolar& polar, double speed, double density, double speedOfSound) {
    FlightEnvelope e;
    const FlightNumbers f = flightNumbers(project, polar, speed, density, speedOfSound);
    if (!f.ok || f.stallSpeed <= 0.0) return e;
    e.ok = true;
    e.limits = loadLimits(project.strength);
    e.stallSpeed = f.stallSpeed;
    // Load is lift / weight, and twice the speed gives four times the most lift.
    const double corner = f.stallSpeed * std::sqrt(e.limits.up);
    if (f.hasEngines && f.canFlyLevel) {
        e.topSpeed = f.topSpeed;
        e.topSpeedLimited = f.topSpeedLimited;
    }
    e.fastest = e.topSpeed ? *e.topSpeed : 1.5 * corner;
    if (corner <= e.fastest) e.manoeuvringSpeed = corner;

    const auto edge = [&](double stall, double limit) {  // stall: the stall speed at 1 g, right way up or upside down
        constexpr int kSteps = 60;
        std::vector<glm::dvec2> line;
        const double sign = limit < 0.0 ? -1.0 : 1.0;
        const double meet = std::min(stall * std::sqrt(std::abs(limit)), e.fastest);
        for (int i = 0; i <= kSteps; ++i) {
            const double v = meet * i / kSteps;
            line.emplace_back(v, sign * (v / stall) * (v / stall));
        }
        if (meet < e.fastest) line.emplace_back(e.fastest, limit);
        return line;
    };
    e.up = edge(f.stallSpeed, e.limits.up);
    if (polar.clMin < 0.0) {
        e.stallSpeedInverted = f.stallSpeed * std::sqrt(polar.clMax / -polar.clMin);
        e.down = edge(*e.stallSpeedInverted, e.limits.down);
    }
    return e;
}

EnvelopePlace placeIn(const FlightEnvelope& envelope, const DragPolar& polar, double pitch, double speed, double load) {
    if (load > envelope.limits.up || load < envelope.limits.down) return EnvelopePlace::Overloaded;
    const auto most = std::max_element(polar.points.begin(), polar.points.end(), [](const PolarPoint& a, const PolarPoint& b) { return a.cl < b.cl; });
    if (most != polar.points.end() && pitch > most->alpha) return EnvelopePlace::Stalled;
    if (polar.clMin < 0.0 && pitch < polar.alphaMin) return EnvelopePlace::Stalled;
    if (envelope.topSpeed && speed > *envelope.topSpeed) return EnvelopePlace::TooFast;
    return EnvelopePlace::Inside;
}

}  // namespace aw
