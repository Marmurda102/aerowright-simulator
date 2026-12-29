// Prints the presets' sizes and flight numbers as JSON, for the documentation's tables
// (tools/make-documentation.py). Everything comes from the app's own code.

#include <cstdio>

#include <nlohmann/json.hpp>

#include "app/Mass.h"
#include "app/Aero.h"
#include "app/Flight.h"
#include "app/Project.h"
#include "core/Parallel.h"

int main() {
    const auto& list = aw::designTemplates();
    std::vector<nlohmann::json> rows(list.size());
    aw::parallelFor(static_cast<int>(list.size()), [&](int i) {
        const aw::DesignTemplate& t = list[static_cast<std::size_t>(i)];
        aw::Project p = aw::makeDesign(i);
        const bool planeWithoutWing = t.kind == aw::DesignKind::Airframe && !p.empty() && p.main().kind != aw::PartKind::Wing;
        if (planeWithoutWing) p.parts.push_back(aw::makeWingFor(p));
        aw::updateMass(p);
        aw::syncMounts(p);
        const aw::ProjectResults r = aw::evaluate(p);
        aw::AeroModel model;
        model.prepare(p);
        const aw::aero::FlowConditions flow = model.conditions(p, r);
        const aw::DragPolar polar = aw::computePolar(model, flow);
        const aw::FlightNumbers f = aw::flightNumbers(p, polar, flow.speed, flow.density, r.air.speedOfSound);
        const glm::dvec3 size = aw::designSize(r);
        const aw::Part& w = p.main();
        double bestRatio = 0.0;
        for (double a = 0.0; a <= 10.0; a += 1.0) {
            aw::aero::FlowConditions at = flow;
            at.alphaDeg = a;
            const auto res = model.solve(at);
            if (res.ok && res.drag > 0.0 && res.lift / res.drag > bestRatio) bestRatio = res.lift / res.drag;
        }
        int bodies = 0;
        for (const aw::Part& q : p.parts) bodies += q.isBody() ? 1 : 0;
        const char* engine = "";
        double each = 0.0;
        for (const aw::Part& q : p.parts) {
            if (!q.isEngine()) continue;
            engine = q.engine.type == aw::EngineType::Jet ? "jet" : "propeller";
            each = q.engine.type == aw::EngineType::Jet ? q.engine.thrust : q.engine.power;
        }
        rows[static_cast<std::size_t>(i)] = nlohmann::json{{"name", t.name}, {"about", t.about}, {"airframe", t.kind == aw::DesignKind::Airframe}, {"wingAdded", planeWithoutWing},
                       {"bodies", bodies}, {"length", size.x}, {"width", size.y}, {"height", size.z}, {"mass", p.mass},
                       {"naca", aw::naca4Code(w.airfoil)}, {"span", w.wing.span}, {"rootChord", w.wing.rootChord}, {"tipChord", w.wing.tipChord},
                       {"sweep", w.wing.sweep}, {"area", r.referenceArea}, {"aspect", r.geometry.aspectRatio}, {"airspeed", p.conditions.airspeed},
                       {"pitch", p.conditions.angleOfAttack}, {"reynolds", r.reynoldsMac}, {"engine", engine}, {"engines", aw::engineCount(p)},
                       {"each", each}, {"clMax", polar.clMax}, {"bestRatio", bestRatio}, {"flight", f.ok}, {"stall", f.stallSpeed},
                       {"top", f.topSpeed}, {"topLimited", f.topSpeedLimited}, {"climb", f.bestClimb}, {"glide", f.bestGlide},
                       {"level", f.angleNeeded}};
    });
    std::printf("%s\n", nlohmann::json(rows).dump(1).c_str());
    return 0;
}
