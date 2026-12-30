#pragma once
// Changes units, such as metres to feet. The app always works in metres, kilograms and seconds
// inside. These are only for showing numbers and reading what is typed in.

namespace aw::units {

// Length
inline constexpr double kMetersPerFoot = 0.3048;
inline constexpr double kMetersPerInch = 0.0254;
inline constexpr double kMetersPerMillimeter = 0.001;

// Speed
inline constexpr double kMpsPerKnot = 1852.0 / 3600.0;
inline constexpr double kMpsPerKmh = 1000.0 / 3600.0;
inline constexpr double kMpsPerMph = 0.44704;

// Mass and force
inline constexpr double kKgPerPound = 0.45359237;
inline constexpr double kNewtonsPerPoundForce = 4.4482216152605;

// Pressure
inline constexpr double kPascalsPerPsi = 6894.757293168;

// Angles
inline constexpr double kRadPerDeg = 3.14159265358979323846 / 180.0;

constexpr double degToRad(double deg) { return deg * kRadPerDeg; }
constexpr double radToDeg(double rad) { return rad / kRadPerDeg; }
constexpr double mmToM(double mm) { return mm * kMetersPerMillimeter; }
constexpr double mToMm(double m) { return m / kMetersPerMillimeter; }
constexpr double ftToM(double ft) { return ft * kMetersPerFoot; }
constexpr double mToFt(double m) { return m / kMetersPerFoot; }
constexpr double knotsToMps(double kt) { return kt * kMpsPerKnot; }
constexpr double mpsToKnots(double mps) { return mps / kMpsPerKnot; }
constexpr double kelvinToCelsius(double k) { return k - 273.15; }
constexpr double celsiusToKelvin(double c) { return c + 273.15; }

}  // namespace aw::units
