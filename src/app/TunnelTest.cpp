#include "app/TunnelTest.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>

#include <nlohmann/json.hpp>

#include "core/Atmosphere.h"
#include "core/Parallel.h"

namespace aw {

const char* sweepName(SweepWhat what) {
    switch (what) {
        case SweepWhat::Angle: return "Pitch";
        case SweepWhat::Airspeed: return "Airspeed";
        case SweepWhat::Altitude: return "Altitude";
    }
    return "";
}

const char* sweepUnit(SweepWhat what) {
    switch (what) {
        case SweepWhat::Angle: return "deg";
        case SweepWhat::Airspeed: return "m/s";
        case SweepWhat::Altitude: return "m";
    }
    return "";
}

double TestSample::swept(SweepWhat what) const {
    switch (what) {
        case SweepWhat::Angle: return angle;
        case SweepWhat::Airspeed: return airspeed;
        case SweepWhat::Altitude: return altitude;
    }
    return 0.0;
}

// Values worked out before the screen needs them, in order.
struct TunnelTest::Worker {
    std::mutex lock;
    std::vector<TestSample> samples;
    std::vector<aero::FlowConditions> flows;
    std::vector<aero::AeroResult> results;
    std::atomic<bool> cancel{false};
};

void TunnelTest::stop() {
    running_ = false;
    if (worker_) worker_->cancel = true;
    worker_.reset();
}

void TunnelTest::start(const Project& project, const aero::FlowConditions& base, double meanChord, int points) {
    stop();
    const TunnelSettings& ts = project.tunnel;
    what_ = static_cast<SweepWhat>(std::clamp(ts.testWhat, 0, 2));
    from_ = ts.testFrom[ts.testWhat];
    to_ = ts.testTo[ts.testWhat];
    duration_ = std::clamp(ts.testSeconds, 1.0, 600.0);
    rate_ = points > 1 ? (points - 1) / duration_ : kSampleRate;
    temperatureOffset_ = project.conditions.temperatureOffset;
    angle_ = project.conditions.angleOfAttack;
    airspeed_ = project.conditions.airspeed;
    altitude_ = project.conditions.altitude;
    meanChord_ = meanChord;
    base_ = base;
    current_ = base;
    samples_.clear();
    running_ = true;
}

double TunnelTest::valueAt(double t) const { return from_ + (to_ - from_) * std::clamp(t / duration_, 0.0, 1.0); }

TestSample TunnelTest::sampleAt(const AeroModel& model, double t) { return compute(model, t, current_, last_); }

TestSample TunnelTest::compute(const AeroModel& model, double t, aero::FlowConditions& flow, aero::AeroResult& result, int cores) const {
    TestSample s;
    s.time = t;
    s.angle = angle_;
    s.airspeed = airspeed_;
    s.altitude = altitude_;
    const double v = valueAt(t);
    switch (what_) {
        case SweepWhat::Angle: s.angle = v; break;
        case SweepWhat::Airspeed: s.airspeed = v; break;
        case SweepWhat::Altitude: s.altitude = v; break;
    }
    flow = flowAt(base_, s.angle, s.airspeed, s.altitude, temperatureOffset_);
    result = model.solve(flow, cores);
    const aero::AeroResult& r = result;
    s.density = flow.density;
    s.reynolds = s.airspeed * meanChord_ / flow.kinematicViscosity;
    s.lift = r.lift;
    s.drag = r.drag;
    s.inducedDrag = r.inducedDrag;
    s.profileDrag = r.profileDrag;
    s.bodyDrag = r.bodyDrag;
    s.moment = r.pitchingMoment;
    s.cl = r.cl;
    s.cd = r.cd;
    s.cm = r.cm;
    s.stalledShare = r.stalledShare;
    return s;
}

bool TunnelTest::advance(const AeroModel& model, double elapsed) {
    if (!running_) return false;
    const int total = static_cast<int>(std::lround(duration_ * rate_));
    if (!worker_) {
        worker_ = std::make_shared<Worker>();
        TunnelTest settings = *this;  // what to test
        settings.worker_.reset();
        settings.samples_.clear();
        // Leave some of the computer's cores free, so the window stays smooth.
        const int cores = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 3, 1, 5);
        std::thread([w = worker_, settings, model, total, cores] {
            setUrgency(Urgency::Background);
            for (int i = 0; i <= total && !w->cancel; ++i) {
                aero::FlowConditions flow;
                aero::AeroResult result;
                const TestSample s = settings.compute(model, static_cast<double>(i) / settings.rate_, flow, result, cores);
                const std::lock_guard<std::mutex> hold(w->lock);
                w->samples.push_back(s);
                w->flows.push_back(flow);
                w->results.push_back(std::move(result));
            }
        }).detach();
    }
    const int due = static_cast<int>(std::floor(std::clamp(elapsed * rate_, 0.0, static_cast<double>(total))));
    bool added = false;
    {
        const std::lock_guard<std::mutex> hold(worker_->lock);
        while (static_cast<int>(samples_.size()) <= due && samples_.size() < worker_->samples.size()) {
            const std::size_t i = samples_.size();
            samples_.push_back(worker_->samples[i]);
            current_ = worker_->flows[i];
            last_ = std::move(worker_->results[i]);
            worker_->results[i] = {};
            added = true;
        }
    }
    if (static_cast<int>(samples_.size()) > total) {
        running_ = false;
        worker_.reset();
    }
    return added;
}

void TunnelTest::runAll(const AeroModel& model) {
    if (!running_) return;
    if (worker_) worker_->cancel = true;
    worker_.reset();
    const int total = static_cast<int>(std::lround(duration_ * rate_));
    while (static_cast<int>(samples_.size()) <= total) samples_.push_back(sampleAt(model, static_cast<double>(samples_.size()) / rate_));
    running_ = false;
}

bool TunnelTest::runCurve(const AeroModel& model, const std::atomic<bool>& stop, const std::function<void(const TunnelTest&)>& publish) const {
    const int total = static_cast<int>(std::lround(duration_ * rate_));
    std::vector<TestSample> all(static_cast<std::size_t>(total) + 1);
    std::vector<char> have(all.size(), 0);
    // Leave some of the computer's cores free, so the window stays smooth.
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 3, 1, 6);
    // Four rounds: every 8th point first, then every 4th, every 2nd, and the rest.
    for (int step = 8; step > 0; step /= 2) {
        if (step < 8 && stop) return false;
        std::vector<int> todo;
        for (int i = 0; i <= total; i += step) {
            if (!have[static_cast<std::size_t>(i)]) todo.push_back(i);
        }
        if (!have.back() && (todo.empty() || todo.back() != total)) todo.push_back(total);
        std::atomic<std::size_t> next{0};
        // Each core takes the next point that nobody has done yet.
        const auto work = [&] {
            setUrgency(Urgency::Background);
            for (std::size_t k = next++; k < todo.size(); k = next++) {
                aero::FlowConditions flow;
                aero::AeroResult result;
                all[static_cast<std::size_t>(todo[k])] = compute(model, static_cast<double>(todo[k]) / rate_, flow, result);
            }
        };
        std::vector<std::thread> pool;
        for (int t = 1; t < threads; ++t) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
        for (int i : todo) have[static_cast<std::size_t>(i)] = 1;

        // Hand over the points we have so far.
        TunnelTest soFar = *this;
        soFar.worker_.reset();
        soFar.running_ = false;
        soFar.samples_.clear();
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (have[i]) soFar.samples_.push_back(all[i]);
        }
        publish(soFar);
    }
    return true;
}

// A table that opens in Excel.
std::string TunnelTest::toCsv() const {
    std::string out =
        "time_s,pitch_deg,airspeed_m_s,altitude_m,air_density_kg_m3,reynolds,lift_N,drag_N,induced_drag_N,profile_drag_N,"
        "lift_to_drag,CL,CD,Cm,pitching_moment_Nm,stalled_span_share\n";
    char buf[512];
    for (const TestSample& s : samples_) {
        std::snprintf(buf, sizeof(buf), "%.3f,%.4f,%.4f,%.2f,%.6f,%.0f,%.6g,%.6g,%.6g,%.6g,%.5g,%.6g,%.6g,%.6g,%.6g,%.4f\n", s.time, s.angle,
                      s.airspeed, s.altitude, s.density, s.reynolds, s.lift, s.drag, s.inducedDrag, s.profileDrag,
                      std::abs(s.drag) > 1e-12 ? s.lift / s.drag : 0.0, s.cl, s.cd, s.cm, s.moment, s.stalledShare);
        out += buf;
    }
    return out;
}

// The same numbers for other programs, with the settings of the test.
std::string TunnelTest::toJson(const std::string& designName) const {
    using nlohmann::json;
    json rows = json::array();
    for (const TestSample& s : samples_) {
        rows.push_back({{"time_s", s.time},
                        {"pitch_deg", s.angle},
                        {"airspeed_m_s", s.airspeed},
                        {"altitude_m", s.altitude},
                        {"air_density_kg_m3", s.density},
                        {"reynolds", s.reynolds},
                        {"lift_N", s.lift},
                        {"drag_N", s.drag},
                        {"induced_drag_N", s.inducedDrag},
                        {"profile_drag_N", s.profileDrag},
                        {"CL", s.cl},
                        {"CD", s.cd},
                        {"Cm", s.cm},
                        {"pitching_moment_Nm", s.moment},
                        {"stalled_span_share", s.stalledShare}});
    }
    const json doc = {{"design", designName},
                      {"test", {{"sweep", sweepName(what_)}, {"unit", sweepUnit(what_)}, {"from", from_}, {"to", to_}, {"seconds", duration_}}},
                      {"reference", {{"area_m2", base_.referenceArea}, {"chord_m", base_.referenceChord}}},
                      {"method", "Vortex lattice over every part; each strip's lift and drag from a viscous airfoil section "
                                 "(panel method + boundary layer) at its real Reynolds number."},
                      {"samples", rows}};
    return doc.dump(2);
}

}  // namespace aw
