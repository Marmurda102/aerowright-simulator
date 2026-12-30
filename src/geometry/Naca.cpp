#include "geometry/Naca.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "core/Constants.h"

namespace aw {

std::optional<Naca4Params> parseNaca4(std::string_view code) {
    std::string digits;
    for (char c : code) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            digits.push_back(c);
        } else if (!std::isspace(static_cast<unsigned char>(c)) && std::toupper(static_cast<unsigned char>(c)) != 'N' &&
                   std::toupper(static_cast<unsigned char>(c)) != 'A' && std::toupper(static_cast<unsigned char>(c)) != 'C') {
            return std::nullopt;
        }
    }
    if (digits.size() != 4) return std::nullopt;

    Naca4Params p;
    p.maxCamber = (digits[0] - '0') / 100.0;
    p.maxCamberPosition = (digits[1] - '0') / 10.0;
    p.thickness = ((digits[2] - '0') * 10 + (digits[3] - '0')) / 100.0;
    if (p.thickness <= 0.0) return std::nullopt;
    // A curved airfoil needs to say where the curve is highest, so "2012" means nothing.
    if (p.maxCamber > 0.0 && p.maxCamberPosition <= 0.0) return std::nullopt;
    return p;
}

std::string naca4Code(const Naca4Params& params) {
    const int m = static_cast<int>(std::lround(params.maxCamber * 100.0));
    const int p = static_cast<int>(std::lround(params.maxCamberPosition * 10.0));
    const int t = static_cast<int>(std::lround(params.thickness * 100.0));
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d%d%02d", std::clamp(m, 0, 9), std::clamp(p, 0, 9), std::clamp(t, 0, 99));
    return buffer;
}

double naca4Thickness(const Naca4Params& params, double x) {
    x = std::clamp(x, 0.0, 1.0);
    const double a4 = params.closedTrailingEdge ? -0.1036 : -0.1015;
    return 5.0 * params.thickness *
           (0.2969 * std::sqrt(x) - 0.1260 * x - 0.3516 * x * x + 0.2843 * x * x * x + a4 * x * x * x * x);
}

double naca4Camber(const Naca4Params& params, double x) {
    const double m = params.maxCamber;
    const double p = params.maxCamberPosition;
    if (m <= 0.0 || p <= 0.0 || p >= 1.0) return 0.0;
    if (x < p) return m / (p * p) * (2.0 * p * x - x * x);
    return m / ((1.0 - p) * (1.0 - p)) * ((1.0 - 2.0 * p) + 2.0 * p * x - x * x);
}

double naca4CamberSlope(const Naca4Params& params, double x) {
    const double m = params.maxCamber;
    const double p = params.maxCamberPosition;
    if (m <= 0.0 || p <= 0.0 || p >= 1.0) return 0.0;
    if (x < p) return 2.0 * m / (p * p) * (p - x);
    return 2.0 * m / ((1.0 - p) * (1.0 - p)) * (p - x);
}

std::vector<glm::dvec2> naca4Outline(const Naca4Params& params, int pointsPerSide) {
    pointsPerSide = std::max(pointsPerSide, 3);
    const int n = pointsPerSide - 1;

    // Points from front to back, closer together at both ends.
    std::vector<double> xs(pointsPerSide);
    for (int i = 0; i <= n; ++i) {
        xs[i] = 0.5 * (1.0 - std::cos(constants::kPi * static_cast<double>(i) / n));
    }

    auto surfacePoint = [&](double x, bool upper) {
        const double yt = naca4Thickness(params, x);
        const double yc = naca4Camber(params, x);
        const double theta = std::atan(naca4CamberSlope(params, x));
        const double sign = upper ? 1.0 : -1.0;
        return glm::dvec2(x - sign * yt * std::sin(theta), yc + sign * yt * std::cos(theta));
    };

    std::vector<glm::dvec2> outline;
    outline.reserve(2 * pointsPerSide - 1);
    for (int i = n; i >= 0; --i) outline.push_back(surfacePoint(xs[i], true));   // back to front, over the top
    for (int i = 1; i <= n; ++i) outline.push_back(surfacePoint(xs[i], false));  // front to back, underneath
    return outline;
}

}  // namespace aw
