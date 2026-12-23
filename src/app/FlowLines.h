#pragma once
// Flow lines around a whole design, for the Airframe wind tunnel's flat
// pictures. Each view gets one neat sheet of evenly spaced lines:
//   side views: a curtain down the middle, from below the design to above it;
//   top / bottom: a sheet just over / under the wing, across the span;
//   3D: one sheet that meets the wing's front edge and parts there, half
//   over the top and half underneath, like smoke let out at that height;
//   nose / back: no lines, but the air's swirl in a slice just behind the
//   wing tips (see swirlSlice), for the picture to float specks of air in.
// Lines follow the air (the oncoming wind plus the swirl from every wing,
// tail and fin) and slide around the bodies and engine casings.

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
    glm::dvec3 a{0.0}, b{0.0};  // bound vortex; trailing legs run back along +x
    double circulation = 0.0;   // per unit wind speed
    // The strip of wing it stands for (chord 0 = none), so that close to the
    // wing its lift can be spread over the chord instead of sitting on one line.
    int part = -1;
    double chord = 0.0;
    double attached = 1.0;      // share of the chord the air still follows, from the front
};
std::vector<LiftingVortex> liftingVortices(const aero::AeroResult& result);

// The air's velocity at p for a wind of speed 1 at this angle of attack.
glm::dvec3 airVelocity(const std::vector<LiftingVortex>& vortices, double alphaDeg, const glm::dvec3& p, double core);

enum class TunnelView { LeftSide = 0, RightSide, Top, Bottom, Nose, Back, Sheet3d };
inline constexpr int kTunnelViewCount = 6;  // the flat pictures; Sheet3d is the 3D view's

struct FlowLine {
    std::vector<glm::dvec3> points;  // body axes (x back, y right, z up)
    std::vector<float> turn;         // per segment: -1 = air heading down .. +1 = heading up
    std::vector<float> speed;        // per point: the air's speed there as a share of the wind's
    // Per point: when the air gets there, as metres the oncoming wind would
    // have travelled in that time. Dots spaced evenly in this bunch up where
    // the air slows and spread out where it speeds up.
    std::vector<double> time;
    int rake = 0;  // its place across the sheet; the two halves of a parted line share it
};

// How the air moves across the wind just behind the wing: the wing-tip swirls
// and the air pushed down between them. A grid in the plane square to the
// wind that touches the back of the wing tips.
struct SwirlSlice {
    glm::dvec3 origin{0.0};         // the grid's middle, body axes
    glm::dvec3 up{0.0, 0.0, 1.0};   // the grid's up (square to the wind); its other way is +y
    double reachY = 1.0, reachUp = 1.0;  // half its size [m]
    int ny = 0, nUp = 0;
    std::vector<glm::vec2> flow;    // (y, up) speed as a share of the wind's; row by row, lowest first
    std::vector<std::uint8_t> solid;  // 1 = inside a body
    float fastest = 0.0f;           // the swirl's top speed (leaving out the odd extreme point)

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

// The lines for one view (none for the nose and back). Empty for an empty design.
// quick: coarser steps, for pictures that change every frame (a running test).
std::vector<FlowLine> tunnelFlowLines(const Project& project, const std::vector<LiftingVortex>& vortices, double alphaDeg, TunnelView view,
                                      bool quick = false);

// The pressure on the design's skin, as a pressure coefficient Cp for each
// triangle of its mesh (+1 = the full push of the oncoming air, where it
// stops at a nose; 0 = the outside air's pressure; below 0 = suction).
//   Wings, tails and fins: from each strip's own airfoil flow (the panel
//   method at the strip's angle), read off at the triangle's place along
//   the chord, top or bottom.
//   Bodies and engine casings: from the speed of the air just outside the
//   skin (Bernoulli: Cp = 1 - (V / V_wind)^2).
// sections: per part, its airfoil (null for bodies and engines).
// partTriangles: per part, its first index and index count in the mesh.
std::vector<float> surfacePressure(const Project& project, const aero::AeroResult& result,
                                   const std::vector<std::shared_ptr<const aero::PanelAirfoil>>& sections, const Mesh& mesh,
                                   const std::vector<std::pair<std::uint32_t, std::uint32_t>>& partTriangles, double alphaDeg);

// Per-triangle values blended to the mesh's points (each point takes its
// triangles' average, bigger triangles counting more), for smooth colours.
std::vector<float> smoothToVertices(const Mesh& mesh, const std::vector<float>& perTriangle);

}  // namespace aw
