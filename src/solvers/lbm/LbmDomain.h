#pragma once
// Everything live air needs before it starts: the size of the grid, what happens at its edges,
// which cells are solid, and exactly where the surface runs between two cells. The processor and
// the graphics card use the same one.
//
// On the grid, cells are 1 apart and a step takes a time of 1. The tunnel's walls are half a cell
// outside the last row.

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include <glm/vec3.hpp>

#include "solvers/lbm/D3Q19.h"

namespace aw::lbm {

enum class EdgeX { Periodic, InletOutlet };  // the two ends are joined, or air comes in at one end and leaves at the other
// The sides are joined, a wall, or a mirror. With a mirror, half a plane is enough.
enum class Edge { Periodic, Wall, Mirror };

enum CellType : std::uint8_t {
    kFluid = 0,
    kSolid = 1,
    kInlet = 2,   // the first column: the speed is set
    kOutlet = 3,  // the last column: the pressure is set
};

struct LbmConfig {
    int nx = 64, ny = 32, nz = 1;
    EdgeX edgeX = EdgeX::Periodic;
    Edge edgeY = Edge::Wall;
    Edge edgeZ = Edge::Periodic;
    double tau = 0.8;            // how slowly the air settles, which sets how sticky it is: viscosity = (tau - 1/2) / 3
    double magic = 3.0 / 16.0;   // 3/16 puts flat walls exactly halfway between two cells
    double smagorinsky = 0.0;    // how strong the turbulence is (0 = off)
    // Clean out noise before the air mixes. In thin air (tau near 1/2) it would build up until the
    // run breaks down. (regularized collision, Latt and Chopard 2006)
    bool regularize = false;
    glm::dvec3 bodyForce{0.0};   // a steady push on all the air, used in tests
    // A calm zone before the way out: over the last `spongeCells` columns the air gets thicker, up
    // to `spongeTau`. Swirls fade there, instead of coming back in and breaking the run.
    int spongeCells = 0;
    double spongeTau = 1.0;
    // The same at the way in. The air is even there, so it isn't changed. This only keeps noise
    // from growing.
    int inletSpongeCells = 0;
    // Soaks up sound waves in both calm zones, so the tunnel doesn't ring like a bell. In every
    // step, the air is pulled this much towards calm air moving at `spongeVelocity`.
    double absorb = 0.0;
    glm::dvec3 spongeVelocity{0.0};
};

// A solid shape on the grid.
class LbmShape {
public:
    virtual ~LbmShape() = default;
    [[nodiscard]] virtual bool inside(const glm::dvec3& p) const = 0;
    // How far along the line from a to b it first meets the shape (0 to 1), or below 0 if it
    // misses. `a` is outside.
    [[nodiscard]] virtual double entry(const glm::dvec3& a, const glm::dvec3& b) const = 0;
};

// A round cylinder that never ends, along z.
class CylinderZ final : public LbmShape {
public:
    CylinderZ(double cx, double cy, double radius) : cx_(cx), cy_(cy), r_(radius) {}
    bool inside(const glm::dvec3& p) const override;
    double entry(const glm::dvec3& a, const glm::dvec3& b) const override;

private:
    double cx_, cy_, r_;
};

// Everything on one side of a flat surface.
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

    // Makes every cell inside the shape solid. finalize() then works out where the surface runs.
    void addShape(std::shared_ptr<const LbmShape> shape);

    // The speed of the air coming in, for each cell at the way in.
    void setInletProfile(const std::function<glm::dvec3(double y, double z)>& profile);
    // The speed of the air at the start (default: still).
    void setInitialVelocity(const std::function<glm::dvec3(double x, double y, double z)>& velocity);

    // Works out where the surfaces run. Call it once, after the last shape.
    void finalize();

    // For the solvers.
    [[nodiscard]] const std::vector<std::uint8_t>& flags() const { return flags_; }
    // For each cell: its row in linkQ(), or -1 if it doesn't touch a shape.
    [[nodiscard]] const std::vector<std::int32_t>& boundaryIndex() const { return boundaryIndex_; }
    // 19 for each cell at a surface: how far away the surface is in each direction (0 to 1), or -1
    // if there is none.
    [[nodiscard]] const std::vector<float>& linkQ() const { return linkQ_; }
    [[nodiscard]] std::size_t boundaryCellCount() const { return linkQ_.size() / 19; }
    // 3 for each cell at the way in: the speed there.
    [[nodiscard]] const std::vector<float>& inletVelocity() const { return inletVelocity_; }
    // The air at the start, saved as its difference from still air because that is more exact.
    [[nodiscard]] std::vector<float> initialDistributions() const;

private:
    LbmConfig config_;
    std::vector<std::uint8_t> flags_;
    std::vector<std::int32_t> boundaryIndex_;
    std::vector<float> linkQ_;
    std::vector<float> inletVelocity_;
    std::vector<std::shared_ptr<const LbmShape>> shapes_;
    std::vector<float> initialVelocity_;  // 3 for each cell, empty = still air
    bool finalized_ = false;
};

// What the air settles towards at this density and speed, saved as its difference from still air.
inline float equilibriumShifted(int i, float rho1, float ux, float uy, float uz) {
    const float cu = static_cast<float>(kCx[i]) * ux + static_cast<float>(kCy[i]) * uy + static_cast<float>(kCz[i]) * uz;
    const float uu = ux * ux + uy * uy + uz * uz;
    return kW[i] * rho1 + kW[i] * (1.0f + rho1) * (3.0f * cu + 4.5f * cu * cu - 1.5f * uu);
}

}  // namespace aw::lbm
