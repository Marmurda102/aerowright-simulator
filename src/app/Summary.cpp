#include "app/Summary.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace aw {
namespace {

constexpr double kG = 9.80665;

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), f, v);
    return buf;
}

std::string withCommas(long long v) {
    std::string digits = std::to_string(std::llabs(v)), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return (v < 0 ? "-" : "") + out;
}

}  // namespace

bool readNumber(const std::string& text, double& value) {
    std::string digits;
    for (char c : text) {
        if (c != ',') digits += c;
    }
    char* end = nullptr;
    const double v = std::strtod(digits.c_str(), &end);
    if (end == digits.c_str() || !std::isfinite(v)) return false;
    value = v;
    return true;
}

std::string forceText(double n) {
    const double a = std::abs(n);
    if (a >= 1.0e6) return fmt("%.2f MN", n / 1.0e6);
    if (a >= 1.0e4) return fmt("%.0f kN", n / 1000.0);
    if (a >= 1.0e3) return fmt("%.1f kN", n / 1000.0);
    if (a >= 10.0) return fmt("%.0f N", n);
    return fmt("%.2f N", n);
}

std::string massText(double kg) {
    const double a = std::abs(kg);
    if (a >= 100.0) return withCommas(std::llround(kg)) + " kg";
    if (a >= 1.0) return fmt("%.1f kg", kg);
    return fmt("%.2f kg", kg);
}

std::string describeNow(const Project& project, const aero::AeroResult& r, const FlightNumbers* flight) {
    if (!r.ok || project.empty()) return "";
    if (std::none_of(project.parts.begin(), project.parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; })) return "No wing.";
    if (r.lift <= 0.0) return "Negative lift at this pitch.";
    if (!flight || !flight->ok) return "";
    if (!flight->canHoldUp) return "Below the stall speed.";
    if (flight->hasEngines && !flight->canFlyLevel) return "Not enough thrust for level flight.";
    const double share = r.lift / std::max(flight->weight, 1e-9);
    if (share >= 0.97 && share <= 1.03) return "Lift equals weight.";
    return std::string(share < 1.0 ? "Lift is below" : "Lift is above") + " the weight. Level flight is at " + fmt("%.1f°", flight->angleNeeded) + " pitch.";
}

// The lift has to drop this far by the end of the test before it counts as a real stall, and not a
// small dip.
constexpr double kPastPeak = 0.985;

std::string describeCurve(const Project& project, const TunnelTest& test, const DisplayUnits& units) {
    const auto& smp = test.samples();
    if (smp.size() < 3) return "";
    const SweepWhat what = test.what();
    const auto place = [&](double v) {
        return what == SweepWhat::Angle ? fmt("%.1f°", v) : what == SweepWhat::Airspeed ? units.speedText(v, 1) : units.heightText(v);
    };
    std::size_t iMax = 0, iBest = 0, iStall = smp.size();
    double best = 0.0;
    for (std::size_t i = 0; i < smp.size(); ++i) {
        if (smp[i].lift > smp[iMax].lift) iMax = i;
        const double ld = smp[i].drag > 1e-12 ? smp[i].lift / smp[i].drag : 0.0;
        if (ld > best) {
            best = ld;
            iBest = i;
        }
        if (iStall == smp.size() && smp[i].stalledShare >= 0.25) iStall = i;  // a quarter of the wing
    }
    if (best <= 0.0) return "No upward lift between " + place(smp.front().swept(what)) + " and " + place(smp.back().swept(what)) + ".";
    std::string s;
    if (what == SweepWhat::Angle) {
        const bool peaked = iMax + 2 < smp.size() && smp.back().lift < kPastPeak * smp[iMax].lift;
        if (peaked) s = "Stall is at " + place(smp[iMax].angle) + ", with " + forceText(smp[iMax].lift) + " of lift.";
        else if (iStall < smp.size()) s = "Stall starts at about " + place(smp[iStall].angle) + ".";
        else s = "No stall up to " + place(smp.back().angle) + ".";
        return s + " Best lift / drag is " + fmt("%.1f", best) + ", at " + place(smp[iBest].angle) + ".";
    }
    if (project.mass > 0.0) {
        const double weight = project.mass * kG;
        for (std::size_t i = 1; i < smp.size(); ++i) {
            const double a = smp[i - 1].lift - weight, b = smp[i].lift - weight;
            if ((a >= 0.0) == (b >= 0.0)) continue;
            const double f = a / (a - b);
            return "Lift matches the weight at " + place(smp[i - 1].swept(what) + f * (smp[i].swept(what) - smp[i - 1].swept(what))) + ".";
        }
        return smp.front().lift >= weight ? "Lift is above the weight all the way." : "Lift is below the weight all the way.";
    }
    return "Lift goes from " + forceText(smp.front().lift) + " to " + forceText(smp.back().lift) + ".";
}

}  // namespace aw
