// Compares Aerowright with real wind tunnels. The measured values are in tests/data, with their
// sources. The limits are a little wider than what the app manages today, so a change that makes
// it less true fails.
// docs/validation.html shows the same as graphs.

#include <algorithm>
#include <cmath>

#include <catch2/catch_test_macros.hpp>

#include "Accuracy.h"

using namespace aw;
using namespace aw::accuracy;

TEST_CASE("Accuracy: NACA 0012 lift and drag at Reynolds number 6 million", "[accuracy]") {
    const auto curve = sectionCurve(*sectionFor(airfoilFor(12)), 6e6, -6.0, 20.0, 0.5);

    double most = 0.0;
    for (const auto& r : loadData("naca0012_ladson.csv")) {
        INFO("measured lift " << r[1] << " at " << r[0] << " degrees");
        most = std::max(most, r[1]);
        if (r[0] < 12.5) CHECK(std::abs(liftAt(curve, r[0]) - r[1]) < 0.03);
        else if (r[0] < 15.5) CHECK(std::abs(liftAt(curve, r[0]) - r[1]) < 0.07);
    }
    const Summary ours = summarise(curve);
    CHECK(std::abs(ours.mostLift / most - 1.0) < 0.10);
    CHECK(std::abs(ours.mostLiftAngle - 17.2) < 1.5);

    // The drag of the smooth airfoil. (Ladson's had a rough strip on it, which the app doesn't
    // do.)
    double sum = 0.0, n = 0.0;
    for (const auto& r : loadData("naca0012_abbott_drag.csv")) {
        if (r[0] < 0.0) continue;
        const double off = dragAtLift(curve, r[0]) / r[1] - 1.0;
        INFO("measured drag " << r[1] << " at lift " << r[0]);
        CHECK(std::abs(off) < 0.17);
        sum += off;
        n += 1.0;
    }
    CHECK(std::abs(sum / n) < 0.10);
}

TEST_CASE("Accuracy: NACA 2415 at model-plane size", "[accuracy]") {
    const auto af = sectionFor(airfoilFor(2415));
    const auto rows = loadData("naca2415_uiuc.csv");
    for (const double re : {200600.0, 301100.0}) {
        const auto curve = sectionCurve(*af, re, -6.0, 13.0, 0.5);
        double sum = 0.0, n = 0.0;
        for (const auto& r : rows) {
            if (r[0] != re) continue;
            INFO("Reynolds number " << re << ", " << r[1] << " degrees, measured lift " << r[2] << ", drag " << r[3]);
            CHECK(std::abs(liftAt(curve, r[1]) - r[2]) < 0.07);
            const double cl = liftAt(curve, r[1]);
            const double cd = dragAtLift(curve, cl);
            CHECK(std::abs(cd / r[3] - 1.0) < 0.22);
            sum += cd / r[3] - 1.0;
            n += 1.0;
        }
        CHECK(std::abs(sum / n) < 0.08);
    }
    // At a Reynolds number of 100,000 the lift is still right, but the drag is too low. This is a
    // known gap: the real airfoil has a long bubble of slow air there.
    const auto small = sectionCurve(*af, 100600.0, -6.0, 13.0, 0.5);
    for (const auto& r : rows) {
        if (r[0] == 100600.0) CHECK(std::abs(liftAt(small, r[1]) - r[2]) < 0.12);
    }
}

TEST_CASE("Accuracy: a real tapered wing, point by point", "[accuracy]") {
    const auto r = loadData("naca_tn_1270.csv").front();
    const auto curve = wingCurve(taperedWing(r[0], r[1], r[2] / 100.0, r[3] / 100.0, r[5]), r[6], -6.0, 24.0, 1.0);
    for (const auto& p : loadData("naca_tn_1270_wing1_lift.csv")) {
        INFO("measured lift " << p[1] << " at " << p[0] << " degrees");
        CHECK(std::abs(liftAt(curve, p[0]) - p[1]) < 0.09);
    }
    for (const auto& p : loadData("naca_tn_1270_wing1_drag.csv")) {
        if (p[0] < 0.1) continue;
        INFO("measured drag " << p[1] << " at lift " << p[0]);
        CHECK(std::abs(dragAtLift(curve, p[0]) / p[1] - 1.0) < 0.18);
    }
}

TEST_CASE("Accuracy: seven tapered wings", "[accuracy]") {
    for (const auto& r : loadData("naca_tn_1270.csv")) {
        INFO("aspect ratio " << r[1] << ", " << r[2] << "% thick at the root");
        const Summary s = summarise(wingCurve(taperedWing(r[0], r[1], r[2] / 100.0, r[3] / 100.0, r[5]), r[6], -6.0, 24.0, 1.0));
        const bool usual = r[2] <= 16.0;  // thicker than any preset; our lift is too high there
        CHECK(std::abs(s.mostLift / r[11] - 1.0) < (usual ? 0.05 : 0.23));
        CHECK(std::abs(s.liftSlope / r[10] - 1.0) < (usual ? 0.07 : 0.14));
        CHECK(std::abs(s.zeroLiftAngle - r[9]) < (usual ? 0.6 : 1.0));
        CHECK(std::abs(s.bestLiftDrag / r[8] - 1.0) < (usual ? 0.15 : 0.25));
    }
}

namespace {
// How fast the lift or twist grows between -4 and 8.4 degrees.
double slopeOf(std::vector<AircraftPoint> c, bool lift) {
    if (lift) {
        for (AircraftPoint& p : c) p.cm = p.cl;
    }
    return momentSlope(c, -4.1, 8.4);
}
struct Compared {
    std::vector<AircraftPoint> real, ours;
};
Compared compare(const Aircraft& aircraft, const char* file, bool drag) {
    Compared c;
    std::vector<double> angles;
    for (const auto& r : loadData(file)) {
        angles.push_back(r[0]);
        c.real.push_back({r[0], r[1], drag ? r[2] : 0.0, drag ? r[3] : r[2]});
    }
    c.ours = aircraftCurve(aircraft, angles);
    return c;
}
}  // namespace

// Real aircraft have gaps, rivets and windows that ours don't, so they have more drag and stall
// earlier. These two only check that we stay on that side.
TEST_CASE("Accuracy: a light twin, full size", "[accuracy][aircraft]") {
    const Compared whole = compare(lightTwin(true), "nasa_tn_d4983_complete.csv", true);
    const Compared bare = compare(lightTwin(false), "nasa_tn_d4983_no_tail.csv", false);
    for (std::size_t i = 0; i < whole.real.size(); ++i) {
        INFO(whole.real[i].angle << " degrees");
        if (whole.real[i].angle < 11.0) CHECK(std::abs(whole.ours[i].cl - whole.real[i].cl) < 0.08);
        CHECK(whole.ours[i].cd < whole.real[i].cd);
        CHECK(whole.ours[i].cd > 0.38 * whole.real[i].cd);
    }
    CHECK(std::abs(slopeOf(whole.ours, true) / slopeOf(whole.real, true) - 1.0) < 0.07);
    // How much the tail adds to the stability, and how stable the whole plane is [average chords].
    const double tailReal = slopeOf(whole.real, false) - slopeOf(bare.real, false), tailOurs = slopeOf(whole.ours, false) - slopeOf(bare.ours, false);
    CHECK(std::abs(tailOurs / tailReal - 1.0) < 0.08);
    const auto margin = [](const std::vector<AircraftPoint>& c) { return -slopeOf(c, false) / slopeOf(c, true); };
    CHECK(std::abs(margin(whole.ours) - margin(whole.real)) < 0.04);
}

TEST_CASE("Accuracy: a light single-engine plane, full size", "[accuracy][aircraft]") {
    const Compared whole = compare(lightSingle(true), "nasa_tn_d5857_complete.csv", true);
    const Compared bare = compare(lightSingle(false), "nasa_tn_d5857_no_tail.csv", false);
    CHECK(std::abs(slopeOf(whole.ours, true) / slopeOf(whole.real, true) - 1.0) < 0.13);
    const double tailReal = slopeOf(whole.real, false) - slopeOf(bare.real, false), tailOurs = slopeOf(whole.ours, false) - slopeOf(bare.ours, false);
    CHECK(std::abs(tailOurs / tailReal - 1.0) < 0.15);
    const auto margin = [](const std::vector<AircraftPoint>& c) { return -slopeOf(c, false) / slopeOf(c, true); };
    CHECK(std::abs(margin(whole.ours) - margin(whole.real)) < 0.05);
}

TEST_CASE("Accuracy: tails of every size and place behind a swept wing", "[accuracy][aircraft]") {
    double sum = 0.0, n = 0.0;
    for (const auto& r : loadData("naca_report_1096.csv")) {
        INFO("body " << r[0] << " in, tail " << r[1] << " of the wing, " << r[2] << " in up, " << r[3] << " chords back");
        const double ours = momentSlope(aircraftCurve(sweptModel(r[0], r[1], r[2], r[3]), {-4.0, 0.0, 4.0}), -4.0, 4.0);
        CHECK(std::abs(ours - r[4]) < 0.005);
        sum += std::abs(ours - r[4]);
        n += 1.0;
    }
    CHECK(sum / n < 0.002);
}

TEST_CASE("Accuracy: 68 airfoils from NACA Report 460", "[accuracy]") {
    // The drag is left out: the air in this tunnel was rough, so its drag is too high.
    double lift = 0.0, slope = 0.0, zero = 0.0, n = 0.0;
    for (const auto& r : loadData("naca_report_460.csv")) {
        const int code = static_cast<int>(r[0]);
        if (code % 100 < 9 || code % 100 > 15) continue;  // the thicknesses planes and models use
        const Summary s = summarise(sectionCurve(*sectionFor(airfoilFor(code)), 3.1e6, -8.0, 22.0, 1.0));
        INFO("NACA " << code);
        CHECK(std::abs(s.mostLift - r[1]) < 0.35);
        CHECK(std::abs(s.liftSlope / r[4] - 1.0) < 0.20);
        CHECK(std::abs(s.zeroLiftAngle - r[3]) < 1.9);
        lift += std::abs(s.mostLift / r[1] - 1.0);
        slope += std::abs(s.liftSlope / r[4] - 1.0);
        zero += std::abs(s.zeroLiftAngle - r[3]);
        n += 1.0;
    }
    CHECK(n > 30.0);
    CHECK(lift / n < 0.06);
    CHECK(slope / n < 0.10);
    CHECK(zero / n < 0.55);

    // The models were whole wings, so ours are too.
    for (const auto& r : loadData("naca_report_460.csv")) {
        const int code = static_cast<int>(r[0]);
        if (code != 12 && code != 2412 && code != 4412 && code != 4415) continue;
        const Summary s = summarise(wingCurve(rectangularWing(code), 3.1e6, 12.0, 24.0, 2.0));
        INFO("NACA " << code << " wing: most lift " << s.mostLift << ", measured " << r[1]);
        CHECK(std::abs(s.mostLift / r[1] - 1.0) < 0.17);
    }
}
