// Timed tests work their samples out on a background thread. These check the
// moments where that could go wrong: stopping, restarting, changing the design
// or closing while the thread is still working.

#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "app/Aero.h"
#include "app/Project.h"
#include "app/TunnelTest.h"

namespace {

aw::Project sweepOf(int design) {
    aw::Project p = aw::makeDesign(design);
    p.tunnel.testWhat = 0;
    p.tunnel.testFrom[0] = 0.0;
    p.tunnel.testTo[0] = 8.0;
    p.tunnel.testSeconds = 1.0;
    return p;
}

void startOn(aw::TunnelTest& test, aw::AeroModel& model, const aw::Project& p) {
    const aw::ProjectResults r = aw::evaluate(p);
    model.prepare(p);
    test.start(p, model.conditions(p, r), r.geometry.meanAeroChord);
}

// Plays a test to its end the way the app does, a frame at a time.
void play(aw::TunnelTest& test, const aw::AeroModel& model) {
    for (int k = 0; k < 6000 && test.running(); ++k) {
        test.advance(model, 1e9);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

}  // namespace

TEST_CASE("Restarting a timed test never mixes in the old design's numbers", "[threads]") {
    aw::AeroModel model;
    aw::TunnelTest expected;
    startOn(expected, model, sweepOf(1));
    expected.runAll(model);

    aw::TunnelTest test;
    for (int round = 0; round < 8; ++round) {
        startOn(test, model, sweepOf(0));
        test.advance(model, 0.1);  // the thread is now busy with design 0
        std::this_thread::sleep_for(std::chrono::milliseconds(round));
        if (round % 2 == 0) test.stop();
        startOn(test, model, sweepOf(1));  // same model object, new shape
        play(test, model);
        REQUIRE_FALSE(test.running());
        REQUIRE(test.samples().size() == expected.samples().size());
        for (std::size_t i = 0; i < test.samples().size(); ++i) {
            REQUIRE(std::abs(test.samples()[i].lift - expected.samples()[i].lift) < 1e-9);
            REQUIRE(std::abs(test.samples()[i].drag - expected.samples()[i].drag) < 1e-9);
        }
    }
}

TEST_CASE("Changing the design during a timed test leaves the test's numbers alone", "[threads]") {
    aw::AeroModel model;
    aw::TunnelTest expected;
    startOn(expected, model, sweepOf(0));
    expected.runAll(model);

    aw::TunnelTest test;
    startOn(test, model, sweepOf(0));
    test.advance(model, 0.0);
    for (int k = 0; k < 6; ++k) model.prepare(sweepOf(k % 6));  // edits while it works
    play(test, model);
    REQUIRE(test.samples().size() == expected.samples().size());
    for (std::size_t i = 0; i < test.samples().size(); ++i) {
        REQUIRE(std::abs(test.samples()[i].lift - expected.samples()[i].lift) < 1e-9);
    }
}

TEST_CASE("Closing a design while its timed test is working is safe", "[threads]") {
    for (int round = 0; round < 12; ++round) {
        auto model = std::make_unique<aw::AeroModel>();
        auto test = std::make_unique<aw::TunnelTest>();
        startOn(*test, *model, sweepOf(round % 6));
        test->advance(*model, 0.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(round % 4));
        model.reset();  // both gone while the thread still has work
        test.reset();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    SUCCEED("no crash");
}

TEST_CASE("The graphs' curve has the same numbers as a test, and stops when told", "[threads]") {
    const aw::Project p = sweepOf(0);
    const aw::ProjectResults r = aw::evaluate(p);
    aw::AeroModel model;
    model.prepare(p);
    aw::TunnelTest curve;
    curve.start(p, model.conditions(p, r), r.geometry.meanAeroChord, 21);
    aw::TunnelTest expected = curve;
    expected.runAll(model);
    REQUIRE(expected.samples().size() == 21);
    CHECK(std::abs(expected.samples().back().angle - 8.0) < 1e-9);

    std::atomic<bool> stop{false};
    std::vector<std::size_t> sizes;
    aw::TunnelTest last;
    REQUIRE(curve.runCurve(model, stop, [&](const aw::TunnelTest& t) {
        sizes.push_back(t.samples().size());
        // Every pass runs from end to end, in order.
        CHECK(t.samples().front().angle == expected.samples().front().angle);
        CHECK(t.samples().back().angle == expected.samples().back().angle);
        for (std::size_t i = 1; i < t.samples().size(); ++i) CHECK(t.samples()[i].angle > t.samples()[i - 1].angle);
        last = t;
    }));
    REQUIRE(sizes.size() == 4);
    REQUIRE(last.samples().size() == expected.samples().size());
    for (std::size_t i = 0; i < last.samples().size(); ++i) {
        CHECK(last.samples()[i].lift == expected.samples()[i].lift);
        CHECK(last.samples()[i].drag == expected.samples()[i].drag);
    }

    // Told to stop, it still hands over the first, rough curve.
    stop = true;
    sizes.clear();
    REQUIRE_FALSE(curve.runCurve(model, stop, [&](const aw::TunnelTest& t) { sizes.push_back(t.samples().size()); }));
    REQUIRE(sizes.size() == 1);
}
