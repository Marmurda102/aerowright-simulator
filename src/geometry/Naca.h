#pragma once
// NACA 4-digit airfoils, made from the published formulas (Abbott & von
// Doenhoff, "Theory of Wing Sections", 1959). Parameters are real numbers, not
// just the digits, so a 12.1 % thick section is as valid as a 12 % one.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>

namespace aw {

struct Naca4Params {
    double maxCamber = 0.0;          // m: max camber as a fraction of chord (2412 -> 0.02)
    double maxCamberPosition = 0.0;  // p: where it sits, fraction of chord (2412 -> 0.4)
    double thickness = 0.12;         // t: max thickness, fraction of chord (2412 -> 0.12)
    bool closedTrailingEdge = true;  // sharp edge (-0.1036 coefficient) instead of the open original
};

// "2412" -> {0.02, 0.4, 0.12}. Accepts an optional "NACA" prefix and spaces.
// Returns nothing if the text isn't a valid 4-digit code.
std::optional<Naca4Params> parseNaca4(std::string_view code);

// Back to the code, e.g. "2412". Rounds to the nearest digit.
std::string naca4Code(const Naca4Params& params);

// Half-thickness y_t at chord position x (both as fractions of chord).
double naca4Thickness(const Naca4Params& params, double x);

// Camber line height y_c and its slope dy_c/dx at x.
double naca4Camber(const Naca4Params& params, double x);
double naca4CamberSlope(const Naca4Params& params, double x);

// Outline points, unit chord, Selig order: trailing edge -> upper surface ->
// leading edge -> lower surface -> trailing edge. pointsPerSide uses cosine
// spacing so points bunch up at the nose and tail, where the flow changes most.
// Total points = 2 * pointsPerSide - 1 (the leading edge point is shared).
std::vector<glm::dvec2> naca4Outline(const Naca4Params& params, int pointsPerSide = 121);

}  // namespace aw
