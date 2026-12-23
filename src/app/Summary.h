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

// How good a lift / drag ratio is, for a wing alone or a whole plane:
// "low", "fair", "good" or "very high".
const char* liftDragRating(double liftOverDrag, bool wholePlane);

// The numbers right now, in a sentence or two. flight may be null.
std::string describeNow(const Project& project, const aero::AeroResult& result, const FlightNumbers* flight, const DisplayUnits& units = {});

// What a finished test showed, in a sentence or two. Empty if it recorded nothing.
std::string describeTest(const Project& project, const TunnelTest& test, const DisplayUnits& units = {});

// The same in a short line, for the graphs that keep themselves up to date.
std::string describeCurve(const Project& project, const TunnelTest& test, const DisplayUnits& units = {});

}  // namespace aw
