#pragma once
// Everything a particle wind tunnel run needs before it starts: grid size,
// what happens at each edge, which cells are solid, and where exactly the
// solid surface cuts each link between a fluid cell and a solid one.
// The CPU solver (LbmCpu) and the GPU solver read the same LbmDomain.
//
// Lattice units: cell (x, y, z) sits at position (x, y, z), cells are 1 apart,
// one time step is 1. Walls at a domain edge sit half a cell outside the last
// row (y = -0.5 and y = ny - 0.5).

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include <glm/vec3.hpp>

#include "solvers/lbm/D3Q19.h"

namespace aw::lbm {

enum class EdgeX { Periodic, InletOutlet };  // x: wraps around, or air comes in at x = 0 and leaves at x = nx-1
// y and z: wraps around, a no-slip wall, or (y only) a mirror: a slip wall
// halfway past the edge cells, so a tunnel can hold half of a symmetric shape.
enum class Edge { Periodic, Wall, Mirror };

enum CellType : std::uint8_t {
    kFluid = 0,
    kSolid = 1,
    kInlet = 2,   // x = 0 with EdgeX::InletOutlet: velocity set from the inlet profile
    kOutlet = 3,  // x = nx-1 with EdgeX::InletOutlet: pressure held at the reference value
};

struct LbmConfig {
    int nx = 64, ny = 32, nz = 1;
    EdgeX edgeX = EdgeX::Periodic;
    Edge edgeY = Edge::Wall;
    Edge edgeZ = Edge::Periodic;
    double tau = 0.8;            // relaxation time; viscosity nu = (tau - 1/2) / 3
    double magic = 3.0 / 16.0;   // TRT "magic" number; 3/16 puts flat walls exactly halfway
    double smagorinsky = 0.0;    // Smagorinsky constant Cs for the turbulence model (0 = off)
    // Before colliding, keep only the stress part of what is out of balance
    // (regularized collision, Latt & Chopard 2006). In thin air (tau near 1/2)
    // the rest is grid-sized noise that stepped walls feed until the run breaks.
    bool regularize = false;
    glm::dvec3 bodyForce{0.0};   // force per unit volume on the air, lattice units (drives test channels)
    // Sponge before the outlet: over the last `spongeCells` columns the base
    // relaxation time rises smoothly to `spongeTau`, so vortices fade before
    // they reach the outlet (where backflow would make the run unstable).
    int spongeCells = 0;
    double spongeTau = 1.0;
    // Same at the inlet: the first `inletSpongeCells` columns get thicker air
    // (up to spongeTau at x = 0). The incoming flow is uniform there, so it is
    // unchanged; it stops the inlet rule amplifying noise when tau is near 1/2.
    int inletSpongeCells = 0;
    // Absorbing layer in both sponge zones: after colliding, the air is pulled
    // toward still-pressure air moving at `spongeVelocity` (times the inlet
    // scale) by up to this fraction per step (rising as s^2 into the zone).
    // Soaks up sound waves of any length, so the tunnel doesn't ring.
    double absorb = 0.0;
    glm::dvec3 spongeVelocity{0.0};
};

// A solid shape in lattice coordinates.
class LbmShape {
public:
    virtual ~LbmShape() = default;
    [[nodiscard]] virtual bool inside(const glm::dvec3& p) const = 0;
    // Fraction t in (0, 1] along a -> b where the segment first enters the
    // shape, or a negative number if it doesn't. `a` is outside.
    [[nodiscard]] virtual double entry(const glm::dvec3& a, const glm::dvec3& b) const = 0;
};

// Circular cylinder along z (infinite length).
class CylinderZ final : public LbmShape {
public:
    CylinderZ(double cx, double cy, double radius) : cx_(cx), cy_(cy), r_(radius) {}
    bool inside(const glm::dvec3& p) const override;
    double entry(const glm::dvec3& a, const glm::dvec3& b) const override;

private:
    double cx_, cy_, r_;
};

// Everything on one side of a plane: points with dot(normal, p) < offset.
class HalfSpace final : public LbmShape {
public:
    HalfSpace(const glm::dvec3& normal, double offset) : n_(normal), d_(offset) {}
    bool inside(const glm::dvec3& p) const override;
    double entry(const glm::dvec3& a, const glm::dvec3& b) const override;

private:
    glm::dvec3 n_;
    double d_;
};

class LbmDomain {
public:
    explicit LbmDomain(const LbmConfig& config);

    [[nodiscard]] const LbmConfig& config() const { return config_; }
    [[nodiscard]] int nx() const { return config_.nx; }
    [[nodiscard]] int ny() const { return config_.ny; }
    [[nodiscard]] int nz() const { return config_.nz; }
    [[nodiscard]] std::size_t cellCount() const { return flags_.size(); }
    [[nodiscard]] std::size_t index(int x, int y, int z) const {
        return static_cast<std::size_t>(x) +
               static_cast<std::size_t>(config_.nx) * (static_cast<std::size_t>(y) + static_cast<std::size_t>(config_.ny) * z);
    }

    // Marks every fluid cell whose centre is inside the shape as solid. The
    // surface links are worked out in finalize().
    void addShape(std::shared_ptr<const LbmShape> shape);

    // Inlet velocity (lattice units) at each inlet cell, from its (y, z).
    void setInletProfile(const std::function<glm::dvec3(double y, double z)>& profile);
    // Starting velocity everywhere (default: still air). Density starts at 1.
    // Both functions are called straight away, not kept.
    void setInitialVelocity(const std::function<glm::dvec3(double x, double y, double z)>& velocity);

    // Works out the surface links. Call once after the last addShape.
    void finalize();

    // Data for the solvers.
    [[nodiscard]] const std::vector<std::uint8_t>& flags() const { return flags_; }
    // Per cell: -1, or the row in linkQ() / the solver's force list for a
    // fluid cell that touches a solid shape.
    [[nodiscard]] const std::vector<std::int32_t>& boundaryIndex() const { return boundaryIndex_; }
    // 19 numbers per boundary cell. linkQ[b*19 + i] is the fraction of the way
    // from the cell to its neighbour at (cell - c_i) where the surface is, for
    // a neighbour that is solid; -1 otherwise.
    [[nodiscard]] const std::vector<float>& linkQ() const { return linkQ_; }
    [[nodiscard]] std::size_t boundaryCellCount() const { return linkQ_.size() / 19; }
    // 3 numbers per (y, z): inlet velocity at x = 0.
    [[nodiscard]] const std::vector<float>& inletVelocity() const { return inletVelocity_; }
    // Starting distributions, stored as their difference from still air at
    // density 1 (f_i - w_i) for precision. Layout: [i * cells + cell].
    [[nodiscard]] std::vector<float> initialDistributions() const;

private:
    LbmConfig config_;
    std::vector<std::uint8_t> flags_;
    std::vector<std::int32_t> boundaryIndex_;
    std::vector<float> linkQ_;
    std::vector<float> inletVelocity_;
    std::vector<std::shared_ptr<const LbmShape>> shapes_;
    std::vector<float> initialVelocity_;  // 3 per cell, empty = still air
    bool finalized_ = false;
};

// Equilibrium distribution, stored as f_eq - w (see initialDistributions).
// rho1 = density - 1.
inline float equilibriumShifted(int i, float rho1, float ux, float uy, float uz) {
    const float cu = static_cast<float>(kCx[i]) * ux + static_cast<float>(kCy[i]) * uy + static_cast<float>(kCz[i]) * uz;
    const float uu = ux * ux + uy * uy + uz * uz;
    return kW[i] * rho1 + kW[i] * (1.0f + rho1) * (3.0f * cu + 4.5f * cu * cu - 1.5f * uu);
}

}  // namespace aw::lbm
