#pragma once
// Makes airfoils from their NACA number, such as 2412, with the published formulas (Abbott and von
// Doenhoff, "Theory of Wing Sections", 1959). Values in between work too, like 12.1% thick.
// All lengths are shares of the chord, the distance from the front edge to the back edge.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>

namespace aw {

struct Naca4Params {
    double maxCamber = 0.0;          // how curved it is (2412: 0.02)
    double maxCamberPosition = 0.0;  // where the curve is highest (2412: 0.4)
    double thickness = 0.12;         // how thick it is (2412: 0.12)
    bool closedTrailingEdge = true;  // close the gap the original formula leaves at the back edge
};

// Reads a number such as "2412" or "NACA 2412". Gives nothing back if it isn't one.
std::optional<Naca4Params> parseNaca4(std::string_view code);

// The number again, such as "2412", rounded to the nearest digit.
std::string naca4Code(const Naca4Params& params);

// Half the thickness at x.
double naca4Thickness(const Naca4Params& params, double x);

// The middle line's height at x, and how steep it is.
double naca4Camber(const Naca4Params& params, double x);
double naca4CamberSlope(const Naca4Params& params, double x);

// Points around the outline: from the back edge over the top to the front, then back underneath.
// They sit closer together at both ends, where the air changes most.
// The front point is shared, so there are 2 * pointsPerSide - 1 of them.
std::vector<glm::dvec2> naca4Outline(const Naca4Params& params, int pointsPerSide = 121);

}  // namespace aw
