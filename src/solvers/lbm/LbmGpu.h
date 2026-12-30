#pragma once
// Live air on the graphics card. It does the same as LbmCpu, but far faster. The step itself is in
// shaders/lbm/lbm_step.comp. Needs OpenGL 4.3 or newer.

#include <vector>
#include <glm/vec2.hpp>
#include <filesystem>
#include <memory>
#include <string>

#include <glad/gl.h>

#include "render/Shader.h"
#include "solvers/lbm/LbmDomain.h"
#include "solvers/lbm/LbmSolver.h"

namespace aw::lbm {

struct GpuLimits {
    long long maxStorageBlockBytes = 0;
    int maxWorkGroupsX = 0;
    int maxStorageBlocks = 0;
};
GpuLimits queryGpuLimits();

class LbmGpu final : public LbmSolver {
public:
    // Gives back nothing and fills `error` if the graphics card can't do this.
    static std::unique_ptr<LbmGpu> create(const LbmDomain& domain, const std::filesystem::path& shaderDir, std::string& error);
    ~LbmGpu() override;
    LbmGpu(const LbmGpu&) = delete;
    LbmGpu& operator=(const LbmGpu&) = delete;

    void step(int count) override;
    std::uint64_t steps() const override { return steps_; }
    void setInletScale(double scale) override;
    glm::dvec3 surfaceForce() override;
    CellState cell(int x, int y, int z) override;
    void readDistributions(std::vector<float>& out) override;
    std::string name() const override { return "GPU"; }

    // Waits for the graphics card to finish, for timing.
    void finish() const { glFinish(); }
    [[nodiscard]] std::size_t gpuBytes() const { return gpuBytes_; }

    // Draws one slice into `texture`. axis 2 = seen from above, axis 1 = seen from the side;
    // `index` is which slice.
    // mode 0 = speed, 1 = spin. `scale` = 1 / the value drawn in full colour.
    // fillSolid: solid cells take the colour of the air beside them.
    // False if it can't be drawn.
    bool drawSlice(GLuint texture, int axis, int index, int mode, float scale, bool fillSolid = false);
    // Draws smoke on the same slice, after moving it on by `steps`. reset = start again, for when
    // the slice has moved.
    // `inflowSpeed` spreads the smoke evenly over the tunnel.
    bool drawSmoke(GLuint texture, int axis, int index, float steps, bool reset, float inflowSpeed);
    // Asks drawSlice to save the speeds of the air too. fetchSliceVelocity() hands them over when
    // they are ready, and never waits. 1e30 = solid.
    void keepSliceVelocity(bool on) { keepVelocity_ = on; }
    bool fetchSliceVelocity(std::vector<glm::vec2>& out);

private:
    LbmGpu() = default;

    LbmConfig config_;
    std::size_t cells_ = 0;
    std::size_t boundaryCells_ = 0;
    Shader program_;
    Shader slice_;
    bool sliceReady_ = false;
    Shader smoke_;
    bool smokeReady_ = false;
    GLuint particles_ = 0;
    bool keepVelocity_ = false;
    GLuint velBuffer_ = 0;
    std::size_t velBytesUsed_ = 0;
    GLsync velFence_ = nullptr;
    int particleCount_ = 0, smokeLines_ = 0;
    GLuint state_[2] = {0, 0};
    GLuint flags_ = 0, boundaryIndex_ = 0, linkQ_ = 0, inlet_ = 0, force_ = 0;
    int current_ = 0;
    GLuint groupsX_ = 1, groupsY_ = 1;
    std::uint64_t steps_ = 0;
    std::size_t gpuBytes_ = 0;
};

}  // namespace aw::lbm
