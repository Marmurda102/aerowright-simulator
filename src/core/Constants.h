#pragma once
// Fixed numbers from physics, in metres, kilograms and seconds. From the U.S. Standard Atmosphere
// 1976.

#include <numbers>

namespace aw::constants {

inline constexpr double kPi = std::numbers::pi;

// Earth
inline constexpr double kG0 = 9.80665;               // gravity [m/s^2]
inline constexpr double kEarthRadius = 6356766.0;     // Earth's radius [m]

// Dry air
inline constexpr double kGasConstantAir = 287.05287;  // gas constant of air [J/(kg*K)]
inline constexpr double kGammaAir = 1.4;              // ratio of its two specific heats

// Sea level on a standard day
inline constexpr double kSeaLevelTemperature = 288.15;  // [K]
inline constexpr double kSeaLevelPressure = 101325.0;   // [Pa]
inline constexpr double kSeaLevelDensity = 1.225;       // [kg/m^3]

// For how sticky air is (Sutherland's law)
inline constexpr double kSutherlandMu0 = 1.716e-5;  // viscosity at the temperature below [Pa*s]
inline constexpr double kSutherlandT0 = 273.15;     // reference temperature [K]
inline constexpr double kSutherlandS = 110.4;       // [K]

// Water at 20 C
inline constexpr double kWaterDensity20C = 998.2;        // [kg/m^3]
inline constexpr double kWaterViscosity20C = 1.0016e-3;  // [Pa*s]

}  // namespace aw::constants
