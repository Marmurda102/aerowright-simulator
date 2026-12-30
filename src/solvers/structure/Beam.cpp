#include "solvers/structure/Beam.h"

#include <algorithm>
#include <cmath>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

namespace aw::structure {
namespace {

glm::dmat3 rotation(double angle, const glm::dvec3& axis) { return glm::dmat3(glm::rotate(glm::dmat4(1.0), angle, axis)); }

// How hard each piece is being bent.
std::vector<double> momentsOn(const Beam& beam, const std::vector<glm::dvec3>& force, const std::vector<glm::dvec3>& at,
                              const std::vector<glm::dmat3>* turn) {
    std::vector<double> m(beam.axis.size(), 0.0);
    glm::dvec3 sum(0.0), moment(0.0);  // from the forces further out
    for (std::size_t i = beam.axis.size(); i-- > 0;) {
        sum += force[i + 1];
        moment += glm::cross(at[i + 1], force[i + 1]);
        const glm::dvec3 middle = 0.5 * (at[i] + at[i + 1]);
        const glm::dvec3 axis = turn ? (*turn)[i] * beam.axis[i] : beam.axis[i];
        m[i] = glm::dot(moment - glm::cross(middle, sum), axis);
    }
    return m;
}

}  // namespace

std::vector<double> beamMoments(const Beam& beam, const std::vector<glm::dvec3>& force) { return momentsOn(beam, force, beam.at, nullptr); }

BeamShape shapeFrom(const Beam& beam, const std::vector<double>& angle, double scale) {
    BeamShape s;
    s.ok = true;
    s.angle = angle;
    s.at.reserve(beam.at.size());
    s.turn.reserve(beam.at.size());
    s.at.push_back(beam.at.front());
    s.turn.emplace_back(1.0);
    for (std::size_t i = 0; i < angle.size(); ++i) {
        const glm::dvec3 axis = s.turn[i] * beam.axis[i];  // turning about itself doesn't move it
        const double a = scale * angle[i];
        s.at.push_back(s.at[i] + rotation(0.5 * a, axis) * (s.turn[i] * (beam.at[i + 1] - beam.at[i])));
        s.turn.push_back(rotation(a, axis) * s.turn[i]);
    }
    return s;
}

BeamShape bendBeam(const Beam& beam, const std::vector<glm::dvec3>& force) {
    const std::size_t n = beam.axis.size();
    BeamShape s;
    if (n == 0 || beam.at.size() != n + 1 || force.size() != n + 1) return s;
    std::vector<double> angle(n, 0.0);
    double mix = 1.0, last = 1e300;
    for (int step = 0; step < 1000; ++step) {
        s = shapeFrom(beam, angle);
        const std::vector<double> m = momentsOn(beam, force, s.at, &s.turn);
        double change = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double to = m[i] * glm::length(beam.at[i + 1] - beam.at[i]) / beam.stiffness[i];
            change += std::abs(to - angle[i]);
            angle[i] += mix * (to - angle[i]);
        }
        if (!std::isfinite(change)) break;
        if (change < 1e-7) {
            s = shapeFrom(beam, angle);
            return s;
        }
        mix = change > last ? std::max(0.5 * mix, 0.02) : std::min(1.0, 1.05 * mix);  // take smaller steps if it swings back and forth
        last = change;
    }
    s.ok = false;
    return s;
}

}  // namespace aw::structure
