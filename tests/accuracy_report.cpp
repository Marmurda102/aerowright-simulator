// Writes the curves for every measured shape to a file, for tools/make-validation-page.py:
// aerowright_accuracy > curves.json

#include <cstdio>
#include <future>
#include <string>
#include <vector>

#include "Accuracy.h"

using namespace aw;
using namespace aw::accuracy;

namespace {
std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

std::string curveJson(const std::vector<Point>& c) {
    std::string s = "[";
    for (const Point& p : c) s += (s.size() > 1 ? "," : "") + ("[" + num(p.angle) + "," + num(p.cl) + "," + num(p.cd) + "]");
    return s + "]";
}

std::string summaryJson(const Summary& s) {
    return "{\"zero\":" + num(s.zeroLiftAngle) + ",\"slope\":" + num(s.liftSlope) + ",\"most\":" + num(s.mostLift) + ",\"mostAngle\":" +
           num(s.mostLiftAngle) + ",\"drag\":" + num(s.leastDrag) + ",\"ld\":" + num(s.bestLiftDrag) + "}";
}
}  // namespace

int main() {
    std::string out = "{\n\"sections\":{";
    const auto s12 = sectionFor(airfoilFor(12));
    const auto s2415 = sectionFor(airfoilFor(2415));
    out += "\"0012\":" + curveJson(sectionCurve(*s12, 6e6, -18.0, 20.0, 0.5));
    for (const double re : {59700.0, 100600.0, 200600.0, 301100.0}) {
        out += ",\n\"2415@" + num(re / 1000.0) + "k\":" + curveJson(sectionCurve(*s2415, re, -6.0, 19.0, 0.5));
    }
    out += "},\n\"report460\":{";

    const auto r460 = loadData("naca_report_460.csv");
    std::vector<std::future<std::string>> jobs;
    for (const auto& row : r460) {
        const int code = static_cast<int>(row[0]);
        jobs.push_back(std::async(std::launch::async, [code] {
            char name[8];
            std::snprintf(name, sizeof name, "%04d", code);
            const Summary sec = summarise(sectionCurve(*sectionFor(airfoilFor(code)), 3.1e6, -8.0, 22.0, 1.0));
            const Summary wing = summarise(wingCurve(rectangularWing(code), 3.1e6, -8.0, 26.0, 1.0));
            return "\"" + std::string(name) + "\":{\"section\":" + summaryJson(sec) + ",\"wing\":" + summaryJson(wing) + "}";
        }));
        if (jobs.size() % 6 == 0) jobs.back().wait();  // a few at a time, so the computer stays usable
    }
    for (std::size_t i = 0; i < jobs.size(); ++i) out += (i ? ",\n" : "\n") + jobs[i].get();
    out += "},\n\"tn1270\":[";
    bool first = true;
    for (const auto& r : loadData("naca_tn_1270.csv")) {
        const auto curve = wingCurve(taperedWing(r[0], r[1], r[2] / 100.0, r[3] / 100.0, r[5]), r[6], -6.0, 24.0, 1.0);
        out += std::string(first ? "\n" : ",\n") + "{\"summary\":" + summaryJson(summarise(curve)) + ",\"curve\":" + curveJson(curve) + "}";
        first = false;
    }
    out += "],\n\"sweep\":[";
    // A long wing at more and more sweep.
    for (int sweep = 0; sweep <= 40; sweep += 5) {
        aero::SurfaceInput w;
        w.airfoil = airfoilFor(2412);
        w.section = sectionFor(w.airfoil);
        w.wing.span = 32.0;
        w.wing.rootChord = 16.0 / 3.0;
        w.wing.tipChord = 8.0 / 3.0;
        w.wing.sweep = sweep;
        w.wing.twist = w.wing.dihedral = w.wing.incidence = 0.0;
        const Summary s = summarise(wingCurve({{w}, 128.0, 4.0}, 9e6, 12.0, 28.0, 1.0));
        out += (sweep ? "," : "") + ("[" + num(sweep) + "," + num(s.mostLift) + "]");
    }
    out += "],\n\"aircraft\":{";
    // Whole aircraft: [pitch, lift, drag, moment].
    const auto whole = [](const Aircraft& a, double to) {
        std::vector<double> angles;
        for (double x = -4.0; x <= to; x += 1.0) angles.push_back(x);
        std::string s = "[";
        for (const AircraftPoint& p : aircraftCurve(a, angles)) s += (s.size() > 1 ? "," : "") + ("[" + num(p.angle) + "," + num(p.cl) + "," + num(p.cd) + "," + num(p.cm) + "]");
        return s + "]";
    };
    out += "\"single\":" + whole(lightSingle(true), 22.0) + ",\n\"singleNoTail\":" + whole(lightSingle(false), 22.0) + ",\n\"twin\":" +
           whole(lightTwin(true), 19.0) + ",\n\"twinNoTail\":" + whole(lightTwin(false), 19.0) + ",\n\"swept\":[";
    first = true;
    for (const auto& r : loadData("naca_report_1096.csv")) {  // how fast our twist and lift grow with pitch
        const auto c = aircraftCurve(sweptModel(r[0], r[1], r[2], r[3]), {-4.0, -2.0, 0.0, 2.0, 4.0});
        out += (first ? "" : ",") + ("[" + num(momentSlope(c, -4.0, 4.0)) + "," + num((c.back().cl - c.front().cl) / 8.0) + "]");
        first = false;
    }
    out += "]},\n\"bending\":{\"pazy\":[";
    for (int i = 0; i <= 31; ++i) out += (i ? "," : "") + ("[" + num(0.1 * i) + "," + num(100.0 * pazyTip(0.1 * i)) + "]");
    out += "],\n\"airliners\":[";
    first = true;
    for (const auto& w : testedWings()) {
        out += (first ? "" : ",") + ("[\"" + std::string(w.name) + "\"," + num(w.load) + "," + num(w.measured) + "," + num(w.ours) + "]");
        first = false;
    }
    out += "]}\n}\n";
    std::fputs(out.c_str(), stdout);
    return 0;
}
