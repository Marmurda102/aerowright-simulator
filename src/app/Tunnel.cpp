#include <glm/geometric.hpp>
#include <glm/common.hpp>
#include "app/Tunnel.h"

#include <array>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <cmath>

#include <GLFW/glfw3.h>

#include <numbers>

#include "app/ProjectFile.h"

namespace aw {

std::string designKey(const Project& project) {
    Project p = project;
    p.name.clear();
    p.tunnel = TunnelSettings{};
    return projectToJson(p);
}

double roughWingLift(const Project& project, const WingGeometry& geometry) {
    const double pi = std::numbers::pi;
    const double m = project.main().airfoil.maxCamber, pc = project.main().airfoil.maxCamberPosition;
    // Zero-lift angle: alpha0 = -(1/pi) * integral of dz/dx (cos(theta) - 1) over theta in (0, pi).
    double alpha0 = 0.0;
    if (m > 0.0 && pc > 0.0 && pc < 1.0) {
        const int n = 2000;
        for (int k = 0; k < n; ++k) {
            const double th = pi * (k + 0.5) / n;
            const double x = 0.5 * (1.0 - std::cos(th));
            const double slope = x < pc ? 2.0 * m / (pc * pc) * (pc - x) : 2.0 * m / ((1.0 - pc) * (1.0 - pc)) * (pc - x);
            alpha0 -= slope * (std::cos(th) - 1.0) * (pi / n) / pi;
        }
    }
    const double ar = std::max(geometry.aspectRatio, 0.1);
    const double lambda = geometry.taperRatio;
    const double twistMean = project.main().wing.twist * (1.0 + 2.0 * lambda) / (3.0 * (1.0 + lambda));
    const double alpha = (project.conditions.angleOfAttack + project.main().wing.incidence + twistMean) * pi / 180.0;
    return 2.0 * pi * ar / (ar + 2.0) * (alpha - alpha0);
}

std::unique_ptr<TunnelSession> TunnelSession::startCylinder(lbm::CylinderCase which, int cellsPerDiameter,
                                                            const std::filesystem::path& shaderDir, std::string& error) {
    lbm::CylinderSetup setup;
    setup.which = which;
    setup.cellsPerDiameter = cellsPerDiameter;
    std::unique_ptr<TunnelSession> s(new TunnelSession());
    s->cylinder_ = std::make_unique<lbm::CylinderRun>(lbm::buildCylinderRun(setup));
    if (!s->startGpu(shaderDir, error)) return nullptr;
    return s;
}

std::unique_ptr<TunnelSession> TunnelSession::startShape(const Mesh& mesh, const lbm::ShapeTunnelSetup& setup,
                                                         const std::filesystem::path& shaderDir, std::string& error) {
    if (mesh.indices.empty()) {
        error = "there is no shape to test";
        return nullptr;
    }
    std::unique_ptr<TunnelSession> s(new TunnelSession());
    s->shape_ = std::make_unique<lbm::ShapeTunnelRun>(lbm::buildShapeTunnel(mesh, setup));
    if (!s->startGpu(shaderDir, error)) return nullptr;
    return s;
}

bool TunnelSession::startGpu(const std::filesystem::path& shaderDir, std::string& error) {
    const auto& d = domain();
    solver_ = lbm::LbmGpu::create(d, shaderDir, error);
    if (!solver_) return false;
    texW_ = d.nx();
    texH_ = std::max(d.ny(), d.nz());
    glCreateTextures(GL_TEXTURE_2D, 1, &texture_);
    glTextureStorage2D(texture_, 1, GL_RGBA8, texW_, texH_);
    glTextureParameteri(texture_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(texture_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(texture_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(texture_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    picW_ = texW_;
    picH_ = d.ny();
    // About 3 million cell updates a frame: ~10 ms on the Arc 140V.
    stepsPerFrame_ = std::clamp(static_cast<int>(3.0e6 / static_cast<double>(d.cellCount())), 1, 400);
    rateClock_ = glfwGetTime();
    return true;
}

TunnelSession::~TunnelSession() {
    if (texture_) glDeleteTextures(1, &texture_);
}

double TunnelSession::startProgress() const {
    if (!shape_ || shape_->rampSteps <= 0.0) return 1.0;
    return std::min(1.0, static_cast<double>(solver_->steps()) / shape_->rampSteps);
}

double TunnelSession::startEndTime() const { return shape_ ? shape_->rampSteps * timeStep() : 0.0; }

double TunnelSession::chordsTravelled() const {
    if (!shape_) return 0.0;
    const double chordCells = std::max(shape_->shapeHi.x - shape_->shapeLo.x, 1.0);
    return static_cast<double>(solver_->steps()) * shape_->latticeSpeed / chordCells;
}

void TunnelSession::advance() {
    if (!running || blewUp_) return;
    if (shape_) solver_->setInletScale(shape_->inletScale(solver_->steps()));
    solver_->step(stepsPerFrame_);
    const glm::dvec3 f = solver_->surfaceForce();
    if (!std::isfinite(f.x) || !std::isfinite(f.z)) {
        blewUp_ = true;
        running = false;
        return;
    }
    const double t = simulatedTime();
    if (shape_) {
        const double lift = f.z * shape_->forceScale();
        const double drag = f.x * shape_->forceScale();
        const double q = 0.5 * shape_->density * shape_->airspeed * shape_->airspeed;
        const double S = std::max(shape_->referenceArea, 1e-12);
        cl_ = lift / (q * S);
        cd_ = drag / (q * S);
        // Average over about 2 chord lengths of travel, so the readout is steady.
        const double chordCells = std::max(shape_->shapeHi.x - shape_->shapeLo.x, 1.0);
        const double window = 2.0 * chordCells / shape_->latticeSpeed;  // steps
        const double k = std::min(1.0, static_cast<double>(stepsPerFrame_) / window);
        liftAvg_ += (t_.empty() ? 1.0 : k) * (lift - liftAvg_);
        dragAvg_ += (t_.empty() ? 1.0 : k) * (drag - dragAvg_);
        clAvg_ = liftAvg_ / (q * S);
        cdAvg_ = dragAvg_ / (q * S);
    } else {
        const auto& run = *cylinder_;
        const double u = run.meanSpeedLu;
        const double coef = 2.0 / (u * u * run.diameterLu * run.spanLu);
        cd_ = coef * f.x;
        cl_ = coef * f.y;
        lift_.add(t, cl_);
        // Drag peak over the last 3 lift periods.
        const auto& ps = lift_.periods();
        if (ps.size() >= 3) {
            const double from = (ps.end() - 3)->start;
            double best = 0.0;
            for (std::size_t i = t_.size(); i-- > 0 && t_[i] >= from;) best = std::max(best, cdHist_[i]);
            cdMax_ = std::max(best, cd_);
        }
    }
    t_.push_back(t);
    cdHist_.push_back(cd_);
    clHist_.push_back(cl_);
    const double now = glfwGetTime();
    if (now - rateClock_ >= 0.5) {
        stepsPerSecond_ = static_cast<double>(solver_->steps() - rateSteps_) / (now - rateClock_);
        rateSteps_ = solver_->steps();
        rateClock_ = now;
    }
}

void TunnelSession::updatePicture(int mode, int view, double slice, bool smoke, bool lines) {
    const auto& d = domain();
    int axis = 2, index = 0;
    float scale = 1.0f;
    if (!shape_) {
        const auto& run = *cylinder_;
        const double peak = 1.5 * run.meanSpeedLu * (run.spanLu > 1.0 ? 1.5 : 1.0);  // inflow peak, lattice units
        scale = mode == 0 ? static_cast<float>(1.0 / (1.6 * peak)) : static_cast<float>(run.diameterLu / (5.0 * peak));
        index = static_cast<int>(std::lround(run.zMid));
    } else {
        const auto& run = *shape_;
        const double u = run.latticeSpeed;
        const double chordCells = std::max(run.shapeHi.x - run.shapeLo.x, 1.0);
        scale = mode == 0 ? static_cast<float>(1.0 / (1.6 * u)) : static_cast<float>(chordCells / (6.0 * u));
        if (view == 0) {
            // Across the span: root is world y = 0, tip is the shape's +y edge.
            const double root = -run.origin.y / run.dx;
            const double y = root + std::clamp(slice, 0.0, 1.0) * (run.shapeHi.y - root);
            axis = 1;
            index = static_cast<int>(std::lround(std::clamp(y, 0.0, d.ny() - 1.0)));
        } else {
            index = static_cast<int>(std::lround(0.5 * (run.shapeLo.z + run.shapeHi.z)));
        }
    }
    picH_ = axis == 1 ? d.nz() : d.ny();
    axis_ = axis;
    if (shape_ && (axis != outlineAxis_ || index != outlineIndex_)) buildOutline(axis, index);
    // Swirl at full colour, the same for the picture and the lines.
    if (!shape_) {
        const auto& run = *cylinder_;
        const double peak = 1.5 * run.meanSpeedLu * (run.spanLu > 1.0 ? 1.5 : 1.0);
        swirlScale_ = static_cast<float>(run.diameterLu / (5.0 * peak));
    } else {
        swirlScale_ = static_cast<float>(std::max(shape_->shapeHi.x - shape_->shapeLo.x, 1.0) / (6.0 * shape_->latticeSpeed));
    }
    // While the wind is still coming up the air is nearly still, and lines
    // (which follow direction only) would trace leftover pressure ripples.
    lines = lines && startProgress() >= kLinesFrom;
    solver_->keepSliceVelocity(lines);
    if (!lines) {
        lines_.clear();
    } else if (solver_->fetchSliceVelocity(sliceVel_)) {
        traceLines(axis == 1 ? d.nz() : d.ny());
    }
    solver_->drawSlice(texture_, axis, index, mode, scale, shape_ != nullptr);
    if (smoke) {
        const bool moved = axis != lastAxis_ || index != lastIndex_;
        const auto steps = static_cast<float>(moved ? 0 : solver_->steps() - smokeSteps_);
        const double inflow = shape_ ? shape_->latticeSpeed * shape_->inletScale(solver_->steps()) : cylinder_->meanSpeedLu;
        solver_->drawSmoke(texture_, axis, index, steps, moved, static_cast<float>(std::max(inflow, 0.2 * (shape_ ? shape_->latticeSpeed : 1.0))));
        lastAxis_ = axis;
        lastIndex_ = index;
        smokeSteps_ = solver_->steps();
    } else {
        lastAxis_ = -1;  // start fresh when smoke is turned back on
    }
}

double TunnelSession::strouhal() const {
    if (!cylinder_) return 0.0;
    const auto& ps = lift_.periods();
    if (ps.size() < 5) return 0.0;
    double len = 0.0;
    for (auto it = ps.end() - 3; it != ps.end(); ++it) len += it->length;
    return 0.1 / (len / 3.0 * cylinder_->meanSpeedPhys);
}

double TunnelSession::clMax() const {
    const auto& ps = lift_.periods();
    if (ps.size() < 5) return 0.0;
    double m = 0.0;
    for (auto it = ps.end() - 3; it != ps.end(); ++it) m += it->max;
    return m / 3.0;
}

TunnelSession::Crop TunnelSession::pictureCrop() const {
    const auto& d = domain();
    if (!shape_) return {0.0f, static_cast<float>(picW_), 0.0f, static_cast<float>(picH_)};
    const auto& run = *shape_;
    const double chord = std::max(run.shapeHi.x - run.shapeLo.x, 4.0);
    const double x0 = std::max(0.0, run.shapeLo.x - 0.5 * chord);
    const double x1 = std::min(static_cast<double>(d.nx()), run.shapeHi.x + 1.5 * chord);
    double v0, v1;
    if (axis_ == 1) {  // side view: up is z, centred on the shape
        const double height = std::min(0.45 * (x1 - x0), static_cast<double>(d.nz()));
        v0 = std::clamp(0.5 * (run.shapeLo.z + run.shapeHi.z) - 0.5 * height, 0.0, d.nz() - height);
        v1 = v0 + height;
    } else {  // top view: up is y, from the root (or the shape's edge) past the tip
        v0 = run.halfModel ? 0.0 : std::max(0.0, run.shapeLo.y - 0.4 * chord);
        v1 = std::min(static_cast<double>(d.ny()), run.shapeHi.y + 0.4 * chord);
    }
    return {static_cast<float>(x0), static_cast<float>(x1), static_cast<float>(v0), static_cast<float>(v1)};
}

void TunnelSession::buildOutline(int axis, int index) {
    // Cut every triangle with the slice plane (y = index or z = index). Each
    // crossing point belongs to a mesh edge, so neighbouring triangles share
    // it exactly and the pieces chain into closed loops.
    outlineAxis_ = axis;
    outlineIndex_ = index;
    outline_.clear();
    const auto& run = *shape_;
    const auto& v = run.latticeVertices;
    const auto& tri = run.indices;
    const double c = index;
    // Weld points that sit in the same place (the wing's upper and lower
    // surfaces meet at the trailing edge without sharing points), so the
    // pieces join into whole loops.
    std::vector<std::uint32_t> same(v.size());
    {
        std::map<std::array<long long, 3>, std::uint32_t> first;
        for (std::uint32_t k = 0; k < v.size(); ++k) {
            const std::array<long long, 3> at{std::llround(v[k].x * 1e5), std::llround(v[k].y * 1e5), std::llround(v[k].z * 1e5)};
            same[k] = first.emplace(at, k).first->second;
        }
    }
    const auto coord = [&](std::uint32_t k) { return axis == 1 ? v[k].y - c : v[k].z - c; };
    const auto key = [](std::uint32_t a, std::uint32_t b) { return a < b ? (static_cast<std::uint64_t>(a) << 32) | b : (static_cast<std::uint64_t>(b) << 32) | a; };
    std::unordered_map<std::uint64_t, glm::vec2> point;
    std::unordered_map<std::uint64_t, std::vector<std::uint64_t>> links;  // edge -> edges it joins
    for (std::size_t t = 0; t + 2 < tri.size(); t += 3) {
        std::uint64_t hit[2];
        int n = 0;
        for (int e = 0; e < 3; ++e) {
            const std::uint32_t a = same[tri[t + e]], b = same[tri[t + (e + 1) % 3]];
            if (a == b) continue;
            if ((coord(a) < 0.0) == (coord(b) < 0.0)) continue;
            const std::uint32_t lo = std::min(a, b), hi = std::max(a, b);
            const double s = coord(lo) / (coord(lo) - coord(hi));
            const glm::dvec3 p = v[lo] + s * (v[hi] - v[lo]);
            if (n < 2) {
                hit[n++] = key(a, b);
                point[key(a, b)] = glm::vec2(static_cast<float>(p.x), static_cast<float>(axis == 1 ? p.z : p.y));
            }
        }
        if (n == 2) {
            links[hit[0]].push_back(hit[1]);
            links[hit[1]].push_back(hit[0]);
        }
    }
    std::unordered_map<std::uint64_t, bool> used;
    for (const auto& [start, unusedLinks] : links) {
        if (used[start]) continue;
        std::vector<glm::vec2> loop;
        std::uint64_t at = start, prev = start;
        while (!used[at]) {
            used[at] = true;
            loop.push_back(point[at]);
            std::uint64_t next = at;
            for (const std::uint64_t k : links[at])
                if (k != prev && !used[k]) {
                    next = k;
                    break;
                }
            if (next == at) break;
            prev = at;
            at = next;
        }
        if (loop.size() >= 3) outline_.push_back(std::move(loop));
    }
}

void TunnelSession::traceLines(int rows) {
    // Flow lines from the slice velocity: each follows the air's direction
    // from a seed on the left of the shown area, in half-cell midpoint steps,
    // until it hits a solid or leaves the shown area.
    const int nx = texW_;
    if (rows <= 0 || sliceVel_.size() < static_cast<std::size_t>(nx) * static_cast<std::size_t>(rows)) return;
    const auto vel = [&](int h, int v) {
        h = std::clamp(h, 0, nx - 1);
        v = std::clamp(v, 0, rows - 1);
        const glm::vec2 u = sliceVel_[static_cast<std::size_t>(h) + static_cast<std::size_t>(v) * static_cast<std::size_t>(nx)];
        return u.x > 1e29f ? glm::vec2(0.0f) : u;
    };
    const auto solidAt = [&](int h, int v) {
        return sliceVel_[static_cast<std::size_t>(h) + static_cast<std::size_t>(v) * static_cast<std::size_t>(nx)].x > 1e29f;
    };
    const auto velAt = [&](glm::vec2 p) {
        const int h = static_cast<int>(std::floor(p.x)), v = static_cast<int>(std::floor(p.y));
        const float fx = p.x - static_cast<float>(h), fy = p.y - static_cast<float>(v);
        return glm::mix(glm::mix(vel(h, v), vel(h + 1, v), fx), glm::mix(vel(h, v + 1), vel(h + 1, v + 1), fx), fy);
    };
    const Crop c = pictureCrop();
    const int count = shape_ ? 36 : 30;
    const float step = 0.5f;
    const int maxPts = std::min(4000, static_cast<int>(2.5f * (c.x1 - c.x0) / step));
    lines_.assign(static_cast<std::size_t>(count), {});
    for (int k = 0; k < count; ++k) {
        const float t = (static_cast<float>(k) + 0.5f) / static_cast<float>(count);
        glm::vec2 p(c.x0 + 1.0f, c.v0 + t * (c.v1 - c.v0));
        auto& line = lines_[static_cast<std::size_t>(k)];
        for (int n = 0; n < maxPts; ++n) {
            if (p.x < 0.0f || p.x > static_cast<float>(nx - 1) || p.y < 0.0f || p.y > static_cast<float>(rows - 1) || p.x > c.x1) break;
            if (solidAt(static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y)))) break;
            line.emplace_back(p.x, p.y, 0.0f);
            const glm::vec2 u1 = velAt(p);
            const float s1 = glm::length(u1);
            if (s1 < 1e-7f) break;
            const glm::vec2 u2 = velAt(p + 0.5f * step * u1 / s1);
            const float s2 = glm::length(u2);
            if (s2 < 1e-7f) break;
            p += step * u2 / s2;
        }
    }
}

}  // namespace aw
