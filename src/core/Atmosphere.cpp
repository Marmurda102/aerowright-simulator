#include "core/Atmosphere.h"

#include <algorithm>
#include <cmath>

#include "core/Constants.h"

namespace aw {
namespace {

using namespace constants;

// The layers of the atmosphere: where each starts, how warm it is there, and how fast that changes
// on the way up. The pressures are worked out from these. (U.S. Standard Atmosphere 1976)
struct Layer {
    double baseAltitude;  // height where the layer starts [m]
    double baseTemperature;  // [K]
    double lapseRate;     // [K/m]
};

constexpr Layer kLayers[] = {
    {0.0, 288.15, -0.0065},     // the lowest layer, where we live
    {11000.0, 216.65, 0.0},     // where airliners cruise
    {20000.0, 216.65, 0.001},   // lower stratosphere
    {32000.0, 228.65, 0.0028},  // upper stratosphere
    {47000.0, 270.65, 0.0},     // the highest we go
};
constexpr int kLayerCount = static_cast<int>(sizeof(kLayers) / sizeof(kLayers[0]));

// The pressure at height h in a layer, from the pressure at the bottom of that layer.
double layerPressure(const Layer& layer, double basePressure, double h) {
    const double dh = h - layer.baseAltitude;
    if (layer.lapseRate == 0.0) {
        return basePressure * std::exp(-kG0 * dh / (kGasConstantAir * layer.baseTemperature));
    }
    const double t = layer.baseTemperature + layer.lapseRate * dh;
    return basePressure * std::pow(t / layer.baseTemperature, -kG0 / (layer.lapseRate * kGasConstantAir));
}

}  // namespace

double geopotentialAltitude(double geometricAltitude) {
    return kEarthRadius * geometricAltitude / (kEarthRadius + geometricAltitude);
}

double sutherlandViscosity(double temperature) {
    return kSutherlandMu0 * std::pow(temperature / kSutherlandT0, 1.5) * (kSutherlandT0 + kSutherlandS) /
           (temperature + kSutherlandS);
}

AirState standardAtmosphere(double altitude, double temperatureOffset) {
    const double z = std::clamp(altitude, -500.0, 47000.0);
    const double h = geopotentialAltitude(z);

    // Climb through the layers one by one, working out the pressure at the start of each.
    double basePressure = kSeaLevelPressure;
    int i = 0;
    for (; i + 1 < kLayerCount && h > kLayers[i + 1].baseAltitude; ++i) {
        basePressure = layerPressure(kLayers[i], basePressure, kLayers[i + 1].baseAltitude);
    }
    const Layer& layer = kLayers[i];

    AirState s;
    s.altitude = z;
    const double standardTemperature = layer.baseTemperature + layer.lapseRate * (h - layer.baseAltitude);
    s.pressure = layerPressure(layer, basePressure, h);
    s.temperature = standardTemperature + temperatureOffset;
    s.density = s.pressure / (kGasConstantAir * s.temperature);
    s.viscosity = sutherlandViscosity(s.temperature);
    s.kinematicViscosity = s.viscosity / s.density;
    s.speedOfSound = std::sqrt(kGammaAir * kGasConstantAir * s.temperature);
    return s;
}

}  // namespace aw
