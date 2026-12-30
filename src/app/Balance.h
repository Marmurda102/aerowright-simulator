#pragma once
// Balance and stability: where the plane's weight sits, whether the nose comes back by itself
// after a gust, and how to set the tail so that it flies level.

#include <optional>

#include <glm/vec3.hpp>

#include "app/Aero.h"
#include "app/Flight.h"
#include "app/Project.h"

namespace aw {

// The load: pilot, passengers, freight, fuel or battery. It is this share of the body's mass, or
// of the main wing's if there is no body. It sits at Project::loadAt.
inline constexpr double kLoadShare = 0.7;

struct MassBalance {
    bool ok = false;
    glm::dvec3 centre{0.0};  // the balance point [m]
    double load = 0.0;       // [kg]
    glm::dvec3 loadAt{0.0};  // where the load is [m]
};
// Adds up every part at its own middle, and the load.
MassBalance massBalance(const Project& project);

// What tilting the tail does. This takes extra work, because the shape changes.
TailEffect tailEffect(const Project& project, const aero::FlowConditions& flow);

struct Stability {
    bool ok = false;           // false: no mass, or nothing that makes lift
    MassBalance mass;
    double chord = 0.0;        // average chord of the wing [m]
    double neutralX = 0.0;     // the neutral point: where extra lift from a gust pulls [m]
    double margin = 0.0;       // how far that is behind the balance point, as a share of `chord`; above 0 = stable
    // Flying by itself, with the tail as it is.
    std::optional<double> trimPitch;  // [deg]
    std::optional<double> trimSpeed;  // [m/s]
    // Flying level at the current speed.
    std::optional<double> levelPitch;  // [deg]
    std::optional<double> tailTilt;    // how the tail has to be tilted for it [deg]
};
Stability stability(const Project& project, const DragPolar& polar, double speed, double density);

// How hard the nose is turned up or down about the balance point.
double momentAbout(const PolarPoint& point, const DragPolar& polar, const MassBalance& mass, double chord);

// The front and the length of what holds the load: the body, or the main wing.
struct LoadSpace {
    glm::dvec3 front{0.0};
    double length = 0.0;
};
LoadSpace loadSpace(const Project& project);

// The tilt of the first tail [deg], and a way to set it on every tail.
std::optional<double> tailTilt(const Project& project);
void setTailTilt(Project& project, double degrees);

}  // namespace aw
