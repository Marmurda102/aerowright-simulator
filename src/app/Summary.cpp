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

bool wholePlane(const Project& p) {
    return p.kind == DesignKind::Airframe && p.firstBody() != nullptr;
}

const char* thing(const Project& p) {
    return wholePlane(p) ? "plane" : "wing";
}

// Aspect ratio (span squared over area) of the main wing.
double aspectRatio(const Part& w) {
    const double sum = w.wing.rootChord + w.wing.tipChord;
    return sum > 1e-9 ? 2.0 * w.wing.span / sum : 0.0;  // span / mean chord
}

// One short tip for a design whose lift / drag is low.
std::string tipForLowLiftDrag(const Project& project, double bodyShare) {
    if (bodyShare > 0.45) return " Tip: try a slimmer body, it makes most of the drag.";
    if (project.hasLiftingPart()) {
        const Part& w = project.main();
        if (aspectRatio(w) < 6.0) return " Tip: try a longer, slimmer wing.";
        if (w.airfoil.thickness > 0.15) return " Tip: try a thinner airfoil.";
    }
    return " Tip: try less pitch or a slimmer shape.";
}

// "14.1 (good for a whole plane)"
std::string ratedLiftDrag(double ld, bool plane) {
    return fmt("%.1f", ld) + " (" + liftDragRating(ld, plane) + " for a " + (plane ? "whole plane" : "wing") + ")";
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

const char* liftDragRating(double ld, bool plane) {
    const double fair = plane ? 6.0 : 8.0, good = plane ? 12.0 : 15.0, high = plane ? 18.0 : 25.0;
    if (ld < fair) return "low";
    if (ld < good) return "fair";
    if (ld < high) return "good";
    return "very high";
}

std::string describeNow(const Project& project, const aero::AeroResult& r, const FlightNumbers* flight, const DisplayUnits& units) {
    if (!r.ok || project.empty()) return "";
    const bool plane = wholePlane(project);
    std::string s;
    if (!project.hasLiftingPart()) {
        s = "With no wing it makes almost no lift; its drag is " + forceText(r.drag) + ".";
        if (plane) s += " Add a wing (Add part > Wing) to make it fly.";
        return s;
    }
    if (r.lift <= 0.0) {
        s = "At this pitch the " + std::string(thing(project)) + " pushes down instead of up (" + forceText(r.lift) +
            "): tilt it up to make lift.";
        return s;
    }
    // First line: does it fly? Second line: how well, and what else to know.
    const std::string holds = massText(r.lift / kG);
    bool tip = true;
    if (flight && flight->ok) {
        const std::string mass = massText(project.mass);
        const double share = r.lift / std::max(flight->weight, 1e-9);
        const std::string level = "For level flight, set pitch to about " + fmt("%.1f°", flight->angleNeeded) + ".";
        if (!flight->canHoldUp) {
            s = "Too slow to fly: at " + units.speedText(project.conditions.airspeed) + " no pitch makes enough lift to hold its " + mass + ". It needs at least " +
                units.speedText(std::ceil(flight->stallSpeed * units.perSpeed()) / units.perSpeed()) + ".";
            tip = false;
        } else if (share < 0.97) {
            s = "Not enough lift to stay up: it can hold " + holds + " but weighs " + mass + ". " + level;
            tip = false;
        } else if (share > 1.03) {
            s = "More lift than it needs: it can hold " + holds + " and weighs " + mass + ", so it would climb. " + level;
        } else {
            s = "Just the right lift to fly level: it can hold " + holds + " and weighs " + mass + ".";
        }
    } else {
        s = "It makes " + forceText(r.lift) + " of lift, enough to hold up " + holds + ".";
    }
    const double ld = std::abs(r.drag) > 1e-9 ? r.lift / r.drag : 0.0;
    const std::string rating = liftDragRating(ld, plane);
    s += "\nEvery 1 N of drag gives it " + fmt("%.1f N", ld) + " of lift (its lift / drag), which is " + rating + " for a " + (plane ? "whole plane" : "wing") + ".";
    if (plane) {
        bool hasWing = false;
        for (const Part& p : project.parts) hasWing = hasWing || p.kind == PartKind::Wing;
        if (!hasWing) {
            s += " It has no main wing yet, so only its tail makes lift: add one (Add part > Wing).";
            tip = false;
        }
    }
    if (r.stalledShare > 0.02) {
        s += fmt(" %.0f%%", 100.0 * r.stalledShare) + " of the wing has stalled (the air has come off its top), so more pitch now adds drag, not lift.";
        tip = false;
    }
    if (tip && (rating == "low" || rating == "fair")) s += tipForLowLiftDrag(project, r.drag > 1e-12 ? r.bodyDrag / r.drag : 0.0);
    if (flight && flight->ok && flight->canHoldUp) {
        const auto climb = [&](double rate) { return fmt(units.height == HeightUnit::Feet ? "%.0f " : "%.1f ", rate * units.perClimb()) + units.climbName(); };
        if (flight->hasEngines && !flight->canFlyLevel) {
            s += " Its engines are too weak to keep it level at any speed: give it more thrust or less drag.";
        } else if (flight->hasEngines) {
            s += " It can fly from " + fmt("%.0f", units.perSpeed() * flight->stallSpeed) + " to " + (flight->topSpeedLimited ? "over " : "") + units.speedText(flight->topSpeed) + ".";
            s += flight->climbRate >= 0.0 ? " At this speed and the right pitch, it can climb at " + climb(flight->climbRate) + "."
                                          : " At this speed its engines can't keep up, so it sinks at " + climb(-flight->climbRate) + ".";
        } else {
            s += " With no engine, it glides " + fmt("%.0f ", flight->bestGlide) + units.heightName() + " forward for every 1 " + units.heightName() + " it drops (best at " +
                 units.speedText(flight->bestGlideSpeed) + ").";
        }
    }
    return s;
}

// Lift this far below its highest by the end of a pitch test: the peak was a real one, not a ripple.
constexpr double kPastPeak = 0.985;

std::string describeTest(const Project& project, const TunnelTest& test, const DisplayUnits& units) {
    const auto& smp = test.samples();
    if (smp.size() < 3) return "";
    const bool plane = wholePlane(project);
    const SweepWhat what = test.what();
    const TestSample& first = smp.front();
    const TestSample& last = smp.back();

    std::size_t iMax = 0, iBest = 0;
    double best = -1e30;
    for (std::size_t i = 0; i < smp.size(); ++i) {
        if (smp[i].lift > smp[iMax].lift) iMax = i;
        const double ld = smp[i].drag > 1e-12 ? smp[i].lift / smp[i].drag : -1e30;
        if (smp[i].lift > 0.0 && ld > best) {
            best = ld;
            iBest = i;
        }
    }
    const bool anyLift = best > -1e29;
    const double bodyShare = anyLift && smp[iBest].drag > 0.0 ? smp[iBest].bodyDrag / smp[iBest].drag : 0.0;
    const auto bestSentence = [&](const std::string& where) {
        if (!anyLift) return std::string(" It made no upward lift anywhere in this test: tilt it up.");
        const std::string rating = liftDragRating(best, plane);
        std::string s = " It's most efficient at " + where + ", with a lift / drag of " + ratedLiftDrag(best, plane) + ".";
        if (rating == "low" || rating == "fair") s += tipForLowLiftDrag(project, bodyShare);
        return s;
    };

    // What stayed put, so the numbers make sense.
    std::vector<std::string> kept;
    if (what != SweepWhat::Airspeed) kept.push_back(units.speedText(first.airspeed));
    if (what != SweepWhat::Angle) kept.push_back(fmt("%.1f° pitch", first.angle));
    if (what != SweepWhat::Altitude) kept.push_back(std::abs(first.altitude) < 0.5 ? std::string("sea level") : units.heightText(first.altitude) + " up");
    const std::string it = "the " + std::string(thing(project));
    std::string s = "At " + kept[0] + " and " + kept[1] + ", ";

    // With a mass: where lift is just enough to hold the plane up.
    const double weight = project.mass * kG;
    const std::string mass = massText(project.mass);
    std::size_t cross = 0;
    for (std::size_t i = 1; i < smp.size() && cross == 0 && project.mass > 0.0; ++i) {
        if ((smp[i - 1].lift >= weight) != (smp[i].lift >= weight)) cross = i;
    }
    double crossAt = 0.0;
    if (cross > 0) {
        const double a = smp[cross - 1].lift - weight, b = smp[cross].lift - weight;
        const double f = std::abs(b - a) > 1e-12 ? a / (a - b) : 0.0;
        crossAt = smp[cross - 1].swept(what) + f * (smp[cross].swept(what) - smp[cross - 1].swept(what));
    }
    const bool heldAtStart = first.lift >= weight;

    if (what == SweepWhat::Angle) {
        const bool peaked = iMax + 2 < smp.size() && smp.back().lift < kPastPeak * smp[iMax].lift;
        // Where a quarter of the wing has stalled (lift can still rise past it
        // while the tail and body keep adding theirs).
        std::size_t iStall = smp.size();
        for (std::size_t i = 0; i < smp.size(); ++i) {
            if (smp[i].stalledShare >= 0.25) {
                iStall = i;
                break;
            }
        }
        const std::string most = forceText(smp[iMax].lift) + ", enough to hold up " + massText(smp[iMax].lift / kG);
        if (smp[iMax].lift <= 0.0) {
            s += it + " pushed down at every pitch in this test.";
        } else if (peaked) {
            s += it + " stalls at " + fmt("%.1f°", smp[iMax].angle) + ". That's where it lifts the most (" + most +
                 "). Pitch up more and lift drops while drag shoots up.";
        } else if (iStall < smp.size()) {
            s += "the wing starts to stall at about " + fmt("%.1f°", smp[iStall].angle) + ". Pitch up more and lift grows slowly while drag climbs fast. The most lift was " +
                 most + ", at " + fmt("%.1f°", smp[iMax].angle) + ".";
        } else {
            s += "lift keeps growing up to " + fmt("%.1f°", smp[iMax].angle) + " (" + most + "). It didn't stall: test a higher pitch to find where it does.";
        }
        if (project.mass > 0.0 && smp[iMax].lift > 0.0) {
            if (cross > 0) {
                s += heldAtStart ? " Past about " + fmt("%.1f°", crossAt) + " it can't hold its " + mass + "."
                                 : " To fly level with its " + mass + ", it needs about " + fmt("%.1f°", crossAt) + ".";
            } else {
                s += heldAtStart ? " It can hold its " + mass + " at every pitch tested." : " It never lifts its own " + mass + ": fly faster.";
            }
        }
        s += bestSentence(fmt("%.1f°", smp[iBest].angle));
        return s;
    }
    if (what == SweepWhat::Airspeed) {
        const TestSample &slow = first.airspeed <= last.airspeed ? first : last, &fast = first.airspeed <= last.airspeed ? last : first;
        if (project.mass > 0.0) {
            if (cross > 0) s += it + " can hold its " + mass + " from about " + units.speedText(crossAt) + ". Any slower and it sinks. Lift";
            else if (heldAtStart) s += it + " can hold its " + mass + " at every speed tested. Lift";
            else s += it + " never lifts its own " + mass + ": pitch up or fly faster. Lift";
        } else {
            s += "lift";
        }
        s += " and drag grow with the square of the speed: go twice as fast and you get four times as much. Here lift goes from " +
             forceText(slow.lift) + " at " + units.speedText(slow.airspeed) + " to " + forceText(fast.lift) + " at " + units.speedText(fast.airspeed) + ".";
        s += bestSentence(units.speedText(smp[iBest].airspeed));
        return s;
    }
    const TestSample &low = first.altitude <= last.altitude ? first : last, &high = first.altitude <= last.altitude ? last : first;
    if (project.mass > 0.0) {
        if (cross > 0) s += it + " can hold its " + mass + " up to about " + units.heightText(crossAt) + ". Higher than that, it has to fly faster.";
        else if (heldAtStart) s += it + " can hold its " + mass + " at every height tested.";
        else s += it + " never lifts its own " + mass + ": pitch up or fly faster.";
        s += " The air thins";
    } else {
        s += "the air thins";
    }
    s += " as you climb: at " + units.heightText(high.altitude) + " there is only " +
         fmt("%.0f%%", 100.0 * (low.density > 0.0 ? high.density / low.density : 1.0)) + " as much as at " + units.heightText(low.altitude) +
         ", so lift falls from " + forceText(low.lift) + " to " + forceText(high.lift) + ".";
    const double ldLow = low.drag > 1e-12 ? low.lift / low.drag : 0.0, ldHigh = high.drag > 1e-12 ? high.lift / high.drag : 0.0;
    if (ldLow > 0.0 && std::abs(ldHigh - ldLow) < 0.1 * ldLow) {
        s += " Drag falls just as much, so lift / drag stays about " + ratedLiftDrag(ldLow, plane) + ".";
    } else if (ldLow > 0.0) {
        s += " Lift / drag goes from " + fmt("%.1f", ldLow) + " to " + fmt("%.1f", ldHigh) + ".";
    }
    return s;
}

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
        if (iStall == smp.size() && smp[i].stalledShare >= 0.25) iStall = i;  // a quarter of the wing, as in describeTest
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
