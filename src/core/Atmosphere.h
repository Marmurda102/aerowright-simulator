#pragma once
// What the air is like at any height, from sea level to 47 km: temperature, pressure and density.
// Also a few numbers that describe a flow (Reynolds, Mach, dynamic pressure).

namespace aw {

struct AirState {
    double altitude = 0.0;         // height above sea level [m]
    double temperature = 0.0;      // [K]
    double pressure = 0.0;         // [Pa]
    double density = 0.0;          // [kg/m^3]
    double viscosity = 0.0;        // how thick and sticky the air is [Pa*s]
    double kinematicViscosity = 0.0;  // viscosity / density [m^2/s]
    double speedOfSound = 0.0;     // [m/s]
};

// The air on a standard day at this height [m]. Works from -500 m to 47 km; anything outside uses
// the nearest end. temperatureOffset makes the day hotter or colder.
AirState standardAtmosphere(double altitude, double temperatureOffset = 0.0);

// The height used in the standard's formulas, which allows for gravity getting weaker further up
// [m].
double geopotentialAltitude(double geometricAltitude);

// How sticky air is at this temperature (Sutherland's law) [Pa*s].
double sutherlandViscosity(double temperature);

// Numbers that describe a flow.
inline double dynamicPressure(double density, double speed) { return 0.5 * density * speed * speed; }
inline double reynoldsNumber(double density, double speed, double length, double viscosity) {
    return density * speed * length / viscosity;
}
inline double machNumber(double speed, double speedOfSound) { return speed / speedOfSound; }

}  // namespace aw
