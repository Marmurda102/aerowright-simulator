#pragma once
// The standard check for a flow solver: laminar flow around a cylinder,
// Schäfer & Turek (1996), "Benchmark computations of laminar flow around a
// cylinder" (DFG benchmark). Air with nu = 0.001 m^2/s, rho = 1 kg/m^3,
// cylinder D = 0.1 m in a channel 0.41 m high, parabolic inflow.
//   2D-1  Re 20, steady       2.2 m long channel, cylinder centre (0.2, 0.2)
//   2D-2  Re 100, shedding    same channel, faster inflow
//   3D-1Z Re 20, steady       0.41 x 0.41 m duct 2.5 m long, cylinder across it at x = 0.5, y = 0.2
// Builds the tunnel for any LbmSolver and measures what the paper lists.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "solvers/lbm/LbmDomain.h"
#include "solvers/lbm/LbmSolver.h"

namespace aw::lbm {

enum class CylinderCase { Dfg2D1, Dfg2D2, Dfg3D1Z };

struct CylinderSetup {
    CylinderCase which = CylinderCase::Dfg2D1;
    int cellsPerDiameter = 20;     // must be a multiple of 10 (the channel is 4.1 diameters high)
    double meanLatticeSpeed = 0.02;  // mean inflow speed in lattice units (sets the time step). 0.04 gave ~1% extra drag from compressibility
    double smagorinsky = 0.0;      // turbulence model constant (0 = off; the benchmark is laminar)
};

struct CylinderRun {
    CylinderSetup setup;
    LbmDomain domain;
    double reynolds = 0.0;
    double dx = 0.0;            // cell size [m]
    double dt = 0.0;            // time step [s]
    double meanSpeedPhys = 0.0;  // mean inflow speed [m/s]
    double meanSpeedLu = 0.0;
    double diameterLu = 0.0;
    double spanLu = 1.0;        // cylinder length in cells (1 for the 2D cases)
    double cx = 0.0, cy = 0.0;  // cylinder centre in cell coordinates
    double zMid = 0.0;          // z where pressures are read
    double tau = 0.0;
};

CylinderRun buildCylinderRun(const CylinderSetup& setup);
const char* cylinderCaseName(CylinderCase which);

// Finds the period, peaks and mean of a signal that settles into a steady
// oscillation (lift on a shedding cylinder). Feed samples in time order.
class PeriodAnalyzer {
public:
    struct Period {
        double start = 0.0, length = 0.0;  // upward zero crossings of (value - running mean)
        double max = 0.0, min = 0.0, mean = 0.0;
    };
    void add(double t, double value);
    [[nodiscard]] const std::vector<Period>& periods() const { return periods_; }
    // True once the last `count` periods agree to within the given fractions.
    [[nodiscard]] bool settled(int count, double periodTolerance, double peakTolerance) const;

private:
    std::vector<double> t_, v_;
    std::vector<Period> periods_;
    double lastCrossing_ = -1.0;
    std::size_t lastCrossingIndex_ = 0;
};

// Peak of the parabola through three equally spaced samples (b is the largest).
double parabolicPeak(double a, double b, double c);

struct CylinderSample {
    double t = 0.0;  // simulated time [s]
    double cd = 0.0, cl = 0.0;
};

struct CylinderResult {
    bool finished = false;      // settled before the time limit
    std::string note;
    double cd = 0.0;            // steady: final value; shedding: maximum
    double cl = 0.0;            // steady: final value; shedding: maximum
    double cdMean = 0.0;        // shedding: average over the last periods
    double strouhal = 0.0;      // shedding only
    double deltaP = 0.0;        // steady only: pressure in front minus behind [Pa]
    std::uint64_t steps = 0;
    double simulatedSeconds = 0.0;
    double wallSeconds = 0.0;
    std::vector<CylinderSample> samples;
};

// Runs until the forces settle (or the time limit), then measures.
// `progress` gets a short status line now and then.
CylinderResult runCylinder(LbmSolver& solver, const CylinderRun& run, const std::function<void(const std::string&)>& progress = {});

}  // namespace aw::lbm
