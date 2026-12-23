#pragma once
// The wind tunnel's timed test: sweeps one setting (angle, airspeed or
// altitude) from one value to another over a chosen time, recording the
// lift and drag about 20 times a second, then exports the data.

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/Aero.h"
#include "app/Project.h"

namespace aw {

enum class SweepWhat { Angle = 0, Airspeed = 1, Altitude = 2 };
const char* sweepName(SweepWhat what);
const char* sweepUnit(SweepWhat what);

struct TestSample {
    double time = 0.0;                         // [s] since the test started
    double angle = 0.0, airspeed = 0.0, altitude = 0.0;  // [deg], [m/s], [m]
    double density = 0.0, reynolds = 0.0;      // [kg/m^3], main wing mean chord
    double lift = 0.0, drag = 0.0, inducedDrag = 0.0, profileDrag = 0.0;  // [N]
    double bodyDrag = 0.0;                     // the bodies' and engine casings' share [N]
    double moment = 0.0;                       // [N m]
    double cl = 0.0, cd = 0.0, cm = 0.0;
    double stalledShare = 0.0;                 // 0..1
    [[nodiscard]] double swept(SweepWhat what) const;
};

class TunnelTest {
public:
    // Starts a sweep. base: the flow at the project's conditions.
    // points: how many samples to take from one end to the other (0: 20 a second).
    void start(const Project& project, const aero::FlowConditions& base, double meanChord, int points = 0);
    void stop();
    // Shows every sample due by `elapsed` seconds since start. The samples
    // are worked out ahead on a worker thread (started on the first call,
    // with its own copy of the model), so the screen never waits for them.
    // Returns true if any was added.
    bool advance(const AeroModel& model, double elapsed);
    // Records everything at once (for automated screenshots).
    void runAll(const AeroModel& model);
    // The graphs beside the tunnel: records the sweep started here on a few
    // threads in four passes, each twice as fine as the last, and hands over
    // the points so far after each one. Once `stop` is set it ends after the
    // pass it's on. Returns true if it recorded every point.
    bool runCurve(const AeroModel& model, const std::atomic<bool>& stop, const std::function<void(const TunnelTest&)>& publish) const;

    [[nodiscard]] bool running() const { return running_; }
    [[nodiscard]] double duration() const { return duration_; }
    [[nodiscard]] SweepWhat what() const { return what_; }
    [[nodiscard]] const std::vector<TestSample>& samples() const { return samples_; }
    [[nodiscard]] bool empty() const { return samples_.empty(); }
    // The conditions of the last sample (the picture follows the test while it runs).
    [[nodiscard]] const aero::FlowConditions& currentFlow() const { return current_; }
    [[nodiscard]] const aero::AeroResult& currentResult() const { return last_; }
    // Value of the swept setting at time t.
    [[nodiscard]] double valueAt(double t) const;

    [[nodiscard]] std::string toCsv() const;
    [[nodiscard]] std::string toJson(const std::string& designName) const;

    static constexpr double kSampleRate = 20.0;  // samples per second of a timed test

private:
    struct Worker;
    TestSample sampleAt(const AeroModel& model, double t);
    // One sample, without changing the test (safe on another thread).
    [[nodiscard]] TestSample compute(const AeroModel& model, double t, aero::FlowConditions& flow, aero::AeroResult& result) const;
    std::shared_ptr<Worker> worker_;
    SweepWhat what_ = SweepWhat::Angle;
    double from_ = 0.0, to_ = 0.0, duration_ = 10.0, rate_ = kSampleRate;
    double temperatureOffset_ = 0.0, meanChord_ = 1.0;
    double angle_ = 0.0, airspeed_ = 0.0, altitude_ = 0.0;  // the settings that stay put
    aero::FlowConditions base_, current_;
    aero::AeroResult last_;
    std::vector<TestSample> samples_;
    bool running_ = false;
};

}  // namespace aw
