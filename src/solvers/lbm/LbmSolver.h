#pragma once
// What every particle wind tunnel solver offers, so the validation runs and
// the app can drive the CPU and the GPU solver the same way. Lattice units.

#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

namespace aw::lbm {

struct CellState {
    double density = 1.0;
    glm::dvec3 velocity{0.0};
};

class LbmSolver {
public:
    virtual ~LbmSolver() = default;

    virtual void step(int count) = 0;
    [[nodiscard]] virtual std::uint64_t steps() const = 0;

    // Multiplies the inlet profile (to start a tunnel smoothly). Default 1.
    virtual void setInletScale(double scale) = 0;

    // Total force the air put on all solid shapes during the last step,
    // measured from the momentum the particles hand to the surface.
    [[nodiscard]] virtual glm::dvec3 surfaceForce() = 0;

    [[nodiscard]] virtual CellState cell(int x, int y, int z) = 0;

    // All distributions, as f_i - w_i, layout [i * cells + cell].
    virtual void readDistributions(std::vector<float>& out) = 0;

    [[nodiscard]] virtual std::string name() const = 0;
};

}  // namespace aw::lbm
