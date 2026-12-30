#pragma once
// A well-known test for flow programs: air flowing slowly around a cylinder. Schäfer and Turek
// published the right answers in 1996, so we can compare ours with them.
//   2D-1   slow and steady
//   2D-2   faster, so the wake swings from side to side
//   3D-1Z  slow and steady, in 3D
// The cylinder is 0.1 m wide, in a channel 0.41 m high. ("Benchmark computations of laminar flow
// around a cylinder")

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
    int cellsPerDiameter = 20;     // must be a multiple of 10, so that the channel fits the grid
    double meanLatticeSpeed = 0.02;  // average speed on the grid. Slower takes longer but is more exact: 0.04 gave about 1% too much drag
    double smagorinsky = 0.0;      // turbulence (0 = off; there is none in this test)
};

struct CylinderRun {
    CylinderSetup setup;
    LbmDomain domain;
    double reynolds = 0.0;
    double dx = 0.0;            // cell size [m]
    double dt = 0.0;            // time step [s]
    double meanSpeedPhys = 0.0;  // average speed of the air coming in [m/s]
    double meanSpeedLu = 0.0;
    double diameterLu = 0.0;
    double spanLu = 1.0;        // length of the cylinder in cells (1 in 2D)
    double cx = 0.0, cy = 0.0;  // middle of the cylinder, in cells
    double zMid = 0.0;          // where the pressures are read
    double tau = 0.0;
};

CylinderRun buildCylinderRun(const CylinderSetup& setup);
const char* cylinderCaseName(CylinderCase which);

// Finds the rhythm, the peaks and the average of a value that swings up and down.
class PeriodAnalyzer {
public:
    struct Period {
        double start = 0.0, length = 0.0;  // from one upward crossing of the average to the next
        double max = 0.0, min = 0.0, mean = 0.0;
    };
    void add(double t, double value);
    [[nodiscard]] const std::vector<Period>& periods() const { return periods_; }
    // True once the last `count` swings are nearly the same.
    [[nodiscard]] bool settled(int count, double periodTolerance, double peakTolerance) const;

private:
    std::vector<double> t_, v_;
    std::vector<Period> periods_;
    double lastCrossing_ = -1.0;
    std::size_t lastCrossingIndex_ = 0;
};

// The top of a smooth curve through three values (b is the highest).
double parabolicPeak(double a, double b, double c);

struct CylinderSample {
    double t = 0.0;  // simulated time [s]
    double cd = 0.0, cl = 0.0;
};

struct CylinderResult {
    bool finished = false;      // settled before time ran out
    std::string note;
    double cd = 0.0;            // steady: the last value; swinging: the highest
    double cl = 0.0;            // steady: the last value; swinging: the highest
    double cdMean = 0.0;        // swinging: the average
    double strouhal = 0.0;      // swinging: how fast, as a Strouhal number
    double deltaP = 0.0;        // steady: pressure in front minus behind [Pa]
    std::uint64_t steps = 0;
    double simulatedSeconds = 0.0;
    double wallSeconds = 0.0;
    std::vector<CylinderSample> samples;
};

// Runs until the forces settle or time runs out, then measures. `progress` gets a short message
// now and then.
CylinderResult runCylinder(LbmSolver& solver, const CylinderRun& run, const std::function<void(const std::string&)>& progress = {});

}  // namespace aw::lbm
