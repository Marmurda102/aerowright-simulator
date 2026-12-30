#pragma once
// Everything about a design: its parts, the wind it is tested in, and the values worked out from
// them.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "core/Atmosphere.h"
#include "geometry/Mesh.h"
#include "geometry/Naca.h"
#include "geometry/BodyMesh.h"
#include "geometry/EngineMesh.h"
#include "geometry/WingMesh.h"

namespace aw {

struct TestConditions {
    double airspeed = 20.0;          // speed of the wind [m/s]
    double altitude = 0.0;           // [m]
    double temperatureOffset = 0.0;  // hotter or colder than a standard day [K]
    double angleOfAttack = 4.0;      // pitch [deg]
};

// How finely a wing may be drawn.
inline constexpr int kMinAirfoilPoints = 21;
inline constexpr int kMaxAirfoilPoints = 401;
inline constexpr int kMinSpanStations = 4;
inline constexpr int kMaxSpanStations = 200;
inline constexpr double kMinMassScale = 0.01, kMaxMassScale = 100.0;
inline constexpr std::size_t kMaxParts = 64;  // keeps designs, and files from elsewhere, to a sensible size

// The settings of live air, saved with the design.
struct TunnelSettings {
    int testCase = 1;           // 0 and 1 = the cylinder tests, 2 = my wing
    int cellsPerDiameter = 20;  // detail: 20 = normal, 40 = fine
    int view = 1;               // 0 = speed, 1 = swirl
    int sliceView = 0;          // wing: 0 = side, 1 = top
    double slicePosition = 0.3; // wing side view: 0 = root .. 1 = tip
    bool smoke = true;          // draw smoke on the picture
    bool lines = true;          // draw flow lines on the picture
    int slicePart = 0;          // which part the tunnel's picture cuts through
    // The test: 0 = pitch [deg], 1 = airspeed [m/s], 2 = altitude [m].
    int testWhat = 0;
    double testFrom[3] = {-4.0, 5.0, 0.0};
    double testTo[3] = {22.0, 40.0, 5000.0};
    double testSeconds = 10.0;
};

// What a part is. Wings, tails and fins are made from an airfoil and work the same way. A body
// only has drag. An engine is a propeller or a jet, with thrust and a little drag.
enum class PartKind { Wing, Tail, Fin, Body, Engine };
const char* partKindName(PartKind kind);

// One part. mirror: it has a twin on the other side, as wings and tails do. A fin in the middle
// has none.
struct Part {
    std::string name = "Wing";
    PartKind kind = PartKind::Wing;
    Naca4Params airfoil{0.02, 0.4, 0.12, true};  // NACA 2412
    WingParams wing;
    BodyParams body;           // for a body
    EngineParams engine;       // for an engine
    glm::dvec3 position{0.0};  // the front of its inner end, or a body's nose [m]: x back, y right, z up
    bool mirror = true;

    // What the part is fixed to, so it can follow it. mountedOn is that part (-1 = none).
    //   An engine under a wing: mountShare is how far out (0 to 1), mountOffset a small shift from
    //   the normal place.
    //   A part on a body: mountShare is how far back (0 to 1), mountOffset holds how far to the
    //   side [m] and how high (-1 bottom to 1 top).
    // This isn't saved. It is worked out again when a design is opened.
    int mountedOn = -1;
    double mountShare = 0.0;
    glm::dvec3 mountOffset{0.0};
    glm::dvec3 placedAt{1e300};  // where it was last put; if it is somewhere else, the user moved it

    // Length of one side [m] (the span is tip to tip for a mirrored pair).
    [[nodiscard]] double halfSpan() const { return 0.5 * wing.span; }
    [[nodiscard]] bool isBody() const { return kind == PartKind::Body; }
    [[nodiscard]] bool isEngine() const { return kind == PartKind::Engine; }
    [[nodiscard]] bool lifts() const { return kind != PartKind::Body && kind != PartKind::Engine; }
    // Bodies and engines are drawn and handled in the same way.
    [[nodiscard]] bool bodyLike() const { return !lifts(); }
    [[nodiscard]] BodyParams bodyShape() const { return isEngine() ? nacelleShape(engine) : body; }
};

// Sensible values for a new part of this kind.
Part makePart(PartKind kind, const Part& mainWing);

// A new wing: a copy of the main wing above it, or one that suits the body if there is no wing
// yet.
struct Project;
Part makeWingFor(const Project& project);

// A place on a body: how far back (0 to 1) and how high (-1 bottom to 1 top).
glm::dvec3 pointOnBody(const Part& body, double alongShare, double heightShare);

// Where an engine hangs under a wing, `share` of the way to the tip.
glm::dvec3 underWing(const glm::dvec3& root, double halfSpan, double sweepDeg, double dihedralDeg, double share, double length, double diameter);

// Where a jet engine hangs under this wing: right against it, whatever its shape, and mostly in
// front of it.
glm::dvec3 jetSpot(const Part& wing, const Part& engine, double share);

// How far out a jet engine belongs (0 = inner end, 1 = tip), from the wing's shape and the
// engine's weight. beyond: where the next engine further in is (0 = none).
// Below 0 if the wing is too short for it.
double jetShare(const Project& project, const Part& wing, const Part& engine, double beyond = 0.0);

// Moves the jets under the wing to where they belong. Other engines stay where they are.
void fitJetsToWing(Project& project, int wingIndex);

// Makes parts follow what they are fixed to. Wings, tails and fins follow their body, and engines
// follow their wing. A part that was moved by hand is fixed to whatever it sits on now.
// True if anything moved.
struct Project;
bool syncMounts(Project& project);

// The other way round: how far back and how high a wing sits on a body.
glm::dvec2 placeOnBody(const Part& body, const glm::dvec3& point);

// The same wing, made bigger or smaller to fit this span.
Part scaledToSpan(const Part& wing, double span);

// The design with `wing` as its main wing. It takes the old one's place and its engines, and its
// span if `resize`.
void useAsMainWing(Project& project, Part wing, bool resize);

// The two kinds of design: Airfoil = only wings, Airframe = a whole plane.
enum class DesignKind { Airfoil, Airframe };

inline constexpr double kDefaultLoadAt = 0.35;

// How strong it has to be (see Envelope.h).
enum class StrengthClass { Normal, Aerobatic, Airliner };

// The spar, the strong beam inside the main wing (see Structure.h): a flat strip (cap) under the
// top skin, another above the bottom skin, and walls between them.
enum class WingMaterial { Aluminium, CarbonFibre, Wood, Steel };
struct SparDesign {
    WingMaterial material = WingMaterial::Aluminium;
    double width = 0.10;  // width of the strips, as a share of the chord
    double cap = 0.0;     // how thick they are at the body [m]; 0 = choose one that fits
};

struct Project {
    std::string name = "Sample wing";
    DesignKind kind = DesignKind::Airfoil;
    std::vector<Part> parts{Part{}};  // may be empty. The first one is the main wing
    int airfoilPointsPerSide = 81;
    TestConditions conditions;
    TunnelSettings tunnel;
    double mass = 0.0;  // the whole plane, loaded [kg]; 0 = not set (then there are no flight numbers)
    bool massAuto = false;   // true: the mass follows the parts (see Mass.h)
    double massScale = 1.0;  // heavier or lighter built than a normal plane
    double loadAt = kDefaultLoadAt;  // where the load (pilot, fuel, battery) sits: 0 = the body's nose, 1 = its tail (see Balance.h)
    StrengthClass strength = StrengthClass::Normal;
    SparDesign spar;

    // The main wing: the first wing, or else the first tail or fin. If there is none, a normal
    // wing that is never drawn.
    [[nodiscard]] const Part& main() const {
        static const Part kNone{};
        for (const Part& p : parts) {
            if (p.kind == PartKind::Wing) return p;
        }
        for (const Part& p : parts) {
            if (p.lifts()) return p;
        }
        return kNone;
    }
    [[nodiscard]] bool empty() const { return parts.empty(); }
    [[nodiscard]] bool hasLiftingPart() const {
        for (const Part& p : parts) {
            if (p.lifts()) return true;
        }
        return false;
    }
    [[nodiscard]] const Part* firstBody() const {
        for (const Part& p : parts) {
            if (p.isBody()) return &p;
        }
        return nullptr;
    }
};

// Adds copies of parts (Paste, Duplicate). They go where they were copied from, or beside it if
// something is there already. An airfoil design only takes wings.
// Gives back how many were added: all of them, or none if there would be too many.
int pasteParts(Project& project, const std::vector<Part>& parts);

struct ProjectResults;
// How far one press of an arrow key moves a part [m]. A round number that suits the design's size.
double nudgeStep(const ProjectResults& results);
// Moves a part. One with a twin never crosses the middle.
void nudgePart(Part& part, const glm::dvec3& by);

// Stretches a part or a whole design: sx = longer, sy = wider, sz = higher. Everything follows,
// within its limits.
void scalePart(Part& part, double sx, double sy, double sz);
void scaleDesign(Project& project, double sx, double sy, double sz);

// The design's overall size [m]: x = length, y = width, z = height.
glm::dvec3 designSize(const ProjectResults& results);

// A design with nothing in it.
Project presetBlank(DesignKind kind);

// The ready-made designs offered after Start, per section.
struct DesignTemplate {
    const char* name;
    const char* about;
    DesignKind kind;
    Project (*make)();
    double loadAt = kDefaultLoadAt;  // airframes: puts the balance point where such planes have it
    StrengthClass strength = StrengthClass::Normal;
    WingMaterial material = WingMaterial::Aluminium;
};
const std::vector<DesignTemplate>& designTemplates();
// One of designTemplates(), or an empty design: -1 = wing, -2 = airframe.
Project makeDesign(int templateIndex);

// Ready-made designs (File > New from preset, the home screen's model).
Project presetSampleWing();
Project presetGlider();     // wing, tail and fin
Project presetFlyingWing(); // a flying wing with no tail, like the B-2

struct ProjectResults {
    std::vector<glm::dvec2> outline;  // the main wing's airfoil as points
    Mesh wingMesh;                    // every part together
    std::vector<std::pair<std::uint32_t, std::uint32_t>> partTriangles;  // for each part: its first triangle point, and how many
    std::vector<std::pair<std::uint32_t, std::uint32_t>> partEdges;      // for each part: its first edge point, and how many
    WingGeometry geometry;            // the main wing's size
    double referenceArea = 0.0;       // the main wing's area, both sides [m^2]
    AirState air;
    double dynamicPressure = 0.0;     // the push of the wind [Pa]
    double reynoldsMac = 0.0;         // with the wing's average chord
    double reynoldsRoot = 0.0;
    double reynoldsTip = 0.0;
    double mach = 0.0;
};

ProjectResults evaluate(const Project& project);

}  // namespace aw
