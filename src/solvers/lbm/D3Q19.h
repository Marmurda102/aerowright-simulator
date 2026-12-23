#pragma once
// The D3Q19 lattice: each cell holds packets of air moving in 19 directions
// (resting, 6 faces, 12 edges). Same order in the CPU solver and the GPU
// shader (shaders/lbm/lbm_step.comp): change one, change both.
//
// Directions come in opposite pairs: 1/2, 3/4, ... 17/18, so the opposite of
// direction i (i > 0) is i + 1 for odd i and i - 1 for even i.

#include <array>

namespace aw::lbm {

inline constexpr int kQ = 19;

inline constexpr std::array<int, kQ> kCx = {0, 1, -1, 0, 0, 0, 0, 1, -1, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0};
inline constexpr std::array<int, kQ> kCy = {0, 0, 0, 1, -1, 0, 0, 1, -1, 0, 0, 1, -1, -1, 1, 0, 0, 1, -1};
inline constexpr std::array<int, kQ> kCz = {0, 0, 0, 0, 0, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0, -1, 1, -1, 1};
// Direction with the same x and z but y flipped (for mirror edges).
inline constexpr std::array<int, kQ> kMirrorY = {0, 1, 2, 4, 3, 5, 6, 13, 14, 9, 10, 18, 17, 7, 8, 15, 16, 12, 11};

inline constexpr std::array<float, kQ> kW = {
    1.0f / 3.0f,
    1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f,
    1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f,
    1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f};

constexpr int opposite(int i) { return i == 0 ? 0 : ((i & 1) ? i + 1 : i - 1); }

// Speed of sound squared in lattice units.
inline constexpr double kCs2 = 1.0 / 3.0;

}  // namespace aw::lbm
