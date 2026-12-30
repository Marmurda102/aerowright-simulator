#include "app/DisplayUnits.h"

#include <cmath>
#include <cstdio>

namespace aw {

const char* speedUnitName(SpeedUnit unit) {
    switch (unit) {
        case SpeedUnit::MetresPerSecond: return "m/s";
        case SpeedUnit::KilometresPerHour: return "km/h";
        case SpeedUnit::Knots: return "kt";  // not "kn": too close to kN, kilonewtons
        case SpeedUnit::MilesPerHour: return "mph";
    }
    return "m/s";
}

const char* heightUnitName(HeightUnit unit) { return unit == HeightUnit::Feet ? "ft" : "m"; }

bool parseSpeedUnit(const std::string& name, SpeedUnit& unit) {
    for (int i = 0; i < kSpeedUnitCount; ++i) {
        if (name != speedUnitName(static_cast<SpeedUnit>(i))) continue;
        unit = static_cast<SpeedUnit>(i);
        return true;
    }
    return false;
}

bool parseHeightUnit(const std::string& name, HeightUnit& unit) {
    for (int i = 0; i < kHeightUnitCount; ++i) {
        if (name != heightUnitName(static_cast<HeightUnit>(i))) continue;
        unit = static_cast<HeightUnit>(i);
        return true;
    }
    return false;
}

// These are exact: a knot is 1852 m an hour, a mile is 1609.344 m, a foot is 0.3048 m.
double DisplayUnits::perSpeed() const {
    switch (speed) {
        case SpeedUnit::MetresPerSecond: return 1.0;
        case SpeedUnit::KilometresPerHour: return 3.6;
        case SpeedUnit::Knots: return 3600.0 / 1852.0;
        case SpeedUnit::MilesPerHour: return 3600.0 / 1609.344;
    }
    return 1.0;
}
double DisplayUnits::perHeight() const { return height == HeightUnit::Feet ? 1.0 / 0.3048 : 1.0; }
const char* DisplayUnits::speedName() const { return speedUnitName(speed); }
const char* DisplayUnits::heightName() const { return heightUnitName(height); }

std::string DisplayUnits::speedText(double metresPerSecond, int decimals) const {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.*f %s", decimals, metresPerSecond * perSpeed(), speedName());
    return buf;
}

std::string DisplayUnits::heightText(double metres) const {
    const long long n = std::llround(metres * perHeight());
    const std::string digits = std::to_string(std::llabs(n));
    std::string out = n < 0 ? "-" : "";
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out + " " + heightName();
}

}  // namespace aw
