#pragma once
// Bends a long thin beam that is held at one end, like a wing. It may bend a lot: the forces move
// with the beam as it bends. It doesn't stretch or twist. (Euler's elastica)

#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

namespace aw::structure {

struct Beam {
    std::vector<glm::dvec3> at;    // its shape before bending, from the held end [m]
    // One for each piece, so one fewer than the points.
    std::vector<glm::dvec3> axis;  // the line it bends about, across the beam
    std::vector<double> stiffness; // how stiff it is (E times I) [N m^2]
};

// How hard each piece is bent before it moves [N m]. force: one for each point [N].
std::vector<double> beamMoments(const Beam& beam, const std::vector<glm::dvec3>& force);

struct BeamShape {
    bool ok = false;                // false = it didn't settle
    std::vector<double> angle;      // how far each piece bends [rad]
    std::vector<glm::dvec3> at;     // the bent shape
    std::vector<glm::dmat3> turn;   // how far it is turned at each point
};
// The shape for these bends. scale draws it bigger than it is.
BeamShape shapeFrom(const Beam& beam, const std::vector<double>& angle, double scale = 1.0);
// The forces keep pointing the same way.
BeamShape bendBeam(const Beam& beam, const std::vector<glm::dvec3>& force);

}  // namespace aw::structure
