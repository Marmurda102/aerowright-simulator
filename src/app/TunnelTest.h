#pragma once
// The wind tunnel's test: changes one setting (pitch, airspeed or altitude) from one value to
// another, and records the lift and drag about 30 times a second. It can also save the results to
// a file.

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

inline constexpr double kStalling = 0.25;  // a wing is called stalling when this much of it is

struct TestSample {
    double time = 0.0;                         // [s] since the test started
    double angle = 0.0, airspeed = 0.0, altitude = 0.0;  // [deg], [m/s], [m]
    double density = 0.0, reynolds = 0.0;      // [kg/m^3], and the Reynolds number for the average chord
    double lift = 0.0, drag = 0.0, inducedDrag = 0.0, profileDrag = 0.0;  // [N]
    double bodyDrag = 0.0;                     // the bodies' and engine casings' share [N]
    double moment = 0.0;                       // [N m]
    double cl = 0.0, cd = 0.0, cm = 0.0;
    double stalledShare = 0.0;                 // 0..1
    [[nodiscard]] double swept(SweepWhat what) const;
};

class TunnelTest {
public:
    // Starts a test. base: the wind to start from. points: how many values to take (0 = 20 a
    // second).
    void start(const Project& project, const aero::FlowConditions& base, double meanChord, int points = 0);
    void stop();
    // Shows every value due by now. They are worked out ahead in the background, so the screen
    // never waits.
    // True if there were new ones.
    bool advance(const AeroModel& model, double elapsed);
    // Does the whole test at once, for pictures.
    void runAll(const AeroModel& model);
    // For the graphs beside the tunnel. Works out the curve in four rounds, each twice as fine,
    // and hands over what it has after each. Once `stop` is set, it ends after the round it is on.
    // True if it got through every point.
    bool runCurve(const AeroModel& model, const std::atomic<bool>& stop, const std::function<void(const TunnelTest&)>& publish) const;

    [[nodiscard]] bool running() const { return running_; }
    [[nodiscard]] double duration() const { return duration_; }
    [[nodiscard]] SweepWhat what() const { return what_; }
    [[nodiscard]] const std::vector<TestSample>& samples() const { return samples_; }
    [[nodiscard]] bool empty() const { return samples_.empty(); }
    // The wind at the last value, so the picture can follow the test.
    [[nodiscard]] const aero::FlowConditions& currentFlow() const { return current_; }
    [[nodiscard]] const aero::AeroResult& currentResult() const { return last_; }
    // Value of the swept setting at time t.
    [[nodiscard]] double valueAt(double t) const;

    [[nodiscard]] std::string toCsv() const;
    [[nodiscard]] std::string toJson(const std::string& designName) const;

    static constexpr double kSampleRate = 30.0;  // samples per second of a timed test

private:
    struct Worker;
    TestSample sampleAt(const AeroModel& model, double t);
    // One value, without changing the test.
    [[nodiscard]] TestSample compute(const AeroModel& model, double t, aero::FlowConditions& flow, aero::AeroResult& result,
                                     int cores = 1) const;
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
