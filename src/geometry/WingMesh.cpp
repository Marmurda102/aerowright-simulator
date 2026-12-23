#include "geometry/WingMesh.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <glm/geometric.hpp>

#include "core/Units.h"

namespace aw {

WingGeometry wingGeometry(const WingParams& p) {
    WingGeometry g;
    g.area = p.span * (p.rootChord + p.tipChord) * 0.5;
    g.aspectRatio = g.area > 0.0 ? p.span * p.span / g.area : 0.0;
    g.taperRatio = p.rootChord > 0.0 ? p.tipChord / p.rootChord : 0.0;
    const double l = g.taperRatio;
    g.meanAeroChord = (2.0 / 3.0) * p.rootChord * (1.0 + l + l * l) / (1.0 + l);
    return g;
}

namespace {

// Adds a flat cap (tip face), wound so its face normal points along outward.
// The ring runs trailing edge -> over the top -> leading edge (index le) ->
// underneath -> trailing edge. The cap is a strip of triangles across the
// section, top point to bottom point, front to back: it stays inside the
// outline however curved the section is (a fan from one middle point would
// spill outside a strongly cambered one).
void addCap(Mesh& mesh, const std::vector<glm::vec3>& ring, int le, const glm::vec3& outward) {
    const auto base = static_cast<std::uint32_t>(mesh.positions.size());
    for (const auto& p : ring) {
        mesh.positions.push_back(p);
        mesh.normals.push_back(outward);
    }
    const int n = static_cast<int>(ring.size());
    const auto tri = [&](int ia, int ib, int ic) {
        std::uint32_t a = base + static_cast<std::uint32_t>(ia), b = base + static_cast<std::uint32_t>(ib), c = base + static_cast<std::uint32_t>(ic);
        const glm::vec3 faceNormal = glm::cross(mesh.positions[b] - mesh.positions[a], mesh.positions[c] - mesh.positions[a]);
        if (glm::length(faceNormal) < 1e-12f) return;
        if (glm::dot(faceNormal, outward) < 0.0f) std::swap(b, c);
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
    };
    // Walk both surfaces from the leading edge back, keeping level with each other.
    const int upperCount = le, lowerCount = n - 1 - le;  // steps on each side
    int u = 0, l = 0;  // steps taken: upper point le - u, lower point le + l
    while (u < upperCount || l < lowerCount) {
        const bool stepUpper = l >= lowerCount || (u < upperCount && (u + 1) * lowerCount <= (l + 1) * upperCount);
        if (stepUpper) {
            tri(le - u, le - u - 1, le + l);
            ++u;
        } else {
            tri(le - u, le + l + 1, le + l);
            ++l;
        }
    }
}

}  // namespace

SectionPose sectionPose(const WingParams& p, double eta, bool left, const glm::dvec3& rightOrigin) {
    SectionPose sp;
    // The left twin is the right side's mirror image across the centre line (y = 0).
    const glm::dvec3 origin(rightOrigin.x, left ? -rightOrigin.y : rightOrigin.y, rightOrigin.z);
    const double halfSpan = 0.5 * p.span;
    const double sPos = std::clamp(eta, 0.0, 1.0) * halfSpan;
    const double gamma = units::degToRad(p.dihedral);
    const double sweep = std::tan(units::degToRad(p.sweep));
    const double side = left ? -1.0 : 1.0;
    sp.chord = p.rootChord + (p.tipChord - p.rootChord) * std::clamp(eta, 0.0, 1.0);
    sp.halfSpanPosition = sPos;
    sp.spanDir = glm::dvec3(0.0, side * std::cos(gamma), std::sin(gamma));
    const glm::dvec3 up0(0.0, -side * std::sin(gamma), std::cos(gamma));
    const glm::dvec3 x0(1.0, 0.0, 0.0);
    const double theta = units::degToRad(p.incidence + p.twist * std::clamp(eta, 0.0, 1.0));  // nose-up positive
    sp.chordDir = std::cos(theta) * x0 - std::sin(theta) * up0;
    sp.upDir = std::sin(theta) * x0 + std::cos(theta) * up0;
    const glm::dvec3 le0 = origin + glm::dvec3(sPos * sweep, 0.0, 0.0) + sPos * sp.spanDir;
    const glm::dvec3 quarter = le0 + 0.25 * sp.chord * x0;
    sp.leadingEdge = quarter - 0.25 * sp.chord * sp.chordDir;
    return sp;
}

void appendMesh(Mesh& a, const Mesh& b) {
    const auto base = static_cast<std::uint32_t>(a.positions.size());
    a.positions.insert(a.positions.end(), b.positions.begin(), b.positions.end());
    a.normals.insert(a.normals.end(), b.normals.begin(), b.normals.end());
    for (auto i : b.indices) a.indices.push_back(base + i);
    a.edgeLines.insert(a.edgeLines.end(), b.edgeLines.begin(), b.edgeLines.end());
}

Mesh buildWingMesh(const WingParams& p, const std::vector<glm::dvec2>& airfoil, bool mirror, const glm::dvec3& origin) {
    Mesh mesh;
    if (airfoil.size() < 3 || p.span <= 0.0 || p.rootChord <= 0.0) return mesh;
    if (mirror && std::abs(origin.y) > 1e-9) {
        // Root off the centre line (an outer panel): two separate halves, the
        // left one the mirror image of the right across y = 0.
        mesh = buildWingMesh(p, airfoil, false, origin);
        Mesh left = mesh;
        for (auto& q : left.positions) q.y = -q.y;
        for (auto& n : left.normals) n.y = -n.y;
        for (auto& q : left.edgeLines) q.y = -q.y;
        for (std::size_t k = 0; k + 2 < left.indices.size(); k += 3) std::swap(left.indices[k + 1], left.indices[k + 2]);  // keep faces outward
        appendMesh(mesh, left);
        return mesh;
    }

    const int half = std::max(p.spanStations / 2, 1);
    const int stations = mirror ? 2 * half + 1 : half + 1;  // a mirrored wing has a station exactly at the root
    const int rootStation = mirror ? half : 0;
    const auto pointsPerStation = static_cast<int>(airfoil.size());
    const int leadingEdgeIndex = (pointsPerStation - 1) / 2;

    // Sections from the left tip (or the root) to the right tip, worked in
    // double precision and stored as float for the GPU.
    std::vector<std::vector<glm::vec3>> rings(stations);
    for (int s = 0; s < stations; ++s) {
        const double eta = mirror ? -1.0 + static_cast<double>(s) / half : static_cast<double>(s) / half;
        const SectionPose pose = sectionPose(p, std::abs(eta), eta < 0.0, origin);
        rings[s].reserve(pointsPerStation);
        for (const auto& pt : airfoil) rings[s].push_back(glm::vec3(pose.point(pt.x, pt.y)));
    }

    // Skin: one vertex per (station, outline point); smooth normals along the
    // chord, but the trailing edge stays sharp because its first and last
    // points are separate vertices.
    for (const auto& ring : rings) {
        mesh.positions.insert(mesh.positions.end(), ring.begin(), ring.end());
    }
    mesh.normals.assign(mesh.positions.size(), glm::vec3(0.0f));
    auto vertex = [&](int s, int i) { return static_cast<std::uint32_t>(s * pointsPerStation + i); };
    for (int s = 0; s + 1 < stations; ++s) {
        for (int i = 0; i + 1 < pointsPerStation; ++i) {
            const std::uint32_t a = vertex(s, i), b = vertex(s + 1, i), c = vertex(s, i + 1), d = vertex(s + 1, i + 1);
            mesh.indices.insert(mesh.indices.end(), {a, b, c, b, d, c});
            for (const auto& tri : {std::array<std::uint32_t, 3>{a, b, c}, std::array<std::uint32_t, 3>{b, d, c}}) {
                const glm::vec3 n = glm::cross(mesh.positions[tri[1]] - mesh.positions[tri[0]],
                                               mesh.positions[tri[2]] - mesh.positions[tri[0]]);
                for (auto v : tri) mesh.normals[v] += n;  // area-weighted
            }
        }
    }
    for (auto& n : mesh.normals) {
        const float len = glm::length(n);
        n = len > 0.0f ? n / len : glm::vec3(0.0f, 0.0f, 1.0f);
    }

    // End caps, fanned around a point on the camber line at 30 % chord.
    auto capCentre = [&](int s) {
        const auto& ring = rings[s];
        const glm::vec3 le = ring[leadingEdgeIndex];
        const glm::vec3 te = 0.5f * (ring.front() + ring.back());
        return le + 0.3f * (te - le);
    };
    const auto outwardAt = [&](int s, int towards) {
        glm::vec3 d = capCentre(s) - capCentre(towards);
        const float len = glm::length(d);
        return len > 0.0f ? d / len : glm::vec3(0.0f, 1.0f, 0.0f);
    };
    addCap(mesh, rings.front(), leadingEdgeIndex, outwardAt(0, 1));
    addCap(mesh, rings.back(), leadingEdgeIndex, outwardAt(stations - 1, stations - 2));

    // Outline edges: both ends, the root, the leading and trailing edges.
    auto addRingEdges = [&](int s) {
        const auto& ring = rings[s];
        for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
            mesh.edgeLines.push_back(ring[i]);
            mesh.edgeLines.push_back(ring[i + 1]);
        }
    };
    addRingEdges(0);
    if (rootStation != 0) addRingEdges(rootStation);
    addRingEdges(stations - 1);
    for (int s = 0; s + 1 < stations; ++s) {
        for (int idx : {0, leadingEdgeIndex, pointsPerStation - 1}) {
            mesh.edgeLines.push_back(rings[s][idx]);
            mesh.edgeLines.push_back(rings[s + 1][idx]);
        }
    }
    return mesh;
}

}  // namespace aw
