// Aerowright against real wind tunnels. The measured values are in tests/data
// (each file says where it is from); the limits here are a little wider than
// what the solver manages today, so a change that makes it less true fails.
// docs/validation.html shows the same comparisons as graphs.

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

    // Drag of the smooth airfoil (Ladson's was tripped, which our solver doesn't do).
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
    // At 100,000 the lift still holds; the drag reads too low (a known gap: the
    // real airfoil has a long bubble of separated air there).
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
        const bool usual = r[2] <= 16.0;  // thicker roots than any preset has: our lift is too high there
        CHECK(std::abs(s.mostLift / r[11] - 1.0) < (usual ? 0.05 : 0.23));
        CHECK(std::abs(s.liftSlope / r[10] - 1.0) < (usual ? 0.07 : 0.14));
        CHECK(std::abs(s.zeroLiftAngle - r[9]) < (usual ? 0.6 : 1.0));
        CHECK(std::abs(s.bestLiftDrag / r[8] - 1.0) < (usual ? 0.15 : 0.25));
    }
}

TEST_CASE("Accuracy: 68 airfoils from NACA Report 460", "[accuracy]") {
    // Drag is left out: this tunnel's air was rough, so its drag is high.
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

    // The models were whole wings (aspect ratio 6): the same wings in ours.
    for (const auto& r : loadData("naca_report_460.csv")) {
        const int code = static_cast<int>(r[0]);
        if (code != 12 && code != 2412 && code != 4412 && code != 4415) continue;
        const Summary s = summarise(wingCurve(rectangularWing(code), 3.1e6, 12.0, 24.0, 2.0));
        INFO("NACA " << code << " wing: most lift " << s.mostLift << ", measured " << r[1]);
        CHECK(std::abs(s.mostLift / r[1] - 1.0) < 0.17);
    }
}
