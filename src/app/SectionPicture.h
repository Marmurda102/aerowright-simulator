#pragma once
// The wind tunnel's main picture: the flow around one cut through a wing,
// at the real speed. Air comes from the left, level; the airfoil is tilted
// by the angle the air really meets it there. Computed from the airfoil
// section's solution (panel method with its boundary layer), so it can run
// on a worker thread.
// Lengths are in chords, the leading edge at (0, 0) before tilting; the
// tilt turns about the quarter chord.

#include <memory>
#include <vector>

#include <glm/vec2.hpp>

#include "solvers/aero/Airfoil2d.h"

namespace aw {

struct SectionPicture {
    bool ok = false;
    double alphaDeg = 0.0, reynolds = 0.0;
    aero::SectionResult section;
    // Area shown, in chords.
    float x0 = -0.55f, x1 = 1.95f, y0 = -0.80f, y1 = 0.80f;
    // Pressure coefficient Cp at grid nodes (gw x gh, row 0 at y0); NaN inside the airfoil.
    int gw = 0, gh = 0;
    std::vector<float> cp;
    std::vector<std::vector<glm::vec2>> lines;  // flow lines
    std::vector<glm::vec2> outline;             // closed airfoil outline
    // Where the air leaves the surface (only if it does), and the trailing edge.
    bool separatedUpper = false, separatedLower = false;
    glm::vec2 separationUpper{0.0f}, separationLower{0.0f}, trailingEdge{0.0f};
    // The separated wake region (empty if none): the upper surface from the
    // separation point to the trailing edge, then four points: the wake's
    // far bottom, far top, middle top and the top just behind the separation.
    std::vector<glm::vec2> deadAir;
};

// quick: a coarser pressure grid and longer line steps, for pictures that
// change every frame (a running test).
SectionPicture computeSectionPicture(const aero::PanelAirfoil& airfoil, double alphaDeg, double reynolds, int lineCount = 62, bool quick = false);

}  // namespace aw
