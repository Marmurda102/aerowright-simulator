#pragma once
// Live air, worked out on the processor. It is slow but runs on any computer, and it is used to
// check the graphics card's version: both do exactly the same sums.
//
// How it works: the space is cut into small cells. In every step, the air in a cell mixes, and
// then moves on to the cells around it. Repeated many times, this flows like real air. (lattice
// Boltzmann method)
//
// The published methods it uses:
// - 19 directions for each cell (D3Q19)
// - mixing: TRT with the number 3/16 (Ginzburg 2008)
// - turbulence, if switched on: Smagorinsky (Hou and others 1996)
// - pushing the air: Guo, Zheng and Shi (2002)
// - walls between two cells: Bouzidi, Firdaouss and Lallemand (2001)
// - the way in and the way out: Guo, Zheng and Shi (2002)
// - the force on a shape: momentum exchange (Ladd 1994; Wen and others 2014)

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
    std::vector<float> a_, b_;     // the air now, and after the next step
    std::vector<float> force_;     // 3 for each cell at a surface, from the last step
    float inletScale_ = 1.0f;
    std::uint64_t steps_ = 0;
};

}  // namespace aw::lbm
