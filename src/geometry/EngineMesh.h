#pragma once

// An engine: a propeller (a piston or turboprop engine turning a propeller)
// or a jet. Drawn as a plain nacelle (with propeller blades for a propeller).

#include <glm/vec3.hpp>

#include "geometry/BodyMesh.h"
#include "geometry/Mesh.h"

namespace aw {

enum class EngineType { Propeller, Jet };

struct EngineParams {
    EngineType type = EngineType::Propeller;
    double power = 100000.0;   // propeller: shaft power at sea level [W]
    double propDiameter = 1.8; // propeller diameter [m]
    double thrust = 20000.0;   // jet: thrust standing still at sea level [N]
    double length = 1.2;       // nacelle, front to back [m]
    double diameter = 0.6;     // nacelle [m]
};

// The nacelle as a body shape (for drawing and for its drag).
BodyParams nacelleShape(const EngineParams& engine);

// position = the front of the nacelle (the propeller's hub), on its centre line.
Mesh buildEngineMesh(const EngineParams& engine, const glm::dvec3& position);

void clampEngine(EngineParams& engine);

}  // namespace aw
