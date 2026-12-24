// .awproj project files and autosave: round trips must give back exactly the
// same numbers, and bad files must be refused with a clear reason.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>

#include "app/Aero.h"
#include "app/Autosave.h"
#include "app/ProjectFile.h"

using namespace aw;
namespace fs = std::filesystem;

namespace {

// A fresh, empty folder for one test, removed afterwards.
struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() / ("aerowright_test_" + std::to_string(rd()) + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

// A design with awkward numbers: none of them are short decimals.
Project awkwardProject() {
    Project p;
    p.name = "Test wing \xC2\xB5 \xE2\x80\x94 \xE6\xB5\x8B\xE8\xAF\x95";  // µ, em dash, Chinese
    p.parts.front().airfoil = {0.0213, 0.4017, 0.1234567890123456789, false};
    p.airfoilPointsPerSide = 133;
    p.parts.front().wing.span = 1.2 + 0.001 / 3.0;
    p.parts.front().wing.rootChord = 0.1 + 0.2;  // 0.30000000000000004
    p.parts.front().wing.tipChord = std::nextafter(0.15, 1.0);
    p.parts.front().wing.sweep = -12.345678901234567;
    p.parts.front().wing.dihedral = 1e-9;
    p.parts.front().wing.twist = -3.0 / 7.0;
    p.parts.front().wing.incidence = 2.5;
    p.parts.front().wing.spanStations = 57;
    p.conditions.airspeed = 33.333333333333336;
    p.conditions.altitude = 1234.5678;
    p.conditions.temperatureOffset = -7.25;
    p.conditions.angleOfAttack = std::acos(-1.0);
    return p;
}

void requireSame(const Project& a, const Project& b) {
    REQUIRE(a.name == b.name);
    REQUIRE(a.main().airfoil.maxCamber == b.main().airfoil.maxCamber);
    REQUIRE(a.main().airfoil.maxCamberPosition == b.main().airfoil.maxCamberPosition);
    REQUIRE(a.main().airfoil.thickness == b.main().airfoil.thickness);
    REQUIRE(a.main().airfoil.closedTrailingEdge == b.main().airfoil.closedTrailingEdge);
    REQUIRE(a.airfoilPointsPerSide == b.airfoilPointsPerSide);
    REQUIRE(a.main().wing.span == b.main().wing.span);
    REQUIRE(a.main().wing.rootChord == b.main().wing.rootChord);
    REQUIRE(a.main().wing.tipChord == b.main().wing.tipChord);
    REQUIRE(a.main().wing.sweep == b.main().wing.sweep);
    REQUIRE(a.main().wing.dihedral == b.main().wing.dihedral);
    REQUIRE(a.main().wing.twist == b.main().wing.twist);
    REQUIRE(a.main().wing.incidence == b.main().wing.incidence);
    REQUIRE(a.main().wing.spanStations == b.main().wing.spanStations);
    REQUIRE(a.tunnel.testCase == b.tunnel.testCase);
    REQUIRE(a.tunnel.cellsPerDiameter == b.tunnel.cellsPerDiameter);
    REQUIRE(a.tunnel.view == b.tunnel.view);
    REQUIRE(a.tunnel.sliceView == b.tunnel.sliceView);
    REQUIRE(a.tunnel.slicePosition == b.tunnel.slicePosition);
    REQUIRE(a.tunnel.smoke == b.tunnel.smoke);
    REQUIRE(a.tunnel.lines == b.tunnel.lines);
    REQUIRE(a.conditions.airspeed == b.conditions.airspeed);
    REQUIRE(a.conditions.altitude == b.conditions.altitude);
    REQUIRE(a.conditions.temperatureOffset == b.conditions.temperatureOffset);
    REQUIRE(a.conditions.angleOfAttack == b.conditions.angleOfAttack);
}

void writeBytes(const fs::path& file, const std::string& bytes) {
    std::ofstream out(file, std::ios::binary);
    out << bytes;
}

}  // namespace

TEST_CASE("project.json round trip keeps every number exactly (64-bit)", "[file]") {
    const Project original = awkwardProject();
    Project loaded;
    std::string error;
    REQUIRE(projectFromJson(projectToJson(original), loaded, error));
    requireSame(original, loaded);
}

TEST_CASE("a one-bit change in a measurement survives saving", "[file]") {
    // The smallest possible change to the span (1 ulp, about 2e-16 m) must still
    // be there after a save and open: nothing is rounded on the way.
    Project a = awkwardProject();
    Project b = a;
    b.parts.front().wing.span = std::nextafter(a.main().wing.span, 2.0);
    Project la, lb;
    std::string error;
    REQUIRE(projectFromJson(projectToJson(a), la, error));
    REQUIRE(projectFromJson(projectToJson(b), lb, error));
    REQUIRE(la.main().wing.span != lb.main().wing.span);
    REQUIRE(lb.main().wing.span == b.main().wing.span);
}

TEST_CASE(".awproj file round trip, with a non-English folder name", "[file]") {
    TempDir dir;
    const fs::path folder = dir.path / fs::path(u8"Designs \u00e9\u00e8 \u6d4b\u8bd5");
    fs::create_directories(folder);
    const fs::path file = folder / "wing.awproj";

    const Project original = awkwardProject();
    std::string error;
    REQUIRE(saveProjectFile(file, original, error));
    REQUIRE(fs::exists(file));
    REQUIRE_FALSE(fs::exists(fs::path(file) += ".tmp"));  // temporary file cleaned up

    Project loaded;
    REQUIRE(loadProjectFile(file, loaded, error));
    requireSame(original, loaded);

    SECTION("saving again over the same file works") {
        Project changed = original;
        changed.parts.front().wing.span = 2.0;
        REQUIRE(saveProjectFile(file, changed, error));
        REQUIRE(loadProjectFile(file, loaded, error));
        REQUIRE(loaded.parts.front().wing.span == 2.0);
    }
}

TEST_CASE("the default project round trips", "[file]") {
    TempDir dir;
    const fs::path file = dir.path / "default.awproj";
    std::string error;
    REQUIRE(saveProjectFile(file, Project{}, error));
    Project loaded;
    loaded.parts.front().wing.span = 99.0;  // overwritten by the load
    REQUIRE(loadProjectFile(file, loaded, error));
    requireSame(Project{}, loaded);
}

TEST_CASE("bad files are refused with a reason, and leave the design alone", "[file]") {
    TempDir dir;
    Project untouched = awkwardProject();
    Project target = untouched;
    std::string error;

    SECTION("missing file") {
        REQUIRE_FALSE(loadProjectFile(dir.path / "nope.awproj", target, error));
        REQUIRE(error.find("doesn't exist") != std::string::npos);
    }
    SECTION("not a zip") {
        writeBytes(dir.path / "text.awproj", "hello, not a zip");
        REQUIRE_FALSE(loadProjectFile(dir.path / "text.awproj", target, error));
        REQUIRE(error.find("isn't a zip") != std::string::npos);
    }
    SECTION("invalid JSON") {
        REQUIRE_FALSE(projectFromJson("{ \"format\": ", target, error));
        REQUIRE(error.find("damaged") != std::string::npos);
    }
    SECTION("some other JSON file") {
        REQUIRE_FALSE(projectFromJson(R"({"name": "x"})", target, error));
        REQUIRE(error.find("isn't an Aerowright project") != std::string::npos);
    }
    SECTION("header values of the wrong type") {
        REQUIRE_FALSE(projectFromJson(R"({"format": 5, "formatVersion": 1})", target, error));
        REQUIRE_FALSE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 3, "savedBy": 3})", target, error));
        REQUIRE_FALSE(error.empty());
    }
    SECTION("made by a newer version") {
        REQUIRE_FALSE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 999, "savedBy": "Aerowright 9.0.0"})",
                                      target, error));
        REQUIRE(error.find("newer version") != std::string::npos);
    }
    SECTION("wrong type for a value") {
        REQUIRE_FALSE(projectFromJson(
            R"({"format": "aerowright-project", "formatVersion": 1, "project": {"wing": {"span": "long"}}})", target, error));
        REQUIRE(error.find("damaged") != std::string::npos);
    }
    SECTION("impossible value") {
        REQUIRE_FALSE(projectFromJson(
            R"({"format": "aerowright-project", "formatVersion": 1, "project": {"wing": {"span": -1.0}}})", target, error));
        REQUIRE(error.find("impossible") != std::string::npos);
    }
    requireSame(untouched, target);
}

TEST_CASE("older files missing newer settings still open, with defaults", "[file]") {
    Project loaded;
    std::string error;
    REQUIRE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 1,
                                "project": {"name": "old", "wing": {"span": 2.5}}})",
                            loaded, error));
    REQUIRE(loaded.name == "old");
    REQUIRE(loaded.parts.front().wing.span == 2.5);
    REQUIRE(loaded.parts.front().wing.rootChord == Project{}.main().wing.rootChord);
    REQUIRE(loaded.conditions.airspeed == Project{}.conditions.airspeed);
    REQUIRE(loaded.tunnel.testCase == Project{}.tunnel.testCase);
    REQUIRE(loaded.tunnel.cellsPerDiameter == Project{}.tunnel.cellsPerDiameter);
}

TEST_CASE("wind tunnel settings round trip, and odd values fall back safely", "[file]") {
    Project p;
    p.tunnel = {0, 40, 0};
    Project loaded;
    std::string error;
    REQUIRE(projectFromJson(projectToJson(p), loaded, error));
    REQUIRE(loaded.tunnel.testCase == 0);
    REQUIRE(loaded.tunnel.cellsPerDiameter == 40);
    REQUIRE(loaded.tunnel.view == 0);

    REQUIRE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 1,
                                "project": {"tunnel": {"case": "jet-engine", "cellsPerDiameter": 9000, "view": "x"}}})",
                            loaded, error));
    REQUIRE(loaded.tunnel.testCase == Project{}.tunnel.testCase);
    REQUIRE(loaded.tunnel.cellsPerDiameter == 40);
    REQUIRE(loaded.tunnel.view == Project{}.tunnel.view);

    p.tunnel = {2, 20, 1, 1, 0.75, false, false};  // my wing, swirl, top view, slice 75%, no smoke, no lines
    REQUIRE(projectFromJson(projectToJson(p), loaded, error));
    REQUIRE(loaded.tunnel.testCase == 2);
    REQUIRE(loaded.tunnel.sliceView == 1);
    REQUIRE(loaded.tunnel.slicePosition == 0.75);
    REQUIRE_FALSE(loaded.tunnel.smoke);
    REQUIRE_FALSE(loaded.tunnel.lines);

    REQUIRE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 1,
                                "project": {"tunnel": {"slicePosition": 7.0}}})",
                            loaded, error));
    REQUIRE(loaded.tunnel.slicePosition == 1.0);
}

TEST_CASE("resolution settings out of range are pulled into range", "[file]") {
    Project loaded;
    std::string error;
    REQUIRE(projectFromJson(R"({"format": "aerowright-project", "formatVersion": 1,
                                "project": {"airfoil": {"pointsPerSide": 5}, "wing": {"spanStations": 100000}}})",
                            loaded, error));
    REQUIRE(loaded.airfoilPointsPerSide == kMinAirfoilPoints);
    REQUIRE(loaded.parts.front().wing.spanStations == kMaxSpanStations);
}

TEST_CASE("a part position far out of range is pulled into range", "[file]") {
    TempDir dir;
    Project far;
    far.parts.front().position = {1e300, -1e20, 2.5};
    std::string error;
    REQUIRE(saveProjectFile(dir.path / "far.awproj", far, error));
    Project loaded;
    REQUIRE(loadProjectFile(dir.path / "far.awproj", loaded, error));
    REQUIRE(loaded.parts.front().position == glm::dvec3(1e4, -1e4, 2.5));
}

TEST_CASE("project extension check ignores letter case", "[file]") {
    REQUIRE(hasProjectExtension("C:/a/wing.awproj"));
    REQUIRE(hasProjectExtension("wing.AWPROJ"));
    REQUIRE_FALSE(hasProjectExtension("wing.awproj.txt"));
    REQUIRE_FALSE(hasProjectExtension("wing"));
}

TEST_CASE("autosave writes a copy with its info and finds the newest", "[autosave]") {
    TempDir dir;
    REQUIRE_FALSE(autosave::findNewest(dir.path).has_value());

    const fs::path file = dir.path / "autosave.awproj";
    const Project p = awkwardProject();
    autosave::Info info{dir.path / "My wing.awproj", p.name, "2026-12-18 21:04"};
    std::string error;
    REQUIRE(autosave::write(file, p, info, error));

    const auto found = autosave::findNewest(dir.path);
    REQUIRE(found.has_value());
    REQUIRE(found->filename() == "autosave.awproj");
    const autosave::Info read = autosave::readInfo(*found);
    REQUIRE(read.originalFile == info.originalFile);
    REQUIRE(read.projectName == info.projectName);
    REQUIRE(read.savedAt == info.savedAt);

    Project restored;
    REQUIRE(loadProjectFile(*found, restored, error));
    requireSame(p, restored);

    // Other .awproj files in the folder are not autosaves and are never touched.
    writeBytes(dir.path / "keep-me.awproj", "x");
    REQUIRE(autosave::write(dir.path / "autosave-42.awproj", p, info, error));
    autosave::removeAll(dir.path, file);
    REQUIRE(fs::exists(file));
    REQUIRE_FALSE(fs::exists(dir.path / "autosave-42.awproj"));
    REQUIRE_FALSE(fs::exists(dir.path / "autosave-42.json"));
    REQUIRE(fs::exists(dir.path / "keep-me.awproj"));

    autosave::remove(file);
    REQUIRE_FALSE(fs::exists(file));
    REQUIRE_FALSE(fs::exists(dir.path / "autosave.json"));
    REQUIRE_FALSE(autosave::findNewest(dir.path).has_value());
}

TEST_CASE("several parts survive a save and open", "[file]") {
    Project p = presetGlider();
    p.parts[1].position = {0.61, -0.002, 0.0125};
    p.parts[2].mirror = false;
    p.parts[2].name = "Tall fin";
    const std::string text = projectToJson(p);
    Project loaded;
    std::string error;
    REQUIRE(projectFromJson(text, loaded, error));
    REQUIRE(loaded.parts.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        REQUIRE(loaded.parts[i].name == p.parts[i].name);
        REQUIRE(loaded.parts[i].kind == p.parts[i].kind);
        REQUIRE(loaded.parts[i].mirror == p.parts[i].mirror);
        REQUIRE(loaded.parts[i].position == p.parts[i].position);
        REQUIRE(loaded.parts[i].wing.span == p.parts[i].wing.span);
        REQUIRE(loaded.parts[i].wing.dihedral == p.parts[i].wing.dihedral);
        REQUIRE(loaded.parts[i].airfoil.thickness == p.parts[i].airfoil.thickness);
    }
}

TEST_CASE("presets make sensible designs", "[file]") {
    for (const Project& p : {presetSampleWing(), presetGlider(), presetFlyingWing()}) {
        const ProjectResults r = evaluate(p);
        REQUIRE(r.wingMesh.triangleCount() > 0);
        REQUIRE(r.partTriangles.size() == p.parts.size());
        REQUIRE(r.referenceArea > 0.0);
    }
    // The flying wing's panels join edge to edge: each root sits on the previous tip.
    const Project fw = presetFlyingWing();
    for (std::size_t i = 1; i < fw.parts.size(); ++i) {
        const Part& a = fw.parts[i - 1];
        const Part& b = fw.parts[i];
        const SectionPose tip = sectionPose(a.wing, 1.0, false, a.position);
        const SectionPose root = sectionPose(b.wing, 0.0, false, b.position);
        CHECK(glm::length(tip.leadingEdge - root.leadingEdge) < 1e-9);
        CHECK(tip.chord == Catch::Approx(root.chord));
    }
}

TEST_CASE("A blank design saves and opens and computes nothing", "[project]") {
    aw::Project blank = aw::presetBlank(aw::DesignKind::Airframe);
    REQUIRE(blank.empty());
    const std::string text = aw::projectToJson(blank);
    aw::Project back;
    std::string error;
    REQUIRE(aw::projectFromJson(text, back, error));
    CHECK(back.empty());
    CHECK(back.kind == aw::DesignKind::Airframe);
    const aw::ProjectResults r = aw::evaluate(back);
    CHECK(r.wingMesh.positions.empty());
    CHECK(r.referenceArea == 0.0);
    aw::AeroModel model;
    model.prepare(back);
    CHECK_FALSE(model.solve(model.conditions(back, r)).ok);
    // A design that had a wing and then lost it computes nothing too.
    aw::Project one;
    model.prepare(one);
    CHECK(model.solve(model.conditions(one, aw::evaluate(one))).ok);
    model.prepare(back);
    CHECK_FALSE(model.solve(model.conditions(back, r)).ok);
}

TEST_CASE("Pasting parts", "[project][paste]") {
    Project plane;
    plane.kind = DesignKind::Airframe;
    plane.parts.clear();
    Part body;
    body.kind = PartKind::Body;
    body.name = "Body";
    Part wing;
    wing.name = "Wing";
    wing.position = {0.4 * body.body.length, 0.0, 0.0};
    plane.parts = {body, wing};
    syncMounts(plane);
    REQUIRE(plane.parts[1].mountedOn == 0);

    SECTION("a copy never sits on top of the original") {
        REQUIRE(pasteParts(plane, {plane.parts[1]}) == 1);
        REQUIRE(pasteParts(plane, {plane.parts[1]}) == 1);
        REQUIRE(plane.parts.size() == 4);
        CHECK(plane.parts[2].name == "Wing copy");
        CHECK(plane.parts[2].position.x > plane.parts[1].position.x);
        CHECK(plane.parts[3].position.x > plane.parts[2].position.x);
        CHECK(plane.parts[2].wing.span == plane.parts[1].wing.span);
    }
    SECTION("a cut part goes back exactly where it was") {
        const Part cut = plane.parts[1];
        plane.parts.pop_back();
        REQUIRE(pasteParts(plane, {cut}) == 1);
        CHECK(glm::length(plane.parts[1].position - cut.position) < 1e-12);
        CHECK(plane.parts[1].name == "Wing");
    }
    SECTION("a whole plane keeps its wing on its own body") {
        REQUIRE(pasteParts(plane, std::vector<Part>(plane.parts)) == 2);
        syncMounts(plane);
        CHECK(plane.parts[3].mountedOn == 2);
        const glm::dvec3 was = plane.parts[3].position;
        plane.parts[2].position.z += 1.0;
        syncMounts(plane);
        CHECK(plane.parts[3].position.z == Catch::Approx(was.z + 1.0));
        CHECK(plane.parts[1].mountedOn == 0);
    }
    SECTION("an airfoil design takes only the wings") {
        Project airfoil;
        airfoil.parts.clear();
        CHECK(pasteParts(airfoil, {body}) == 0);
        REQUIRE(pasteParts(airfoil, plane.parts) == 1);
        CHECK(airfoil.parts[0].kind == PartKind::Wing);
        CHECK(airfoil.parts[0].mountedOn == -1);
        CHECK(glm::length(airfoil.parts[0].position) < 1e-12);
    }
    SECTION("a part absurdly far away can still be pasted") {
        plane.parts[1].position.x = 1e300;  // a step is lost to rounding
        CHECK(pasteParts(plane, {plane.parts[1]}) == 1);
        CHECK(pasteParts(plane, std::vector<Part>(plane.parts)) == 3);
    }
    SECTION("never more parts than a design can have") {
        while (plane.parts.size() < kMaxParts) plane.parts.push_back(wing);
        CHECK(pasteParts(plane, {wing}) == 0);
        CHECK(plane.parts.size() == kMaxParts);
    }
}

TEST_CASE("Nudging a part", "[project][paste]") {
    Part wing;
    wing.mirror = true;
    wing.position = {1.0, 0.01, 0.0};
    nudgePart(wing, {0.1, -0.05, 0.2});
    CHECK(wing.position.x == Catch::Approx(1.1));
    CHECK(wing.position.y == 0.0);  // a mirrored part stops at the centre line
    CHECK(wing.position.z == Catch::Approx(0.2));
    wing.mirror = false;
    nudgePart(wing, {0.0, -0.05, 0.0});
    CHECK(wing.position.y == Catch::Approx(-0.05));
}
