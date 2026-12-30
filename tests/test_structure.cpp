// Checks how the wing bends: first the beam alone, against exact answers and a real wing, and then
// the whole wing.

#include <algorithm>
#include <cmath>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Accuracy.h"
#include "app/Flight.h"
#include "app/Mass.h"
#include "app/ProjectFile.h"
#include "app/Structure.h"

using Catch::Approx;

namespace {

constexpr double kG = 9.80665;

aw::structure::Beam straight(double length, double stiffness, int n = 200) {
    aw::structure::Beam b;
    for (int i = 0; i <= n; ++i) b.at.push_back({0.0, length * i / n, 0.0});
    b.axis.assign(static_cast<std::size_t>(n), {1.0, 0.0, 0.0});
    b.stiffness.assign(static_cast<std::size_t>(n), stiffness);
    return b;
}

struct Plane {
    aw::Project project;
    aw::aero::AeroResult air;  // how its lift is spread
    aw::AeroModel model;

    void work() {
        aw::syncMounts(project);
        aw::updateMass(project);
        model.prepare(project);
        air = aw::computePolar(model, model.conditions(project, aw::evaluate(project))).wingLoad;
        REQUIRE(air.ok);
    }
    [[nodiscard]] aw::WingSpar spar() const { return aw::wingSpar(project); }
    [[nodiscard]] aw::WingStrength strength() const { return aw::wingStrength(spar(), project, air); }
    [[nodiscard]] aw::WingBend at(double load) const {  // the lift, in times the plane's weight
        aw::aero::AeroResult a = air;
        const double k = load * project.mass * kG / a.lift;
        a.lift *= k;
        a.dynamicPressure *= k;
        return aw::bendWing(spar(), project, a);
    }
};
Plane planeOf(const std::string& name) {
    Plane p;
    const auto& t = aw::designTemplates();
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (name == t[i].name) p.project = aw::makeDesign(static_cast<int>(i));
    }
    REQUIRE(p.project.name == name);
    if (p.project.main().kind != aw::PartKind::Wing) p.project.parts.push_back(aw::makeWingFor(p.project));
    p.work();
    p.project.spar.cap = aw::fittingCap(p.project, p.air);
    return p;
}
aw::Part& wingOf(aw::Project& p) {
    return *std::find_if(p.parts.begin(), p.parts.end(), [](const aw::Part& q) { return q.kind == aw::PartKind::Wing; });
}

}  // namespace

TEST_CASE("Small bends follow the textbook beam formulas", "[structure]") {
    const double length = 2.0, stiffness = 5000.0;
    const aw::structure::Beam beam = straight(length, stiffness);
    std::vector<glm::dvec3> tip(beam.at.size(), glm::dvec3(0.0)), even = tip;
    tip.back().z = 3.0;
    CHECK(aw::structure::bendBeam(beam, tip).at.back().z == Approx(3.0 * std::pow(length, 3) / (3.0 * stiffness)).epsilon(0.001));
    const double w = 4.0;  // [N/m]
    for (std::size_t i = 0; i < even.size(); ++i) even[i].z = w * length / 200.0 * (i == 0 || i + 1 == even.size() ? 0.5 : 1.0);
    CHECK(aw::structure::bendBeam(beam, even).at.back().z == Approx(w * std::pow(length, 4) / (8.0 * stiffness)).epsilon(0.001));
    CHECK(std::abs(aw::structure::beamMoments(beam, even).front()) == Approx(w * length * length / 2.0).epsilon(0.011));  // half a piece from the root
}

TEST_CASE("Large bends follow the exact solution", "[structure]") {
    // The exact answer from Bisshopp and Drucker (1945) for a force at the tip.
    const double exact[][2] = {{1.0, 0.30171}, {2.0, 0.49345}, {5.0, 0.71379}, {10.0, 0.81060}};
    for (const auto& [load, tip] : exact) {
        const aw::structure::Beam beam = straight(1.0, 1.0);
        std::vector<glm::dvec3> force(beam.at.size(), glm::dvec3(0.0));
        force.back().z = load;
        const aw::structure::BeamShape s = aw::structure::bendBeam(beam, force);
        REQUIRE(s.ok);
        CHECK(s.at.back().z == Approx(tip).epsilon(0.002));
        double length = 0.0;  // it bends but doesn't get longer
        for (std::size_t i = 0; i + 1 < s.at.size(); ++i) length += glm::length(s.at[i + 1] - s.at[i]);
        CHECK(length == Approx(1.0).epsilon(1e-9));
    }
}

TEST_CASE("A real wing with weights on its tip", "[structure]") {
    double total = 0.0;
    const auto rows = aw::accuracy::loadData("pazy_wing_bending.csv");
    REQUIRE(rows.size() == 15);
    for (const auto& r : rows) {
        const double error = aw::accuracy::pazyTip(r[0]) / (r[1] / 100.0) - 1.0;
        INFO(r[0] << " kg: " << 100.0 * error << "%");
        CHECK(std::abs(error) < 0.16);
        total += std::abs(error);
    }
    CHECK(total / 15.0 < 0.10);
}

TEST_CASE("Airliner wings bend about as far as in their factory tests", "[structure]") {
    // The real spars aren't published, so this only checks that the size of it is right.
    for (const auto& w : aw::accuracy::testedWings()) {
        INFO(w.name << ": " << w.ours << " m, measured " << w.measured << " m");
        CHECK(std::abs(w.ours / w.measured - 1.0) < 0.35);
    }
}

TEST_CASE("The bending at the root is that of the lift and the weight outside the body", "[structure]") {
    Plane p = planeOf("Light plane, high wing");
    const aw::WingSpar spar = p.spar();
    double moment = 0.0;
    for (const auto& s : p.air.strips) {
        if (s.left || p.project.parts[static_cast<std::size_t>(s.surface)].kind != aw::PartKind::Wing || s.spanPosition <= spar.bodySide) continue;
        moment += p.air.dynamicPressure * s.cl * s.chord * s.width * s.spanPosition;
    }
    const auto lift = aw::wingForces(spar, p.project, p.air, 1.0, 0.0);
    CHECK(std::abs(aw::structure::beamMoments(spar.beam, lift).front()) == Approx(moment).epsilon(0.03));
    const auto weight = aw::wingForces(spar, p.project, p.air, 0.0, 1.0);
    double down = 0.0;
    for (const auto& f : weight) down -= f.z;
    const double half = 0.5 * aw::kWingShare * p.project.mass * kG;
    CHECK(down < half);  // the piece inside the body isn't part of the beam
    CHECK(down > 0.8 * half);
}

TEST_CASE("A sized spar holds just what its class needs, on every airframe", "[structure]") {
    const auto& t = aw::designTemplates();
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind != aw::DesignKind::Airframe) continue;
        INFO(t[i].name);
        Plane p = planeOf(t[i].name);
        REQUIRE(p.project.spar.cap > 0.0);
        const aw::WingStrength s = p.strength();
        const double need = aw::loadLimits(p.project.strength).up;
        CHECK(s.limit >= need);
        if (p.project.spar.cap > aw::kThinnestCap + 1e-9) CHECK(s.limit < 1.05 * need);
        CHECK(s.breaks >= 1.4999 * s.limit);
        const aw::WingSpar spar = p.spar();
        CHECK(spar.mass > 0.0);
        CHECK(spar.mass < 0.12 * p.project.mass);
        const aw::WingBend one = p.at(1.0), most = p.at(need);
        REQUIRE(one.ok);
        REQUIRE(most.ok);
        CHECK(most.state == aw::WingState::Holds);
        CHECK(one.tip > 0.0);
        CHECK(most.tip > one.tip);
        CHECK(most.tip < 0.30 * spar.length);
    }
}

TEST_CASE("Too much load bends the wing for good, then breaks it", "[structure]") {
    Plane p = planeOf("Light plane, high wing");
    p.project.spar.material = aw::WingMaterial::Steel;
    p.project.spar.cap = aw::fittingCap(p.project, p.air);
    const aw::WingStrength s = p.strength();
    CHECK(p.at(0.9 * s.limit).state == aw::WingState::Holds);
    const double yields = s.limit * aw::materialData(aw::WingMaterial::Steel).yield / aw::materialData(aw::WingMaterial::Steel).allowed();
    CHECK(p.at(0.5 * (yields + s.breaks) * 1.05).state == aw::WingState::Bent);
    const aw::WingBend broken = p.at(1.3 * s.breaks);
    CHECK(broken.state == aw::WingState::Broken);
    CHECK(broken.ok);
    CHECK(broken.tip == Approx(p.at(1.8 * s.breaks).tip).epsilon(0.05));  // drawn as it breaks, and no further
    CHECK(p.at(-1.0).tip < 0.0);  // pushed down
}

TEST_CASE("A longer wing, a heavier plane or a weaker material holds less", "[structure]") {
    Plane p = planeOf("Light plane, high wing");
    const double limit = p.strength().limit;
    Plane longer = p;
    wingOf(longer.project).wing.span *= 1.5;
    longer.work();
    CHECK(longer.strength().limit < 0.8 * limit);
    Plane heavy = p;
    heavy.project.massAuto = false;
    heavy.project.mass *= 2.0;
    CHECK(heavy.strength().limit == Approx(0.5 * limit).epsilon(1e-6));
    Plane wood = p;
    wood.project.spar.material = aw::WingMaterial::Wood;
    CHECK(wood.strength().limit < 0.2 * limit);
    // Choosing a new size mends it.
    longer.project.spar.cap = aw::fittingCap(longer.project, longer.air);
    CHECK(longer.strength().limit >= 3.8);
}

TEST_CASE("A wing made of several pieces is one beam", "[structure]") {
    const Plane p = planeOf("Flying wing");
    const aw::WingSpar spar = p.spar();
    CHECK(spar.pieces.size() == 3);
    CHECK(spar.length == Approx(0.9).epsilon(0.02));
    for (std::size_t i = 0; i + 1 < spar.along.size(); ++i) CHECK(spar.along[i + 1] > spar.along[i]);
}

TEST_CASE("The drawn wing bends, the rest stays where it is", "[structure]") {
    const Plane p = planeOf("Airliner");
    const aw::ProjectResults results = aw::evaluate(p.project);
    const aw::WingSpar spar = p.spar();
    const aw::WingBend bend = p.at(2.5);
    REQUIRE(bend.ok);
    const aw::Mesh mesh = aw::bentMesh(results, p.project, spar, bend, 1.0);
    const auto& before = results.wingMesh;
    REQUIRE(mesh.positions.size() == before.positions.size());
    const auto colours = aw::stressColours(results, p.project, spar, bend);
    REQUIRE(colours.size() == before.positions.size());
    float highest = 0.0f;
    for (std::size_t part = 0; part < p.project.parts.size(); ++part) {
        const auto kind = p.project.parts[part].kind;
        const auto [first, count] = results.partTriangles[part];
        for (auto i = first; i < first + count; ++i) {
            const auto v = before.indices[static_cast<std::size_t>(i)];
            if (kind == aw::PartKind::Wing) {
                highest = std::max(highest, mesh.positions[v].z - before.positions[v].z);
                CHECK(colours[v] >= 0.0f);
                CHECK(glm::length(mesh.normals[v]) == Approx(1.0f).margin(0.001));
            } else {
                CHECK(colours[v] < 0.0f);
                if (!p.project.parts[part].isEngine()) CHECK(mesh.positions[v] == before.positions[v]);
            }
        }
    }
    CHECK(highest == Approx(bend.tip).epsilon(0.05));
}

TEST_CASE("The spar is saved with the design", "[structure]") {
    Plane p = planeOf("Glider");
    CHECK(p.project.spar.material == aw::WingMaterial::CarbonFibre);
    p.project.spar = {aw::WingMaterial::Steel, 0.23, 0.0123};
    const std::string text = aw::projectToJson(p.project);
    aw::Project back, old;
    std::string error;
    REQUIRE(aw::projectFromJson(text, back, error));
    CHECK(back.spar.material == aw::WingMaterial::Steel);
    CHECK(back.spar.width == Approx(0.23));
    CHECK(back.spar.cap == Approx(0.0123));
    // A design from an older version gets aluminium, and a spar that fits.
    const std::size_t at = text.find("\"spar\"");
    REQUIRE(at != std::string::npos);
    REQUIRE(aw::projectFromJson(std::string(text).replace(at, 6, "\"was\""), old, error));
    CHECK(old.spar.cap == 0.0);
    CHECK(old.spar.material == aw::WingMaterial::Aluminium);
}
