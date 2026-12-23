#pragma once
// Builds a 3D wing by lofting an airfoil outline along the span.

#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "geometry/Mesh.h"

namespace aw {

struct WingParams {
    double span = 1.20;          // tip to tip [m] (a part without its mirror twin is half of this long)
    double rootChord = 0.25;     // [m]
    double tipChord = 0.15;      // [m]
    double sweep = 5.0;          // leading-edge sweep back [deg]
    double dihedral = 3.0;       // tips raised [deg]
    double twist = -2.0;         // tip incidence relative to root [deg]; negative = washout
    double incidence = 0.0;      // whole-wing angle relative to the body (pitch up) [deg]
    int spanStations = 32;       // sections from tip to tip (more = smoother)
};

struct WingGeometry {
    double area = 0.0;           // planform area S [m^2]
    double aspectRatio = 0.0;    // b^2 / S
    double meanAeroChord = 0.0;  // MAC [m]
    double taperRatio = 0.0;     // tip / root chord
};

// Planform numbers (exact for a straight-tapered wing).
WingGeometry wingGeometry(const WingParams& params);

// Where one cross-section of a wing-like part sits. eta runs from the root
// (0) to the tip (1) along one half; left = the mirrored (y < 0) half.
// Dihedral tilts the half about the x axis (90 degrees = a vertical fin);
// incidence and twist turn the section nose-up about its quarter chord.
struct SectionPose {
    glm::dvec3 leadingEdge{0.0};
    glm::dvec3 chordDir{1.0, 0.0, 0.0};  // leading edge -> trailing edge
    glm::dvec3 upDir{0.0, 0.0, 1.0};     // the side the upper surface faces
    glm::dvec3 spanDir{0.0, 1.0, 0.0};   // root -> tip
    double chord = 0.0;
    double halfSpanPosition = 0.0;       // distance from the root along the half [m]
    // A point on the section: x along the chord, y up, both as fractions of chord.
    [[nodiscard]] glm::dvec3 point(double x, double y) const {
        return leadingEdge + chord * (x * chordDir + y * upDir);
    }
};
// origin: the right half's root leading edge. left = the mirror twin, the
// right half's mirror image across the centre line (y = 0).
SectionPose sectionPose(const WingParams& params, double eta, bool left, const glm::dvec3& origin = glm::dvec3(0.0));

// Triangle mesh of a wing-like part. airfoil is a closed outline with unit
// chord, Selig order. origin is the root leading edge. mirror: both halves
// (a wing); otherwise just the right half (y >= 0), e.g. a fin.
Mesh buildWingMesh(const WingParams& params, const std::vector<glm::dvec2>& airfoil, bool mirror = true,
                   const glm::dvec3& origin = glm::dvec3(0.0));

// Appends b to a (offsetting b's indices).
void appendMesh(Mesh& a, const Mesh& b);

}  // namespace aw
