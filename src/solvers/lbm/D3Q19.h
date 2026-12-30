#pragma once
// The 19 ways air can move out of a cell: stay, 6 straight and 12 diagonal. (This grid is known as
// D3Q19.) The graphics card uses the same order in shaders/lbm/lbm_step.comp: change one, change
// both.
//
// They come in opposite pairs: 1 and 2, 3 and 4, up to 17 and 18.

#include <array>

namespace aw::lbm {

inline constexpr int kQ = 19;

inline constexpr std::array<int, kQ> kCx = {0, 1, -1, 0, 0, 0, 0, 1, -1, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0};
inline constexpr std::array<int, kQ> kCy = {0, 0, 0, 1, -1, 0, 0, 1, -1, 0, 0, 1, -1, -1, 1, 0, 0, 1, -1};
inline constexpr std::array<int, kQ> kCz = {0, 0, 0, 0, 0, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0, -1, 1, -1, 1};
// The same direction seen in a mirror (y turned round).
inline constexpr std::array<int, kQ> kMirrorY = {0, 1, 2, 4, 3, 5, 6, 13, 14, 9, 10, 18, 17, 7, 8, 15, 16, 12, 11};

inline constexpr std::array<float, kQ> kW = {
    1.0f / 3.0f,
    1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f, 1.0f / 18.0f,
    1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f,
    1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f, 1.0f / 36.0f};

constexpr int opposite(int i) { return i == 0 ? 0 : ((i & 1) ? i + 1 : i - 1); }

// The speed of sound on the grid, squared.
inline constexpr double kCs2 = 1.0 / 3.0;

}  // namespace aw::lbm
