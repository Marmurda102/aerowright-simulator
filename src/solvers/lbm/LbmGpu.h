#pragma once
// Particle wind tunnel on the GPU (OpenGL 4.6 compute shader). Same method
// and same arithmetic as LbmCpu; shaders/lbm/lbm_step.comp holds the step.
// Needs a current OpenGL 4.3+ context on the calling thread.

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
    // Returns nullptr and fills `error` if the GPU can't hold this tunnel or
    // the shader doesn't build.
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

    // Waits until the GPU has finished all queued steps (for timing).
    void finish() const { glFinish(); }
    [[nodiscard]] std::size_t gpuBytes() const { return gpuBytes_; }

    // Colours one slice into `texture` (RGBA8, at least nx wide): axis 2 =
    // the slice z = index (nx by ny), axis 1 = the slice y = index (nx by nz).
    // mode 0 speed, 1 swirl (red counterclockwise on screen). `scale` = 1 /
    // the value drawn at full colour. False if the slice shader is missing.
    // fillSolid: solid cells take the colour of the air beside them (for a smooth outline drawn on top).
    bool drawSlice(GLuint texture, int axis, int index, int mode, float scale, bool fillSolid = false);
    // Smoke on the same slice: moves the tracer particles by `steps` time
    // steps of air motion and draws them into `texture`. reset = scatter them
    // along their release lines again (after the slice moves).
    // `inflowSpeed` (lattice units) spreads each line's releases over one trip through the tunnel.
    bool drawSmoke(GLuint texture, int axis, int index, float steps, bool reset, float inflowSpeed);
    // Asks drawSlice to also keep the slice's in-plane air velocity;
    // fetchSliceVelocity() hands it over once the GPU is done (never waits):
    // (along x, up) per picture cell, [x + up * nx], solids = 1e30.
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
