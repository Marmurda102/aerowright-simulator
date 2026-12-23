#pragma once
// Particle wind tunnel on the CPU. Slow, but runs anywhere (GitHub's build
// machines have no GPU), and it is the reference the GPU solver is checked
// against: both do exactly the same arithmetic in 32-bit floats.
//
// Method:
// - D3Q19 lattice Boltzmann, "pull" streaming with two copies of the grid.
// - TRT collision (two relaxation times; Ginzburg 2008) with the "magic"
//   number 3/16, optional Smagorinsky turbulence model (Hou et al. 1996).
// - Body force by Guo, Zheng & Shi (2002), split over the TRT parts.
// - Sub-cell walls: linear interpolated bounce-back (Bouzidi, Firdaouss &
//   Lallemand 2001). Domain walls: halfway bounce-back.
// - Inlet (set velocity) and outlet (set pressure): non-equilibrium
//   extrapolation (Guo, Zheng & Shi 2002).
// - Surface force: momentum exchange (Ladd 1994; Wen et al. 2014 form).

#include <vector>

#include "solvers/lbm/LbmDomain.h"
#include "solvers/lbm/LbmSolver.h"

namespace aw::lbm {

class LbmCpu final : public LbmSolver {
public:
    explicit LbmCpu(const LbmDomain& domain);

    void step(int count) override;
    std::uint64_t steps() const override { return steps_; }
    void setInletScale(double scale) override { inletScale_ = static_cast<float>(scale); }
    glm::dvec3 surfaceForce() override;
    CellState cell(int x, int y, int z) override;
    void readDistributions(std::vector<float>& out) override { out = a_; }
    std::string name() const override { return "CPU"; }

private:
    void updateCell(int x, int y, int z);

    LbmConfig config_;
    std::size_t cells_ = 0;
    std::vector<std::uint8_t> flags_;
    std::vector<std::int32_t> boundaryIndex_;
    std::vector<float> linkQ_;
    std::vector<float> inletVelocity_;
    std::vector<float> a_, b_;     // current state and next state, f_i - w_i
    std::vector<float> force_;     // 3 per boundary cell, last step
    float inletScale_ = 1.0f;
    std::uint64_t steps_ = 0;
};

}  // namespace aw::lbm
