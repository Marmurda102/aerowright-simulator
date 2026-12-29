#pragma once
// The plane's mass, worked out from its parts, so it follows every change to
// their size. An estimate: a real design works out each piece on its own.

#include "app/Project.h"

namespace aw {

// One engine without its casing [kg], from its thrust or its power.
double engineMass(const EngineParams& engine);

// What a part weighs [kg], loaded and ready to fly (with its share of the
// fuel and load), both sides if mirrored. scale: Project::massScale.
double partMass(const Part& part, double scale = 1.0);

// Every part together [kg].
double partsMass(const Project& project);

// Sets project.mass from its parts, if it is an airframe with an automatic mass.
void updateMass(Project& project);

// From here on the mass follows the parts, starting from this value: the parts
// as they are now weigh `mass` together. withWing: count the wing that suits
// the body too, if it has none yet (a preset's mass is for the finished plane).
void setAutoMass(Project& project, double mass, bool withWing);

}  // namespace aw
