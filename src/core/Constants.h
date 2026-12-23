#pragma once
// Physical constants used everywhere in Aerowright. SI units throughout.
// Sources: U.S. Standard Atmosphere 1976 / ICAO Standard Atmosphere (Doc 7488).

#include <numbers>

namespace aw::constants {

inline constexpr double kPi = std::numbers::pi;

// Earth
inline constexpr double kG0 = 9.80665;               // standard gravity [m/s^2]
inline constexpr double kEarthRadius = 6356766.0;     // radius used for geopotential altitude [m]

// Dry air
inline constexpr double kGasConstantAir = 287.05287;  // specific gas constant R [J/(kg*K)]
inline constexpr double kGammaAir = 1.4;              // ratio of specific heats cp/cv [-]

// Sea level, International Standard Atmosphere
inline constexpr double kSeaLevelTemperature = 288.15;  // [K]
inline constexpr double kSeaLevelPressure = 101325.0;   // [Pa]
inline constexpr double kSeaLevelDensity = 1.225;       // [kg/m^3]

// Sutherland's law for the viscosity of air
inline constexpr double kSutherlandMu0 = 1.716e-5;  // reference viscosity [Pa*s]
inline constexpr double kSutherlandT0 = 273.15;     // reference temperature [K]
inline constexpr double kSutherlandS = 110.4;       // Sutherland constant [K]

// Water at 20 C (for the "other fluids" option later)
inline constexpr double kWaterDensity20C = 998.2;        // [kg/m^3]
inline constexpr double kWaterViscosity20C = 1.0016e-3;  // [Pa*s]

}  // namespace aw::constants
