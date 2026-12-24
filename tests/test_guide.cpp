// The guide (Help > Guide to every value) explains every value people see.

#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "app/Guide.h"

TEST_CASE("The guide explains every main value", "[guide]") {
    const auto& entries = aw::guideEntries();
    REQUIRE(entries.size() >= 60);
    std::set<std::string> seen;
    for (const auto& e : entries) {
        INFO(e.name);
        CHECK(std::string(e.what).size() > 10);
        CHECK(seen.insert(std::string(e.group) + "|" + e.name).second);  // no repeats
    }
    const auto has = [&](const char* name) {
        for (const auto& e : entries)
            if (std::string(e.name).find(name) != std::string::npos) return true;
        return false;
    };
    for (const char* name : {"Mass", "NACA code", "Max camber", "Camber position", "Thickness", "Span", "Sweep", "Dihedral", "Incidence", "Twist",
                             "Tail cone", "Tail end", "Power", "Propeller", "Thrust", "Airspeed", "Pitch", "Altitude", "Temperature offset",
                             "Lift", "Drag", "Lift / drag", "Stall", "Stall speed", "Top speed", "Climb", "Glide", "Pitch to fly level", "Reynolds number",
                             "Mach number", "Aspect ratio", "Wing area", "Dynamic pressure", "Pitching moment", "Lines", "Dots on the lines"}) {
        INFO(name);
        CHECK(has(name));
    }
}

TEST_CASE("The guide has lift and drag tips", "[guide]") {
    std::set<std::string> goals;
    for (const auto& t : aw::guideTips()) {
        goals.insert(t.goal);
        CHECK(std::string(t.how).find('\n') != std::string::npos);  // more than one idea
    }
    CHECK(goals.count("More lift") == 1);
    CHECK(goals.count("Less drag") == 1);
    CHECK(goals.count("Better lift / drag") == 1);
}
