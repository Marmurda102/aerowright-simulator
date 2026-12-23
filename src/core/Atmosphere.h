#pragma once
// International Standard Atmosphere (ISA), 0 to 47 km, plus the flow numbers
// that depend on it (Reynolds number, Mach number, dynamic pressure).

namespace aw {

struct AirState {
    double altitude = 0.0;         // geometric altitude above sea level [m]
    double temperature = 0.0;      // static temperature [K]
    double pressure = 0.0;         // static pressure [Pa]
    double density = 0.0;          // [kg/m^3]
    double viscosity = 0.0;        // dynamic viscosity mu [Pa*s]
    double kinematicViscosity = 0.0;  // nu = mu / rho [m^2/s]
    double speedOfSound = 0.0;     // [m/s]
};

// Standard day at the given geometric altitude [m]. Valid from -500 m to 47 km;
// altitudes outside are clamped. temperatureOffset shifts the whole profile
// (ISA+15 hot day = +15 K); pressure stays standard, density follows the gas law.
AirState standardAtmosphere(double altitude, double temperatureOffset = 0.0);

// Geopotential altitude [m] from geometric altitude [m].
double geopotentialAltitude(double geometricAltitude);

// Dynamic viscosity of air from Sutherland's law [Pa*s].
double sutherlandViscosity(double temperature);

// Flow numbers.
inline double dynamicPressure(double density, double speed) { return 0.5 * density * speed * speed; }
inline double reynoldsNumber(double density, double speed, double length, double viscosity) {
    return density * speed * length / viscosity;
}
inline double machNumber(double speed, double speedOfSound) { return speed / speedOfSound; }

}  // namespace aw
