#pragma once
// What every live air solver can do, so the app and the checks can use either the processor or the
// graphics card in the same way.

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

    // Turns the wind up or down (1 = normal), to start a run gently.
    virtual void setInletScale(double scale) = 0;

    // The force of the air on all solid shapes in the last step.
    [[nodiscard]] virtual glm::dvec3 surfaceForce() = 0;

    [[nodiscard]] virtual CellState cell(int x, int y, int z) = 0;

    // The air in every cell, saved as its difference from still air.
    virtual void readDistributions(std::vector<float>& out) = 0;

    [[nodiscard]] virtual std::string name() const = 0;
};

}  // namespace aw::lbm
