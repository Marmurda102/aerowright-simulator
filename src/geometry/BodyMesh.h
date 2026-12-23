#pragma once

// A plane's body (fuselage): a smooth closed shape, round or oval in cross
// section, with a rounded nose and a tail cone that can sweep up. No windows
// or other detail: just the shape the air sees.

#include <glm/vec3.hpp>

#include "geometry/Mesh.h"

namespace aw {

struct BodyParams {
    double length = 1.0;     // nose to tail [m]
    double width = 0.12;     // widest, side to side [m]
    double height = 0.14;    // tallest, bottom to top [m]
    double nose = 0.15;      // share of the length that is nose (from a point to full size)
    double tail = 0.40;      // share of the length that is tail cone
    double tailSize = 0.15;  // size of the tail end, as a share of the full size
    double tailUp = 0.6;     // 0 = tail end on the centre line, 1 = the top stays straight to the end
    // Where a new wing goes on this body: root leading edge at this share of the length,
    // at this height (-1 = bottom, 0 = middle, 1 = top).
    double wingAt = 0.35;
    double wingHeight = -0.5;
    double wingSpan = 0.0;    // tip to tip [m]; 0 = 1.1 x the length
    double wingSweep = 0.0;   // leading-edge sweep [deg]
    double wingAspect = 8.0;  // span / mean chord: long and slim (gliders) to short and wide
};

struct BodySection {
    double size = 0.0;     // share of the full width and height here (0..1)
    double centreZ = 0.0;  // how far the centre is raised here [m]
};

// The cross-section at t = 0 (nose) .. 1 (tail end).
BodySection bodySection(const BodyParams& body, double t);

// position = nose tip, on the body's centre line.
Mesh buildBodyMesh(const BodyParams& body, const glm::dvec3& position);

// Outside surface area [m^2] (what the air rubs along) and the largest cross-section area [m^2].
double bodyWettedArea(const BodyParams& body);
double bodyFrontalArea(const BodyParams& body);

// Keeps every number in a sensible range.
void clampBody(BodyParams& body);

}  // namespace aw
