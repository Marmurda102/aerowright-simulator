#include "app/Validate.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <numeric>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <vector>

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "platform/Paths.h"
#include "solvers/lbm/CylinderBenchmark.h"
#include "solvers/lbm/LbmCpu.h"
#include "solvers/lbm/LbmGpu.h"
#include "solvers/lbm/MeshShape.h"
#include "solvers/lbm/WingTunnel.h"
#include "app/Project.h"
#include "app/Tunnel.h"
#include "geometry/Naca.h"

namespace aw {
namespace {

using namespace lbm;
using Clock = std::chrono::steady_clock;

// Writes to the report file and to stdout as it goes.
class Report {
public:
    explicit Report(const std::filesystem::path& file) : out_(file) {}
    [[nodiscard]] bool ok() const { return static_cast<bool>(out_); }

    void line(const std::string& text = {}) {
        out_ << text << "\n";
        out_.flush();
        std::fputs((text + "\n").c_str(), stdout);
        std::fflush(stdout);
    }
    void check(bool pass, const std::string& what, const std::string& detail) {
        if (!pass) ++failures_;
        line(std::string("| ") + (pass ? "PASS" : "**FAIL**") + " | " + what + " | " + detail + " |");
    }
    void info(const std::string& what, const std::string& detail) { line("| info | " + what + " | " + detail + " |"); }
    // Progress goes to stdout only, so the report's table stays whole.
    static void progress(const std::string& text) {
        std::fputs((text + "\n").c_str(), stdout);
        std::fflush(stdout);
    }
    [[nodiscard]] int failures() const { return failures_; }

private:
    std::ofstream out_;
    int failures_ = 0;
};

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), f, v);
    return buf;
}

// --- GPU matches CPU -------------------------------------------------------

LbmDomain compareCylinderTunnel() {
    LbmConfig c;
    c.nx = 60;
    c.ny = 24;
    c.nz = 1;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Wall;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.8;
    LbmDomain d(c);
    const double H = c.ny;
    auto profile = [H](double y) { const double s = y + 0.5; return glm::dvec3(4.0 * 0.05 * s * (H - s) / (H * H), 0, 0); };
    d.setInletProfile([&](double y, double) { return profile(y); });
    d.setInitialVelocity([&](double, double y, double) { return profile(y); });
    d.addShape(std::make_shared<CylinderZ>(15.0, 11.8, 4.3));
    d.finalize();
    return d;
}

LbmDomain compareDuct3d() {
    LbmConfig c;
    c.nx = 40;
    c.ny = 20;
    c.nz = 12;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Wall;
    c.edgeZ = Edge::Wall;
    c.tau = 0.56;
    c.smagorinsky = 0.15;
    c.spongeCells = 10;  // outlet and inlet sponges on too, so they are checked GPU against CPU
    c.spongeTau = 0.9;
    c.inletSpongeCells = 6;
    c.absorb = 0.1;
    c.spongeVelocity = glm::dvec3(0.03, 0.0, 0.0);
    LbmDomain d(c);
    const double H = c.ny, Z = c.nz;
    auto profile = [H, Z](double y, double z) {
        const double s = y + 0.5, t = z + 0.5;
        return glm::dvec3(16.0 * 0.06 * s * (H - s) * t * (Z - t) / (H * H * Z * Z), 0, 0);
    };
    d.setInletProfile(profile);
    d.setInitialVelocity([&](double, double y, double z) { return profile(y, z); });
    d.addShape(std::make_shared<CylinderZ>(10.0, 9.3, 2.7));
    d.finalize();
    return d;
}

// Half tunnel with mirror edges in y, a cylinder cut by the mirror.
LbmDomain compareMirror(bool regularize = false) {
    LbmConfig c;
    c.regularize = regularize;
    c.nx = 40;
    c.ny = 12;
    c.nz = 10;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Mirror;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.6;
    c.smagorinsky = 0.15;
    LbmDomain d(c);
    d.setInletProfile([](double, double) { return glm::dvec3(0.05, 0.0, 0.0); });
    d.setInitialVelocity([](double, double, double) { return glm::dvec3(0.05, 0.0, 0.0); });
    d.addShape(std::make_shared<CylinderZ>(12.0, -0.5, 3.6));
    d.finalize();
    return d;
}

LbmDomain comparePeriodicForced(bool regularize = false) {
    LbmConfig c;
    c.regularize = regularize;
    c.nx = 16;
    c.ny = 16;
    c.nz = 8;
    c.edgeX = EdgeX::Periodic;
    c.edgeY = Edge::Periodic;
    c.edgeZ = Edge::Periodic;
    c.tau = 0.7;
    c.bodyForce = glm::dvec3(2e-5, -1e-5, 5e-6);
    LbmDomain d(c);
    const double k = 2.0 * 3.14159265358979 / 16.0;
    d.setInitialVelocity([k](double x, double y, double z) {
        return glm::dvec3(0.03 * std::sin(k * y), 0.02 * std::cos(k * z), 0.01 * std::sin(k * x));
    });
    d.finalize();
    return d;
}

void compareSolvers(Report& r, const std::string& label, const LbmDomain& domain, const std::filesystem::path& shaderDir) {
    std::string error;
    auto gpu = LbmGpu::create(domain, shaderDir, error);
    if (!gpu) {
        r.check(false, "GPU matches CPU: " + label, error);
        return;
    }
    LbmCpu cpu(domain);
    constexpr int kSteps = 500;
    cpu.step(kSteps);
    gpu->step(kSteps);
    std::vector<float> a, b;
    cpu.readDistributions(a);
    gpu->readDistributions(b);
    double maxDiff = 0.0, maxValue = 0.0;
    bool finite = true;
    for (std::size_t k = 0; k < a.size(); ++k) {
        if (!std::isfinite(a[k]) || !std::isfinite(b[k])) finite = false;
        maxDiff = std::max(maxDiff, static_cast<double>(std::abs(a[k] - b[k])));
        maxValue = std::max(maxValue, static_cast<double>(std::abs(a[k])));
    }
    std::string detail = std::string(finite ? "" : "NOT FINITE; ") + "max difference " + fmt("%.2e", maxDiff) + " (values up to " + fmt("%.3f", maxValue) + ") after 500 steps";
    bool pass = finite && maxDiff < 1e-5;
    if (domain.boundaryCellCount() > 0) {
        const glm::dvec3 fc = cpu.surfaceForce(), fg = gpu->surfaceForce();
        const double rel = std::abs(fc.x - fg.x) / std::max(1e-30, std::abs(fc.x));
        detail += "; drag force differs by " + fmt("%.2e", rel) + " relative";
        pass = pass && rel < 1e-4;
    }
    r.check(pass, "GPU matches CPU: " + label, detail);
}

// --- Speed -----------------------------------------------------------------

void measureSpeed(Report& r, const std::filesystem::path& shaderDir, double smagorinsky) {
    LbmConfig c;
    c.nx = 256;
    c.ny = 128;
    c.nz = 128;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = Edge::Wall;
    c.edgeZ = Edge::Wall;
    c.tau = 0.52;
    c.smagorinsky = smagorinsky;
    LbmDomain d(c);
    d.setInletProfile([](double, double) { return glm::dvec3(0.05, 0, 0); });
    d.setInitialVelocity([](double, double, double) { return glm::dvec3(0.05, 0, 0); });
    d.addShape(std::make_shared<CylinderZ>(64.0, 63.7, 16.0));
    d.finalize();
    std::string error;
    auto gpu = LbmGpu::create(d, shaderDir, error);
    const std::string label = std::string("Speed, 256x128x128 tunnel") + (smagorinsky > 0 ? ", turbulence model on" : "");
    if (!gpu) {
        r.check(false, label, error);
        return;
    }
    // Warm up for about a second so the GPU clock is up, then time three runs.
    gpu->step(100);
    gpu->finish();
    constexpr int kSteps = 200;
    std::vector<double> rates;
    for (int run = 0; run < 3; ++run) {
        const auto t0 = Clock::now();
        gpu->step(kSteps);
        gpu->finish();
        const double seconds = std::chrono::duration<double>(Clock::now() - t0).count();
        rates.push_back(static_cast<double>(d.cellCount()) * kSteps / seconds / 1e6);
    }
    std::sort(rates.begin(), rates.end());
    const double mlups = rates.back();
    const double median = rates[1];
    const double stepsPerSecond = mlups * 1e6 / static_cast<double>(d.cellCount());
    const glm::dvec3 f = gpu->surfaceForce();
    const bool finite = std::isfinite(f.x) && std::isfinite(f.y);
    r.check(finite && mlups >= 300.0, label,
            fmt("%.0f", mlups) + " million cell updates/s best of 3 (median " + fmt("%.0f", median) + ", target 300), " +
                fmt("%.0f", stepsPerSecond) + " steps/s, GPU memory " +
                fmt("%.0f", static_cast<double>(gpu->gpuBytes()) / (1 << 20)) + " MB" + (finite ? "" : ", NOT FINITE"));
}

// --- Cylinder benchmarks (Schäfer & Turek 1996) ------------------------------

std::string range(double v, double lo, double hi, const char* f) {
    return fmt(f, v) + " (paper " + fmt(f, lo) + "-" + fmt(f, hi) + (v >= lo && v <= hi ? ", inside" : ", outside") + ")";
}

std::string percent(double v, double ref) { return fmt("%+.2f", 100.0 * (v - ref) / ref) + "%"; }

std::string caseLabel(const CylinderSetup& s) {
    std::string tag = s.which == CylinderCase::Dfg2D1 ? "2D-1" : s.which == CylinderCase::Dfg2D2 ? "2D-2" : "3D-1Z";
    std::string label = tag + ", " + std::to_string(s.cellsPerDiameter) + " cells per diameter";
    if (s.smagorinsky > 0.0) label += ", turbulence model Cs " + fmt("%.2f", s.smagorinsky);
    return label;
}

std::optional<CylinderResult> runCase(Report& r, const CylinderSetup& setup, const std::filesystem::path& shaderDir,
                                      const std::filesystem::path& outDir) {
    const std::string label = caseLabel(setup);
    CylinderRun run = buildCylinderRun(setup);
    std::string error;
    auto gpu = LbmGpu::create(run.domain, shaderDir, error);
    if (!gpu) {
        r.check(false, label, error);
        return std::nullopt;
    }
    Report::progress(label + ": " + std::to_string(run.domain.nx()) + "x" + std::to_string(run.domain.ny()) + "x" +
                     std::to_string(run.domain.nz()) + " cells, tau " + fmt("%.4f", run.tau) + ", time step " + fmt("%.3g", run.dt) + " s");
    CylinderResult res = runCylinder(*gpu, run, [&](const std::string& s) { Report::progress("  " + s); });

    std::string file = "cylinder_" + std::string(setup.which == CylinderCase::Dfg2D1 ? "2d1" : setup.which == CylinderCase::Dfg2D2 ? "2d2" : "3d1z") +
                       "_n" + std::to_string(setup.cellsPerDiameter) + (setup.smagorinsky > 0 ? "_les" : "") + ".csv";
    std::ofstream csv(outDir / file);
    csv << "time_s,cd,cl\n";
    for (const auto& smp : res.samples) csv << smp.t << "," << smp.cd << "," << smp.cl << "\n";
    return res;
}

std::string runStats(const CylinderResult& res) {
    return std::to_string(res.steps) + " steps (" + fmt("%.2f", res.simulatedSeconds) + " s simulated) in " + fmt("%.0f", res.wallSeconds) +
           " s" + (res.finished ? "" : "; " + res.note);
}

bool reportSteady(Report& r, const CylinderSetup& setup, const CylinderResult& res, bool marks) {
    const bool is3d = setup.which == CylinderCase::Dfg3D1Z;
    std::string detail;
    bool pass;
    if (!is3d) {
        detail = "Cd " + range(res.cd, 5.57, 5.59, "%.4f") + " " + percent(res.cd, 5.58) + " vs 5.58; Cl " + range(res.cl, 0.0104, 0.0110, "%.4f") +
                 "; dP " + range(res.deltaP, 0.1172, 0.1176, "%.4f") + " Pa; " + runStats(res);
        pass = res.finished && std::abs(res.cd - 5.58) <= 0.01 * 5.58;
    } else {
        detail = "Cd " + range(res.cd, 6.05, 6.25, "%.4f") + "; Cl " + range(res.cl, 0.008, 0.010, "%.4f") + "; dP " +
                 range(res.deltaP, 0.165, 0.175, "%.4f") + " Pa; " + runStats(res);
        pass = res.finished && res.cd >= 6.05 && res.cd <= 6.25;
    }
    if (marks) r.check(pass, caseLabel(setup) + (is3d ? " (pass: Cd inside 6.05-6.25)" : " (pass: Cd within 1%)"), detail);
    else r.info(caseLabel(setup), detail);
    return pass;
}

bool reportShedding(Report& r, const CylinderSetup& setup, const CylinderResult& res, bool marks) {
    const std::string detail = "St " + range(res.strouhal, 0.295, 0.305, "%.4f") + " " + percent(res.strouhal, 0.300) + "; Cd max " +
                               range(res.cd, 3.22, 3.24, "%.4f") + " " + percent(res.cd, 3.23) + "; Cl max " + range(res.cl, 0.99, 1.01, "%.4f") +
                               " " + percent(res.cl, 1.00) + "; mean Cd " + fmt("%.4f", res.cdMean) + "; " + runStats(res);
    const bool pass = res.finished && std::abs(res.strouhal - 0.300) <= 0.02 * 0.300 && std::abs(res.cd - 3.23) <= 0.02 * 3.23 &&
                      std::abs(res.cl - 1.00) <= 0.05;
    if (marks) r.check(pass, caseLabel(setup) + " (pass: St, Cd max within 2%, Cl max within 5%)", detail);
    else r.info(caseLabel(setup), detail);
    return pass;
}

}  // namespace

// Sphere made of triangles in a uniform stream at Re 100 (steady, axisymmetric).
// Reference: the standard sphere drag curve, Schiller & Naumann (1933),
// Cd = 24/Re (1 + 0.15 Re^0.687) = 1.092 at Re 100, good to about 5%.
// Sides wrap around (a square array of spheres 10 diameters apart: 0.8% blockage).
bool runSphere(Report& r, const std::filesystem::path& shaderDir, double latticeSpeed) {
    const int D = 16;
    const double Re = 100.0, u = latticeSpeed;
    LbmConfig c;
    c.nx = 12 * D + 1;
    c.ny = c.nz = 10 * D;  // spheres 10 diameters apart through the wrap-around sides: 0.8% blockage
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = c.edgeZ = Edge::Periodic;
    c.tau = 0.5 + 3.0 * u * D / Re;
    c.spongeCells = (c.nx - static_cast<int>(3.5 * D)) / 3;  // soaks up the start-up sound waves and calms the wake
    c.spongeTau = 1.0;
    c.inletSpongeCells = D;
    LbmDomain d(c);
    d.setInletProfile([u](double, double) { return glm::dvec3(u, 0.0, 0.0); });
    d.setInitialVelocity([u](double, double, double) { return glm::dvec3(u, 0.0, 0.0); });
    std::vector<glm::dvec3> v;
    std::vector<std::uint32_t> idx;
    makeSphereMesh({3.5 * D, 0.5 * (c.ny - 1), 0.5 * (c.nz - 1)}, 0.5 * D, 96, v, idx);
    auto mesh = std::make_shared<MeshShape>(v, idx);
    const std::size_t tris = mesh->triangleCount();
    d.addShape(mesh);
    d.finalize();
    std::string error;
    auto gpu = LbmGpu::create(d, shaderDir, error);
    const std::string what = "Sphere from a triangle mesh, Re 100, " + std::to_string(D) + " cells per diameter (pass: Cd within 5% of 1.092)";
    if (!gpu) {
        r.check(false, what, "GPU solver failed: " + error);
        return false;
    }
    Report::progress("Sphere, Re 100: " + std::to_string(c.nx) + "x" + std::to_string(c.ny) + "x" + std::to_string(c.nz) + " cells, tau " +
                     fmt("%.4f", c.tau) + ", " + std::to_string(tris) + " triangles");
    const auto t0 = Clock::now();
    const double coef = 2.0 / (u * u * std::numbers::pi * D * D / 4.0);
    const int sample = 100;
    const auto minSteps = static_cast<std::uint64_t>(4.0 * c.nx / u);  // four trips through the tunnel
    const std::uint64_t maxSteps = 3 * minSteps;
    std::vector<double> cds;
    bool converged = false;
    const auto window = static_cast<std::size_t>(c.nx / u / sample);  // samples in one trip through the tunnel
    while (gpu->steps() < maxSteps) {
        gpu->step(sample);
        const glm::dvec3 f = gpu->surfaceForce();
        if (!std::isfinite(f.x)) break;
        cds.push_back(coef * f.x);
        if (gpu->steps() % 10000 == 0) Report::progress("  step " + std::to_string(gpu->steps()) + ", Cd = " + fmt("%.5f", cds.back()));
        // Settled when the average over one trip of air through the tunnel
        // agrees with the trip before to 0.3% (sound waves keep the
        // instantaneous value wobbling).
        if (gpu->steps() >= minSteps && cds.size() >= 2 * window) {
            const double a = std::accumulate(cds.end() - 2 * window, cds.end() - window, 0.0) / window;
            const double b = std::accumulate(cds.end() - window, cds.end(), 0.0) / window;
            if (std::abs(b - a) <= 0.003 * std::abs(b)) {
                converged = true;
                break;
            }
        }
    }
    const double cd = cds.size() >= window ? std::accumulate(cds.end() - window, cds.end(), 0.0) / window : 0.0;
    const double ref = 24.0 / Re * (1.0 + 0.15 * std::pow(Re, 0.687));
    const glm::dvec3 f = gpu->surfaceForce();
    const bool pass = converged && std::abs(cd - ref) <= 0.05 * ref;
    r.check(pass, what,
            "Cd " + fmt("%.4f", cd) + " (average over one trip through the tunnel) " + percent(cd, ref) + " vs " + fmt("%.3f", ref) + "; side force " + fmt("%.1e", std::hypot(f.y, f.z) / std::max(std::abs(f.x), 1e-30)) +
                " of drag; " + std::to_string(gpu->steps()) + " steps in " +
                fmt("%.0f", std::chrono::duration<double>(Clock::now() - t0).count()) + " s" + (converged ? "" : " (did not settle)"));
    return pass;
}

// NACA 0012 at zero angle, Re 1000, in a one-cell-thick (2D) tunnel. A
// thick-air airfoil case like the ones the tunnel runs for real wings.
// Reference: CD = 0.119, where a hybrid lattice Boltzmann study and XFOIL
// agree (arXiv:2006.10487, Table 1).
bool runAirfoil2d(Report& r, const std::filesystem::path& shaderDir) {
    const int C = 120;  // cells per chord (80 gave +6.0%, 120 gives +2.4%: closing in on 0.119 as the grid gets finer)
    const double Re = 1000.0, u = 0.05, ref = 0.119;
    LbmConfig c;
    c.nx = 13 * C;  // 4 chords ahead, 8 behind
    c.ny = 10 * C;  // airfoils 10 chords apart through the wrap-around sides (20 apart gave the same CD)
    c.nz = 1;
    c.edgeX = EdgeX::InletOutlet;
    c.edgeY = c.edgeZ = Edge::Periodic;
    c.tau = 0.5 + 3.0 * u * C / Re;
    c.spongeCells = 3 * C;
    c.spongeTau = 1.0;
    c.inletSpongeCells = C;
    c.absorb = 0.02;
    c.regularize = ShapeTunnelSetup{}.regularize;  // as in the wing tunnel
    c.spongeVelocity = glm::dvec3(u, 0.0, 0.0);
    LbmDomain d(c);
    d.setInletProfile([u](double, double) { return glm::dvec3(u, 0.0, 0.0); });
    d.setInitialVelocity([u](double, double, double) { return glm::dvec3(u, 0.0, 0.0); });

    // Outline extruded through the slab (end caps well outside it).
    std::vector<glm::dvec2> outline = naca4Outline(Naca4Params{0.0, 0.0, 0.12, true}, 201);
    if (outline.size() > 1 && glm::length(outline.front() - outline.back()) < 1e-12) outline.pop_back();
    const glm::dvec2 at(4.0 * C, 0.5 * c.ny - 0.5);
    std::vector<glm::dvec3> v;
    std::vector<std::uint32_t> idx;
    const auto n = static_cast<std::uint32_t>(outline.size());
    for (const double z : {-3.0, 4.0})
        for (const auto& p : outline) v.emplace_back(at.x + C * p.x, at.y + C * p.y, z);
    v.emplace_back(at.x + 0.3 * C, at.y, -3.0);  // cap centres (the section is convex)
    v.emplace_back(at.x + 0.3 * C, at.y, 4.0);
    for (std::uint32_t k = 0; k < n; ++k) {
        const std::uint32_t k1 = (k + 1) % n;
        idx.insert(idx.end(), {k, k1, n + k1, k, n + k1, n + k, 2 * n, k1, k, 2 * n + 1, n + k, n + k1});
    }
    d.addShape(std::make_shared<MeshShape>(v, idx));
    d.finalize();
    std::string error;
    auto gpu = LbmGpu::create(d, shaderDir, error);
    const std::string what = "NACA 0012 airfoil, Re 1000, 0 deg, " + std::to_string(C) + " cells per chord, 2D (pass: CD within 5% of 0.119)";
    if (!gpu) {
        r.check(false, what, "GPU solver failed: " + error);
        return false;
    }
    Report::progress("Airfoil, Re 1000: " + std::to_string(c.nx) + "x" + std::to_string(c.ny) + " cells, tau " + fmt("%.4f", c.tau));
    const auto t0 = Clock::now();
    const double coef = 2.0 / (u * u * C * c.nz);
    const int sample = 100;
    const auto minSteps = static_cast<std::uint64_t>(2.0 * c.nx / u);
    const std::uint64_t maxSteps = 4 * minSteps;
    const auto window = static_cast<std::size_t>(c.nx / u / sample / 2);  // half a trip through the tunnel
    std::vector<double> cds, cls;
    bool converged = false;
    while (gpu->steps() < maxSteps) {
        gpu->step(sample);
        const glm::dvec3 f = gpu->surfaceForce();
        if (!std::isfinite(f.x)) break;
        cds.push_back(coef * f.x);
        cls.push_back(coef * f.y);
        if (gpu->steps() % 10000 == 0) Report::progress("  step " + std::to_string(gpu->steps()) + ", CD = " + fmt("%.5f", cds.back()));
        if (gpu->steps() >= minSteps && cds.size() >= 2 * window) {
            const double a = std::accumulate(cds.end() - 2 * window, cds.end() - window, 0.0) / window;
            const double b = std::accumulate(cds.end() - window, cds.end(), 0.0) / window;
            if (std::abs(b - a) <= 0.002 * std::abs(b)) {
                converged = true;
                break;
            }
        }
    }
    const double cd = cds.size() >= window ? std::accumulate(cds.end() - window, cds.end(), 0.0) / window : 0.0;
    const double cl = cls.size() >= window ? std::accumulate(cls.end() - window, cls.end(), 0.0) / window : 0.0;
    const bool pass = converged && std::abs(cd - ref) <= 0.05 * ref;
    r.check(pass, what,
            "CD " + fmt("%.4f", cd) + " " + percent(cd, ref) + " vs 0.119; CL " + fmt("%.4f", cl) + " (should be 0); " + std::to_string(gpu->steps()) +
                " steps in " + fmt("%.0f", std::chrono::duration<double>(Clock::now() - t0).count()) + " s" + (converged ? "" : " (did not settle)"));
    return pass;
}

// Where the air moves fastest, for finding out where a run breaks down.
std::string fastestCell(LbmGpu& gpu, const lbm::LbmDomain& d, const ShapeTunnelRun& run) {
    static constexpr int cx[19] = {0, 1, -1, 0, 0, 0, 0, 1, -1, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0};
    static constexpr int cy[19] = {0, 0, 0, 1, -1, 0, 0, 1, -1, 0, 0, 1, -1, -1, 1, 0, 0, 1, -1};
    static constexpr int cz[19] = {0, 0, 0, 0, 0, 1, -1, 0, 0, 1, -1, 1, -1, 0, 0, -1, 1, -1, 1};
    std::vector<float> f;
    gpu.readDistributions(f);
    const std::size_t n = d.cellCount();
    double best = 0.0;
    std::size_t at = 0;
    for (std::size_t c = 0; c < n; ++c) {
        double jx = 0.0, jy = 0.0, jz = 0.0;
        for (std::size_t i = 1; i < 19; ++i) {
            const double v = f[i * n + c];
            jx += cx[i] * v, jy += cy[i] * v, jz += cz[i] * v;
        }
        const double speed = std::sqrt(jx * jx + jy * jy + jz * jz);
        if (speed > best && std::isfinite(speed)) best = speed, at = c;
    }
    const auto nx = static_cast<std::size_t>(d.nx()), ny = static_cast<std::size_t>(d.ny());
    return "fastest air " + fmt("%.2f", best / run.latticeSpeed) + "x the wind at cell (" + std::to_string(at % nx) + ", " +
           std::to_string(at / nx % ny) + ", " + std::to_string(at / nx / ny) + "); the shape spans (" + fmt("%.1f", run.shapeLo.x) + ", " +
           fmt("%.1f", run.shapeLo.y) + ", " + fmt("%.1f", run.shapeLo.z) + ") to (" + fmt("%.1f", run.shapeHi.x) + ", " +
           fmt("%.1f", run.shapeHi.y) + ", " + fmt("%.1f", run.shapeHi.z) + ")";
}

// A design's wing in the tunnel for
// 12 chord lengths of air, with the app's settings. Checks it stays stable;
// the lift it reports is experimental (not yet validated) and shown next to
// the rough formula for information only.
bool runWing(Report& r, const std::filesystem::path& shaderDir, std::size_t cells, const Project& project, const std::string& name) {
    const ProjectResults res = evaluate(project);
    ShapeTunnelSetup setup;
    setup.angleOfAttack = project.conditions.angleOfAttack;
    setup.pivot = project.main().position + glm::dvec3(0.25 * project.main().wing.rootChord, 0.0, 0.0);
    setup.airspeed = project.conditions.airspeed;
    setup.density = res.air.density;
    setup.kinematicViscosity = res.air.kinematicViscosity;
    setup.referenceArea = res.referenceArea;
    setup.halfModel = std::all_of(project.parts.begin(), project.parts.end(), [](const Part& p) { return p.mirror; });
    setup.cellBudget = cells;
    const ShapeTunnelRun run = buildShapeTunnel(res.wingMesh, setup);
    const auto& d = run.domain;
    std::string error;
    auto gpu = LbmGpu::create(d, shaderDir, error);
    const double reMac = run.tunnelReynoldsPerMetre * res.geometry.meanAeroChord;
    const std::string what = name + " at " + fmt("%.0f", setup.angleOfAttack) + " deg, " + std::to_string(d.nx()) + "x" + std::to_string(d.ny()) + "x" + std::to_string(d.nz()) +
                             " cells, tunnel Re " + fmt("%.0f", reMac) + " (pass: stays stable for 12 chord lengths)";
    if (!gpu) {
        r.check(false, what, "GPU solver failed: " + error);
        return false;
    }
    Report::progress("Wing: " + what + ", tau " + fmt("%.6f", run.tau) + ", Cs " + fmt("%.2f", setup.smagorinsky) + ", magic " +
                     fmt("%.4f", setup.magic) + ", ramp " + fmt("%.1f", setup.rampChords) + " chords");
    const auto t0 = Clock::now();
    const double chordCells = run.shapeHi.x - run.shapeLo.x;
    const auto stepsPerChord = static_cast<std::uint64_t>(chordCells / run.latticeSpeed);
    const double q = 0.5 * run.density * run.airspeed * run.airspeed;
    double sumL = 0.0, sumD = 0.0;
    int count = 0;
    bool stable = true;
    for (int chord = 1; chord <= 12 && stable; ++chord) {
        for (std::uint64_t k = 0; k < stepsPerChord; k += 20) {
            gpu->setInletScale(run.inletScale(gpu->steps()));
            gpu->step(20);
            const glm::dvec3 f = gpu->surfaceForce() * run.forceScale();
            if (!std::isfinite(f.x) || !std::isfinite(f.z)) {
                stable = false;
                break;
            }
            if (chord > 10) {  // average over the last 2 chord lengths
                sumL += f.z;
                sumD += f.x;
                ++count;
            }
        }
        if (stable) {
            const glm::dvec3 f = gpu->surfaceForce() * run.forceScale();
            Report::progress("  " + std::to_string(chord) + " chords: CL " + fmt("%.3f", f.z / (q * run.referenceArea)) + ", CD " +
                             fmt("%.4f", f.x / (q * run.referenceArea)) + "; " + fastestCell(*gpu, d, run));
        } else {
            Report::progress("  broke in chord " + std::to_string(chord));
        }
    }
    const double cl = count ? sumL / count / (q * run.referenceArea) : 0.0;
    const double cd = count ? sumD / count / (q * run.referenceArea) : 0.0;
    const double est = roughWingLift(project, res.geometry);
    r.check(stable, what,
            stable ? "in thick air: CL " + fmt("%.3f", cl) + " (rough formula " + fmt("%.3f", est) + ", " + percent(cl, est) + "), CD " + fmt("%.4f", cd) +
                         ", lift " + fmt("%.1f", cl * q * run.referenceArea) + " N; " + std::to_string(gpu->steps()) + " steps in " +
                         fmt("%.0f", std::chrono::duration<double>(Clock::now() - t0).count()) + " s"
                   : "became unstable after " + std::to_string(gpu->steps()) + " steps");
    return stable;
}

int runValidation(const ValidateOptions& options) {
    std::error_code ec;
    std::filesystem::create_directories(options.outDir, ec);
    Report r(options.outDir / "lbm_report.md");
    if (!r.ok()) {
        std::fprintf(stderr, "Cannot write to %s\n", paths::toUtf8(options.outDir).c_str());
        return 2;
    }
    if (!glfwInit()) {
        r.line("Could not start GLFW.");
        return 2;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "Aerowright validation", nullptr, nullptr);
    if (!window) {
        r.line("Could not create an OpenGL 4.6 context.");
        glfwTerminate();
        return 2;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGL(glfwGetProcAddress)) {
        r.line("Could not load OpenGL.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 2;
    }
    const std::filesystem::path shaderDir = paths::executableDir() / "shaders";
    const GpuLimits limits = queryGpuLimits();

    r.line("# Aerowright particle tunnel validation");
    r.line();
    r.line(std::string("- GPU: ") + reinterpret_cast<const char*>(glGetString(GL_RENDERER)) + ", OpenGL " +
           reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    r.line("- Largest storage buffer: " + std::to_string(limits.maxStorageBlockBytes >> 20) + " MB; storage buffers per shader: " +
           std::to_string(limits.maxStorageBlocks));
    r.line("- Suite: " + options.suite + ", cylinder inflow speed " + fmt("%.3f", options.latticeSpeed) + " (lattice units)");
    r.line();
    r.line("| Result | Check | Detail |");
    r.line("|---|---|---|");

    const auto start = Clock::now();
    const std::string& suite = options.suite;
    const bool gpuChecks = suite == "lbm-gpu" || suite == "lbm" || suite == "lbm-full";
    std::vector<int> grids2d;
    if (suite == "lbm-2d20") grids2d = {20};
    if (suite == "lbm") grids2d = {20, 40};
    if (suite == "lbm-full") grids2d = {20, 40, 80};
    const bool run3d = suite == "lbm" || suite == "lbm-full";
    const bool sphere = suite == "lbm" || suite == "lbm-full" || suite == "lbm-sphere";
    const bool wing = suite == "lbm" || suite == "lbm-full" || suite == "lbm-wing";
    const bool airfoil = suite == "lbm" || suite == "lbm-full" || suite == "lbm-airfoil";
    if (!gpuChecks && grids2d.empty() && !sphere && !wing && !airfoil && suite != "lbm-wings") {
        r.line("Unknown suite '" + suite + "'. Use lbm-gpu, lbm-2d20, lbm-sphere, lbm-airfoil, lbm-wing, lbm-wings, lbm or lbm-full.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 2;
    }

    if (gpuChecks) {
        compareSolvers(r, "cylinder in a 2D tunnel", compareCylinderTunnel(), shaderDir);
        compareSolvers(r, "3D duct with cylinder, turbulence model and outlet sponge on", compareDuct3d(), shaderDir);  // (sponges on)
        compareSolvers(r, "periodic box with body force", comparePeriodicForced(), shaderDir);
        compareSolvers(r, "half tunnel with mirror edges (half model)", compareMirror(), shaderDir);
        compareSolvers(r, "half tunnel, regularized collision", compareMirror(true), shaderDir);
        compareSolvers(r, "periodic box with body force, regularized collision", comparePeriodicForced(true), shaderDir);
        measureSpeed(r, shaderDir, 0.0);
        measureSpeed(r, shaderDir, 0.1);
    }

    // Cylinder benchmarks. Pass marks apply on the finest grid; coarser grids are shown for the grid check.
    std::vector<CylinderResult> shedding;  // 2D-2, one per grid
    for (std::size_t g = 0; g < grids2d.size(); ++g) {
        const bool finest = g + 1 == grids2d.size();
        const CylinderSetup s1{CylinderCase::Dfg2D1, grids2d[g], options.latticeSpeed, 0.0};
        if (auto res = runCase(r, s1, shaderDir, options.outDir)) reportSteady(r, s1, *res, finest);
        const CylinderSetup s2{CylinderCase::Dfg2D2, grids2d[g], options.latticeSpeed, 0.0};
        if (auto res = runCase(r, s2, shaderDir, options.outDir)) {
            reportShedding(r, s2, *res, finest);
            shedding.push_back(*res);
        }
    }
    if (!shedding.empty() && grids2d.size() > 1) {
        // Turbulence model on, coarsest grid: a laminar flow should barely notice it.
        const CylinderSetup les{CylinderCase::Dfg2D2, grids2d[0], options.latticeSpeed, 0.1};
        if (auto res = runCase(r, les, shaderDir, options.outDir)) {
            const CylinderResult& base = shedding.front();
            const double dSt = std::abs(res->strouhal - base.strouhal) / base.strouhal;
            const double dCd = std::abs(res->cd - base.cd) / base.cd;
            r.check(res->finished && dSt < 0.02 && dCd < 0.02, caseLabel(les) + " vs off (pass: under 2% change)",
                    "St changes " + fmt("%.2f", 100 * dSt) + "%, Cd max " + fmt("%.2f", 100 * dCd) + "%; Cl max " + fmt("%.4f", res->cl) +
                        " vs " + fmt("%.4f", base.cl));
        }
    }
    if (shedding.size() == grids2d.size() && shedding.size() >= 2) {
        std::string detail;
        for (std::size_t g = 0; g < shedding.size(); ++g)
            detail += (g ? "; " : "") + std::to_string(grids2d[g]) + " cells: St " + fmt("%.4f", shedding[g].strouhal) + ", Cd max " +
                      fmt("%.4f", shedding[g].cd) + ", Cl max " + fmt("%.4f", shedding[g].cl);
        if (shedding.size() >= 3) {
            bool settles = true;
            for (double CylinderResult::*f : {&CylinderResult::strouhal, &CylinderResult::cd, &CylinderResult::cl}) {
                const double d1 = std::abs(shedding[1].*f - shedding[0].*f), d2 = std::abs(shedding[2].*f - shedding[1].*f);
                if (d2 > d1 && d2 > 1e-3 * std::abs(shedding[2].*f)) settles = false;
            }
            r.check(settles, "Grid check, 2D-2 (pass: changes shrink as the grid gets finer)", detail);
        } else {
            r.info("Grid check, 2D-2", detail);
        }
    }
    if (run3d) {
        const CylinderSetup s3{CylinderCase::Dfg3D1Z, 20, options.latticeSpeed, 0.0};
        if (auto res = runCase(r, s3, shaderDir, options.outDir)) reportSteady(r, s3, *res, true);
    }
    // tau must stay well above 1/2 in 3D: 0.05 gives tau 0.524 at 16 cells per diameter (0.02 drifted and went unstable).
    if (sphere) runSphere(r, shaderDir, 0.05);
    if (airfoil) runAirfoil2d(r, shaderDir);
    if (wing) runWing(r, shaderDir, 4'000'000, Project{}, "Default wing");  // same settings as the app's wing test
    if (suite == "lbm-wings") {
        const auto& list = designTemplates();
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            Project p = makeDesign(i);
            if (p.firstBody() || (options.wing >= 0 && options.wing != i)) continue;
            const std::string name = list[static_cast<std::size_t>(i)].name;
            const std::vector<double> pitches = options.pitch < 1e8 ? std::vector<double>{options.pitch} : std::vector<double>{6.0, 25.0};
            for (const double pitch : pitches) {
                p.conditions.angleOfAttack = pitch;
                runWing(r, shaderDir, options.cells, p, name);
            }
        }
    }

    r.line();
    r.line(std::string("**") + (r.failures() == 0 ? "All checks passed" : std::to_string(r.failures()) + " check(s) failed") + "** in " +
           fmt("%.0f", std::chrono::duration<double>(Clock::now() - start).count()) + " s.");

    glfwDestroyWindow(window);
    glfwTerminate();
    return r.failures() == 0 ? 0 : 1;
}

}  // namespace aw
