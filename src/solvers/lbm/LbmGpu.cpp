#include "solvers/lbm/LbmGpu.h"

#include <algorithm>
#include <vector>

namespace aw::lbm {
namespace {

constexpr GLuint kLocalSize = 64;  // the same as local_size_x in lbm_step.comp

GLuint makeBuffer(const void* data, std::size_t bytes, std::size_t& total) {
    GLuint b = 0;
    glCreateBuffers(1, &b);
    const std::size_t size = std::max<std::size_t>(bytes, 16);  // an empty one is not allowed
    glNamedBufferData(b, static_cast<GLsizeiptr>(size), nullptr, GL_DYNAMIC_DRAW);
    if (data && bytes) glNamedBufferSubData(b, 0, static_cast<GLsizeiptr>(bytes), data);
    total += size;
    return b;
}

}  // namespace

GpuLimits queryGpuLimits() {
    GpuLimits l;
    GLint64 block = 0;
    glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &block);
    l.maxStorageBlockBytes = block;
    glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 0, &l.maxWorkGroupsX);
    glGetIntegerv(GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS, &l.maxStorageBlocks);
    return l;
}

std::unique_ptr<LbmGpu> LbmGpu::create(const LbmDomain& domain, const std::filesystem::path& shaderDir, std::string& error) {
    const GpuLimits limits = queryGpuLimits();
    const std::size_t cells = domain.cellCount();
    const std::size_t stateBytes = cells * kQ * sizeof(float);
    if (limits.maxStorageBlocks < 7) {
        error = "This GPU driver allows only " + std::to_string(limits.maxStorageBlocks) + " storage buffers in a compute shader (7 needed).";
        return nullptr;
    }
    if (static_cast<long long>(stateBytes) > limits.maxStorageBlockBytes) {
        error = "Tunnel grid needs " + std::to_string(stateBytes >> 20) + " MB in one GPU buffer; this driver allows " +
                std::to_string(limits.maxStorageBlockBytes >> 20) + " MB. Use a smaller grid.";
        return nullptr;
    }

    std::unique_ptr<LbmGpu> g(new LbmGpu());
    if (!g->program_.loadCompute(shaderDir / "lbm" / "lbm_step.comp")) {
        error = "The tunnel's GPU shader (shaders/lbm/lbm_step.comp) didn't build; see the Console.";
        return nullptr;
    }
    g->sliceReady_ = g->slice_.loadCompute(shaderDir / "lbm" / "lbm_slice.comp");
    g->smokeReady_ = g->smoke_.loadCompute(shaderDir / "lbm" / "lbm_smoke.comp");
    g->config_ = domain.config();
    g->cells_ = cells;
    g->boundaryCells_ = domain.boundaryCellCount();

    const std::vector<float> h = domain.initialDistributions();
    g->state_[0] = makeBuffer(h.data(), stateBytes, g->gpuBytes_);
    g->state_[1] = makeBuffer(h.data(), stateBytes, g->gpuBytes_);

    // Four cells share one number.
    const auto& flags = domain.flags();
    std::vector<std::uint32_t> words((cells + 3) / 4, 0u);
    for (std::size_t c = 0; c < cells; ++c) words[c >> 2] |= static_cast<std::uint32_t>(flags[c]) << ((c & 3u) * 8u);
    g->flags_ = makeBuffer(words.data(), words.size() * 4, g->gpuBytes_);

    std::vector<std::int32_t> bidx = domain.boundaryIndex();
    if (bidx.size() != cells) bidx.assign(cells, -1);
    g->boundaryIndex_ = makeBuffer(bidx.data(), bidx.size() * 4, g->gpuBytes_);
    g->linkQ_ = makeBuffer(domain.linkQ().data(), domain.linkQ().size() * 4, g->gpuBytes_);
    g->inlet_ = makeBuffer(domain.inletVelocity().data(), domain.inletVelocity().size() * 4, g->gpuBytes_);
    std::vector<float> zeros(g->boundaryCells_ * 3, 0.0f);
    g->force_ = makeBuffer(zeros.data(), zeros.size() * 4, g->gpuBytes_);

    // One piece of work for each cell, split over rows when there are too many for one.
    const auto groups = static_cast<GLuint>((cells + kLocalSize - 1) / kLocalSize);
    const auto maxX = static_cast<GLuint>(std::max(1, std::min(limits.maxWorkGroupsX, 32768)));
    g->groupsX_ = std::min(groups, maxX);
    g->groupsY_ = (groups + g->groupsX_ - 1) / g->groupsX_;

    const LbmConfig& c = g->config_;
    Shader& p = g->program_;
    p.use();
    p.set("uNx", c.nx);
    p.set("uNy", c.ny);
    p.set("uNz", c.nz);
    p.set("uWallY", c.edgeY == Edge::Wall ? 1 : c.edgeY == Edge::Mirror ? 2 : 0);
    p.set("uWallZ", c.edgeZ == Edge::Wall ? 1 : 0);
    p.set("uRowStride", g->groupsX_ * kLocalSize);
    p.set("uTau", static_cast<float>(c.tau));
    p.set("uMagic", static_cast<float>(c.magic));
    p.set("uSmagorinsky", static_cast<float>(c.smagorinsky));
    p.set("uSpongeCells", c.spongeCells);
    p.set("uSpongeTau", static_cast<float>(c.spongeTau));
    p.set("uInletSpongeCells", c.inletSpongeCells);
    p.set("uAbsorb", static_cast<float>(c.absorb));
    p.set("uRegularize", c.regularize ? 1 : 0);
    p.set("uSpongeVel", glm::vec3(c.spongeVelocity));
    p.set("uInletScale", 1.0f);
    p.set("uForce", glm::vec3(c.bodyForce));
    return g;
}

LbmGpu::~LbmGpu() {
    const GLuint buffers[] = {state_[0], state_[1], flags_, boundaryIndex_, linkQ_, inlet_, force_};
    glDeleteBuffers(7, buffers);
    if (particles_) glDeleteBuffers(1, &particles_);
    if (velFence_) glDeleteSync(velFence_);
    if (velBuffer_) glDeleteBuffers(1, &velBuffer_);
}

void LbmGpu::setInletScale(double scale) {
    program_.use();
    program_.set("uInletScale", static_cast<float>(scale));
}

// Moves the air on. There are two copies of it: each step reads one, writes the other, and then
// they swap.
void LbmGpu::step(int count) {
    program_.use();
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, flags_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, boundaryIndex_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, linkQ_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, inlet_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, force_);
    for (int s = 0; s < count; ++s) {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, state_[current_]);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, state_[1 - current_]);
        glDispatchCompute(groupsX_, groupsY_, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        current_ = 1 - current_;
        ++steps_;
    }
}

// Adds up the push of the air on every cell next to the shape.
glm::dvec3 LbmGpu::surfaceForce() {
    if (boundaryCells_ == 0) return glm::dvec3(0.0);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    std::vector<float> f(boundaryCells_ * 3);
    glGetNamedBufferSubData(force_, 0, static_cast<GLsizeiptr>(f.size() * 4), f.data());
    glm::dvec3 sum(0.0);
    for (std::size_t k = 0; k + 2 < f.size(); k += 3) sum += glm::dvec3(f[k], f[k + 1], f[k + 2]);
    return sum;
}

CellState LbmGpu::cell(int x, int y, int z) {
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    const std::size_t c = static_cast<std::size_t>(x) + static_cast<std::size_t>(config_.nx) * (static_cast<std::size_t>(y) + static_cast<std::size_t>(config_.ny) * z);
    double rho1 = 0.0;
    glm::dvec3 j(0.0);
    for (int i = 0; i < kQ; ++i) {
        float h = 0.0f;
        glGetNamedBufferSubData(state_[current_], static_cast<GLintptr>((static_cast<std::size_t>(i) * cells_ + c) * 4), 4, &h);
        rho1 += h;
        j += glm::dvec3(kCx[i], kCy[i], kCz[i]) * static_cast<double>(h);
    }
    CellState s;
    s.density = 1.0 + rho1;
    s.velocity = (j - 0.5 * config_.bodyForce) / s.density;  // the same as in LbmCpu::cell
    return s;
}

bool LbmGpu::drawSlice(GLuint texture, int axis, int index, int mode, float scale, bool fillSolid) {
    if (!sliceReady_) return false;
    slice_.use();
    slice_.set("uNx", config_.nx);
    slice_.set("uNy", config_.ny);
    slice_.set("uNz", config_.nz);
    slice_.set("uAxis", axis == 1 ? 1 : 2);
    slice_.set("uSlice", std::clamp(index, 0, (axis == 1 ? config_.ny : config_.nz) - 1));
    slice_.set("uMode", mode);
    slice_.set("uScale", scale);
    slice_.set("uFillSolid", fillSolid ? 1 : 0);
    // The speeds for the app's flow lines, only if it asked and has collected the last ones.
    const bool writeVel = keepVelocity_ && velFence_ == nullptr;
    slice_.set("uWriteVelocity", writeVel ? 1 : 0);
    if (!velBuffer_) {
        glCreateBuffers(1, &velBuffer_);
        glNamedBufferStorage(velBuffer_, static_cast<GLsizeiptr>(config_.nx) * std::max(config_.ny, config_.nz) * 8, nullptr, 0);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, velBuffer_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, state_[current_]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, flags_);
    glBindImageTexture(0, texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    const int rows = axis == 1 ? config_.nz : config_.ny;
    glDispatchCompute(static_cast<GLuint>((config_.nx + 15) / 16), static_cast<GLuint>((rows + 15) / 16), 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
    if (writeVel) {
        velBytesUsed_ = static_cast<std::size_t>(config_.nx) * static_cast<std::size_t>(rows) * 8;
        velFence_ = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    return true;
}

bool LbmGpu::drawSmoke(GLuint texture, int axis, int index, float steps, bool reset, float inflowSpeed) {
    if (!smokeReady_) return false;
    if (!particles_) {
        smokeLines_ = 14;
        particleCount_ = smokeLines_ * std::max(128, config_.nx);
        glCreateBuffers(1, &particles_);
        glNamedBufferStorage(particles_, static_cast<GLsizeiptr>(particleCount_) * 16, nullptr, GL_DYNAMIC_STORAGE_BIT);
        reset = true;
    }
    smoke_.use();
    smoke_.set("uNx", config_.nx);
    smoke_.set("uNy", config_.ny);
    smoke_.set("uNz", config_.nz);
    smoke_.set("uAxis", axis == 1 ? 1 : 2);
    smoke_.set("uSlice", std::clamp(index, 0, (axis == 1 ? config_.ny : config_.nz) - 1));
    smoke_.set("uCount", particleCount_);
    smoke_.set("uLines", smokeLines_);
    smoke_.set("uSteps", steps);
    smoke_.set("uReset", reset ? 1 : 0);
    smoke_.set("uRelease", static_cast<float>(config_.nx) / std::max(inflowSpeed, 1e-4f));
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, state_[current_]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, flags_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, particles_);
    glBindImageTexture(0, texture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA8);
    glDispatchCompute(static_cast<GLuint>((particleCount_ + 63) / 64), 1, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    return true;
}

bool LbmGpu::fetchSliceVelocity(std::vector<glm::vec2>& out) {
    if (!velFence_) return false;
    const GLenum state = glClientWaitSync(velFence_, 0, 0);
    if (state != GL_ALREADY_SIGNALED && state != GL_CONDITION_SATISFIED) return false;
    glDeleteSync(velFence_);
    velFence_ = nullptr;
    out.resize(velBytesUsed_ / 8);
    glGetNamedBufferSubData(velBuffer_, 0, static_cast<GLsizeiptr>(velBytesUsed_), out.data());
    return true;
}

void LbmGpu::readDistributions(std::vector<float>& out) {
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    out.resize(cells_ * kQ);
    glGetNamedBufferSubData(state_[current_], 0, static_cast<GLsizeiptr>(out.size() * 4), out.data());
}

}  // namespace aw::lbm
