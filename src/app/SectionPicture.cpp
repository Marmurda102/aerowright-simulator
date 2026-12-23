#include "app/SectionPicture.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/geometric.hpp>

#include "core/Parallel.h"

namespace aw {

SectionPicture computeSectionPicture(const aero::PanelAirfoil& airfoil, double alphaDeg, double reynolds, int lineCount, bool quick) {
    SectionPicture pic;
    if (!airfoil.valid()) return pic;
    pic.alphaDeg = alphaDeg;
    pic.reynolds = reynolds;
    aero::PanelSolution sol;
    pic.section = airfoil.solve(alphaDeg, reynolds, &sol);

    const double a = alphaDeg * 3.14159265358979323846 / 180.0;
    const double c = std::cos(a), s = std::sin(a);
    const glm::dvec2 pivot(0.25, 0.0);
    // Airfoil frame -> picture (nose up by alpha) and back.
    const auto toPicture = [&](glm::dvec2 p) {
        const glm::dvec2 d = p - pivot;
        return pivot + glm::dvec2(c * d.x + s * d.y, -s * d.x + c * d.y);
    };
    const auto toAirfoil = [&](glm::dvec2 q) {
        const glm::dvec2 d = q - pivot;
        return pivot + glm::dvec2(c * d.x - s * d.y, s * d.x + c * d.y);
    };
    const auto velocity = [&](glm::dvec2 q) {
        const glm::dvec2 v = airfoil.velocity(sol, toAirfoil(q));
        return glm::dvec2(c * v.x + s * v.y, -s * v.x + c * v.y);
    };
    const auto inside = [&](glm::dvec2 q) { return airfoil.inside(toAirfoil(q)); };

    // Pressure everywhere (Bernoulli: Cp = 1 - (V / V_inf)^2).
    pic.gw = quick ? 121 : 181;
    pic.gh = quick ? 79 : 117;
    pic.cp.assign(static_cast<std::size_t>(pic.gw) * pic.gh, std::numeric_limits<float>::quiet_NaN());
    parallelFor(pic.gh, [&](int j) {
        for (int i = 0; i < pic.gw; ++i) {
            const glm::dvec2 q(pic.x0 + (pic.x1 - pic.x0) * static_cast<double>(i) / (pic.gw - 1.0),
                               pic.y0 + (pic.y1 - pic.y0) * static_cast<double>(j) / (pic.gh - 1.0));
            if (inside(q)) continue;
            const glm::dvec2 v = velocity(q);
            pic.cp[static_cast<std::size_t>(j) * pic.gw + i] = static_cast<float>(1.0 - glm::dot(v, v));
        }
    });

    // Flow lines from the left edge, followed with fixed-length steps.
    const double kStep = quick ? 0.02 : 0.012;
    std::vector<std::vector<glm::vec2>> traced(static_cast<std::size_t>(std::max(lineCount, 0)));
    parallelFor(lineCount, [&](int k) {
        glm::dvec2 q(pic.x0, pic.y0 + (pic.y1 - pic.y0) * (k + 0.5) / static_cast<double>(lineCount));
        std::vector<glm::vec2> line{glm::vec2(q)};
        for (int n = 0; n < 600; ++n) {
            const glm::dvec2 v1 = velocity(q);
            const double l1 = glm::length(v1);
            if (l1 < 1e-4) break;
            const glm::dvec2 mid = q + 0.5 * kStep * v1 / l1;
            const glm::dvec2 v2 = velocity(mid);
            const double l2 = glm::length(v2);
            if (l2 < 1e-4) break;
            q += kStep * v2 / l2;
            if (inside(q)) break;
            line.emplace_back(q);
            if (q.x > pic.x1 || q.y < pic.y0 - 0.05 || q.y > pic.y1 + 0.05) break;
        }
        traced[static_cast<std::size_t>(k)] = std::move(line);
    });
    for (auto& line : traced) {
        if (line.size() > 1) pic.lines.push_back(std::move(line));
    }

    // Outline, and the points where the air leaves each surface.
    const auto& nodes = airfoil.nodes();
    for (const auto& p : nodes) pic.outline.emplace_back(toPicture(p));
    std::size_t le = 0;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].x < nodes[le].x) le = i;
    }
    const auto surfacePoint = [&](bool upper, double x) {
        // Upper: nodes 0..le run trailing edge -> leading edge; lower: le..end.
        const std::size_t from = upper ? 0 : le, to = upper ? le : nodes.size() - 1;
        glm::dvec2 best = nodes[from];
        double bestDist = 1e9;
        for (std::size_t i = from; i <= to; ++i) {
            if (std::abs(nodes[i].x - x) < bestDist) {
                bestDist = std::abs(nodes[i].x - x);
                best = nodes[i];
            }
        }
        return best;
    };
    pic.trailingEdge = glm::vec2(toPicture(0.5 * (nodes.front() + nodes.back())));
    pic.separatedUpper = pic.section.separationUpper < 0.97;
    pic.separatedLower = pic.section.separationLower < 0.97;
    if (pic.separatedUpper) pic.separationUpper = glm::vec2(toPicture(surfacePoint(true, pic.section.separationUpper)));
    if (pic.separatedLower) pic.separationLower = glm::vec2(toPicture(surfacePoint(false, pic.section.separationLower)));

    // Dead air behind an upper-surface separation: the surface from the
    // separation point to the trailing edge, then a wake that widens downstream.
    // (Only when it starts well forward of the trailing edge: a little
    // separation right at the back is normal and too small to show.)
    if (pic.separatedUpper && pic.section.separationUpper < 0.8) {
        const double xs = pic.section.separationUpper;
        for (std::size_t i = 0; i <= le; ++i) {
            if (nodes[i].x >= xs) pic.deadAir.emplace_back(toPicture(nodes[i]));  // trailing edge -> separation point
        }
        std::reverse(pic.deadAir.begin(), pic.deadAir.end());  // separation point -> trailing edge
        const glm::vec2 sep = pic.separationUpper, te = pic.trailingEdge;
        const float height = static_cast<float>(0.06 + 0.35 * (1.0 - xs) * std::max(0.3, std::sin(std::abs(a)) * 3.0));
        const float tail = 0.75f;
        pic.deadAir.emplace_back(te.x + tail, te.y + 0.3f * (sep.y - te.y) - 0.02f);
        pic.deadAir.emplace_back(te.x + tail, sep.y + height);
        pic.deadAir.emplace_back(0.5f * (sep.x + te.x), sep.y + 0.7f * height);
        pic.deadAir.emplace_back(sep.x + 0.05f, sep.y + 0.03f);
    }
    pic.ok = true;
    return pic;
}

}  // namespace aw
