#pragma once
// Aerowright.exe --validate <suite> [--out <folder>]
// Runs physics checks that need the GPU, writes a report (lbm_report.md)
// plus CSV files into the folder, and returns 0 only if every check passed.
//   lbm-gpu   GPU matches the CPU solver; speed on a 256x128x128 tunnel
//   lbm       lbm-gpu + the Schäfer & Turek cylinder benchmarks (20 and 40 cells per diameter)
//   lbm-full  lbm + 80 cells per diameter (slow)
//   lbm-wings every wing template at a low and a high pitch, for 12 chord lengths each (slow);
//             --wing N, --pitch P and --cells C pick one run

#include <cstddef>
#include <filesystem>
#include <string>

namespace aw {

struct ValidateOptions {
    std::string suite = "lbm";
    std::filesystem::path outDir = "validation";
    int wing = -1;         // lbm-wings: only this template (index into designTemplates())
    std::size_t cells = 4'000'000;  // lbm-wings: 4 million is the app's Normal detail, 12 million Fine detail
    double pitch = 1e9;    // lbm-wings: only this pitch [deg]
    double latticeSpeed = 0.02;  // mean inflow speed of the cylinder runs, lattice units (--lattice-speed)
};

int runValidation(const ValidateOptions& options);

}  // namespace aw
