#pragma once

// The body of a plane (the fuselage): round or oval, with a rounded nose and a tail that gets
// thinner. No windows or other detail, only the shape the air meets.

#include <glm/vec3.hpp>

#include "geometry/Mesh.h"

namespace aw {

struct BodyParams {
    double length = 1.0;     // nose to tail [m]
    double width = 0.12;     // widest, side to side [m]
    double height = 0.14;    // tallest, bottom to top [m]
    double nose = 0.15;      // how much of the length is nose
    double tail = 0.40;      // how much of the length is tail
    double tailSize = 0.15;  // size of the tail end compared with the full size
    double tailUp = 0.6;     // 0 = the tail end sits in the middle, 1 = the top stays straight to the end
    // Where a new wing goes: how far back (as a share of the length), and how high (-1 = bottom, 0
    // = middle, 1 = top).
    double wingAt = 0.35;
    double wingHeight = -0.5;
    double wingSpan = 0.0;    // tip to tip [m]; 0 = 1.1 x the length
    double wingSweep = 0.0;   // how far the wing points back [deg]
    double wingAspect = 8.0;  // high = long and slim like a glider, low = short and wide
};

struct BodySection {
    double size = 0.0;     // size here compared with the full size (0 to 1)
    double centreZ = 0.0;  // how far the middle is raised here [m]
};

// The body's size at t: 0 is the nose, 1 is the tail end.
BodySection bodySection(const BodyParams& body, double t);

// position is the tip of the nose.
Mesh buildBodyMesh(const BodyParams& body, const glm::dvec3& position);

// The outside surface the air rubs along, and the largest cross-section [m^2].
double bodyWettedArea(const BodyParams& body);
double bodyFrontalArea(const BodyParams& body);

// Keeps every number sensible.
void clampBody(BodyParams& body);

}  // namespace aw
