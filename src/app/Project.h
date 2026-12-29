#pragma once
// What the user is designing and the conditions it's tested in, plus
// everything worked out from them.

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
    double airspeed = 20.0;          // freestream speed [m/s]
    double altitude = 0.0;           // [m]
    double temperatureOffset = 0.0;  // ISA deviation [K]
    double angleOfAttack = 4.0;      // [deg]
};

// Resolution limits the app can draw (Properties panel and file loading use them).
inline constexpr int kMinAirfoilPoints = 21;
inline constexpr int kMaxAirfoilPoints = 401;
inline constexpr int kMinSpanStations = 4;
inline constexpr int kMaxSpanStations = 200;
inline constexpr double kMinMassScale = 0.01, kMaxMassScale = 100.0;
inline constexpr std::size_t kMaxParts = 64;  // keeps meshes and solver sizes bounded (also for files from elsewhere)

// Particle wind tunnel choices (saved so a project reopens the same test).
struct TunnelSettings {
    int testCase = 1;           // 0 = cylinder Re 20 (steady), 1 = cylinder Re 100 (shedding), 2 = my wing
    int cellsPerDiameter = 20;  // cylinders: 20 or 40 cells per diameter; wing: 20 = normal, 40 = fine detail
    int view = 1;               // 0 = speed, 1 = swirl
    int sliceView = 0;          // wing: 0 = side, 1 = top
    double slicePosition = 0.3; // wing side view: 0 = root .. 1 = tip
    bool smoke = true;          // draw smoke (tracer particles) on the picture
    bool lines = true;          // draw flow lines (streamlines) coloured by swirl
    int slicePart = 0;          // which part the tunnel's picture cuts through
    // Timed test: sweep 0 = angle [deg], 1 = airspeed [m/s], 2 = altitude [m].
    int testWhat = 0;
    double testFrom[3] = {-4.0, 5.0, 0.0};
    double testTo[3] = {22.0, 40.0, 5000.0};
    double testSeconds = 10.0;
};

// What a part is for. Wing, Tail and Fin are wing-like surfaces made from an
// airfoil (the kind only sets sensible starting values and the name). Body is
// the plane's body (fuselage): no airfoil, only drag. Engine: a propeller or a
// jet (thrust, plus the drag of its nacelle).
enum class PartKind { Wing, Tail, Fin, Body, Engine };
const char* partKindName(PartKind kind);

// One wing-like part. mirror: it has a twin on the other side of the centre
// line (wings, tails); without, only the right half exists (a centre fin).
struct Part {
    std::string name = "Wing";
    PartKind kind = PartKind::Wing;
    Naca4Params airfoil{0.02, 0.4, 0.12, true};  // NACA 2412
    WingParams wing;
    BodyParams body;           // used when kind == Body
    EngineParams engine;       // used when kind == Engine (position = front of the nacelle)
    glm::dvec3 position{0.0};  // root leading edge [m] (a body's nose tip): x back, y right, z up
    bool mirror = true;

    // Parts follow what they're fixed to (see syncMounts). mountedOn: the
    // part it's fixed to (-1 = none).
    //   An engine under a wing: mountShare = how far out along it (0 root,
    //   1 tip), mountOffset = its small shift from the standard spot there.
    //   A wing, tail or fin (or an engine) on a body: mountShare = where along
    //   the body (0 nose, 1 tail), mountOffset = (0, sideways [m], height on
    //   the body from -1 bottom to 1 top).
    // Not saved: worked out again from where the parts sit when a design is opened.
    int mountedOn = -1;
    double mountShare = 0.0;
    glm::dvec3 mountOffset{0.0};
    glm::dvec3 placedAt{1e300};  // where syncMounts last put it (a change means the user moved it)

    // Length of one side [m] (the span is tip to tip for a mirrored pair).
    [[nodiscard]] double halfSpan() const { return 0.5 * wing.span; }
    [[nodiscard]] bool isBody() const { return kind == PartKind::Body; }
    [[nodiscard]] bool isEngine() const { return kind == PartKind::Engine; }
    [[nodiscard]] bool lifts() const { return kind != PartKind::Body && kind != PartKind::Engine; }
    // Bodies and engines are drawn and handled as body shapes (an engine as its nacelle).
    [[nodiscard]] bool bodyLike() const { return !lifts(); }
    [[nodiscard]] BodyParams bodyShape() const { return isEngine() ? nacelleShape(engine) : body; }
};

// Starting values for a new part of the given kind, placed behind or on top
// of the main wing.
Part makePart(PartKind kind, const Part& mainWing);

// A new wing for this design: a copy of its main wing (above it), or, on a
// body with no wing yet, a wing sized and placed to suit that body.
struct Project;
Part makeWingFor(const Project& project);

// Where a part's root goes to sit on a body: x along the body from its nose
// (share of the length), z from -1 (bottom) to 1 (top).
glm::dvec3 pointOnBody(const Part& body, double alongShare, double heightShare);

// Where an engine hangs under a wing (root leading edge at `root`), `share` of
// the way to the tip.
glm::dvec3 underWing(const glm::dvec3& root, double halfSpan, double sweepDeg, double dihedralDeg, double share, double length, double diameter);

// Where a jet engine hangs under this wing, `share` of the way to the tip: its
// casing against the underside, whatever the wing's thickness, camber, sweep
// and tilt, with most of it ahead of the leading edge.
glm::dvec3 jetSpot(const Part& wing, const Part& engine, double share);

// How far out along the wing a jet engine belongs (0 root, 1 tip), from the
// wing's taper and the engine's weight against the plane's, clear of the body.
// beyond: the share of the next engine in, if there is one (0 = none).
// Returns less than 0 if the wing is too short to carry it.
double jetShare(const Project& project, const Part& wing, const Part& engine, double beyond = 0.0);

// Puts the plane's wing-mounted jets where they belong on this wing. Jets on
// the body (at the tail or inside it) and propellers stay where they are.
void fitJetsToWing(Project& project, int wingIndex);

// Parts follow what they're fixed to: wings, tails and fins (and engines
// not under a wing) follow the body they sit on; engines follow the wing they
// hang from. A part the user moved (or a new one) is fixed again to whatever
// it now sits on, if anything; a fixed part is then put back in its place on
// its body or wing, wherever that has moved to or however it has changed.
// Returns true if any part moved.
struct Project;
bool syncMounts(Project& project);

// A wing's span along the body, in shares of the body's length, and its
// height, -1 (bottom) to 1 (top): the inverse of pointOnBody.
glm::dvec2 placeOnBody(const Part& body, const glm::dvec3& point);

// The same wing scaled (span and chords together) to the given span.
Part scaledToSpan(const Part& wing, double span);

// A design with `wing` as its main wing: the wing takes the old main wing's
// place (and its engines), scaled to the old wing's span if `resize`.
// A design with no wing gets it on its body (or at the centre).
void useAsMainWing(Project& project, Part wing, bool resize);

// Which section a design belongs to: Airfoil = wings only; Airframe = a whole plane.
enum class DesignKind { Airfoil, Airframe };

struct Project {
    std::string name = "Sample wing";
    DesignKind kind = DesignKind::Airfoil;
    std::vector<Part> parts{Part{}};  // may be empty (a blank design); parts[0], if any, is the main wing (sets the reference area)
    int airfoilPointsPerSide = 81;
    TestConditions conditions;
    TunnelSettings tunnel;
    double mass = 0.0;  // the whole plane, loaded [kg]; 0 = not set (then there are no flight numbers)
    bool massAuto = false;   // airframes: the mass follows the parts (see Mass.h); false = typed in
    double massScale = 1.0;  // how heavily this plane is built and loaded, next to a typical one

    // The main wing: the first wing, else the first part that makes lift (a
    // tail or fin). A default wing (never drawn) when there is none.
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

// Adds copies of these parts to a design (Paste, Duplicate). They go where they
// were copied from; if a part is already there, a wing goes behind it and a
// body or engine beside it. An airfoil design takes only the wings.
// Returns how many were added: all that fit, or none if the design would get too many.
int pasteParts(Project& project, const std::vector<Part>& parts);

struct ProjectResults;
// How far one press of an arrow key moves a part of this design [m]: a round
// number near 1/200 of the design's longest side.
double nudgeStep(const ProjectResults& results);
// Moves a part. A mirrored part's root stays on the centre line or to its right.
void nudgePart(Part& part, const glm::dvec3& by);

// Stretch a part or a whole design: sx along the length (x, nose to tail),
// sy across (y, the width) and sz up (z, the height). Chords, span, sweep,
// dihedral, thickness and positions all follow, so the shape stays the same
// shape stretched (thickness and camber are kept within their limits).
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
};
const std::vector<DesignTemplate>& designTemplates();
// Template i of designTemplates(), or a blank design: -1 = blank wing, -2 = blank airframe.
Project makeDesign(int templateIndex);

// Ready-made designs (File > New from preset, the home screen's model).
Project presetSampleWing();
Project presetGlider();     // wing, tail and fin
Project presetFlyingWing(); // rounded B-2-like flying wing, no tail

struct ProjectResults {
    std::vector<glm::dvec2> outline;  // main wing's airfoil, unit chord, Selig order
    Mesh wingMesh;                    // every part together
    std::vector<std::pair<std::uint32_t, std::uint32_t>> partTriangles;  // per part: first index, index count
    std::vector<std::pair<std::uint32_t, std::uint32_t>> partEdges;      // per part: first edge point, count
    WingGeometry geometry;            // main wing (reference area and chord)
    double referenceArea = 0.0;       // main wing planform area, both sides if mirrored [m^2]
    AirState air;
    double dynamicPressure = 0.0;     // [Pa]
    double reynoldsMac = 0.0;         // based on mean aerodynamic chord
    double reynoldsRoot = 0.0;
    double reynoldsTip = 0.0;
    double mach = 0.0;
};

ProjectResults evaluate(const Project& project);

}  // namespace aw
