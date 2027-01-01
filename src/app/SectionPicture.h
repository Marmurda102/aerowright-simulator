#pragma once
// The wind tunnel's main picture: the air around one slice of a wing. The wind comes from the
// left, and the airfoil is tilted by the angle the air really meets it at. It is worked out in the
// background, from Airfoil2d.h.
// Lengths are in chords. The front edge is at (0, 0) before it is tilted.

#include <atomic>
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
    // The pressure on a grid, from the bottom row up. NaN = inside the airfoil.
    int gw = 0, gh = 0;
    std::vector<float> cp;
    std::vector<std::vector<glm::vec2>> lines;  // flow lines
    // For each point of a line: when the air gets there (the wind takes 1 for each chord). For the
    // moving dots.
    std::vector<std::vector<float>> times;
    std::vector<glm::vec2> outline;             // the outline of the airfoil
    // Where the air lets go (if it does), and the back edge.
    bool separatedUpper = false, separatedLower = false;
    glm::vec2 separationUpper{0.0f}, separationLower{0.0f}, trailingEdge{0.0f};
    // The dead air as an outline: along the top of the wing first, then four points behind it.
    // Empty if there is none.
    std::vector<glm::vec2> deadAir;
};

// quick: rougher, for pictures that change all the time.
// stop: set it to give up early, when the picture is no longer needed. It then has ok = false.
SectionPicture computeSectionPicture(const aero::PanelAirfoil& airfoil, double alphaDeg, double reynolds, int lineCount = 62, bool quick = false,
                                     const std::atomic<bool>* stop = nullptr);

}  // namespace aw
