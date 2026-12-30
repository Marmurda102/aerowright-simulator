#pragma once
// Builds a 3D wing by stretching an airfoil's outline along its length.

#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "geometry/Mesh.h"

namespace aw {

struct WingParams {
    double span = 1.20;          // tip to tip [m] (a part with no twin is half as long)
    double rootChord = 0.25;     // front to back at the inner end [m]
    double tipChord = 0.15;      // front to back at the tip [m]
    double sweep = 5.0;          // how far it points back [deg]
    double dihedral = 3.0;       // how far the tips are raised [deg]
    double twist = -2.0;         // how far the tip is turned compared with the inner end [deg]; below 0 = nose down
    double incidence = 0.0;      // how far the whole wing is turned nose up [deg]
    int spanStations = 32;       // number of sections used to draw it
};

struct WingGeometry {
    double area = 0.0;           // area seen from above [m^2]
    double aspectRatio = 0.0;    // long and slim = high (span squared / area)
    double meanAeroChord = 0.0;  // average chord [m]
    double taperRatio = 0.0;     // tip chord / inner chord
};

// These are exact for a wing with straight edges.
WingGeometry wingGeometry(const WingParams& params);

// Where one slice of a wing sits and which way it faces. eta goes from 0 at the inner end to 1 at
// the tip. left = the mirrored half.
struct SectionPose {
    glm::dvec3 leadingEdge{0.0};
    glm::dvec3 chordDir{1.0, 0.0, 0.0};  // from the front edge to the back edge
    glm::dvec3 upDir{0.0, 0.0, 1.0};     // the way the top faces
    glm::dvec3 spanDir{0.0, 1.0, 0.0};   // from the inner end to the tip
    double chord = 0.0;
    double halfSpanPosition = 0.0;       // distance from the inner end [m]
    // A point on the slice: x is how far back and y how far up, as shares of the chord.
    [[nodiscard]] glm::dvec3 point(double x, double y) const {
        return leadingEdge + chord * (x * chordDir + y * upDir);
    }
};
// origin is the front of the right half's inner end. left = the mirror image of it.
SectionPose sectionPose(const WingParams& params, double eta, bool left, const glm::dvec3& origin = glm::dvec3(0.0));

// The wing as triangles. airfoil is its outline. mirror = both halves (a wing); without it, only
// the right half, such as a fin.
Mesh buildWingMesh(const WingParams& params, const std::vector<glm::dvec2>& airfoil, bool mirror = true,
                   const glm::dvec3& origin = glm::dvec3(0.0));

// Adds b to a.
void appendMesh(Mesh& a, const Mesh& b);

}  // namespace aw
