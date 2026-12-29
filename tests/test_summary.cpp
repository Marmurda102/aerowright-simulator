// The tunnel's plain-words summaries and the whole-plane flow lines.

#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include "app/Mass.h"
#include "app/Aero.h"
#include "app/Flight.h"
#include "app/FlowLines.h"
#include "app/Summary.h"
#include "app/TunnelTest.h"
#include "geometry/BodyMesh.h"
#include "geometry/Naca.h"
#include "geometry/WingMesh.h"

namespace {

bool has(const std::string& text, const char* bit) { return text.find(bit) != std::string::npos; }

int templateNamed(const char* name) {
    const auto& t = aw::designTemplates();
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        if (std::string(t[static_cast<std::size_t>(i)].name) == name) return i;
    }
    return -100;
}

// Runs a timed test on the design, all at once.
aw::TunnelTest runTest(aw::Project& p, int what, double from, double to) {
    p.tunnel.testWhat = what;
    p.tunnel.testFrom[what] = from;
    p.tunnel.testTo[what] = to;
    p.tunnel.testSeconds = 2.0;
    const aw::ProjectResults r = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    aw::TunnelTest test;
    test.start(p, model.conditions(p, r), p.main().wing.rootChord);
    test.runAll(model);
    return test;
}

}  // namespace

TEST_CASE("Numbers in plain words", "[summary]") {
    CHECK(aw::forceText(12855.48) == "13 kN");
    CHECK(aw::forceText(1627.8) == "1.6 kN");
    CHECK(aw::forceText(23.27) == "23 N");
    CHECK(aw::forceText(1.104) == "1.10 N");
    CHECK(aw::massText(17116.01) == "17,116 kg");
    CHECK(aw::massText(2.37) == "2.4 kg");
}

TEST_CASE("The sentence about the numbers right now", "[summary]") {
    aw::Project p = aw::makeDesign(0);  // a tapered wing
    const aw::ProjectResults r = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    const auto now = model.solve(model.conditions(p, r));
    const std::string s = aw::describeNow(p, now, nullptr);
    CHECK(s.empty());  // a wing on its own: the numbers say it all
    // Tilted down hard: it pushes down, and says so.
    p.conditions.angleOfAttack = -8.0;
    const auto down = model.solve(model.conditions(p, aw::evaluate(p)));
    CHECK(aw::describeNow(p, down, nullptr) == "Negative lift at this pitch.");
    // An empty design: nothing to say.
    CHECK(aw::describeNow(aw::makeDesign(-1), down, nullptr).empty());
}

TEST_CASE("The sentence says first whether the plane can fly", "[summary]") {
    aw::Project p = aw::makeDesign(templateNamed("Turboprop airliner"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    REQUIRE(p.mass > 0.0);
    const auto at = [&](double speed, double pitch) {
        p.conditions.airspeed = speed;
        p.conditions.angleOfAttack = pitch;
        const aw::ProjectResults r = aw::evaluate(p);
        aw::AeroModel model;
        model.prepare(p);
        const auto now = model.solve(model.conditions(p, r));
        const auto fl = aw::flightNumbers(p, aw::computePolar(model, model.conditions(p, r)), speed, r.air.density, r.air.speedOfSound);
        REQUIRE(fl.ok);
        return std::pair{aw::describeNow(p, now, &fl), fl};
    };
    const auto [low, fl] = at(70.0, 2.0);
    INFO(low);
    CHECK(low.rfind("Lift is below the weight. Level flight is at ", 0) == 0);
    CHECK(at(70.0, 14.0).first.rfind("Lift is above the weight", 0) == 0);
    CHECK(at(70.0, fl.angleNeeded).first.rfind("Lift equals weight.", 0) == 0);  // its own advice works
    CHECK(at(20.0, 5.0).first.rfind("Below the stall speed.", 0) == 0);
}

TEST_CASE("Typed numbers are read with or without a unit", "[summary]") {
    double v = 0.0;
    CHECK((aw::readNumber("120", v) && v == 120.0));
    CHECK((aw::readNumber("8,041 m", v) && v == 8041.0));
    CHECK((aw::readNumber(" -2.5\u00b0", v) && v == -2.5));
    v = 7.0;
    CHECK_FALSE(aw::readNumber("", v));
    CHECK_FALSE(aw::readNumber("fast", v));
    CHECK_FALSE(aw::readNumber("nan", v));
    CHECK_FALSE(aw::readNumber("1e999", v));
    CHECK(v == 7.0);
}

TEST_CASE("The 3D sheet of air parts at the wing's front edge", "[flowlines]") {
    for (const char* name : {"Airliner", "Light plane, high wing", "Flying wing"}) {
        INFO(name);
        aw::Project p = aw::makeDesign(templateNamed(name));
        if (!p.hasLiftingPart() || p.main().kind != aw::PartKind::Wing) p.parts.push_back(aw::makeWingFor(p));
        aw::updateMass(p);
        const double alpha = p.conditions.angleOfAttack = 6.0;
        aw::AeroModel model;
        model.prepare(p);
        const auto result = model.solve(model.conditions(p, aw::evaluate(p)));
        const auto lines = aw::tunnelFlowLines(p, aw::liftingVortices(result), alpha, aw::TunnelView::Sheet3d);
        const double a = glm::radians(alpha);
        const auto height = [&](const glm::dvec3& q) { return -q.x * std::sin(a) + q.z * std::cos(a); };  // above the wind
        std::map<int, std::vector<const aw::FlowLine*>> rakes;
        for (const auto& line : lines) {
            REQUIRE(line.points.size() > 20);
            REQUIRE(line.time.size() == line.points.size());
            REQUIRE(line.turn.size() + 1 == line.points.size());
            for (std::size_t k = 1; k < line.time.size(); ++k) REQUIRE(line.time[k] >= line.time[k - 1]);
            rakes[line.rake].push_back(&line);
        }
        CHECK(rakes.size() == 38);

        // Two thirds of the sheet is as wide as the wing, so most lines part.
        int parted = 0, topFirst = 0, pushedDown = 0;
        for (const auto& [rake, pair] : rakes) {
            if (pair.size() < 2) continue;
            ++parted;
            const aw::FlowLine &over = *pair[0], &under = *pair[1];
            const glm::dvec3 front = under.points.front();
            // Part way along the wing one is above the other, and the top one gets there first.
            const auto when = [&](const aw::FlowLine& line, double x) {
                for (std::size_t k = 0; k < line.points.size(); ++k) {
                    if (line.points[k].x >= x) return std::pair{line.time[k], line.points[k]};
                }
                return std::pair{1e9, line.points.back()};
            };
            double chord = 0.0, nearest = 1e9;
            for (const auto& strip : result.strips) {
                const double away = glm::length(strip.centre - glm::dvec3(0.25 * strip.chord, 0.0, 0.0) - front);
                if (away < nearest) {
                    nearest = away;
                    chord = strip.chord;
                }
            }
            const double x = front.x + 0.8 * chord;
            const auto [overTime, overAt] = when(over, x);
            const auto [underTime, underAt] = when(under, x);
            CHECK(overAt.z >= underAt.z);  // equal right at the tip
            topFirst += overTime < underTime ? 1 : 0;
            pushedDown += height(over.points.back()) < height(front) ? 1 : 0;
        }
        CHECK(parted >= 20);
        CHECK(topFirst > 0.8 * parted);
        CHECK(pushedDown > parted / 2);

        // No line runs through a wing's skin.
        int inside = 0;
        for (const aw::Part& part : p.parts) {
            if (part.kind != aw::PartKind::Wing) continue;
            for (const auto& line : lines) {
                for (const glm::dvec3& q : line.points) {
                    const double eta = std::abs(q.y) / (0.5 * part.wing.span * std::cos(glm::radians(part.wing.dihedral)));
                    if (part.position.y != 0.0 || eta > 1.0) continue;
                    const aw::SectionPose pose = aw::sectionPose(part.wing, eta, q.y < 0.0, part.position);
                    const glm::dvec3 d = q - pose.leadingEdge;
                    const double u = glm::dot(d, pose.chordDir) / pose.chord, v = glm::dot(d, pose.upDir) / pose.chord;
                    if (u <= 0.02 || u >= 0.98) continue;
                    const bool in = std::abs(v - aw::naca4Camber(part.airfoil, u)) < 0.98 * aw::naca4Thickness(part.airfoil, u);
                    if (in && inside++ < 3) UNSCOPED_INFO(part.name << " u " << u << " v " << v << " y " << q.y << " rake " << line.rake);
                }
            }
        }
        CHECK(inside == 0);
    }
}

TEST_CASE("The sentence after a test", "[summary]") {
    aw::Project p = aw::makeDesign(0);
    SECTION("angle sweep past the stall") {
        const aw::TunnelTest t = runTest(p, 0, -4.0, 24.0);
        const std::string s = aw::describeCurve(p, t);
        CHECK(has(s, "Stall is at "));
        CHECK(has(s, "Best lift / drag is "));
    }
    SECTION("speed sweep") {
        const aw::TunnelTest t = runTest(p, 1, 10.0, 40.0);
        CHECK(has(aw::describeCurve(p, t), "Lift goes from "));
    }
    SECTION("altitude sweep") {
        const aw::TunnelTest t = runTest(p, 2, 0.0, 8000.0);
        CHECK(has(aw::describeCurve(p, t), "Lift goes from "));
    }
    SECTION("no test yet") {
        aw::TunnelTest none;
        CHECK(aw::describeCurve(p, none).empty());
    }
}

TEST_CASE("A big airliner wing stalls in a test too", "[summary][regression]") {
    aw::Project p = aw::makeDesign(templateNamed("Airliner"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    const aw::TunnelTest t = runTest(p, 0, -4.0, 24.0);
    const std::string s = aw::describeCurve(p, t);
    INFO(s);
    CHECK((has(s, "Stall is at ") || has(s, "Stall starts at ")));
}

TEST_CASE("Flow lines go around the whole plane", "[flowlines]") {
    aw::Project p = aw::makeDesign(templateNamed("Light plane, high wing"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    const aw::ProjectResults r = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    const auto now = model.solve(model.conditions(p, r));
    const auto vortices = aw::liftingVortices(now);
    const double alpha = p.conditions.angleOfAttack;
    const auto lines = aw::tunnelFlowLines(p, vortices, alpha, aw::TunnelView::LeftSide);
    REQUIRE(lines.size() >= 20);

    const aw::Part* body = p.firstBody();
    REQUIRE(body);
    int goingDown = 0;
    for (const auto& line : lines) {
        REQUIRE(line.points.size() > 20);
        REQUIRE(line.turn.size() == line.points.size() - 1);
        // Each line starts ahead of the nose and ends behind the tail.
        CHECK(line.points.front().x < body->position.x);
        CHECK(line.points.back().x > body->position.x + body->body.length);
        // ...and never runs through the body.
        for (const glm::dvec3& q : line.points) {
            const double t = (q.x - body->position.x) / body->body.length;
            if (t <= 0.02 || t >= 0.98) continue;
            const aw::BodySection s = aw::bodySection(body->body, t);
            const double dy = (q.y - body->position.y) / (0.5 * body->body.width * s.size);
            const double dz = (q.z - body->position.z - s.centreZ) / (0.5 * body->body.height * s.size);
            CHECK(dy * dy + dz * dz >= 0.98);
        }
        for (float k : line.turn) goingDown += k < -0.5f ? 1 : 0;
    }
    CHECK(goingDown > 0);  // some air is coloured as pushed down

    // Every other view has neat lines too.
    for (aw::TunnelView view : {aw::TunnelView::RightSide, aw::TunnelView::Top, aw::TunnelView::Bottom}) {
        const auto other = aw::tunnelFlowLines(p, vortices, alpha, view);
        CHECK(other.size() >= 20);
        for (const auto& line : other) CHECK(line.turn.size() + 1 == line.points.size());
    }
    // A bigger angle turns the air down harder behind the wing; and the
    // dots' timing goes with every point.
    const auto downwash = [&](double angle) {
        const auto ls = aw::tunnelFlowLines(p, vortices, angle, aw::TunnelView::LeftSide);
        double sum = 0.0;
        for (const auto& line : ls) {
            REQUIRE(line.time.size() == line.points.size());
            for (std::size_t k = 0; k < line.turn.size(); ++k)
                if (line.points[k].x > p.main().position.x + 2.0 * p.main().wing.rootChord) sum += line.turn[k];
        }
        return sum;
    };
    CHECK(downwash(alpha) < 0.0);
    {
        aw::Project steep = p;
        steep.conditions.angleOfAttack = 10.0;
        const auto steepNow = model.solve(model.conditions(steep, r));
        const auto steepVortices = aw::liftingVortices(steepNow);
        double sum = 0.0;
        for (const auto& line : aw::tunnelFlowLines(steep, steepVortices, 10.0, aw::TunnelView::LeftSide))
            for (std::size_t k = 0; k < line.turn.size(); ++k)
                if (line.points[k].x > p.main().position.x + 2.0 * p.main().wing.rootChord) sum += line.turn[k];
        CHECK(sum < 1.25 * downwash(alpha));  // colours top out at 2.5 degrees, so not 5x
    }

    // Top view: the sheet over the wing runs across the whole span.
    const auto top = aw::tunnelFlowLines(p, vortices, alpha, aw::TunnelView::Top);
    double yLo = 1e9, yHi = -1e9;
    for (const auto& line : top) {
        yLo = std::min(yLo, line.points.front().y);
        yHi = std::max(yHi, line.points.front().y);
    }
    CHECK(yHi - yLo > p.main().wing.span);

    // Behind the wing the air is pushed down (that's the lift).
    const aw::Part& w = p.main();
    const glm::dvec3 behind = w.position + glm::dvec3(1.5 * w.wing.rootChord, 0.3 * w.wing.span, 0.0);
    const glm::dvec3 v = aw::airVelocity(vortices, alpha, behind, 0.05);
    const double a = glm::radians(alpha);
    CHECK(glm::dot(v, glm::dvec3(-std::sin(a), 0.0, std::cos(a))) < 0.0);
}

TEST_CASE("Test summaries say where lift meets the weight", "[summary]") {
    aw::Project p = aw::makeDesign(templateNamed("Light plane, high wing"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    REQUIRE(p.mass > 0.0);
    p.conditions.airspeed = 55.0;
    p.conditions.angleOfAttack = 2.0;
    p.conditions.altitude = 0.0;

    const std::string high = aw::describeCurve(p, runTest(p, 2, 0.0, 12000.0));
    INFO(high);
    CHECK(high.rfind("Lift matches the weight at ", 0) == 0);  // lift falls below the weight somewhere up there

    const std::string fast = aw::describeCurve(p, runTest(p, 1, 10.0, 80.0));
    INFO(fast);
    CHECK(fast.rfind("Lift matches the weight at ", 0) == 0);  // the speed where lift reaches the weight
}

TEST_CASE("Flow lines know the air's speed: faster over the wing, slower at the nose", "[flowlines]") {
    aw::Project p = aw::makeDesign(templateNamed("Light plane, high wing"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    aw::AeroModel model;
    model.prepare(p);
    const aw::aero::AeroResult r = model.solve(model.conditions(p, aw::evaluate(p)));
    const auto lines = aw::tunnelFlowLines(p, aw::liftingVortices(r), p.conditions.angleOfAttack, aw::TunnelView::LeftSide);
    REQUIRE_FALSE(lines.empty());
    float slowest = 10.0f, fastest = 0.0f;
    for (const auto& line : lines) {
        REQUIRE(line.speed.size() == line.points.size());
        CHECK(std::abs(line.speed.front() - 1.0f) < 0.03f);  // far upstream: the wind's own speed
        for (float v : line.speed) {
            slowest = std::min(slowest, v);
            fastest = std::max(fastest, v);
        }
    }
    CHECK(fastest > 1.03f);  // over the wing and round the body
    CHECK(slowest < 0.9f);   // ahead of the nose
    CHECK(fastest < 2.0f);
}

TEST_CASE("The swirls behind the wing sit at its tips and turn the right way", "[flowlines]") {
    // Straight, swept and raised wings: the picture's strongest swirl belongs at the tip.
    for (const char* name : {"Airliner", "Light plane, high wing", "Glider", "Turboprop airliner"}) {
        aw::Project p = aw::makeDesign(templateNamed(name));
        p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
        p.conditions.angleOfAttack = 6.0;
        aw::AeroModel model;
        model.prepare(p);
        const aw::aero::AeroResult r = model.solve(model.conditions(p, aw::evaluate(p)));
        const aw::SwirlSlice s = aw::swirlSlice(p, aw::liftingVortices(r), 6.0);
        INFO(name);
        REQUIRE_FALSE(s.empty());
        REQUIRE(s.fastest > 0.0f);
        REQUIRE(p.hasLiftingPart());
        const aw::Part& wing = p.main();
        const double halfSpan = wing.position.y + 0.5 * wing.wing.span;
        // Air goes down between the tips and comes up outside them.
        const auto at = [&](double y, double up) {
            return s.at(static_cast<float>(0.5 + 0.5 * y / s.reachY), static_cast<float>(0.5 + 0.5 * up / s.reachUp));
        };
        CHECK(at(0.5 * halfSpan, 0.0).y < 0.0f);
        CHECK(at(1.12 * halfSpan, 0.0).y > 0.0f);
        // Over the tip it goes inwards, under it outwards, on both sides.
        CHECK(at(halfSpan, 0.1 * halfSpan).x < 0.0f);
        CHECK(at(halfSpan, -0.1 * halfSpan).x > 0.0f);
        CHECK(at(-halfSpan, 0.1 * halfSpan).x > 0.0f);
        CHECK(at(-halfSpan, -0.1 * halfSpan).x < 0.0f);
    }
}

TEST_CASE("Blending triangle values to points keeps an even colour even", "[pressure]") {
    aw::Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
    m.normals.assign(4, {0, 0, 1});
    m.indices = {0, 1, 2, 1, 3, 2};
    for (float v : aw::smoothToVertices(m, {0.4f, 0.4f})) CHECK(std::abs(v - 0.4f) < 1e-5f);
    const auto mixed = aw::smoothToVertices(m, {0.0f, 1.0f});
    CHECK(mixed[0] == 0.0f);
    CHECK(std::abs(mixed[1] - 0.5f) < 1e-5f);  // shared by both
    CHECK(mixed[3] == 1.0f);
}

TEST_CASE("Skin pressure: the nose takes the air's push, the wing's top is sucked", "[flowlines][pressure]") {
    aw::Project p = aw::makeDesign(templateNamed("Airliner"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    p.conditions.angleOfAttack = 4.0;
    const aw::ProjectResults res = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    const aw::aero::AeroResult r = model.solve(model.conditions(p, res));
    std::vector<std::shared_ptr<const aw::aero::PanelAirfoil>> sections;
    for (const aw::Part& part : p.parts) sections.push_back(part.bodyLike() ? nullptr : model.section(part.airfoil));
    const std::vector<float> cp = aw::surfacePressure(p, r, sections, res.wingMesh, res.partTriangles, 4.0);
    REQUIRE(cp.size() == res.wingMesh.indices.size() / 3);
    int bodyIndex = -1, wingIndex = -1;
    for (int i = 0; i < static_cast<int>(p.parts.size()); ++i) {
        if (p.parts[static_cast<std::size_t>(i)].isBody()) bodyIndex = i;
        if (p.parts[static_cast<std::size_t>(i)].kind == aw::PartKind::Wing) wingIndex = i;
    }
    REQUIRE(bodyIndex >= 0);
    REQUIRE(wingIndex >= 0);
    const auto& mesh = res.wingMesh;
    // The front of the body: the air stops there.
    float noseMax = -10.0f;
    {
        const auto [first, count] = res.partTriangles[static_cast<std::size_t>(bodyIndex)];
        const aw::Part& body = p.parts[static_cast<std::size_t>(bodyIndex)];
        for (std::uint32_t k = first; k < first + count; k += 3) {
            const float x = (mesh.positions[mesh.indices[k]].x + mesh.positions[mesh.indices[k + 1]].x + mesh.positions[mesh.indices[k + 2]].x) / 3.0f;
            if (x < body.position.x + 0.03 * body.body.length) noseMax = std::max(noseMax, cp[k / 3]);
        }
    }
    CHECK(noseMax > 0.6f);
    CHECK(noseMax <= 1.0f);
    // The wing: suction on top, more than underneath.
    double top = 0.0, bottom = 0.0;
    int nTop = 0, nBottom = 0;
    float topMin = 10.0f;
    const auto [first, count] = res.partTriangles[static_cast<std::size_t>(wingIndex)];
    for (std::uint32_t k = first; k < first + count; k += 3) {
        const glm::vec3 n = mesh.normals[mesh.indices[k]] + mesh.normals[mesh.indices[k + 1]] + mesh.normals[mesh.indices[k + 2]];
        if (n.z > 0.5f * glm::length(n)) {
            top += cp[k / 3];
            ++nTop;
            topMin = std::min(topMin, cp[k / 3]);
        } else if (n.z < -0.5f * glm::length(n)) {
            bottom += cp[k / 3];
            ++nBottom;
        }
    }
    REQUIRE(nTop > 0);
    REQUIRE(nBottom > 0);
    CHECK(top / nTop < -0.2);
    CHECK(top / nTop < bottom / nBottom - 0.2);
    CHECK(topMin < -0.6f);
    CHECK(topMin > -4.0f);
}

namespace {
aw::Project planeWithWing(const char* name) {
    aw::Project p = aw::makeDesign(templateNamed(name));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    return p;
}
int wingIndex(const aw::Project& p) {
    for (int i = 0; i < static_cast<int>(p.parts.size()); ++i) {
        if (p.parts[static_cast<std::size_t>(i)].kind == aw::PartKind::Wing) return i;
    }
    return -1;
}
}  // namespace

TEST_CASE("Engines hang from their wing and follow it", "[mounts]") {
    SECTION("Hanging them doesn't move them, on every template") {
        for (int i = 0; i < static_cast<int>(aw::designTemplates().size()); ++i) {
            aw::Project p = aw::makeDesign(i);
            if (p.kind == aw::DesignKind::Airframe) p.parts.push_back(aw::makeWingFor(p));
            aw::updateMass(p);
            const aw::Project before = p;
            aw::syncMounts(p);
            for (std::size_t k = 0; k < p.parts.size(); ++k) {
                INFO(aw::designTemplates()[static_cast<std::size_t>(i)].name << ", part " << p.parts[k].name);
                CHECK(glm::length(p.parts[k].position - before.parts[k].position) < 1e-9);
            }
        }
    }
    aw::Project p = planeWithWing("Airliner");
    aw::syncMounts(p);
    const int w = wingIndex(p);
    REQUIRE(w >= 0);
    int jets = -1;
    for (int i = 0; i < static_cast<int>(p.parts.size()); ++i) {
        if (p.parts[static_cast<std::size_t>(i)].isEngine()) jets = i;
    }
    REQUIRE(jets >= 0);
    aw::Part& wing = p.parts[static_cast<std::size_t>(w)];
    const aw::Part& engine = p.parts[static_cast<std::size_t>(jets)];
    REQUIRE(engine.mountedOn == w);
    const glm::dvec3 start = engine.position;

    SECTION("Moving the wing moves its engines") {
        wing.position += glm::dvec3(2.0, 0.0, 0.5);
        aw::syncMounts(p);
        CHECK(glm::length(engine.position - (start + glm::dvec3(2.0, 0.0, 0.5))) < 1e-9);
    }
    SECTION("A longer wing keeps them the same share of the way out") {
        const double share = engine.mountShare;
        wing.wing.span *= 1.25;
        aw::syncMounts(p);
        CHECK(std::abs((engine.position.y - wing.position.y) / wing.halfSpan() - share) < 1e-9);
        CHECK(std::abs(engine.position.y - 1.25 * start.y) < 1e-6);
    }
    SECTION("An engine dragged far from the wing is freed, and stays where it was put") {
        aw::Part& e = p.parts[static_cast<std::size_t>(jets)];
        e.position.z += 8.0;
        aw::syncMounts(p);
        CHECK(e.mountedOn == -1);
        const glm::dvec3 put = e.position;
        wing.position.x += 1.0;
        aw::syncMounts(p);
        CHECK(glm::length(e.position - put) < 1e-12);
    }
    SECTION("A nose propeller is fixed to the body, not the wing") {
        aw::Project light = planeWithWing("Light plane, high wing");
        aw::syncMounts(light);
        for (const aw::Part& part : light.parts) {
            if (!part.isEngine()) continue;
            REQUIRE(part.mountedOn >= 0);
            CHECK(light.parts[static_cast<std::size_t>(part.mountedOn)].isBody());
        }
    }
}

TEST_CASE("A saved wing takes the plane's wing's place, resized, with its engines", "[mounts]") {
    aw::Project p = planeWithWing("Airliner");
    const int w = wingIndex(p);
    const aw::Part old = p.parts[static_cast<std::size_t>(w)];
    aw::Part small;  // the Airfoil section's 1.2 m sample wing, NACA 4415
    small.name = "My wing";
    small.airfoil = aw::Naca4Params{0.04, 0.4, 0.15, true};
    small.wing.span = 1.2;
    small.wing.rootChord = 0.25;
    small.wing.tipChord = 0.15;
    aw::useAsMainWing(p, small, true);
    REQUIRE(wingIndex(p) == w);
    const aw::Part& now = p.parts[static_cast<std::size_t>(w)];
    CHECK(now.name == "My wing");
    CHECK(std::abs(now.wing.span - old.wing.span) < 1e-9);
    CHECK(std::abs(now.wing.rootChord / now.wing.tipChord - 0.25 / 0.15) < 1e-9);  // same shape
    CHECK(std::abs(now.airfoil.thickness - 0.15) < 1e-12);
    CHECK(glm::length(now.position - old.position) < 1e-12);
    for (const aw::Part& part : p.parts) {
        if (!part.isEngine()) continue;
        CHECK(part.mountedOn == w);
        // Still just under the wing: its top within a casing's height below the wing.
        const double y = part.position.y - now.position.y;
        const double wingZ = now.position.z + y * std::tan(glm::radians(now.wing.dihedral));
        CHECK(part.position.z < wingZ);
        CHECK(part.position.z > wingZ - 2.0 * part.engine.diameter);
    }
    // It still flies like a plane: lift at a small angle, and a sensible lift / drag.
    p.conditions.angleOfAttack = 4.0;
    const aw::ProjectResults res = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    const aw::aero::AeroResult r = model.solve(model.conditions(p, res));
    CHECK(r.lift > 0.0);
    CHECK(r.lift / r.drag > 8.0);

    SECTION("On a body with no wing yet, it goes where the wing belongs") {
        aw::Project bare = aw::makeDesign(templateNamed("Airliner"));
        aw::useAsMainWing(bare, small, true);
        const int k = wingIndex(bare);
        REQUIRE(k >= 0);
        const aw::Part expect = aw::makeWingFor(aw::makeDesign(templateNamed("Airliner")));
        CHECK(glm::length(bare.parts[static_cast<std::size_t>(k)].position - expect.position) < 1e-9);
        CHECK(std::abs(bare.parts[static_cast<std::size_t>(k)].wing.span - expect.wing.span) < 1e-9);
    }
}

TEST_CASE("Jets fit any wing put on a plane", "[mounts]") {
    struct Shape { const char* name; double span, root, tip, sweep, dihedral, incidence, twist; aw::Naca4Params airfoil; };
    const Shape shapes[] = {
        {"tapered", 1.2, 0.22, 0.12, 2, 4, 2, -2, {0.03, 0.4, 0.10, true}},   {"rectangular", 1.2, 0.20, 0.20, 0, 2, 0, 0, {0.04, 0.4, 0.12, true}},
        {"glider", 2.4, 0.20, 0.09, 1, 4, 0, -2, {0.03, 0.4, 0.10, true}},    {"swept", 1.0, 0.30, 0.12, 30, 0, 0, -3, {0.01, 0.4, 0.10, true}},
        {"delta", 0.8, 0.70, 0.04, 55, 0, 0, 0, {0.0, 0.0, 0.08, true}},      {"stubby", 0.7, 0.28, 0.20, 0, 0, 0, 0, {0.02, 0.4, 0.15, true}},
        {"very thick", 1.0, 0.25, 0.15, 10, 5, 0, 0, {0.06, 0.4, 0.35, true}}, {"swept forward", 1.0, 0.22, 0.12, -25, 3, 1, -1, {0.02, 0.4, 0.12, true}},
        {"tilted up", 1.0, 0.22, 0.12, 15, 0, 10, 0, {0.02, 0.4, 0.12, true}}, {"drooping", 1.0, 0.22, 0.12, 20, -8, 0, 0, {0.02, 0.4, 0.12, true}},
        {"wide tip", 1.0, 0.12, 0.25, 5, 2, 0, 0, {0.02, 0.4, 0.12, true}},
    };
    for (const char* plane : {"Airliner", "Wide-body airliner"}) {
        for (const Shape& shape : shapes) {
            for (const bool replaces : {false, true}) {
                INFO(plane << ", " << shape.name << (replaces ? ", in place of its wing" : ", on the bare preset"));
                aw::Project p = aw::makeDesign(templateNamed(plane));
                if (replaces) p.parts.push_back(aw::makeWingFor(p));
                aw::updateMass(p);
                aw::syncMounts(p);  // as the app does once the preset is open
                aw::Part made;
                made.airfoil = shape.airfoil;
                made.wing.span = shape.span;
                made.wing.rootChord = shape.root;
                made.wing.tipChord = shape.tip;
                made.wing.sweep = shape.sweep;
                made.wing.dihedral = shape.dihedral;
                made.wing.incidence = shape.incidence;
                made.wing.twist = shape.twist;
                aw::useAsMainWing(p, made, true);
                const int w = wingIndex(p);
                REQUIRE(w >= 0);
                const aw::Part& wing = p.parts[static_cast<std::size_t>(w)];
                const aw::Part& body = *p.firstBody();
                const auto jet = std::find_if(p.parts.begin(), p.parts.end(), [](const aw::Part& q) { return q.isEngine(); });
                REQUIRE(jet != p.parts.end());
                CHECK(jet->mountedOn == w);
                const double d = jet->engine.diameter, L = jet->engine.length;
                // In the inner half of the wing, clear of the body.
                CHECK(jet->mountShare > 0.15);
                CHECK(jet->mountShare < 0.5);
                CHECK(jet->position.y - 0.5 * d > 0.5 * body.body.width + 0.09 * d);
                // Most of it ahead of the wing, but reaching under it.
                const aw::SectionPose pose = aw::sectionPose(wing.wing, jet->mountShare, false, wing.position);
                CHECK(jet->position.x + 0.55 * L < pose.leadingEdge.x);
                CHECK(jet->position.x + L > pose.leadingEdge.x);
                // Against the underside: no gap, and not through the top.
                double least = 1e300, throughTop = -1e300;
                const aw::BodyParams casing = aw::nacelleShape(jet->engine);
                for (int i = 0; i <= 200; ++i) {
                    const double x = i / 200.0;
                    const auto point = [&](double side) {
                        const double v = aw::naca4Camber(wing.airfoil, x) + side * aw::naca4Thickness(wing.airfoil, x);
                        return pose.leadingEdge + pose.chord * (x * pose.chordDir + v * pose.upDir);
                    };
                    const glm::dvec3 under = point(-1.0), over = point(1.0);
                    const auto casingTop = [&](double at) { return jet->position.z + 0.5 * d * aw::bodySection(casing, (at - jet->position.x) / L).size; };
                    if (under.x <= jet->position.x + L) least = std::min(least, under.z - casingTop(under.x));
                    if (x > 0.05 && over.x <= jet->position.x + L) throughTop = std::max(throughTop, casingTop(over.x) - over.z);
                }
                CHECK(least <= 1e-6);
                CHECK(least > -0.12 * d);
                CHECK(throughTop < 0.0);
                // It stays put once the app goes over the design again, and when the file is opened afresh.
                const glm::dvec3 at = jet->position;
                aw::syncMounts(p);
                CHECK(glm::length(jet->position - at) < 1e-9);
                for (aw::Part& q : p.parts) q.mountedOn = -1, q.placedAt = glm::dvec3(1e300);
                aw::syncMounts(p);
                CHECK(jet->mountedOn == w);
                CHECK(glm::length(jet->position - at) < 1e-9);
            }
        }
    }
}

TEST_CASE("Jets that don't belong on the wing stay where they are", "[mounts]") {
    for (const char* plane : {"Regional jet", "Business jet", "Jet trainer", "Cargo plane", "Turboprop airliner", "Twin light plane"}) {
        INFO(plane);
        aw::Project p = aw::makeDesign(templateNamed(plane));
        p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
        aw::syncMounts(p);
        const aw::Project before = p;
        aw::fitJetsToWing(p, wingIndex(p));
        aw::syncMounts(p);
        for (std::size_t k = 0; k < p.parts.size(); ++k) {
            if (p.parts[k].isEngine()) CHECK(glm::length(p.parts[k].position - before.parts[k].position) < 1e-9);
        }
    }
}

TEST_CASE("Where jets hang depends on their weight and the wing", "[mounts]") {
    aw::Project p = planeWithWing("Airliner");
    aw::syncMounts(p);
    const int w = wingIndex(p);
    aw::Part wing = p.parts[static_cast<std::size_t>(w)];
    aw::Part jet = *std::find_if(p.parts.begin(), p.parts.end(), [](const aw::Part& q) { return q.isEngine(); });
    const double normal = aw::jetShare(p, wing, jet);
    CHECK(normal > 0.28);
    CHECK(normal < 0.38);
    aw::Part heavy = jet;
    heavy.engine.thrust *= 3.0;
    CHECK(aw::jetShare(p, wing, heavy) < normal);  // heavier: further in
    aw::Part pointed = wing;
    pointed.wing.tipChord = 0.1 * pointed.wing.rootChord;
    CHECK(aw::jetShare(p, pointed, jet) < normal);  // its lift sits further in
    wing.wing.span = 1.2;
    CHECK(aw::jetShare(p, wing, jet) < 0.0);  // doesn't reach past the body

    // Two pairs: side by side, not in each other.
    p.parts.push_back(jet);
    p.parts.back().position.y += 6.0;
    aw::syncMounts(p);
    aw::fitJetsToWing(p, w);
    std::vector<double> ys;
    for (const aw::Part& q : p.parts) {
        if (q.isEngine()) ys.push_back(q.position.y);
    }
    REQUIRE(ys.size() == 2);
    CHECK(std::abs(ys[1] - ys[0]) > 1.5 * jet.engine.diameter);

    // Moved by hand, it stays where it was put.
    aw::Project q = planeWithWing("Airliner");
    aw::syncMounts(q);
    for (aw::Part& part : q.parts) {
        if (!part.isEngine()) continue;
        part.position += glm::dvec3(0.3, 1.0, -0.2);
        const glm::dvec3 put = part.position;
        aw::syncMounts(q);
        CHECK(glm::length(part.position - put) < 1e-9);
    }
}

TEST_CASE("Along the body and up / down undo each other", "[mounts]") {
    const aw::Project p = aw::makeDesign(templateNamed("Airliner"));
    const aw::Part& body = *p.firstBody();
    for (double along : {0.1, 0.34, 0.6, 0.9}) {
        for (double h : {-1.0, -0.3, 0.0, 0.7, 1.0}) {
            const glm::dvec2 back = aw::placeOnBody(body, aw::pointOnBody(body, along, h));
            CHECK(std::abs(back.x - along) < 1e-9);
            CHECK(std::abs(back.y - h) < 1e-9);
        }
    }
}

TEST_CASE("Wings, tails and engines stay on the body when it moves or changes", "[mounts]") {
    aw::Project p = planeWithWing("Airliner");
    aw::syncMounts(p);
    int body = -1, tail = -1, w = wingIndex(p), jets = -1;
    for (int i = 0; i < static_cast<int>(p.parts.size()); ++i) {
        const aw::Part& q = p.parts[static_cast<std::size_t>(i)];
        if (q.isBody()) body = i;
        if (q.kind == aw::PartKind::Tail) tail = i;
        if (q.isEngine()) jets = i;
    }
    REQUIRE(body >= 0);
    REQUIRE(tail >= 0);
    CHECK(p.parts[static_cast<std::size_t>(w)].mountedOn == body);
    CHECK(p.parts[static_cast<std::size_t>(tail)].mountedOn == body);
    const aw::Project before = p;

    SECTION("Moving the body moves everything on it") {
        p.parts[static_cast<std::size_t>(body)].position += glm::dvec3(3.0, 0.0, 1.0);
        aw::syncMounts(p);
        for (std::size_t k = 0; k < p.parts.size(); ++k) {
            INFO(p.parts[k].name);
            CHECK(glm::length(p.parts[k].position - (before.parts[k].position + glm::dvec3(3.0, 0.0, 1.0))) < 1e-9);
        }
    }
    SECTION("A shorter body takes its tail with it, and the wing keeps its share of the length") {
        aw::Part& b = p.parts[static_cast<std::size_t>(body)];
        const double share = (before.parts[static_cast<std::size_t>(tail)].position.x - b.position.x) / b.body.length;
        b.body.length *= 0.8;
        aw::syncMounts(p);
        CHECK(std::abs((p.parts[static_cast<std::size_t>(tail)].position.x - b.position.x) / b.body.length - share) < 1e-9);
        CHECK(p.parts[static_cast<std::size_t>(w)].position.x < before.parts[static_cast<std::size_t>(w)].position.x);
        // The jets came along with the wing.
        const double dx = p.parts[static_cast<std::size_t>(w)].position.x - before.parts[static_cast<std::size_t>(w)].position.x;
        CHECK(std::abs(p.parts[static_cast<std::size_t>(jets)].position.x - before.parts[static_cast<std::size_t>(jets)].position.x - dx) < 1e-9);
    }
}

TEST_CASE("Speeds and heights in other units", "[summary][units]") {
    const aw::DisplayUnits si, aviation{aw::SpeedUnit::Knots, aw::HeightUnit::Feet};
    CHECK(si.speedText(80.0) == "80 m/s");
    CHECK(si.heightText(8041.0) == "8,041 m");
    CHECK(aviation.speedText(100.0, 1) == "194.4 kt");
    CHECK(aviation.heightText(3048.0) == "10,000 ft");
    CHECK(aw::DisplayUnits{aw::SpeedUnit::KilometresPerHour, {}}.speedText(10.0) == "36 km/h");
    CHECK(aw::DisplayUnits{aw::SpeedUnit::MilesPerHour, {}}.speedText(44.704) == "100 mph");
    CHECK(std::abs(aviation.perClimb() * 5.08 - 1000.0) < 1e-9);  // 5.08 m/s = 1,000 ft/min
    aw::SpeedUnit u = aw::SpeedUnit::Knots;
    CHECK_FALSE(aw::parseSpeedUnit("furlongs", u));
    CHECK(u == aw::SpeedUnit::Knots);

    // The sentences use them too.
    aw::Project p = aw::makeDesign(templateNamed("Light plane, high wing"));
    p.parts.push_back(aw::makeWingFor(p)); aw::updateMass(p);
    p.conditions.angleOfAttack = 2.0;
    const aw::TunnelTest speed = runTest(p, 1, 10.0, 80.0);
    CHECK(has(aw::describeCurve(p, speed, aviation), " kt."));
    CHECK_FALSE(has(aw::describeCurve(p, speed, aviation), "m/s"));
}

TEST_CASE("The mass follows the parts and their size", "[mass]") {
    SECTION("Every preset has its real mass with its own wing on, and less without it") {
        for (std::size_t i = 0; i < aw::designTemplates().size(); ++i) {
            const auto& t = aw::designTemplates()[i];
            if (t.kind != aw::DesignKind::Airframe) continue;
            INFO(t.name);
            aw::Project p = aw::makeDesign(static_cast<int>(i));
            REQUIRE(p.massAuto);
            CHECK(p.massScale > 0.4);  // the estimate is near the real plane by itself
            CHECK(p.massScale < 2.5);
            const double finished = t.make().mass, bare = p.mass;
            if (p.hasLiftingPart() && p.main().kind == aw::PartKind::Wing) {
                CHECK(bare > 0.0);
                continue;
            }
            CHECK(bare > 0.3 * finished);
            p.parts.push_back(aw::makeWingFor(p));
            aw::updateMass(p);
            CHECK(std::abs(p.mass / finished - 1.0) < 1e-12);
            CHECK(bare < 0.9 * finished);
        }
    }

    aw::Project p = planeWithWing("Airliner");
    REQUIRE(p.massAuto);
    const double before = p.mass;

    SECTION("Any part made bigger is heavier, smaller is lighter") {
        for (std::size_t i = 0; i < p.parts.size(); ++i) {
            for (int axis = 0; axis < 3; ++axis) {
                INFO(p.parts[i].name << ", axis " << axis);
                double last = 0.0;
                for (double k : {0.5, 0.7, 0.9, 1.0, 1.1, 1.5, 2.0}) {
                    aw::Project q = p;
                    glm::dvec3 s(1.0);
                    s[axis] = k;
                    // The thickness of a real wing part stays within its limits, so thin ones stop changing.
                    aw::scalePart(q.parts[i], s.x, s.y, s.z);
                    aw::updateMass(q);
                    CHECK(q.mass >= last - 1e-9 * before);
                    last = q.mass;
                }
                CHECK(last > before);
            }
        }
    }
    SECTION("Twice the size is about eight times the mass, engines aside") {
        double engines = 0.0;
        for (const aw::Part& q : p.parts) {
            if (q.isEngine()) engines += 2.0 * aw::engineMass(q.engine);
        }
        aw::scaleDesign(p, 2.0, 2.0, 2.0);
        aw::updateMass(p);
        CHECK(std::abs((p.mass - engines) / (before - engines) - 8.0) < 1e-6);
    }
    SECTION("Adding, copying and removing parts changes it by what they weigh") {
        const aw::Part jets = *std::find_if(p.parts.begin(), p.parts.end(), [](const aw::Part& q) { return q.isEngine(); });
        aw::pasteParts(p, {jets});
        aw::updateMass(p);
        CHECK(std::abs(p.mass - before - aw::partMass(jets, p.massScale)) < 1e-6);
        p.parts.pop_back();
        aw::updateMass(p);
        CHECK(std::abs(p.mass - before) < 1e-6);
        p.parts.clear();
        aw::updateMass(p);
        CHECK(p.mass == 0.0);
    }
    SECTION("A wing swapped in brings its own mass") {
        aw::Part wing = p.main();
        wing.wing.rootChord *= 1.5;
        aw::useAsMainWing(p, wing, false);
        CHECK(p.mass > before * 1.05);
    }
    SECTION("A typed mass stays, and turning Auto on again carries on from it") {
        p.massAuto = false;
        p.mass = 70000.0;
        aw::scaleDesign(p, 1.2, 1.2, 1.2);
        aw::updateMass(p);
        CHECK(p.mass == 70000.0);
        aw::setAutoMass(p, p.mass, false);
        CHECK(std::abs(p.mass - 70000.0) < 1e-6);
    }
    SECTION("Airfoil designs have no mass") {
        aw::Project wing = aw::makeDesign(templateNamed("Tapered wing"));
        aw::updateMass(wing);
        CHECK(wing.mass == 0.0);
    }
}
