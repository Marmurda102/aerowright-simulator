#pragma once
// Aerowright.exe --validate <test> [--out <folder>]
// Checks live air against known results. Needs a graphics card. It writes a report (lbm_report.md)
// and tables into the folder, and gives back 0 only if everything passed.
//   lbm-gpu   does the graphics card get the same as the processor, and how fast is it?
//   lbm       the same, plus the Schäfer and Turek cylinder tests
//   lbm-full  the same, plus a finer grid (slow)
//   lbm-wings every ready-made wing at a low and a high pitch (slow);
//             --wing N, --pitch P and --cells C pick one

#include <cstddef>
#include <filesystem>
#include <string>

namespace aw {

struct ValidateOptions {
    std::string suite = "lbm";
    std::filesystem::path outDir = "validation";
    int wing = -1;         // lbm-wings: only this one, from designTemplates()
    std::size_t cells = 4'000'000;  // lbm-wings: 4 million is Normal detail in the app, 12 million is Fine
    double pitch = 1e9;    // lbm-wings: only this pitch [deg]
    double latticeSpeed = 0.02;  // the wind's speed on the grid in the cylinder tests (--lattice-speed)
};

int runValidation(const ValidateOptions& options);

}  // namespace aw
