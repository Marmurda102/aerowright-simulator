// Checks the balance and stability, against textbooks where possible.

#include <cmath>
#include <memory>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/Aero.h"
#include "app/Balance.h"
#include "app/Flight.h"
#include "app/Mass.h"
#include "app/ProjectFile.h"
#include "geometry/BodyMesh.h"
#include "solvers/aero/Vlm.h"

using Catch::Approx;

namespace {

struct Twist {
    double atNoLift = 0.0;  // the twist where there is no lift
    double centre = 0.0;    // where extra lift pulls, in chords behind the front edge
};
Twist twistOf(aw::Naca4Params airfoil, double span, double tip, double sweep) {
    aw::aero::SurfaceInput s;
    s.airfoil = airfoil;
    s.section = std::make_shared<aw::aero::PanelAirfoil>(aw::naca4Outline(airfoil, 61));
    s.wing.span = span;
    s.wing.rootChord = 1.0;
    s.wing.tipChord = tip;
    s.wing.sweep = sweep;
    s.wing.dihedral = s.wing.twist = s.wing.incidence = 0.0;
    aw::aero::VortexLattice lattice;
    lattice.build({s});
    const aw::WingGeometry g = aw::wingGeometry(s.wing);
    aw::aero::FlowConditions f;
    f.speed = 60.0;
    f.referenceArea = g.area;
    f.referenceChord = g.meanAeroChord;
    f.referencePoint = {0.25, 0.0, 0.0};
    f.alphaDeg = 0.0;
    const auto a = lattice.solve(f);
    f.alphaDeg = 4.0;
    const auto b = lattice.solve(f);
    const double slope = (b.cm - a.cm) / (b.cl - a.cl);
    return {a.cm - slope * a.cl, 0.25 - slope * g.meanAeroChord};
}

struct Plane {
    aw::Project project;
    aw::AeroModel model;
    aw::aero::FlowConditions flow;
    aw::DragPolar polar;
    [[nodiscard]] aw::Stability stability() const { return aw::stability(project, polar, flow.speed, flow.density); }
    void work() {
        aw::syncMounts(project);
        aw::updateMass(project);
        model.prepare(project);
        flow = model.conditions(project, aw::evaluate(project));
        polar = aw::computePolar(model, flow);
        polar.tail = aw::tailEffect(project, flow);
    }
};
Plane planeOf(int templateIndex) {
    Plane p;
    p.project = aw::makeDesign(templateIndex);
    if (p.project.main().kind != aw::PartKind::Wing) p.project.parts.push_back(aw::makeWingFor(p.project));
    p.work();
    return p;
}

void checkTemplates(int first) {
    const auto& t = aw::designTemplates();
    for (int i = first; i < static_cast<int>(t.size()); i += 4) {
        if (t[static_cast<std::size_t>(i)].kind != aw::DesignKind::Airframe) continue;
        INFO(t[static_cast<std::size_t>(i)].name);
        Plane p = planeOf(i);
        const aw::Stability s = p.stability();
        REQUIRE(s.ok);
        CHECK(s.margin > 0.05);
        CHECK(s.margin < 0.30);
        CHECK(s.mass.centre.y == Approx(0.0).margin(1e-9));
        if (!aw::tailTilt(p.project)) continue;  // the flying wing
        // With the tail set, it flies level by itself at that speed.
        REQUIRE(s.tailTilt);
        CHECK(std::abs(*s.tailTilt) < 8.0);
        aw::setTailTilt(p.project, *s.tailTilt);
        p.work();
        const aw::Stability trimmed = p.stability();
        REQUIRE(trimmed.trimSpeed);
        CHECK(*trimmed.trimSpeed == Approx(p.flow.speed).epsilon(0.05));
        CHECK(*trimmed.tailTilt == Approx(*aw::tailTilt(p.project)).margin(0.3));
    }
}

}  // namespace

TEST_CASE("Camber twists the nose down as thin-airfoil theory says", "[balance]") {
    // Exact for a thin airfoil: -0.053 for NACA 24xx and -0.106 for 44xx. Measured ones are about
    // 10% less.
    CHECK(twistOf({0.0, 0.0, 0.12, true}, 400.0, 1.0, 0.0).atNoLift == Approx(0.0).margin(0.001));
    CHECK(twistOf({0.02, 0.4, 0.12, true}, 400.0, 1.0, 0.0).atNoLift == Approx(-0.050).margin(0.005));
    CHECK(twistOf({0.04, 0.4, 0.12, true}, 400.0, 1.0, 0.0).atNoLift == Approx(-0.100).margin(0.008));
}

TEST_CASE("A wing's aerodynamic centre is where theory puts it", "[balance]") {
    CHECK(twistOf({0.0, 0.0, 0.12, true}, 400.0, 1.0, 0.0).centre == Approx(0.25).margin(0.005));  // very long
    CHECK(twistOf({0.0, 0.0, 0.12, true}, 6.0, 1.0, 0.0).centre == Approx(0.24).margin(0.01));
    // A very slim triangle: two thirds back. (slender wing theory)
    CHECK(twistOf({0.0, 0.0, 0.06, true}, 0.25, 0.001, 82.875).centre == Approx(0.667).margin(0.05));
}

TEST_CASE("A body alone turns away from the wind as slender-body theory says", "[balance][body]") {
    aw::Project p = aw::presetBlank(aw::DesignKind::Airframe);
    aw::Part body;
    body.kind = aw::PartKind::Body;
    body.mirror = false;
    body.body.length = 10.0;
    body.body.width = body.body.height = 1.0;
    body.body.tailUp = 0.0;
    p.parts.push_back(body);
    aw::AeroModel model;
    model.prepare(p);
    aw::aero::FlowConditions f;
    f.alphaDeg = 1.0;
    f.referencePoint = {5.0, 0.0, 0.0};
    const aw::aero::AeroResult r = model.solve(f);
    REQUIRE(r.ok);
    double volume = 0.0;
    for (int i = 0; i < 1000; ++i) volume += std::pow(aw::bodySection(body.body, (i + 0.5) / 1000).size, 2) * 3.14159265 / 4.0 * 10.0 / 1000;
    const double q = 0.5 * f.density * f.speed * f.speed;
    CHECK(r.pitchingMoment == Approx(q * 2.0 * volume * 3.14159265 / 180.0).epsilon(0.02));  // nose up
}

TEST_CASE("The load moves the balance point, not the mass or the neutral point", "[balance]") {
    Plane p = planeOf(11);  // light plane, high wing
    const aw::Stability a = p.stability();
    const double mass = p.project.mass;
    p.project.loadAt += 0.10;
    aw::updateMass(p.project);
    const aw::Stability b = p.stability();
    REQUIRE((a.ok && b.ok));
    CHECK(p.project.mass == mass);
    const double moved = a.mass.load / mass * 0.10 * p.project.firstBody()->body.length;
    CHECK(b.mass.centre.x - a.mass.centre.x == Approx(moved).epsilon(1e-6));
    CHECK(b.neutralX == Approx(a.neutralX).margin(0.02 * a.chord));
    CHECK(b.margin < a.margin);
    // With the load all the way back it tips over, and no pitch holds by itself.
    p.project.loadAt = 1.0;
    const aw::Stability c = p.stability();
    CHECK(c.margin < 0.0);
    CHECK_FALSE(c.trimPitch);
}

TEST_CASE("A typed mass changes the weight, not how it is spread out much", "[balance]") {
    Plane p = planeOf(11);
    const aw::MassBalance a = aw::massBalance(p.project);
    p.project.massAuto = false;
    p.project.mass *= 1.5;
    const aw::MassBalance b = aw::massBalance(p.project);
    REQUIRE(b.ok);
    CHECK(b.load > a.load);
    CHECK(std::abs(b.centre.x - a.centre.x) < 0.5);
    p.project.mass = 0.0;
    CHECK_FALSE(aw::massBalance(p.project).ok);
}

TEST_CASE("A bigger tail makes a plane more stable", "[balance]") {
    Plane p = planeOf(12);
    const double before = p.stability().margin;
    for (aw::Part& part : p.project.parts) {
        if (part.kind == aw::PartKind::Tail) part.wing.span *= 1.3;
    }
    p.work();
    CHECK(p.stability().margin > before + 0.03);
}

TEST_CASE("Only airframes have a balance", "[balance]") {
    CHECK_FALSE(aw::massBalance(aw::makeDesign(0)).ok);
    CHECK_FALSE(aw::massBalance(aw::presetBlank(aw::DesignKind::Airframe)).ok);
    CHECK_FALSE(aw::tailTilt(aw::makeDesign(0)));
}

TEST_CASE("The load's place is saved", "[balance][files]") {
    aw::Project p = aw::makeDesign(13);
    p.loadAt = 1.0 / 3.0;
    std::string text = aw::projectToJson(p), error;
    aw::Project back;
    REQUIRE(aw::projectFromJson(text, back, error));
    CHECK(back.loadAt == p.loadAt);
    // Files from before 1.0.3 don't have it.
    text.replace(text.find("\"loadAt\""), 8, "\"noneAt\"");
    REQUIRE(aw::projectFromJson(text, back, error));
    CHECK(back.loadAt == aw::kDefaultLoadAt);
}

TEST_CASE("Every airframe template is stable and can be trimmed (1 of 4)", "[balance][templates]") { checkTemplates(0); }
TEST_CASE("Every airframe template is stable and can be trimmed (2 of 4)", "[balance][templates]") { checkTemplates(1); }
TEST_CASE("Every airframe template is stable and can be trimmed (3 of 4)", "[balance][templates]") { checkTemplates(2); }
TEST_CASE("Every airframe template is stable and can be trimmed (4 of 4)", "[balance][templates]") { checkTemplates(3); }
