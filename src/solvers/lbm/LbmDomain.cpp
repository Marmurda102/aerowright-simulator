#include "solvers/lbm/LbmDomain.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <glm/geometric.hpp>

namespace aw::lbm {

// --- Shapes ----------------------------------------------------------------

bool CylinderZ::inside(const glm::dvec3& p) const {
    const double dx = p.x - cx_, dy = p.y - cy_;
    return dx * dx + dy * dy < r_ * r_;
}

double CylinderZ::entry(const glm::dvec3& a, const glm::dvec3& b) const {
    // |a + t (b - a) - c|^2 = r^2 in the xy plane; a is outside, so the first root is the entry.
    const double ex = a.x - cx_, ey = a.y - cy_;
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double A = dx * dx + dy * dy;
    if (A <= 0.0) return -1.0;
    const double B = 2.0 * (ex * dx + ey * dy);
    const double C = ex * ex + ey * ey - r_ * r_;
    const double disc = B * B - 4.0 * A * C;
    if (disc < 0.0) return -1.0;
    const double t = (-B - std::sqrt(disc)) / (2.0 * A);
    return (t >= 0.0 && t <= 1.0) ? t : -1.0;
}

bool HalfSpace::inside(const glm::dvec3& p) const { return glm::dot(n_, p) < d_; }

double HalfSpace::entry(const glm::dvec3& a, const glm::dvec3& b) const {
    const double denom = glm::dot(n_, b - a);
    if (denom == 0.0) return -1.0;
    const double t = (d_ - glm::dot(n_, a)) / denom;
    return (t >= 0.0 && t <= 1.0) ? t : -1.0;
}

// --- Domain ----------------------------------------------------------------

LbmDomain::LbmDomain(const LbmConfig& config) : config_(config) {
    if (config.nx < 3 || config.ny < 1 || config.nz < 1) throw std::invalid_argument("LBM grid too small");
    if (config.tau <= 0.5) throw std::invalid_argument("LBM tau must be above 0.5");
    flags_.assign(static_cast<std::size_t>(config.nx) * config.ny * config.nz, kFluid);
    if (config.edgeX == EdgeX::InletOutlet) {
        for (int z = 0; z < config.nz; ++z)
            for (int y = 0; y < config.ny; ++y) {
                flags_[index(0, y, z)] = kInlet;
                flags_[index(config.nx - 1, y, z)] = kOutlet;
            }
    }
    inletVelocity_.assign(static_cast<std::size_t>(config.ny) * config.nz * 3, 0.0f);
}

void LbmDomain::addShape(std::shared_ptr<const LbmShape> shape) {
    if (finalized_) throw std::logic_error("LbmDomain: addShape after finalize");
    for (int z = 0; z < nz(); ++z)
        for (int y = 0; y < ny(); ++y)
            for (int x = 0; x < nx(); ++x) {
                auto& f = flags_[index(x, y, z)];
                if (f == kFluid && shape->inside(glm::dvec3(x, y, z))) f = kSolid;
            }
    shapes_.push_back(std::move(shape));
}

void LbmDomain::setInletProfile(const std::function<glm::dvec3(double, double)>& profile) {
    for (int z = 0; z < nz(); ++z)
        for (int y = 0; y < ny(); ++y) {
            const glm::dvec3 u = profile(y, z);
            const std::size_t k = 3 * (static_cast<std::size_t>(y) + static_cast<std::size_t>(ny()) * z);
            inletVelocity_[k + 0] = static_cast<float>(u.x);
            inletVelocity_[k + 1] = static_cast<float>(u.y);
            inletVelocity_[k + 2] = static_cast<float>(u.z);
        }
}

void LbmDomain::setInitialVelocity(const std::function<glm::dvec3(double, double, double)>& velocity) {
    initialVelocity_.assign(cellCount() * 3, 0.0f);
    for (int z = 0; z < nz(); ++z)
        for (int y = 0; y < ny(); ++y)
            for (int x = 0; x < nx(); ++x) {
                const glm::dvec3 u = velocity(x, y, z);
                const std::size_t k = 3 * index(x, y, z);
                initialVelocity_[k] = static_cast<float>(u.x);
                initialVelocity_[k + 1] = static_cast<float>(u.y);
                initialVelocity_[k + 2] = static_cast<float>(u.z);
            }
}

void LbmDomain::finalize() {
    if (finalized_) return;
    finalized_ = true;
    boundaryIndex_.assign(flags_.size(), -1);
    linkQ_.clear();

    const auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
    for (int z = 0; z < nz(); ++z)
        for (int y = 0; y < ny(); ++y)
            for (int x = 0; x < nx(); ++x) {
                const std::size_t cell = index(x, y, z);
                if (flags_[cell] != kFluid) continue;
                std::array<float, kQ> q{};
                q.fill(-1.0f);
                bool touches = false;
                for (int i = 1; i < kQ; ++i) {
                    // Neighbour the packet in direction i streams in from.
                    int sx = x - kCx[i], sy = y - kCy[i], sz = z - kCz[i];
                    if (sx < 0 || sx >= nx()) {
                        if (config_.edgeX != EdgeX::Periodic) continue;  // inlet/outlet cells, never solid
                        sx = wrap(sx, nx());
                    }
                    if (sy < 0 || sy >= ny()) {
                        if (config_.edgeY == Edge::Wall) continue;  // domain wall, handled by the solver
                        // Mirror: the cell beyond is the image of the edge row; the shape
                        // itself reaches across the mirror, so the link geometry below is exact.
                        sy = config_.edgeY == Edge::Mirror ? (sy < 0 ? -1 - sy : 2 * ny() - 1 - sy) : wrap(sy, ny());
                    }
                    if (sz < 0 || sz >= nz()) {
                        if (config_.edgeZ == Edge::Wall) continue;
                        sz = wrap(sz, nz());
                    }
                    if (flags_[index(sx, sy, sz)] != kSolid) continue;
                    // Where the surface cuts the link (unwrapped coordinates).
                    const glm::dvec3 a(x, y, z);
                    const glm::dvec3 b(x - kCx[i], y - kCy[i], z - kCz[i]);
                    double best = 2.0;
                    for (const auto& shape : shapes_) {
                        const double t = shape->entry(a, b);
                        if (t >= 0.0) best = std::min(best, t);
                    }
                    q[i] = static_cast<float>(best <= 1.0 ? best : 0.5);  // 0.5: plain halfway bounce-back
                    touches = true;
                }
                if (!touches) continue;
                boundaryIndex_[cell] = static_cast<std::int32_t>(linkQ_.size() / kQ);
                linkQ_.insert(linkQ_.end(), q.begin(), q.end());
            }
}

std::vector<float> LbmDomain::initialDistributions() const {
    const std::size_t n = cellCount();
    std::vector<float> h(n * kQ, 0.0f);
    for (int z = 0; z < nz(); ++z)
        for (int y = 0; y < ny(); ++y)
            for (int x = 0; x < nx(); ++x) {
                const std::size_t cell = index(x, y, z);
                if (flags_[cell] == kSolid) continue;
                glm::dvec3 u(0.0);
                if (flags_[cell] == kInlet) {
                    const std::size_t k = 3 * (static_cast<std::size_t>(y) + static_cast<std::size_t>(ny()) * z);
                    u = glm::dvec3(inletVelocity_[k], inletVelocity_[k + 1], inletVelocity_[k + 2]);
                } else if (!initialVelocity_.empty()) {
                    const std::size_t k = 3 * cell;
                    u = glm::dvec3(initialVelocity_[k], initialVelocity_[k + 1], initialVelocity_[k + 2]);
                }
                for (int i = 0; i < kQ; ++i)
                    h[static_cast<std::size_t>(i) * n + cell] =
                        equilibriumShifted(i, 0.0f, static_cast<float>(u.x), static_cast<float>(u.y), static_cast<float>(u.z));
            }
    return h;
}

}  // namespace aw::lbm
