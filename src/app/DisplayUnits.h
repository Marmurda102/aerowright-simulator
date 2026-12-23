#pragma once
// The units speeds and heights are shown and typed in. The simulation, design
// files and exported tests always use metres and metres per second.

#include <string>

namespace aw {

enum class SpeedUnit { MetresPerSecond = 0, KilometresPerHour, Knots, MilesPerHour };
enum class HeightUnit { Metres = 0, Feet };
inline constexpr int kSpeedUnitCount = 4, kHeightUnitCount = 2;

struct DisplayUnits {
    SpeedUnit speed = SpeedUnit::MetresPerSecond;
    HeightUnit height = HeightUnit::Metres;

    // How many of the shown unit make one metre per second, or one metre.
    [[nodiscard]] double perSpeed() const;
    [[nodiscard]] double perHeight() const;
    [[nodiscard]] const char* speedName() const;   // "m/s", "km/h", "kt", "mph"
    [[nodiscard]] const char* heightName() const;  // "m", "ft"
    // Climbing and sinking go with the height: m/s, or feet a minute.
    [[nodiscard]] double perClimb() const { return height == HeightUnit::Feet ? 60.0 * perHeight() : 1.0; }
    [[nodiscard]] const char* climbName() const { return height == HeightUnit::Feet ? "ft/min" : "m/s"; }

    // "155 kt" from metres per second, "8,000 ft" from metres.
    [[nodiscard]] std::string speedText(double metresPerSecond, int decimals = 0) const;
    [[nodiscard]] std::string heightText(double metres) const;
};

const char* speedUnitName(SpeedUnit unit);
const char* heightUnitName(HeightUnit unit);
// The other way round, for settings and the command line. False if unknown.
bool parseSpeedUnit(const std::string& name, SpeedUnit& unit);
bool parseHeightUnit(const std::string& name, HeightUnit& unit);

}  // namespace aw
