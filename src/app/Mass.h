#pragma once
// The plane's mass, added up from its parts, so it follows every change in size. It is an
// estimate. Real designers work out every piece.

#include "app/Project.h"

namespace aw {

// One engine without its casing [kg], from its thrust or its power.
double engineMass(const EngineParams& engine);

// The mass of a part [kg], ready to fly, with its share of the fuel and load. Both sides if it has
// a twin. scale: Project::massScale.
double partMass(const Part& part, double scale = 1.0);

// Every part together [kg].
double partsMass(const Project& project);

// Sets the plane's mass from its parts, if the mass is automatic.
void updateMass(Project& project);

// From now on the mass follows the parts, starting from this value. withWing: the value includes
// the wing that suits the body, even if it has none yet.
void setAutoMass(Project& project, double mass, bool withWing);

}  // namespace aw
