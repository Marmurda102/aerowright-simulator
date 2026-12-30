#include "solvers/lbm/LbmCpu.h"

#include <cmath>

namespace aw::lbm {

LbmCpu::LbmCpu(const LbmDomain& domain)
    : config_(domain.config()),
      cells_(domain.cellCount()),
      flags_(domain.flags()),
      boundaryIndex_(domain.boundaryIndex()),
      linkQ_(domain.linkQ()),
      inletVelocity_(domain.inletVelocity()),
      a_(domain.initialDistributions()),
      b_(a_.size(), 0.0f),
      force_(domain.boundaryCellCount() * 3, 0.0f) {
    if (boundaryIndex_.size() != cells_) boundaryIndex_.assign(cells_, -1);  // there are no shapes
}

void LbmCpu::step(int count) {
    for (int s = 0; s < count; ++s) {
        for (int z = 0; z < config_.nz; ++z)
            for (int y = 0; y < config_.ny; ++y)
                for (int x = 0; x < config_.nx; ++x) updateCell(x, y, z);
        a_.swap(b_);
        ++steps_;
    }
}

// main() in shaders/lbm/lbm_step.comp does the same as this. Change one, change both.
void LbmCpu::updateCell(int x, int y, int z) {
    const int nx = config_.nx, ny = config_.ny, nz = config_.nz;
    const std::size_t n = cells_;
    const std::size_t cell = static_cast<std::size_t>(x) + static_cast<std::size_t>(nx) * (static_cast<std::size_t>(y) + static_cast<std::size_t>(ny) * z);
    const auto at = [&](int i, std::size_t c) -> float& { return a_[static_cast<std::size_t>(i) * n + c]; };
    const auto out = [&](int i, std::size_t c) -> float& { return b_[static_cast<std::size_t>(i) * n + c]; };
    const auto idx = [&](int px, int py, int pz) {
        return static_cast<std::size_t>(px) + static_cast<std::size_t>(nx) * (static_cast<std::size_t>(py) + static_cast<std::size_t>(ny) * pz);
    };

    const std::uint8_t type = flags_[cell];
    if (type == kSolid) return;

    const float fx = static_cast<float>(config_.bodyForce.x);
    const float fy = static_cast<float>(config_.bodyForce.y);
    const float fz = static_cast<float>(config_.bodyForce.z);

    // The way in and the way out copy how disturbed the air is in the cell next to them.
    if (type == kInlet || type == kOutlet) {
        const std::size_t nb = idx(type == kInlet ? x + 1 : x - 1, y, z);
        float rho1n = 0.0f, jx = 0.0f, jy = 0.0f, jz = 0.0f;
        for (int i = 0; i < kQ; ++i) {
            const float h = at(i, nb);
            rho1n += h;
            jx += static_cast<float>(kCx[i]) * h;
            jy += static_cast<float>(kCy[i]) * h;
            jz += static_cast<float>(kCz[i]) * h;
        }
        const float rhon = 1.0f + rho1n;
        const float unx = jx / rhon, uny = jy / rhon, unz = jz / rhon;
        float rho1, ux, uy, uz;
        if (type == kInlet) {
            const std::size_t k = 3 * (static_cast<std::size_t>(y) + static_cast<std::size_t>(ny) * z);
            rho1 = rho1n;
            ux = inletVelocity_[k] * inletScale_;
            uy = inletVelocity_[k + 1] * inletScale_;
            uz = inletVelocity_[k + 2] * inletScale_;
        } else {
            rho1 = 0.0f;
            ux = unx;
            uy = uny;
            uz = unz;
        }
        for (int i = 0; i < kQ; ++i)
            out(i, cell) = equilibriumShifted(i, rho1, ux, uy, uz) + (at(i, nb) - equilibriumShifted(i, rho1n, unx, uny, unz));
        return;
    }

    // Collect the air that is moving into this cell.
    const std::int32_t b = boundaryIndex_[cell];
    float h[kQ];
    float sfx = 0.0f, sfy = 0.0f, sfz = 0.0f;  // the push on solid shapes
    h[0] = at(0, cell);
    for (int i = 1; i < kQ; ++i) {
        const int o = opposite(i);
        int sx = x - kCx[i], sy = y - kCy[i], sz = z - kCz[i];
        bool wall = false, mirror = false;
        if (sx < 0) sx += nx; else if (sx >= nx) sx -= nx;  // only when the two ends are joined
        if (sy < 0 || sy >= ny) {
            if (config_.edgeY == Edge::Wall) wall = true;
            else if (config_.edgeY == Edge::Mirror) mirror = true;
            else sy = sy < 0 ? sy + ny : sy - ny;
        }
        if (sz < 0 || sz >= nz) {
            if (config_.edgeZ == Edge::Wall) wall = true;
            else sz = sz < 0 ? sz + nz : sz - nz;
        }
        if (wall) {  // bounces straight back off a wall
            h[i] = at(o, cell);
            continue;
        }
        if (mirror) {  // the mirror sends back the same air, with its sideways part turned round
            const std::size_t src = idx(sx, y, sz);
            if (flags_[src] != kSolid) {
                h[i] = at(kMirrorY[i], src);
                continue;
            }
            // A mirror image of a solid cell. It is treated like any other wall, below.
        } else {
            const std::size_t src = idx(sx, sy, sz);
            if (flags_[src] != kSolid) {
                h[i] = at(i, src);
                continue;
            }
        }
        // A solid shape: bounce back from exactly where its surface is, q of the way to the next
        // cell.
        float q = b >= 0 ? linkQ_[static_cast<std::size_t>(b) * kQ + i] : 0.5f;
        if (q < 0.0f) q = 0.5f;
        const float back = at(o, cell);
        float hi;
        if (q < 0.5f) {
            int ax = x + kCx[i], ay = y + kCy[i], az = z + kCz[i];
            bool ok = true;
            int oa = o;  // the air on the side away from the wall
            if (ax < 0) ax += nx; else if (ax >= nx) ax -= nx;
            if (ay < 0 || ay >= ny) {
                if (config_.edgeY == Edge::Wall) {
                    ok = false;
                } else if (config_.edgeY == Edge::Mirror) {
                    ay = ay < 0 ? -1 - ay : 2 * ny - 1 - ay;
                    oa = kMirrorY[o];
                } else {
                    ay = ay < 0 ? ay + ny : ay - ny;
                }
            }
            if (az < 0 || az >= nz) {
                if (config_.edgeZ == Edge::Wall) ok = false;
                else az = az < 0 ? az + nz : az - nz;
            }
            std::size_t away = 0;
            if (ok) {
                away = idx(ax, ay, az);
                ok = flags_[away] != kSolid;
            }
            hi = ok ? 2.0f * q * back + (1.0f - 2.0f * q) * at(oa, away) : back;
        } else {
            hi = back / (2.0f * q) + (2.0f * q - 1.0f) / (2.0f * q) * at(i, cell);
        }
        h[i] = hi;
        // The push on the wall: what went in plus what came back.
        const float m = back + hi + 2.0f * kW[i];
        sfx += static_cast<float>(kCx[o]) * m;
        sfy += static_cast<float>(kCy[o]) * m;
        sfz += static_cast<float>(kCz[o]) * m;
    }
    if (b >= 0) {
        const std::size_t k = static_cast<std::size_t>(b) * 3;
        force_[k] = sfx;
        force_[k + 1] = sfy;
        force_[k + 2] = sfz;
    }

    // How much air there is, and how fast it moves.
    float rho1 = 0.0f, jx = 0.0f, jy = 0.0f, jz = 0.0f;
    for (int i = 0; i < kQ; ++i) {
        rho1 += h[i];
        jx += static_cast<float>(kCx[i]) * h[i];
        jy += static_cast<float>(kCy[i]) * h[i];
        jz += static_cast<float>(kCz[i]) * h[i];
    }
    const float rho = 1.0f + rho1;
    const float ux = (jx + 0.5f * fx) / rho, uy = (jy + 0.5f * fy) / rho, uz = (jz + 0.5f * fz) / rho;

    float heq[kQ];
    for (int i = 0; i < kQ; ++i) heq[i] = equilibriumShifted(i, rho1, ux, uy, uz);

    // How quickly the air settles, which sets how sticky it is. Swirls smaller than a cell can't
    // be seen, so where there are any, the air is made stickier instead.
    float tau0 = static_cast<float>(config_.tau);
    float sponge = 0.0f;  // 0 outside the calm zones, up to 1 at the ends
    const int spongeStart = config_.nx - 1 - config_.spongeCells;
    if (config_.spongeCells > 0 && x > spongeStart) {
        const float s = static_cast<float>(x - spongeStart) / static_cast<float>(config_.spongeCells);
        sponge = s * s;
    }
    if (config_.inletSpongeCells > 0 && x < config_.inletSpongeCells) {
        const float s = static_cast<float>(config_.inletSpongeCells - x) / static_cast<float>(config_.inletSpongeCells);
        sponge = std::max(sponge, s * s);
    }
    tau0 += (static_cast<float>(config_.spongeTau) - tau0) * sponge;
    float tau = tau0;
    const float cs = static_cast<float>(config_.smagorinsky);
    if (cs > 0.0f) {
        float pxx = 0, pyy = 0, pzz = 0, pxy = 0, pxz = 0, pyz = 0;
        for (int i = 1; i < kQ; ++i) {
            const float d = h[i] - heq[i];
            const float cx = static_cast<float>(kCx[i]), cy = static_cast<float>(kCy[i]), cz = static_cast<float>(kCz[i]);
            pxx += cx * cx * d;
            pyy += cy * cy * d;
            pzz += cz * cz * d;
            pxy += cx * cy * d;
            pxz += cx * cz * d;
            pyz += cy * cz * d;
        }
        const float norm = std::sqrt(pxx * pxx + pyy * pyy + pzz * pzz + 2.0f * (pxy * pxy + pxz * pxz + pyz * pyz));
        tau = 0.5f * (tau0 + std::sqrt(tau0 * tau0 + 18.0f * 1.41421356f * cs * cs * norm / rho));
    }
    const float omP = 1.0f / tau;
    const float omM = 1.0f / (0.5f + static_cast<float>(config_.magic) / (tau - 0.5f));
    const float kP = 1.0f - 0.5f * omP, kM = 1.0f - 0.5f * omM;
    const float uF = ux * fx + uy * fy + uz * fz;

    // Clean out noise: keep only the part of the disturbance that has a physical meaning.
    if (config_.regularize) {
        float qxx = 0, qyy = 0, qzz = 0, qxy = 0, qxz = 0, qyz = 0;
        for (int i = 1; i < kQ; ++i) {
            const float d = h[i] - heq[i];
            const float cx = static_cast<float>(kCx[i]), cy = static_cast<float>(kCy[i]), cz = static_cast<float>(kCz[i]);
            qxx += cx * cx * d;
            qyy += cy * cy * d;
            qzz += cz * cz * d;
            qxy += cx * cy * d;
            qxz += cx * cz * d;
            qyz += cy * cz * d;
        }
        const float third = (qxx + qyy + qzz) / 3.0f;
        for (int i = 0; i < kQ; ++i) {
            const float cx = static_cast<float>(kCx[i]), cy = static_cast<float>(kCy[i]), cz = static_cast<float>(kCz[i]);
            const float stress = cx * cx * qxx + cy * cy * qyy + cz * cz * qzz + 2.0f * (cx * cy * qxy + cx * cz * qxz + cy * cz * qyz) - third;
            const float cF = cx * fx + cy * fy + cz * fz;
            h[i] = heq[i] + kW[i] * (4.5f * stress - 1.5f * cF);  // half of the push stays in
        }
    }

    // Soak up sound waves near the ends (see LbmConfig::absorb).
    const float sigma = static_cast<float>(config_.absorb) * sponge;
    const float tx = static_cast<float>(config_.spongeVelocity.x) * inletScale_, ty = static_cast<float>(config_.spongeVelocity.y) * inletScale_,
                tz = static_cast<float>(config_.spongeVelocity.z) * inletScale_;
    const auto absorb = [&](int i, float v) { return sigma > 0.0f ? v - sigma * (v - equilibriumShifted(i, 0.0f, tx, ty, tz)) : v; };

    // Let the air in the cell mix, and save the result.
    out(0, cell) = absorb(0, h[0] - omP * (h[0] - heq[0]) + kP * (-3.0f * kW[0] * uF));
    for (int i = 1; i < kQ; i += 2) {
        const int j = i + 1;
        const float cx = static_cast<float>(kCx[i]), cy = static_cast<float>(kCy[i]), cz = static_cast<float>(kCz[i]);
        const float cu = cx * ux + cy * uy + cz * uz;
        const float cF = cx * fx + cy * fy + cz * fz;
        const float sP = kW[i] * (9.0f * cu * cF - 3.0f * uF);
        const float sM = kW[i] * 3.0f * cF;
        const float dP = 0.5f * ((h[i] + h[j]) - (heq[i] + heq[j]));
        const float dM = 0.5f * ((h[i] - h[j]) - (heq[i] - heq[j]));
        out(i, cell) = absorb(i, h[i] - omP * dP - omM * dM + kP * sP + kM * sM);
        out(j, cell) = absorb(j, h[j] - omP * dP + omM * dM + kP * sP - kM * sM);
    }
}

glm::dvec3 LbmCpu::surfaceForce() {
    glm::dvec3 f(0.0);
    for (std::size_t k = 0; k + 2 < force_.size(); k += 3) f += glm::dvec3(force_[k], force_[k + 1], force_[k + 2]);
    return f;
}

CellState LbmCpu::cell(int x, int y, int z) {
    const std::size_t c = static_cast<std::size_t>(x) + static_cast<std::size_t>(config_.nx) * (static_cast<std::size_t>(y) + static_cast<std::size_t>(config_.ny) * z);
    CellState s;
    if (flags_[c] == kSolid) return s;
    double rho1 = 0.0;
    glm::dvec3 j(0.0);
    for (int i = 0; i < kQ; ++i) {
        const double h = a_[static_cast<std::size_t>(i) * cells_ + c];
        rho1 += h;
        j += glm::dvec3(kCx[i], kCy[i], kCz[i]) * h;
    }
    s.density = 1.0 + rho1;
    // The saved air already has the whole push in it. Its real speed is half a push less.
    s.velocity = (j - 0.5 * config_.bodyForce) / s.density;
    return s;
}

}  // namespace aw::lbm
