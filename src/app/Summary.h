#pragma once
// The wind tunnel's results in a sentence or two of plain words: what is
// high, what is low, and what that means for the design.

#include <string>

#include "app/DisplayUnits.h"
#include "app/Flight.h"
#include "app/Project.h"
#include "app/TunnelTest.h"
#include "solvers/aero/Vlm.h"

namespace aw {

// "1.2 kN", "84.3 N", "0.52 N".
// Reads a number someone typed, ignoring commas and any unit after it
// ("8,041 m" -> 8041). False if there is no number.
bool readNumber(const std::string& text, double& value);

std::string forceText(double newtons);
// "1,311 kg", "2.4 kg", "0.15 kg".
std::string massText(double kg);

// Whether it flies at this speed and pitch, in one short line. flight may be null.
std::string describeNow(const Project& project, const aero::AeroResult& result, const FlightNumbers* flight);

// What a test shows, in one short line. Empty if it recorded nothing.
std::string describeCurve(const Project& project, const TunnelTest& test, const DisplayUnits& units = {});

}  // namespace aw
