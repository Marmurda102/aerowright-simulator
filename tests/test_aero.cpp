#include <algorithm>
#include <cmath>
#include <iomanip>
#include <filesystem>
#include <cstdio>
#include <iterator>
#include <memory>

#include <chrono>
#include <thread>

#include <catch2/catch_approx.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <catch2/catch_test_macros.hpp>

#include "geometry/Naca.h"
#include "solvers/aero/Airfoil2d.h"
#include "solvers/aero/Vlm.h"

using Catch::Approx;
using namespace aw;
using namespace aw::aero;

namespace {
PanelAirfoil makeSection(const char* code) { return PanelAirfoil(naca4Outline(*parseNaca4(code), 81)); }

double clMax(const PanelAirfoil& af, double re, double* atAngle) {
    double best = -1.0;
    for (double a = 0.0; a <= 24.0; a += 0.5) {
        const double cl = af.solve(a, re).cl;
        if (cl > best) {
            best = cl;
            if (atAngle) *atAngle = a;
        }
    }
    return best;
}
}  // namespace

TEST_CASE("Panel method: inviscid lift of a thick airfoil", "[aero]") {
    // Thin-airfoil theory with the thickness correction: 2 pi (1 + 0.77 t) per radian.
    const PanelAirfoil af = makeSection("0012");
    REQUIRE(af.valid());
    const double slope = af.solveInviscid(5.0).cl / (5.0 * 3.14159265358979 / 180.0);
    CHECK(slope == Approx(2.0 * 3.14159265358979 * (1.0 + 0.77 * 0.12)).epsilon(0.02));
    CHECK(af.solveInviscid(0.0).cl == Approx(0.0).margin(1e-6));
    CHECK(af.solveInviscid(-5.0).cl == Approx(-af.solveInviscid(5.0).cl).epsilon(1e-6));
}

TEST_CASE("NACA 0012 at Re 3 million matches wind-tunnel data", "[aero]") {
    // Abbott & von Doenhoff (1959) and Ladson (1988): lift slope about 0.105-0.11
    // per degree, minimum drag about 0.006, max lift about 1.45-1.6 near 15-16 degrees.
    const PanelAirfoil af = makeSection("0012");
    const double slope = af.solve(4.0, 3e6).cl / 4.0;
    CHECK(slope > 0.100);
    CHECK(slope < 0.118);
    const double cd0 = af.solve(0.0, 3e6).cd;
    CHECK(cd0 > 0.0050);
    CHECK(cd0 < 0.0080);
    double stallAngle = 0.0;
    const double maxLift = clMax(af, 3e6, &stallAngle);
    CHECK(maxLift > 1.30);
    CHECK(maxLift < 1.70);
    CHECK(stallAngle >= 13.0);
    CHECK(stallAngle <= 18.0);
}

TEST_CASE("NACA 2412 at Re 3 million matches wind-tunnel data", "[aero]") {
    // Abbott & von Doenhoff: CL 0.25 at 0 degrees, zero lift near -2 degrees,
    // Cm about -0.05, max lift about 1.6-1.7 near 16 degrees.
    const PanelAirfoil af = makeSection("2412");
    const auto r0 = af.solve(0.0, 3e6);
    CHECK(r0.cl > 0.18);
    CHECK(r0.cl < 0.30);
    const double zeroLift = -r0.cl / (af.solve(2.0, 3e6).cl - r0.cl) * 2.0;
    CHECK(zeroLift > -2.7);
    CHECK(zeroLift < -1.5);
    const auto r4 = af.solve(4.0, 3e6);
    CHECK(r4.cm < -0.03);
    CHECK(r4.cm > -0.07);
    const double maxLift = clMax(af, 3e6, nullptr);
    CHECK(maxLift > 1.45);
    CHECK(maxLift < 1.85);
}

TEST_CASE("Big fast wings still stall near 16 degrees", "[aero][regression]") {
    // Abbott & von Doenhoff: NACA 2412 at Re 9 million peaks at CL about 1.7
    // near 16 degrees. An airliner's wing (Re about 30 million) is no different.
    const PanelAirfoil af = makeSection("2412");
    for (double re : {9e6, 3e7}) {
        double angle = 0.0;
        const double best = clMax(af, re, &angle);
        CHECK(best > 1.4);
        CHECK(best < 1.95);
        CHECK(angle >= 13.0);
        CHECK(angle <= 19.0);
    }
    CHECK(af.solve(2.0, 3e7).cd < af.solve(2.0, 3e6).cd);  // drag still falls with Reynolds number
}

TEST_CASE("Curved airfoils stall when real ones do", "[aero][regression]") {
    // Read off the charts in Abbott & von Doenhoff (1959), smooth surface, Re 3
    // to 9 million: NACA 2412 peaks at 1.6-1.7 near 15.5-17 degrees, 2415 at
    // 1.4-1.63 near 14-16, 4412 at 1.5-1.67 near 14-15. By 20 degrees each has
    // clearly lost lift. (4415 and 6412 are close relatives, held to the same shape.)
    struct Real {
        const char* code;
        double liftLo, liftHi, angleLo, angleHi;
    };
    for (const Real& real : {Real{"2412", 1.50, 1.72, 14.0, 17.5}, Real{"2415", 1.40, 1.66, 13.5, 17.0}, Real{"4412", 1.48, 1.70, 13.0, 17.0},
                             Real{"4415", 1.40, 1.70, 13.0, 17.5}, Real{"6412", 1.45, 1.80, 11.0, 16.5}}) {
        const PanelAirfoil af = makeSection(real.code);
        double angle = 0.0;
        const double best = clMax(af, 3e6, &angle);
        INFO("NACA " << real.code << " peaks at " << best << " at " << angle << " degrees");
        CHECK(best > real.liftLo);
        CHECK(best < real.liftHi);
        CHECK(angle >= real.angleLo);
        CHECK(angle <= real.angleHi);
        CHECK(af.solve(21.0, 3e6).cl < 0.93 * best);
        CHECK(af.solve(-9.0, 3e6).cl < 0.0);  // nose well down: it still pushes down
    }
}

TEST_CASE("Thinner air (lower Reynolds number) means more drag", "[aero]") {
    const PanelAirfoil af = makeSection("2412");
    CHECK(af.solve(2.0, 1e5).cd > af.solve(2.0, 1e6).cd);
    CHECK(af.solve(2.0, 1e6).cd > af.solve(2.0, 1e7).cd);
}

TEST_CASE("Vortex lattice: lift slope of a rectangular wing", "[aero]") {
    // Flat rectangular wing, aspect ratio 6. Lifting-surface theory (and the
    // Helmbold formula) give about 4.3-4.5 per radian; elliptic induced drag
    // is CL^2 / (pi AR e) with e close to 0.9-1.
    SurfaceInput s;
    s.wing.span = 1.2;
    s.wing.rootChord = 0.2;
    s.wing.tipChord = 0.2;
    s.wing.sweep = 0.0;
    s.wing.dihedral = 0.0;
    s.wing.twist = 0.0;
    s.airfoil = {0.0, 0.0, 0.12, true};
    VortexLattice vlm;
    vlm.build({s});
    REQUIRE(vlm.ready());
    FlowConditions fc;
    fc.alphaDeg = 4.0;
    fc.referenceArea = 0.24;
    fc.referenceChord = 0.2;
    const AeroResult r = vlm.solve(fc);  // no section model: the lattice alone
    REQUIRE(r.ok);
    const double slope = r.cl / (4.0 * 3.14159265358979 / 180.0);
    CHECK(slope > 4.2);
    CHECK(slope < 4.7);
    const double e = r.cl * r.cl / (3.14159265358979 * 6.0 * r.cdi);
    CHECK(e > 0.85);
    CHECK(e < 1.02);
}

TEST_CASE("Vortex lattice with viscous sections: a real wing", "[aero]") {
    // A tapered NACA 2412 wing at 20 m/s: lift, drag and a stall.
    SurfaceInput s;
    s.airfoil = {0.02, 0.4, 0.12, true};
    s.section = std::make_shared<PanelAirfoil>(naca4Outline(s.airfoil, 61));
    VortexLattice vlm;
    vlm.build({s});
    FlowConditions fc;
    fc.referenceArea = 0.24;
    fc.referenceChord = 0.204;
    double best = 0.0, bestAngle = 0.0;
    for (double a = -4.0; a <= 22.0; a += 2.0) {
        fc.alphaDeg = a;
        const AeroResult r = vlm.solve(fc);
        REQUIRE(r.ok);
        if (r.cl > best) {
            best = r.cl;
            bestAngle = a;
        }
        if (a == 4.0) {
            // Lifting-line estimate: about 4.4 per radian on (4 + 2.1 zero-lift - 0.9 mean washout) degrees = 0.40.
            CHECK(r.cl > 0.33);
            CHECK(r.cl < 0.50);
            CHECK(r.cd > 0.010);
            CHECK(r.cd < 0.040);
            CHECK(r.lift > 0.0);
        }
    }
    CHECK(best > 0.9);  // the wing stalls...
    CHECK(best < 1.6);
    CHECK(bestAngle < 22.0);  // ...before the end of the sweep
}

TEST_CASE("Swept wings stall earlier, as the published chart says", "[aero][regression]") {
    // USAF DATCOM (1978), figure 4.1.3.4-21: most lift of a long, untwisted
    // wing with a rounded (12% thick) airfoil, against leading-edge sweep, as a
    // share of the unswept wing's. A thin airfoil loses much less.
    CHECK(sweepLiftFactor(0.0, 0.12) == Approx(1.0));
    CHECK(sweepLiftFactor(30.0, 0.12) == Approx(0.795 / 0.90));
    CHECK(sweepLiftFactor(-30.0, 0.12) == Approx(sweepLiftFactor(30.0, 0.12)));
    CHECK(sweepLiftFactor(40.0, 0.08) > 0.95);
    CHECK(sweepLiftFactor(90.0, 0.30) > 0.5);  // off the chart: held at its edge

    SurfaceInput s;
    s.airfoil = {0.02, 0.4, 0.12, true};
    s.section = std::make_shared<PanelAirfoil>(naca4Outline(s.airfoil, 61));
    s.wing.span = 32.0;  // aspect ratio 8, Reynolds number 9 million
    s.wing.rootChord = 16.0 / 3.0;
    s.wing.tipChord = 8.0 / 3.0;
    s.wing.twist = s.wing.dihedral = s.wing.incidence = 0.0;
    FlowConditions fc;
    fc.speed = 33.0;
    fc.referenceArea = 128.0;
    fc.referenceChord = 4.0;
    const auto mostLift = [&](double sweep, double speed) {
        s.wing.sweep = sweep;
        VortexLattice vlm;
        vlm.build({s});
        fc.speed = speed;
        double best = 0.0;
        for (double a = 14.0; a <= 28.0; a += 1.0) {
            fc.alphaDeg = a;
            best = std::max(best, vlm.solve(fc).cl);
        }
        return best;
    };
    const double straight = mostLift(0.0, 33.0);
    for (const auto& [sweep, share] : {std::pair{20.0, 0.835 / 0.90}, std::pair{30.0, 0.795 / 0.90}, std::pair{40.0, 0.735 / 0.90}}) {
        INFO(sweep << " degrees");
        CHECK(mostLift(sweep, 33.0) / straight == Approx(share).epsilon(0.03));
    }
    // At a model's size (Reynolds number 300,000) sweep costs far less.
    CHECK(mostLift(30.0, 1.1) / mostLift(0.0, 1.1) > 0.93);

    // The strips add up to the wing's real area, however far it is swept.
    s.wing.sweep = 40.0;
    VortexLattice vlm;
    vlm.build({s});
    fc.alphaDeg = 4.0;
    double area = 0.0;
    for (const StripResult& st : vlm.solve(fc).strips) area += st.chord * st.width;
    CHECK(area == Approx(128.0).epsilon(0.001));
}

TEST_CASE("Mirror halves load the same, and a fin adds drag but no lift", "[aero]") {
    SurfaceInput wing;
    wing.airfoil = {0.02, 0.4, 0.12, true};
    wing.section = std::make_shared<PanelAirfoil>(naca4Outline(wing.airfoil, 61));
    SurfaceInput fin = wing;
    fin.airfoil = {0.0, 0.0, 0.09, true};
    fin.section = std::make_shared<PanelAirfoil>(naca4Outline(fin.airfoil, 61));
    fin.mirror = false;
    fin.wing.dihedral = 90.0;
    fin.wing.span = 0.4;
    fin.origin = {0.6, 0.0, 0.0};
    FlowConditions fc;
    fc.alphaDeg = 3.0;
    fc.referenceArea = 0.24;
    fc.referenceChord = 0.2;
    VortexLattice a, b;
    a.build({wing});
    b.build({wing, fin});
    const AeroResult ra = a.solve(fc), rb = b.solve(fc);
    CHECK(rb.cl == Approx(ra.cl).epsilon(0.02));
    CHECK(rb.cd > ra.cd);
    // Left and right strips match.
    const std::size_t half = ra.strips.size() / 2;
    for (std::size_t k = 0; k < half; ++k) CHECK(ra.strips[k].cl == Approx(ra.strips[k + half].cl).margin(1e-9));
}


#include <glm/common.hpp>

#include "app/Mass.h"
#include "app/SectionPicture.h"
#include "app/TunnelTest.h"
#include "app/Flight.h"
#include "geometry/BodyMesh.h"
#include "app/ProjectFile.h"
#include "app/WingLibrary.h"

TEST_CASE("Tunnel picture: flow lines pass the airfoil", "[aero]") {
    const PanelAirfoil af = makeSection("2412");
    const aw::SectionPicture pic = aw::computeSectionPicture(af, 4.0, 1e6, 20);
    REQUIRE(pic.ok);
    CHECK(pic.lines.size() >= 18);
    int across = 0;
    for (const auto& line : pic.lines) {
        if (line.back().x > 1.5f) ++across;
    }
    CHECK(across >= 15);  // nearly every line gets past the wing
    // Faster air (negative Cp) over the top than under it.
    const auto cpAt = [&](float x, float y) {
        const int i = static_cast<int>(std::lround((x - pic.x0) / (pic.x1 - pic.x0) * (pic.gw - 1)));
        const int j = static_cast<int>(std::lround((y - pic.y0) / (pic.y1 - pic.y0) * (pic.gh - 1)));
        return pic.cp[static_cast<std::size_t>(j) * pic.gw + i];
    };
    CHECK(cpAt(0.3f, 0.12f) < cpAt(0.3f, -0.12f));
    CHECK_FALSE(pic.separatedUpper);
    const aw::SectionPicture stalled = aw::computeSectionPicture(af, 18.0, 1e6, 10);
    CHECK(stalled.separatedUpper);
    CHECK(stalled.deadAir.size() > 4);
}

TEST_CASE("Timed test records a sweep and exports it", "[aero]") {
    aw::Project project;
    project.tunnel.testWhat = 0;
    project.tunnel.testFrom[0] = 0.0;
    project.tunnel.testTo[0] = 10.0;
    project.tunnel.testSeconds = 2.0;
    const aw::ProjectResults results = aw::evaluate(project);
    aw::AeroModel model;
    model.prepare(project);
    aw::TunnelTest test;
    test.start(project, model.conditions(project, results), results.geometry.meanAeroChord);
    // The samples are worked out on a worker thread; the ones due by 0.5 s show up.
    test.advance(model, 0.5);
    for (int k = 0; k < 1000 && test.samples().size() < 11; ++k) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        test.advance(model, 0.5);
    }
    CHECK(test.running());
    REQUIRE(test.samples().size() == 11);  // 0, 0.05 .. 0.5 s: only those due
    const double liftAt5 = test.samples()[5].lift;
    test.runAll(model);  // the rest at once, on this thread
    CHECK_FALSE(test.running());
    REQUIRE(test.samples().size() == 41);  // 2 s at 20 a second, both ends
    // The worker's numbers match working it out directly.
    aw::TunnelTest direct;
    direct.start(project, model.conditions(project, results), results.geometry.meanAeroChord);
    direct.runAll(model);
    CHECK(direct.samples()[5].lift == Approx(liftAt5));
    CHECK(test.samples().front().angle == Approx(0.0));
    CHECK(test.samples().back().angle == Approx(10.0));
    CHECK(test.samples().back().lift > test.samples().front().lift);
    const std::string csv = test.toCsv();
    CHECK(std::count(csv.begin(), csv.end(), '\n') == 42);
    CHECK(csv.rfind("time_s,pitch_deg", 0) == 0);
    const std::string json = test.toJson("Sample");
    CHECK(json.find("\"samples\"") != std::string::npos);
}

TEST_CASE("A mirrored outer panel's twin sits on the other side of the centre line", "[geometry]") {
    // The flying wing's outer panels start away from the centre line; their
    // twins must be their mirror images across y = 0, not folded back.
    const aw::Project p = aw::presetFlyingWing();
    const auto r = aw::evaluate(p);
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const auto& q : r.wingMesh.positions) {
        lo = glm::min(lo, q);
        hi = glm::max(hi, q);
    }
    CHECK(lo.y == Approx(-hi.y).margin(1e-4));
    CHECK(hi.y == Approx(0.9).margin(0.01));  // 1.8 m span
    // The engine sees the same: left and right halves load the same.
    aw::AeroModel model;
    model.prepare(p);
    const auto res = model.solve(model.conditions(p, r));
    REQUIRE(res.ok);
    double leftArea = 0.0, rightArea = 0.0;
    for (const auto& st : res.strips) (st.left ? leftArea : rightArea) += st.chord * st.width;
    CHECK(leftArea == Approx(rightArea).epsilon(1e-6));
}

namespace {

aw::aero::AeroResult forcesOf(const aw::Project& p) {
    aw::AeroModel model;
    model.prepare(p);
    return model.solve(model.conditions(p, aw::evaluate(p)));
}

}  // namespace

TEST_CASE("Every template builds and flies with sensible numbers", "[templates]") {
    const auto& templates = aw::designTemplates();
    REQUIRE(templates.size() >= 8);
    int airfoils = 0, airframes = 0;
    for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
        const aw::Project p = aw::makeDesign(i);
        INFO(templates[static_cast<std::size_t>(i)].name);
        CHECK(p.kind == templates[static_cast<std::size_t>(i)].kind);
        (p.kind == aw::DesignKind::Airfoil ? airfoils : airframes)++;
        REQUIRE_FALSE(p.empty());
        const aw::ProjectResults r = aw::evaluate(p);
        CHECK_FALSE(r.wingMesh.indices.empty());
        CHECK(r.referenceArea > 0.0);
        const aw::aero::AeroResult f = forcesOf(p);
        REQUIRE(f.ok);
        CHECK(std::isfinite(f.lift));
        CHECK(std::isfinite(f.drag));
        CHECK(f.drag > 0.0);
        CHECK(f.lift > 0.0);  // every template flies at its own starting angle and speed
        CHECK(f.lift / f.drag < 60.0);
        // Wings-only templates have no tail or fin.
        if (p.kind == aw::DesignKind::Airfoil) {
            for (const aw::Part& part : p.parts) CHECK(part.kind == aw::PartKind::Wing);
        }
    }
    CHECK(airfoils >= 5);
    CHECK(airframes >= 3);
    CHECK(aw::makeDesign(-1).empty());
    CHECK(aw::makeDesign(-2).kind == aw::DesignKind::Airframe);
}

TEST_CASE("A long slim wing has a better lift / drag than a stubby one", "[templates][regression]") {
    // Same airfoil, same area, same speed and angle: only the shape differs.
    aw::Project slim, stubby;
    for (aw::Project* p : {&slim, &stubby}) {
        aw::Part& w = p->parts.front();
        w.airfoil = {0.02, 0.4, 0.12, true};
        w.wing.sweep = 0.0;
        w.wing.dihedral = 0.0;
        w.wing.twist = 0.0;
        p->conditions.airspeed = 20.0;
        p->conditions.angleOfAttack = 4.0;
    }
    slim.parts.front().wing.span = 2.0;
    slim.parts.front().wing.rootChord = slim.parts.front().wing.tipChord = 0.15;  // area 0.30, AR 13.3
    stubby.parts.front().wing.span = 0.6;
    stubby.parts.front().wing.rootChord = stubby.parts.front().wing.tipChord = 0.5;  // area 0.30, AR 1.2
    const aw::aero::AeroResult a = forcesOf(slim), b = forcesOf(stubby);
    REQUIRE(a.ok);
    REQUIRE(b.ok);
    CHECK(a.lift / a.drag > 1.5 * (b.lift / b.drag));
    CHECK(a.lift > b.lift);
}

TEST_CASE("Stretching a design scales it along each direction", "[scale]") {
    aw::Project p;  // tapered wing, flat for an exact check
    aw::Part& w = p.parts.front();
    w.wing.dihedral = 0.0;
    w.wing.twist = 0.0;
    w.wing.incidence = 0.0;
    const glm::dvec3 before = aw::designSize(aw::evaluate(p));
    const double sweepTan = std::tan(glm::radians(w.wing.sweep));
    const double thickness = w.airfoil.thickness;

    SECTION("nothing changes at 1, 1, 1") {
        aw::Project q = p;
        aw::scaleDesign(q, 1.0, 1.0, 1.0);
        CHECK(q.parts.front().wing.span == Approx(w.wing.span));
        CHECK(q.parts.front().wing.sweep == Approx(w.wing.sweep));
        CHECK(q.parts.front().airfoil.thickness == Approx(thickness));
    }
    SECTION("each direction on its own") {
        const double k[3][3] = {{1.5, 1.0, 1.0}, {1.0, 2.0, 1.0}, {1.0, 1.0, 1.25}};
        for (const auto& f : k) {
            aw::Project q = p;
            aw::scaleDesign(q, f[0], f[1], f[2]);
            const glm::dvec3 after = aw::designSize(aw::evaluate(q));
            CHECK(after.x == Approx(before.x * f[0]).epsilon(0.01));
            CHECK(after.y == Approx(before.y * f[1]).epsilon(0.01));
            CHECK(after.z == Approx(before.z * f[2]).epsilon(0.02));
            CHECK(std::tan(glm::radians(q.parts.front().wing.sweep)) == Approx(sweepTan * f[0] / f[1]));
        }
    }
    SECTION("all the same: same shape, bigger") {
        aw::Project q = aw::presetGlider();
        const glm::dvec3 b0 = aw::designSize(aw::evaluate(q));
        const aw::Project original = q;
        aw::scaleDesign(q, 2.0, 2.0, 2.0);
        const glm::dvec3 b1 = aw::designSize(aw::evaluate(q));
        CHECK(b1.x == Approx(2.0 * b0.x).epsilon(0.01));
        CHECK(b1.y == Approx(2.0 * b0.y).epsilon(0.01));
        CHECK(b1.z == Approx(2.0 * b0.z).epsilon(0.01));
        for (std::size_t i = 0; i < q.parts.size(); ++i) {
            CHECK(q.parts[i].wing.sweep == Approx(original.parts[i].wing.sweep));
            CHECK(q.parts[i].wing.dihedral == Approx(original.parts[i].wing.dihedral));
            CHECK(q.parts[i].airfoil.thickness == Approx(original.parts[i].airfoil.thickness));
        }
    }
}

TEST_CASE("A body is a closed shape with outward normals", "[body]") {
    aw::BodyParams b;
    b.length = 2.0;
    b.width = 0.3;
    b.height = 0.4;
    const glm::dvec3 nose(1.0, 0.5, -0.2);
    const aw::Mesh m = aw::buildBodyMesh(b, nose);
    REQUIRE_FALSE(m.indices.empty());
    // Normals point away from the body's axis.
    int outward = 0, total = 0;
    for (std::size_t i = 0; i < m.positions.size(); ++i) {
        const glm::dvec3 p(m.positions[i]);
        const double t = (p.x - nose.x) / b.length;
        if (t < 0.05 || t > 0.95) continue;
        const aw::BodySection s = aw::bodySection(b, t);
        const glm::dvec3 axis(p.x, nose.y, nose.z + s.centreZ);
        ++total;
        if (glm::dot(glm::dvec3(m.normals[i]), p - axis) > 0.0) ++outward;
    }
    CHECK(outward == total);
    // Its size matches the numbers.
    glm::dvec3 lo(1e9), hi(-1e9);
    for (const auto& p : m.positions) {
        lo = glm::min(lo, glm::dvec3(p));
        hi = glm::max(hi, glm::dvec3(p));
    }
    CHECK(hi.x - lo.x == Approx(2.0).epsilon(1e-6));
    CHECK(hi.y - lo.y == Approx(0.3).epsilon(0.01));
    CHECK(hi.z - lo.z == Approx(0.4).epsilon(0.02));
    // Wetted area: between a cylinder's and a little less (nose and tail taper).
    const double cylinder = 3.14159265 * 0.35 * 2.0;
    CHECK(aw::bodyWettedArea(b) < cylinder);
    CHECK(aw::bodyWettedArea(b) > 0.6 * cylinder);
}

TEST_CASE("Body drag is about right and behaves", "[body][regression]") {
    // A single-aisle airliner body at 70 m/s, sea level: published fuselage drag is
    // about CD 0.008 on a 122.6 m^2 wing, i.e. close to 3 kN.
    aw::Project p = aw::makeDesign(-2);
    aw::Part body;
    body.kind = aw::PartKind::Body;
    body.mirror = false;
    body.body.length = 37.0;
    body.body.width = 3.9;
    body.body.height = 4.1;
    body.body.nose = 0.10;
    body.body.tail = 0.28;
    body.body.tailSize = 0.08;
    p.parts.push_back(body);
    p.conditions.airspeed = 70.0;
    p.conditions.angleOfAttack = 0.0;
    const aw::aero::AeroResult r = forcesOf(p);
    REQUIRE(r.ok);
    CHECK(r.drag > 2000.0);
    CHECK(r.drag < 4000.0);
    CHECK(r.bodyDrag == Approx(r.drag));
    CHECK(std::abs(r.lift) < 1.0);
    // More drag at an angle; more drag with a blunt tail end.
    p.conditions.angleOfAttack = 8.0;
    CHECK(forcesOf(p).drag > 1.2 * r.drag);
    p.conditions.angleOfAttack = 0.0;
    p.parts.back().body.tailSize = 1.0;
    CHECK(forcesOf(p).drag > 1.3 * r.drag);
}

TEST_CASE("Airframe templates take a wing and fly", "[body][templates]") {
    const auto& templates = aw::designTemplates();
    int bodies = 0;
    for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
        aw::Project p = aw::makeDesign(i);
        const aw::Part* body = p.firstBody();
        if (!body) continue;
        ++bodies;
        INFO(p.name);
        CHECK(p.kind == aw::DesignKind::Airframe);
        CHECK_FALSE((p.hasLiftingPart() && p.main().kind == aw::PartKind::Wing));  // no wing yet: just tails
        // The tails sit at the back of the body.
        for (const aw::Part& part : p.parts) {
            if (part.bodyLike()) continue;
            CHECK(part.position.x > body->position.x + 0.5 * body->body.length);
            CHECK(part.position.x < body->position.x + body->body.length);
        }
        // Save and open keeps the body.
        aw::Project back;
        std::string error;
        REQUIRE(aw::projectFromJson(aw::projectToJson(p), back, error));
        REQUIRE(back.firstBody());
        CHECK(back.firstBody()->body.length == Approx(body->body.length));
        CHECK(back.firstBody()->body.tailUp == Approx(body->body.tailUp));
        // Add the suggested wing: it sits on the body and the plane makes lift with a sensible L/D.
        p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
        body = p.firstBody();  // adding a part can move the others in memory
        const aw::Part& wing = p.parts.back();
        CHECK(wing.position.x > body->position.x);
        CHECK(wing.position.x < body->position.x + 0.6 * body->body.length);
        const aw::aero::AeroResult r = forcesOf(p);
        REQUIRE(r.ok);
        CHECK(r.lift > 0.0);
        CHECK(r.lift / r.drag > 6.0);
        CHECK(r.lift / r.drag < 40.0);
        CHECK(r.bodyDrag > 0.0);
        // Strips name real parts, never the body.
        for (const auto& st : r.strips) {
            REQUIRE(st.surface >= 0);
            REQUIRE(st.surface < static_cast<int>(p.parts.size()));
            CHECK_FALSE(p.parts[static_cast<std::size_t>(st.surface)].isBody());
        }
    }
    CHECK(bodies >= 10);
}

TEST_CASE("Wings move between the sections through My wings", "[library]") {
    const auto folder = std::filesystem::temp_directory_path() / "aerowright_test_wings";
    std::error_code ec;
    std::filesystem::remove_all(folder, ec);
    aw::Part wing = aw::makeDesign(2).parts.front();  // glider wing
    wing.name = "My long wing";
    wing.position = glm::dvec3(3.0, 0.0, 1.0);
    std::string error;
    const auto file = aw::saveWing(folder, wing, error);
    REQUIRE_FALSE(file.empty());
    const auto again = aw::saveWing(folder, wing, error);  // same name: a second file, not overwritten
    REQUIRE_FALSE(again.empty());
    CHECK(again != file);
    const auto list = aw::listSavedWings(folder);
    REQUIRE(list.size() == 2);
    aw::Part back;
    REQUIRE(aw::loadWing(list.front().path, back, error));
    CHECK(back.name == "My long wing");
    CHECK(back.wing.span == Approx(wing.wing.span));
    CHECK(back.airfoil.maxCamber == Approx(wing.airfoil.maxCamber));
    CHECK(back.position.x == 0.0);  // where it goes is decided when it's added
    aw::Part body;
    body.kind = aw::PartKind::Body;
    CHECK(aw::saveWing(folder, body, error).empty());  // bodies can't go in My wings
    // Testing a wing from an airframe makes an Airfoil design with just that wing.
    const aw::Project test = aw::designForWing(wing, aw::TestConditions{});
    CHECK(test.kind == aw::DesignKind::Airfoil);
    REQUIRE(test.parts.size() == 1);
    CHECK(forcesOf(test).ok);
    std::filesystem::remove_all(folder, ec);
}

namespace {

int templateNamed(const char* name) {
    const auto& t = aw::designTemplates();
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        if (std::string(t[static_cast<std::size_t>(i)].name) == name) return i;
    }
    return -100;
}

// A body template with its suggested wing, and its flight numbers at the template's speed.
aw::FlightNumbers flyTemplate(const char* name, aw::Project* out = nullptr) {
    aw::Project p = aw::makeDesign(templateNamed(name));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    const aw::ProjectResults r = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    const aw::DragPolar polar = aw::computePolar(model, model.conditions(p, r));
    if (out) *out = p;
    return aw::flightNumbers(p, polar, p.conditions.airspeed, r.air.density, r.air.speedOfSound);
}

}  // namespace

TEST_CASE("Propeller and jet thrust", "[engine]") {
    aw::EngineParams prop;  // a light plane's: 120 kW, 1.9 m propeller
    prop.type = aw::EngineType::Propeller;
    prop.power = 120000.0;
    prop.propDiameter = 1.9;
    const double still = aw::engineThrust(prop, 0.0, 1.225);
    CHECK(still > 2500.0);
    CHECK(still < 4500.0);
    // Faster = less thrust; at cruise it's close to efficiency x power / speed.
    const double at60 = aw::engineThrust(prop, 60.0, 1.225);
    CHECK(at60 < still);
    CHECK(at60 == Approx(0.8 * 120000.0 / 60.0).epsilon(0.15));
    CHECK(at60 < 0.8 * 120000.0 / 60.0);  // never more than the power allows
    CHECK(aw::engineThrust(prop, 60.0, 0.9) < at60);  // thinner air, less power
    aw::EngineParams jet;
    jet.type = aw::EngineType::Jet;
    jet.thrust = 120000.0;
    CHECK(aw::engineThrust(jet, 0.0, 1.225) == Approx(120000.0));
    CHECK(aw::engineThrust(jet, 100.0, 1.225) > 0.75 * 120000.0);  // a big-fan jet loses some thrust with speed
    CHECK(aw::engineThrust(jet, 100.0, 1.225) < 0.90 * 120000.0);
    CHECK(aw::engineThrust(jet, 0.0, 0.4) < 0.5 * 120000.0);  // ~11 km up
    // A mirrored engine counts twice, and engines save and open.
    aw::Project p = aw::makeDesign(templateNamed("Airliner"));
    CHECK(aw::engineCount(p) == 2);
    CHECK(aw::totalThrust(p, 0.0, 1.225) == Approx(240000.0));
    aw::Project back;
    std::string error;
    REQUIRE(aw::projectFromJson(aw::projectToJson(p), back, error));
    CHECK(back.mass == p.mass);  // exactly, and it still follows the parts
    CHECK(back.massAuto);
    aw::updateMass(back);
    CHECK(back.mass == p.mass);
    // Files from before 1.0.2 say nothing about it: they keep the mass they have.
    std::string old = aw::projectToJson(p);
    for (const char* key : {"\"massAuto\"", "\"massScale\""}) {
        const std::size_t at = old.find(key);
        REQUIRE(at != std::string::npos);
        old.replace(at + 1, 4, "none");
    }
    aw::Project before;
    REQUIRE(aw::projectFromJson(old, before, error));
    CHECK_FALSE(before.massAuto);
    before.parts.pop_back();
    aw::updateMass(before);
    CHECK(before.mass == p.mass);
    CHECK(aw::totalThrust(back, 50.0, 1.0) == Approx(aw::totalThrust(p, 50.0, 1.0)));
}

TEST_CASE("Flight numbers match real planes roughly", "[engine][regression]") {
    SECTION("light plane, high wing (like a four-seat trainer)") {
        const aw::FlightNumbers f = flyTemplate("Light plane, high wing");
        REQUIRE(f.ok);
        CHECK(f.stallSpeed > 20.0);  // real: about 24 m/s
        CHECK(f.stallSpeed < 33.0);
        CHECK(f.canFlyLevel);
        CHECK(f.topSpeed > 50.0);    // real: about 60 m/s (this one has no wheels or struts)
        CHECK(f.topSpeed < 90.0);
        CHECK(f.bestClimb > 2.0);    // real: about 3.5 m/s
        CHECK(f.bestClimb < 9.0);
    }
    SECTION("single-aisle airliner") {
        const aw::FlightNumbers f = flyTemplate("Airliner");
        REQUIRE(f.ok);
        CHECK(f.stallSpeed > 50.0);  // real, flaps up: about 65-75 m/s
        CHECK(f.stallSpeed < 95.0);
        CHECK(f.canFlyLevel);
        CHECK(f.topSpeed > 200.0);
        CHECK(f.bestClimb > 8.0);    // real: 15-25 m/s with full take-off thrust at sea level
        CHECK(f.bestClimb < 40.0);
    }
    SECTION("glider, engines off") {
        const aw::FlightNumbers f = flyTemplate("Glider");
        REQUIRE(f.ok);
        CHECK_FALSE(f.hasEngines);
        CHECK(f.bestGlide > 20.0);   // real: 35-45 for a good glider
        CHECK(f.bestGlide < 50.0);
        CHECK(f.sinkRate > 0.4);
        CHECK(f.sinkRate < 1.5);
    }
    SECTION("no wing, no flight numbers") {
        aw::Project p = aw::makeDesign(templateNamed("Airliner"));
        const aw::ProjectResults r = aw::evaluate(p);
        aw::AeroModel model;
        model.prepare(p);
        CHECK_FALSE(aw::flightNumbers(p, aw::computePolar(model, model.conditions(p, r)), 70.0, 1.225, 340.0).ok);
    }
}

TEST_CASE("Every airframe template flies like a real plane", "[templates][regression]") {
    // Real planes of each type, roughly (wing flaps up, no wheels or struts).
    struct Expect {
        const char* name;
        double stallLo, stallHi, topLo, topHi;  // [m/s]; top 0 = no engine
    };
    static const Expect kExpect[] = {
        {"Turboprop airliner", 40.0, 65.0, 120.0, 200.0},
        {"Twin light plane", 24.0, 36.0, 80.0, 125.0},
        {"Jet trainer", 38.0, 60.0, 170.0, 280.0},
        {"Long-endurance drone", 18.0, 32.0, 55.0, 100.0},
    };
    int checked = 0;
    for (const auto& t : aw::designTemplates()) {
        if (t.kind != aw::DesignKind::Airframe || !aw::makeDesign(templateNamed(t.name)).firstBody()) continue;
        INFO(t.name);
        aw::Project p;
        const aw::FlightNumbers f = flyTemplate(t.name, &p);
        REQUIRE(f.ok);
        ++checked;
        CHECK(p.conditions.airspeed > 1.1 * f.stallSpeed);  // it starts fast enough to fly
        // Everything: a stall speed a real plane could have, and engines that can keep it up.
        CHECK(f.stallSpeed > 5.0);
        CHECK(f.stallSpeed < 75.0);
        if (f.hasEngines) {
            CHECK(f.canFlyLevel);
            CHECK(f.topSpeed > 1.5 * f.stallSpeed);
            CHECK(f.bestClimb > 1.0);
            CHECK(f.bestClimb < 40.0);
        }
        CHECK(f.bestGlide > 8.0);
        CHECK(f.bestGlide < 50.0);
        for (const Expect& e : kExpect) {
            if (std::string(e.name) != t.name) continue;
            CHECK(f.stallSpeed > e.stallLo);
            CHECK(f.stallSpeed < e.stallHi);
            CHECK(f.topSpeed > e.topLo);
            CHECK(f.topSpeed < e.topHi);
        }
    }
    CHECK(checked >= 15);
}

namespace {

// Checks every fourth template from `first`, so the four tests can run side by side.
void checkGolden(std::size_t first) {
    // Every template (planes with their suggested wing) at its own starting
    // conditions, as worked out on 2026-12-22. A change of more than 1% means
    // the physics changed: if that was on purpose, check the tests against real
    // data above, then update these (a failure prints the new line to paste).
    // These hold the numbers still; they don't prove them right. Known: whole
    // planes' clMax includes lift from the body and an untrimmed tail, and
    // the flying wing's is per area of its middle piece only.
    struct Golden {
        const char* name;
        double lift, drag, inducedDrag;  // [N]
        double clMax;                    // the most lift it can make, as a coefficient
    };
    static const Golden kGolden[] = {
        {"Tapered wing", 23.271348, 1.104424, 0.4965939, 1.1923},
        {"Rectangular wing", 19.968776, 1.064664, 0.6643381, 1.1844},
        {"Glider wing", 17.80107, 0.6386874, 0.2110687, 1.1042},
        {"Swept wing", 29.664557, 1.442538, 0.5242436, 1.1039},
        {"Delta wing", 19.131194, 1.308616, 0.485927, 0.71556},
        {"Stubby wing", 11.717334, 0.802222, 0.438306, 1.1471},
        {"Airliner", 215503.67, 14570.13, 2676.685, 1.8313},
        {"Wide-body airliner", 792646.46, 49271.25, 9866.947, 1.6672},
        {"Regional jet", 121101.28, 7436.88, 1628.704, 1.7808},
        {"Business jet", 35267.743, 2397.618, 503.9631, 1.8878},
        {"Cargo plane", 230841.09, 10390.77, 3292.511, 1.9496},
        {"Light plane, high wing", 12786.737, 795.4439, 214.8667, 1.7891},
        {"Light plane, low wing", 10253.614, 636.5073, 152.2375, 1.7948},
        {"Aerobatic plane", 8723.6988, 653.6075, 140.8183, 1.8132},
        {"Glider", 2222.4426, 71.82529, 18.33819, 1.5056},
        {"Drone", 157.21127, 8.274241, 2.118776, 1.4783},
        {"RC model", 16.526678, 1.251274, 0.3020677, 1.2742},
        {"Flying wing", 19.824021, 1.104767, 0.3697087, 2.452},
        {"High-lift wing", 16.807544, 0.9067215, 0.5237209, 1.2254},
        {"Aerobatic wing", 17.062784, 0.9542024, 0.3029104, 1.0636},
        {"Turboprop airliner", 89990.965, 4351.745, 1117.418, 1.9022},
        {"Twin light plane", 14937.641, 852.1668, 220.3717, 1.7809},
        {"Jet trainer", 32525.613, 2420.703, 457.5172, 1.6822},
        {"Long-endurance drone", 9691.1729, 319.4972, 82.8112, 1.6395},
    };
    for (std::size_t i = first; i < aw::designTemplates().size(); i += 4) {
        const aw::DesignTemplate& t = aw::designTemplates()[i];
        aw::Project p = aw::makeDesign(static_cast<int>(i));
        if (p.firstBody()) p.parts.push_back(aw::makeWingFor(p));
        aw::updateMass(p);
        aw::AeroModel model;
        model.prepare(p);
        const auto flow = model.conditions(p, aw::evaluate(p));
        const aw::aero::AeroResult f = model.solve(flow);
        const aw::DragPolar polar = aw::computePolar(model, flow);
        char now[200];
        std::snprintf(now, sizeof(now), "{\"%s\", %.8g, %.7g, %.7g, %.5g},", t.name, f.lift, f.drag, f.inducedDrag, polar.clMax);
        INFO("Now: " << now);
        CHECK(f.ok);
        CHECK(polar.ok);
        const auto g = std::find_if(std::begin(kGolden), std::end(kGolden), [&](const Golden& e) { return std::string(e.name) == t.name; });
        CHECK(g != std::end(kGolden));  // a new template needs its line here
        if (g == std::end(kGolden)) continue;
        CHECK(f.lift == Approx(g->lift).epsilon(0.01));
        CHECK(f.drag == Approx(g->drag).epsilon(0.01));
        CHECK(f.inducedDrag == Approx(g->inducedDrag).epsilon(0.01));
        CHECK(polar.clMax == Approx(g->clMax).epsilon(0.01));
    }
}

}  // namespace

TEST_CASE("Golden numbers, every template (1 of 4)", "[regression][golden]") { checkGolden(0); }
TEST_CASE("Golden numbers, every template (2 of 4)", "[regression][golden]") { checkGolden(1); }
TEST_CASE("Golden numbers, every template (3 of 4)", "[regression][golden]") { checkGolden(2); }
TEST_CASE("Golden numbers, every template (4 of 4)", "[regression][golden]") { checkGolden(3); }

TEST_CASE("Each template's speed test covers its own speed", "[templates][regression]") {
    const auto& t = aw::designTemplates();
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        const aw::Project p = aw::makeDesign(i);
        INFO(p.name);
        CHECK(p.tunnel.testFrom[1] < p.conditions.airspeed);
        CHECK(p.tunnel.testTo[1] > 1.5 * p.conditions.airspeed);
        CHECK(p.tunnel.testFrom[1] >= 5.0);
    }
}
