#include <algorithm>
#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "geometry/Naca.h"

using Catch::Approx;
using namespace aw;

TEST_CASE("NACA codes parse and print", "[naca]") {
    auto p = parseNaca4("2412");
    REQUIRE(p);
    CHECK(p->maxCamber == Approx(0.02));
    CHECK(p->maxCamberPosition == Approx(0.4));
    CHECK(p->thickness == Approx(0.12));
    CHECK(naca4Code(*p) == "2412");

    CHECK(parseNaca4("NACA 0012"));
    CHECK(parseNaca4("naca0012"));
    CHECK_FALSE(parseNaca4("241"));
    CHECK_FALSE(parseNaca4("24123"));
    CHECK_FALSE(parseNaca4("2400"));   // zero thickness
    CHECK_FALSE(parseNaca4("2012"));   // camber with no position
    CHECK_FALSE(parseNaca4("24x2"));
}

TEST_CASE("NACA 0012 thickness matches the published formula", "[naca]") {
    Naca4Params p{0.0, 0.0, 0.12, false};
    // Hand-worked value of the original formula at x = 0.3.
    CHECK(naca4Thickness(p, 0.3) == Approx(0.060018).epsilon(1e-4));
    CHECK(naca4Thickness(p, 0.0) == Approx(0.0).margin(1e-12));
    // Open trailing edge keeps a small thickness; closed one goes to zero.
    CHECK(naca4Thickness(p, 1.0) == Approx(0.00126).epsilon(1e-2));
    p.closedTrailingEdge = true;
    CHECK(naca4Thickness(p, 1.0) == Approx(0.0).margin(1e-12));
}

TEST_CASE("Outline is symmetric for 0012 and has the right thickness", "[naca]") {
    const auto params = *parseNaca4("0012");
    const auto outline = naca4Outline(params, 121);
    REQUIRE(outline.size() == 241);
    // Selig order: starts and ends at the trailing edge, nose in the middle.
    CHECK(outline.front().x == Approx(1.0));
    CHECK(outline.back().x == Approx(1.0));
    CHECK(outline[120].x == Approx(0.0).margin(1e-12));
    for (int i = 0; i < 120; ++i) {
        CHECK(outline[i].y == Approx(-outline[240 - i].y).margin(1e-12));
    }
    double maxThickness = 0.0;
    for (int i = 0; i < 120; ++i) maxThickness = std::max(maxThickness, outline[i].y - outline[240 - i].y);
    CHECK(maxThickness == Approx(0.12).epsilon(2e-3));
}

TEST_CASE("2412 camber line peaks at 2% at 40% chord", "[naca]") {
    const auto params = *parseNaca4("2412");
    CHECK(naca4Camber(params, 0.4) == Approx(0.02));
    CHECK(naca4CamberSlope(params, 0.4) == Approx(0.0).margin(1e-12));
    CHECK(naca4Camber(params, 0.2) < 0.02);
    CHECK(naca4Camber(params, 0.7) < 0.02);
    // Upper surface sits above the lower one everywhere along the chord.
    const auto outline = naca4Outline(params, 81);
    for (int i = 1; i < 80; ++i) CHECK(outline[i].y > outline[160 - i].y);
}

TEST_CASE("A tiny thickness change changes the shape", "[naca][sensitivity]") {
    // Simulation rule: 12.0 % and 12.1 % are different airfoils.
    Naca4Params a = *parseNaca4("2412");
    Naca4Params b = a;
    b.thickness = 0.121;
    const auto oa = naca4Outline(a, 61);
    const auto ob = naca4Outline(b, 61);
    CHECK(ob[30].y > oa[30].y);
    // Same input -> bit-for-bit the same outline.
    CHECK(naca4Outline(a, 61) == oa);
}
