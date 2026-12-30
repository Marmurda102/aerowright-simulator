#pragma once

// An engine: a propeller or a jet. Drawn as a plain pod, with blades on a propeller.

#include <glm/vec3.hpp>

#include "geometry/BodyMesh.h"
#include "geometry/Mesh.h"

namespace aw {

enum class EngineType { Propeller, Jet };

struct EngineParams {
    EngineType type = EngineType::Propeller;
    double power = 100000.0;   // propeller: power at sea level [W]
    double propDiameter = 1.8; // propeller diameter [m]
    double thrust = 20000.0;   // jet: thrust when standing still at sea level [N]
    double length = 1.2;       // the pod, front to back [m]
    double diameter = 0.6;     // the pod [m]
};

// The pod as a body shape, for drawing it and for its drag.
BodyParams nacelleShape(const EngineParams& engine);

// position is the middle of the front.
Mesh buildEngineMesh(const EngineParams& engine, const glm::dvec3& position);

void clampEngine(EngineParams& engine);

}  // namespace aw
