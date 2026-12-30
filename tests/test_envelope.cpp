// Checks the flight envelope, against its formulas and a real plane.

#include <cmath>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/Aero.h"
#include "app/Envelope.h"
#include "app/Mass.h"
#include "app/ProjectFile.h"

using Catch::Approx;

namespace {

struct Plane {
    aw::Project project;
    aw::aero::FlowConditions flow;
    aw::DragPolar polar;
    aw::AeroModel model;
    [[nodiscard]] aw::FlightEnvelope envelope() const { return aw::flightEnvelope(project, polar, flow.speed, flow.density, 340.3); }
};
Plane planeOf(const std::string& name) {
    Plane p;
    const auto& t = aw::designTemplates();
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (name == t[i].name) p.project = aw::makeDesign(static_cast<int>(i));
    }
    REQUIRE(p.project.name == name);
    if (p.project.main().kind != aw::PartKind::Wing) p.project.parts.push_back(aw::makeWingFor(p.project));
    aw::syncMounts(p.project);
    aw::updateMass(p.project);
    p.model.prepare(p.project);
    p.flow = p.model.conditions(p.project, aw::evaluate(p.project));
    p.polar = aw::computePolar(p.model, p.flow);
    aw::addLowestLift(p.polar, p.model, p.flow);
    return p;
}

}  // namespace

TEST_CASE("Load limits are the certified ones", "[envelope]") {
    using S = aw::StrengthClass;
    CHECK(aw::loadLimits(S::Normal).up == 3.8);
    CHECK(aw::loadLimits(S::Normal).down == Approx(-0.4 * 3.8));  // US rule 14 CFR 23.337(b)
    CHECK(aw::loadLimits(S::Aerobatic).up == 6.0);
    CHECK(aw::loadLimits(S::Aerobatic).down == Approx(-0.5 * 6.0));
    CHECK(aw::loadLimits(S::Airliner).up == 2.5);  // US rule 14 CFR 25.337
    CHECK(aw::loadLimits(S::Airliner).down == -1.0);
}

TEST_CASE("A symmetric wing stalls the same way up and down", "[envelope]") {
    aw::Project p = aw::presetBlank(aw::DesignKind::Airframe);
    aw::Part wing;
    wing.airfoil = {0.0, 0.0, 0.12, true};
    wing.wing.span = 10.0;
    wing.wing.rootChord = wing.wing.tipChord = 1.4;
    wing.wing.sweep = wing.wing.dihedral = wing.wing.twist = wing.wing.incidence = 0.0;
    p.parts = {wing};
    p.conditions.airspeed = 50.0;
    aw::AeroModel model;
    model.prepare(p);
    const auto flow = model.conditions(p, aw::evaluate(p));
    aw::DragPolar polar = aw::computePolar(model, flow);
    aw::addLowestLift(polar, model, flow);
    REQUIRE(polar.ok);
    CHECK(-polar.clMin == Approx(polar.clMax).epsilon(0.01));
}

TEST_CASE("The envelope follows its formulas", "[envelope]") {
    Plane p = planeOf("Light plane, high wing");
    const aw::FlightEnvelope e = p.envelope();
    REQUIRE(e.ok);
    REQUIRE(e.manoeuvringSpeed);
    REQUIRE(e.topSpeed);
    REQUIRE(e.stallSpeedInverted);
    const double weight = p.project.mass * 9.80665, s = p.polar.referenceArea;
    for (const auto& [v, load] : {std::pair{e.stallSpeed, 1.0}, {*e.manoeuvringSpeed, 3.8}}) {
        CHECK(0.5 * p.flow.density * v * v * s * p.polar.clMax / weight == Approx(load).epsilon(1e-6));
    }
    const double vi = *e.stallSpeedInverted;
    CHECK(0.5 * p.flow.density * vi * vi * s * p.polar.clMin / weight == Approx(-1.0).epsilon(1e-6));
    CHECK(vi > e.stallSpeed);  // a curved wing is worse upside down
    // The edges start at zero speed, never pass a limit, and end at the top speed.
    for (const auto* line : {&e.up, &e.down}) {
        CHECK(line->front().x == 0.0);
        CHECK(line->back().x == Approx(*e.topSpeed));
        for (std::size_t i = 1; i < line->size(); ++i) {
            CHECK((*line)[i].x > (*line)[i - 1].x);
            CHECK((*line)[i].y <= e.limits.up + 1e-9);
            CHECK((*line)[i].y >= e.limits.down - 1e-9);
        }
    }
    CHECK(e.up.back().y == Approx(3.8));

    // Four times the mass means twice the stall speed. It can no longer reach its load limit, or
    // it can't fly at all.
    Plane heavy = p;
    heavy.project.mass *= 4.0;
    const aw::FlightEnvelope h = heavy.envelope();
    CHECK(h.stallSpeed == Approx(2.0 * e.stallSpeed));
    if (h.topSpeed) CHECK_FALSE(h.manoeuvringSpeed);

    p.project.strength = aw::StrengthClass::Aerobatic;
    CHECK(*p.envelope().manoeuvringSpeed == Approx(e.stallSpeed * std::sqrt(6.0)));
    p.project.mass = 0.0;
    CHECK_FALSE(p.envelope().ok);
}

TEST_CASE("Where a plane is in its envelope", "[envelope]") {
    using P = aw::EnvelopePlace;
    const Plane p = planeOf("Light plane, high wing");
    const aw::FlightEnvelope e = p.envelope();
    CHECK(aw::placeIn(e, p.polar, 2.0, 55.0, 1.2) == P::Inside);
    CHECK(aw::placeIn(e, p.polar, 24.0, 20.0, 0.6) == P::Stalled);
    CHECK(aw::placeIn(e, p.polar, -28.0, 20.0, -0.3) == P::Stalled);
    CHECK(aw::placeIn(e, p.polar, 10.0, 60.0, 4.0) == P::Overloaded);
    CHECK(aw::placeIn(e, p.polar, 28.0, 55.0, 4.4) == P::Overloaded);  // it stalls too, but this is worse
    CHECK(aw::placeIn(e, p.polar, -8.0, 70.0, -2.0) == P::Overloaded);
    CHECK(aw::placeIn(e, p.polar, 0.0, 100.0, 1.0) == P::TooFast);
}

TEST_CASE("Manoeuvring speed of a real four-seat plane", "[envelope][accuracy]") {
    // The Cessna 172S handbook says 105 knots at 2,550 lb. The preset is the same kind of plane, a
    // little lighter.
    const Plane p = planeOf("Light plane, high wing");
    const double real = 105.0 * 0.514444 * std::sqrt(p.project.mass / (2550.0 * 0.45359237));
    const aw::FlightEnvelope e = p.envelope();
    REQUIRE(e.manoeuvringSpeed);
    INFO("ours " << *e.manoeuvringSpeed << ", real " << real);
    CHECK(*e.manoeuvringSpeed == Approx(real).epsilon(0.12));
}

TEST_CASE("Every airframe has a sensible envelope", "[envelope]") {
    for (const char* name : {"Airliner", "Business jet", "Aerobatic plane", "Glider", "Flying wing", "RC model"}) {
        INFO(name);
        const Plane p = planeOf(name);
        const aw::FlightEnvelope e = p.envelope();
        REQUIRE(e.ok);
        REQUIRE(e.manoeuvringSpeed);
        REQUIRE(e.stallSpeedInverted);
        CHECK(p.polar.clMin < -0.4);
        CHECK(p.polar.alphaMin > -30.0);  // the stall was found
        CHECK(e.topSpeed.has_value() == (aw::engineCount(p.project) > 0));
    }
}

TEST_CASE("The strength is saved with the design", "[envelope][projectfile]") {
    aw::Project p = aw::presetBlank(aw::DesignKind::Airframe), back;
    std::string error;
    for (const auto s : {aw::StrengthClass::Normal, aw::StrengthClass::Aerobatic, aw::StrengthClass::Airliner}) {
        p.strength = s;
        REQUIRE(aw::projectFromJson(aw::projectToJson(p), back, error));
        CHECK(back.strength == s);
    }
}
