#pragma once
// The air lines in the Airframe wind tunnel.
//   From the side: lines down the middle of the plane, from below it to above it.
//   From the top or bottom: lines just over or under the wing.
//   In 3D: one sheet of lines that hits the front of the wing and splits, half over and half
//   under, like smoke.
//   From the nose or back: no lines, but the swirl behind the wing tips.
// The lines follow the wind and the swirl from every wing and tail, and slide around the bodies.

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include "app/Project.h"
#include "geometry/Mesh.h"
#include "solvers/aero/Airfoil2d.h"
#include "solvers/aero/Vlm.h"

namespace aw {

struct LiftingVortex {
    glm::dvec3 a{0.0}, b{0.0};  // the spinning line along the strip; it trails straight back from both ends
    double circulation = 0.0;   // how strongly it spins (wind = 1)
    // The strip of wing it stands for (chord 0 = none). Close to the wing, the lift can then be
    // spread over the whole chord.
    int part = -1;
    double chord = 0.0;
    double attached = 1.0;      // share of the chord the air still follows, from the front
};
std::vector<LiftingVortex> liftingVortices(const aero::AeroResult& result);

// How fast and which way the air moves at p (wind = 1), at this pitch.
glm::dvec3 airVelocity(const std::vector<LiftingVortex>& vortices, double alphaDeg, const glm::dvec3& p, double core);

enum class TunnelView { LeftSide = 0, RightSide, Top, Bottom, Nose, Back, Sheet3d };
inline constexpr int kTunnelViewCount = 6;  // the flat pictures; Sheet3d is the 3D view's

struct FlowLine {
    std::vector<glm::dvec3> points;  // x back, y right, z up
    std::vector<float> turn;         // for each piece: -1 = the air goes down, +1 = up
    std::vector<float> speed;        // for each point: the air's speed (1 = the wind's)
    // For each point: when the air gets there. Dots spaced evenly in this sit closer together
    // where the air is slow, and further apart where it is fast.
    std::vector<double> time;
    int rake = 0;  // its place in the row; both halves of a split line have the same one
};

// How the air moves just behind the wing: the swirls from the tips, and the air pushed down
// between them. A flat grid that faces the wind.
struct SwirlSlice {
    glm::dvec3 origin{0.0};         // the middle of the grid
    glm::dvec3 up{0.0, 0.0, 1.0};   // which way is up on the grid
    double reachY = 1.0, reachUp = 1.0;  // half its size [m]
    int ny = 0, nUp = 0;
    std::vector<glm::vec2> flow;    // speed sideways and up (1 = the wind's), row by row from the bottom
    std::vector<std::uint8_t> solid;  // 1 = inside a body
    float fastest = 0.0f;           // the fastest swirl

    [[nodiscard]] bool empty() const { return flow.empty(); }
    // The flow at a place in the grid (u, v from 0 to 1), blended between points.
    [[nodiscard]] glm::vec2 at(float u, float v) const;
    [[nodiscard]] bool isSolid(float u, float v) const;
    [[nodiscard]] glm::dvec3 place(float u, float v) const {
        return origin + glm::dvec3(0.0, (2.0 * u - 1.0) * reachY, 0.0) + (2.0 * v - 1.0) * reachUp * up;
    }
};
SwirlSlice swirlSlice(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, bool quick = false);

// What the picture needs for one view.
struct TunnelFlow {
    std::vector<FlowLine> lines;
    SwirlSlice swirl;
};

// The lines for one side. None from the nose or back. quick: rougher, for pictures that change all
// the time. stop: set it to give up early, when the lines are no longer needed.
std::vector<FlowLine> tunnelFlowLines(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, TunnelView view,
                                      bool quick = false, const std::atomic<bool>* stop = nullptr);

// The pressure on the skin, one value for each triangle: 1 = the full push of the wind, 0 = the
// same as the air outside, below 0 = suction.
//   Wings, tails and fins: from the strip's own airfoil.
//   Bodies and engines: from the speed of the air just outside the skin. Faster air means less
//   pressure (Bernoulli).
// sections: the airfoil of each part (none for bodies and engines).
// partTriangles: where each part's triangles start, and how many there are.
std::vector<float> surfacePressure(const Project& project, const aero::AeroResult& result,
                                   const std::vector<std::shared_ptr<const aero::PanelAirfoil>>& sections, const Mesh& mesh,
                                   const std::vector<std::pair<std::uint32_t, std::uint32_t>>& partTriangles, double alphaDeg);

// Blends the values between triangles, for smooth colours.
std::vector<float> smoothToVertices(const Mesh& mesh, const std::vector<float>& perTriangle);

}  // namespace aw
