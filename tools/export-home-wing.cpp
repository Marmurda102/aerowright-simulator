// Writes the home screen's flying wing for the website: three floats of place and
// three of direction per corner, nose along -x, span 1, centred.
//   aerowright_home_wing website/images/wing.bin

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <vector>

#include <glm/common.hpp>

#include "app/Project.h"

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    aw::Project p = aw::presetFlyingWing();
    p.airfoilPointsPerSide = 31;
    for (aw::Part& part : p.parts) part.wing.spanStations = std::min(part.wing.spanStations, 6);
    const aw::Mesh mesh = aw::evaluate(p).wingMesh;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const auto& v : mesh.positions) {
        lo = glm::min(lo, glm::vec3(v));
        hi = glm::max(hi, glm::vec3(v));
    }
    const glm::vec3 mid = 0.5f * (lo + hi);
    const float span = hi.y - lo.y;
    std::ofstream out(argv[1], std::ios::binary);
    const std::uint32_t counts[2] = {static_cast<std::uint32_t>(mesh.positions.size()), static_cast<std::uint32_t>(mesh.indices.size())};
    out.write(reinterpret_cast<const char*>(counts), sizeof counts);
    std::vector<float> data;
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const glm::vec3 v = (glm::vec3(mesh.positions[i]) - mid) / span, n = glm::vec3(mesh.normals[i]);
        data.insert(data.end(), {v.x, v.y, v.z, n.x, n.y, n.z});
    }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size() * sizeof(float)));
    std::vector<std::uint16_t> index(mesh.indices.begin(), mesh.indices.end());
    if (mesh.positions.size() > 65535) return 2;
    out.write(reinterpret_cast<const char*>(index.data()), static_cast<std::streamsize>(index.size() * 2));
    return out ? 0 : 3;
}
