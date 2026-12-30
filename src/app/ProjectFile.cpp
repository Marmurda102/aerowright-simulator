#include "app/ProjectFile.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

#include <miniz.h>
#include <nlohmann/json.hpp>

#include "app/Version.h"
#include "platform/FileIO.h"

namespace aw {
namespace {

using nlohmann::json;

constexpr const char* kFormatName = "aerowright-project";
constexpr std::array<const char*, 4> kMaterialNames = {"aluminium", "carbon", "wood", "steel"};  // as WingMaterial
constexpr const char* kJsonEntry = "project.json";
constexpr std::size_t kMaxFileBytes = 512u * 1024u * 1024u;  // whole .awproj
constexpr std::size_t kMaxJsonBytes = 64u * 1024u * 1024u;   // project.json inside it

// A missing value keeps its normal setting, so old files still open. A value of the wrong kind is
// an error.
void read(const json& obj, const char* key, double& out) {
    if (const auto it = obj.find(key); it != obj.end()) out = it->get<double>();
}
void read(const json& obj, const char* key, int& out) {
    if (const auto it = obj.find(key); it != obj.end()) out = it->get<int>();
}
void read(const json& obj, const char* key, bool& out) {
    if (const auto it = obj.find(key); it != obj.end()) out = it->get<bool>();
}
void read(const json& obj, const char* key, std::string& out) {
    if (const auto it = obj.find(key); it != obj.end()) out = it->get<std::string>();
}
const json& section(const json& obj, const char* key) {
    static const json empty = json::object();
    const auto it = obj.find(key);
    if (it == obj.end()) return empty;
    if (!it->is_object()) throw std::runtime_error(std::string("\"") + key + "\" should be a group of values");
    return *it;
}

// Values no design can have. Returns what's wrong, or nothing.
std::string checkProject(const Project& p) {
    if (p.parts.size() > kMaxParts) return "it has too many parts";
    for (const Part& part : p.parts) {
        const double values[] = {
            part.airfoil.maxCamber, part.airfoil.maxCamberPosition, part.airfoil.thickness, part.wing.span, part.wing.rootChord,
            part.wing.tipChord, part.wing.sweep, part.wing.dihedral, part.wing.twist, part.wing.incidence,
            part.position.x, part.position.y, part.position.z,
        };
        for (double v : values) {
            if (!std::isfinite(v)) return "a measurement is not a number";
        }
        if (part.isEngine()) {
            const double e[] = {part.engine.power, part.engine.propDiameter, part.engine.thrust, part.engine.length, part.engine.diameter};
            for (double v : e) {
                if (!std::isfinite(v)) return "a measurement is not a number";
            }
        }
        if (part.isBody()) {
            const double b[] = {part.body.length, part.body.width, part.body.height, part.body.nose, part.body.tail, part.body.tailSize,
                                part.body.tailUp, part.body.wingAt, part.body.wingHeight};
            for (double v : b) {
                if (!std::isfinite(v)) return "a measurement is not a number";
            }
            if (part.body.length <= 0.0 || part.body.width <= 0.0 || part.body.height <= 0.0) return "a body's size must be above zero";
        }
        if (part.airfoil.thickness <= 0.0) return "an airfoil thickness must be above zero";
        if (part.wing.span <= 0.0 || part.wing.rootChord <= 0.0 || part.wing.tipChord <= 0.0) {
            return "every span and chord must be above zero";
        }
    }
    const double values[] = {p.conditions.airspeed, p.conditions.altitude, p.conditions.temperatureOffset, p.conditions.angleOfAttack};
    for (double v : values) {
        if (!std::isfinite(v)) return "a measurement is not a number";
    }
    if (p.conditions.airspeed <= 0.0) return "the airspeed must be above zero";
    return {};
}

json partToJson(const Part& part) {
    json j = {
        {"name", part.name},
        {"kind", part.kind == PartKind::Tail ? "tail" : part.kind == PartKind::Fin ? "fin" : part.kind == PartKind::Body ? "body" : part.kind == PartKind::Engine ? "engine" : "wing"},
        {"mirror", part.mirror},
        {"position", {part.position.x, part.position.y, part.position.z}},
        {"airfoil",
         {{"type", "naca4"},
          {"maxCamber", part.airfoil.maxCamber},
          {"maxCamberPosition", part.airfoil.maxCamberPosition},
          {"thickness", part.airfoil.thickness},
          {"closedTrailingEdge", part.airfoil.closedTrailingEdge}}},
        {"wing",
         {{"span", part.wing.span},
          {"rootChord", part.wing.rootChord},
          {"tipChord", part.wing.tipChord},
          {"sweep", part.wing.sweep},
          {"dihedral", part.wing.dihedral},
          {"twist", part.wing.twist},
          {"incidence", part.wing.incidence},
          {"spanStations", part.wing.spanStations}}},
    };
    if (part.isEngine()) {
        const EngineParams& e = part.engine;
        j["engine"] = {{"type", e.type == EngineType::Jet ? "jet" : "propeller"}, {"power", e.power}, {"propDiameter", e.propDiameter},
                       {"thrust", e.thrust}, {"length", e.length}, {"diameter", e.diameter}};
    }
    if (part.isBody()) {
        const BodyParams& b = part.body;
        j["body"] = {{"length", b.length}, {"width", b.width},       {"height", b.height}, {"nose", b.nose},         {"tail", b.tail},
                     {"tailSize", b.tailSize}, {"tailUp", b.tailUp}, {"wingAt", b.wingAt}, {"wingHeight", b.wingHeight},
                     {"wingSpan", b.wingSpan}, {"wingSweep", b.wingSweep}, {"wingAspect", b.wingAspect}};
    }
    return j;
}

// Reads an airfoil. False if this version doesn't know its type.
bool readAirfoil(const json& af, Naca4Params& out, std::string& error) {
    const std::string type = af.value("type", std::string("naca4"));
    if (type != "naca4") {
        error = "The airfoil type \"" + type + "\" isn't supported by this version of Aerowright.";
        return false;
    }
    read(af, "maxCamber", out.maxCamber);
    read(af, "maxCamberPosition", out.maxCamberPosition);
    read(af, "thickness", out.thickness);
    read(af, "closedTrailingEdge", out.closedTrailingEdge);
    return true;
}

void readWing(const json& w, WingParams& out) {
    read(w, "span", out.span);
    read(w, "rootChord", out.rootChord);
    read(w, "tipChord", out.tipChord);
    read(w, "sweep", out.sweep);
    read(w, "dihedral", out.dihedral);
    read(w, "twist", out.twist);
    read(w, "incidence", out.incidence);
    read(w, "spanStations", out.spanStations);
}

}  // namespace

std::string projectToJson(const Project& p) {
    json parts = json::array();
    for (const Part& part : p.parts) parts.push_back(partToJson(part));
    json tunnel = {
        {"case", p.tunnel.testCase == 0 ? "cylinder-re20" : p.tunnel.testCase == 2 ? "my-wing" : "cylinder-re100"},
        {"cellsPerDiameter", p.tunnel.cellsPerDiameter},
        {"view", p.tunnel.view == 0 ? "speed" : "swirl"},
        {"slice", p.tunnel.sliceView == 1 ? "top" : "side"},
        {"slicePosition", p.tunnel.slicePosition},
        {"smoke", p.tunnel.smoke},
        {"lines", p.tunnel.lines},
        {"slicePart", p.tunnel.slicePart},
        {"test", {{"sweep", p.tunnel.testWhat == 1 ? "airspeed" : p.tunnel.testWhat == 2 ? "altitude" : "angle"},
                  {"from", {p.tunnel.testFrom[0], p.tunnel.testFrom[1], p.tunnel.testFrom[2]}},
                  {"to", {p.tunnel.testTo[0], p.tunnel.testTo[1], p.tunnel.testTo[2]}},
                  {"seconds", p.tunnel.testSeconds}}},
    };
    json conditions = {
        {"airspeed", p.conditions.airspeed},
        {"altitude", p.conditions.altitude},
        {"temperatureOffset", p.conditions.temperatureOffset},
        {"angleOfAttack", p.conditions.angleOfAttack},
    };
    json doc = {
        {"format", kFormatName},
        {"formatVersion", kProjectFormatVersion},
        {"savedBy", std::string("Aerowright ") + AEROWRIGHT_VERSION},
        {"units", "SI: lengths in m, speeds in m/s, temperatures in K; angles in degrees; "
                  "airfoil sizes as fractions of chord"},
        {"project",
         {{"name", p.name}, {"mass", p.mass}, {"massAuto", p.massAuto}, {"massScale", p.massScale}, {"loadAt", p.loadAt}, {"strength", p.strength == StrengthClass::Aerobatic ? "aerobatic" : p.strength == StrengthClass::Airliner ? "airliner" : "normal"}, {"spar", {{"material", kMaterialNames[static_cast<std::size_t>(p.spar.material)]}, {"width", p.spar.width}, {"cap", p.spar.cap}}}, {"section", p.kind == DesignKind::Airframe ? "airframe" : "airfoil"}, {"airfoilPointsPerSide", p.airfoilPointsPerSide}, {"parts", parts}, {"conditions", conditions}, {"tunnel", tunnel}}},
    };
    // Numbers are written so that they read back exactly the same.
    return doc.dump(2);
}

namespace {

bool readProjectJson(std::string_view text, Project& out, std::string& error) {
    json doc = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded() || !doc.is_object()) {
        error = "project.json is damaged (it isn't valid JSON).";
        return false;
    }
    if (doc.value("format", std::string()) != kFormatName) {
        error = "This isn't an Aerowright project file.";
        return false;
    }
    const json version = doc.value("formatVersion", json());
    if (!version.is_number_integer()) {
        error = "project.json has no format version.";
        return false;
    }
    if (version.get<int>() > kProjectFormatVersion) {
        error = "This project was saved by a newer version of Aerowright (" + doc.value("savedBy", std::string("unknown")) +
                "). Download the latest version to open it.";
        return false;
    }

    Project p;  // defaults for anything the file doesn't mention
    try {
        const json& proj = section(doc, "project");
        read(proj, "name", p.name);
        read(proj, "mass", p.mass);
        read(proj, "massAuto", p.massAuto);  // files from before 1.0.2 keep the mass they were saved with
        read(proj, "massScale", p.massScale);
        read(proj, "loadAt", p.loadAt);
        std::string strength;
        read(proj, "strength", strength);
        p.strength = strength == "aerobatic" ? StrengthClass::Aerobatic : strength == "airliner" ? StrengthClass::Airliner : StrengthClass::Normal;
        if (const auto it = proj.find("spar"); it != proj.end() && it->is_object()) {
            std::string material;
            read(*it, "material", material);
            for (std::size_t i = 0; i < kMaterialNames.size(); ++i) {
                if (material == kMaterialNames[i]) p.spar.material = static_cast<WingMaterial>(i);
            }
            read(*it, "width", p.spar.width);
            read(*it, "cap", p.spar.cap);
            p.spar.width = std::isfinite(p.spar.width) ? std::clamp(p.spar.width, 0.02, 0.60) : SparDesign{}.width;
            p.spar.cap = std::isfinite(p.spar.cap) ? std::clamp(p.spar.cap, 0.0, 2.0) : 0.0;
        }
        std::string sectionName;
        read(proj, "section", sectionName);
        p.kind = sectionName == "airframe" ? DesignKind::Airframe : DesignKind::Airfoil;

        read(proj, "airfoilPointsPerSide", p.airfoilPointsPerSide);
        if (const auto it = proj.find("parts"); it != proj.end()) {
            if (!it->is_array()) throw std::runtime_error("\"parts\" should be a list of parts");  // an empty list is a blank design
            if (it->size() > kMaxParts) throw std::runtime_error("it has more than " + std::to_string(kMaxParts) + " parts");
            p.parts.clear();
            for (const json& pj : *it) {
                if (!pj.is_object()) throw std::runtime_error("each part should be a group of values");
                Part part;
                read(pj, "name", part.name);
                std::string kind = "wing";
                read(pj, "kind", kind);
                part.kind = kind == "tail" ? PartKind::Tail : kind == "fin" ? PartKind::Fin : kind == "body" ? PartKind::Body : kind == "engine" ? PartKind::Engine : PartKind::Wing;
                if (part.isEngine()) {
                    const json& ej = section(pj, "engine");
                    EngineParams& e = part.engine;
                    std::string type = "propeller";
                    read(ej, "type", type);
                    e.type = type == "jet" ? EngineType::Jet : EngineType::Propeller;
                    read(ej, "power", e.power);
                    read(ej, "propDiameter", e.propDiameter);
                    read(ej, "thrust", e.thrust);
                    read(ej, "length", e.length);
                    read(ej, "diameter", e.diameter);
                }
                if (part.isBody()) {
                    const json& bj = section(pj, "body");
                    BodyParams& b = part.body;
                    read(bj, "length", b.length);
                    read(bj, "width", b.width);
                    read(bj, "height", b.height);
                    read(bj, "nose", b.nose);
                    read(bj, "tail", b.tail);
                    read(bj, "tailSize", b.tailSize);
                    read(bj, "tailUp", b.tailUp);
                    read(bj, "wingAt", b.wingAt);
                    read(bj, "wingHeight", b.wingHeight);
                    read(bj, "wingSpan", b.wingSpan);
                    read(bj, "wingSweep", b.wingSweep);
                    read(bj, "wingAspect", b.wingAspect);
                    part.mirror = false;
                }
                read(pj, "mirror", part.mirror);
                if (const auto pos = pj.find("position"); pos != pj.end()) {
                    if (!pos->is_array() || pos->size() != 3) throw std::runtime_error("a part position should be 3 numbers");
                    part.position = glm::dvec3((*pos)[0].get<double>(), (*pos)[1].get<double>(), (*pos)[2].get<double>());
                }
                if (!readAirfoil(section(pj, "airfoil"), part.airfoil, error)) return false;
                readWing(section(pj, "wing"), part.wing);
                p.parts.push_back(std::move(part));
            }
        } else {
            // Files from version 1 hold only one wing.
            const json& af = section(proj, "airfoil");
            if (!readAirfoil(af, p.parts.front().airfoil, error)) return false;
            read(af, "pointsPerSide", p.airfoilPointsPerSide);
            readWing(section(proj, "wing"), p.parts.front().wing);
        }

        const json& c = section(proj, "conditions");
        read(c, "airspeed", p.conditions.airspeed);
        read(c, "altitude", p.conditions.altitude);
        read(c, "temperatureOffset", p.conditions.temperatureOffset);
        read(c, "angleOfAttack", p.conditions.angleOfAttack);

        const json& t = section(proj, "tunnel");
        std::string tunnelCase, tunnelView, tunnelSlice;
        read(t, "slice", tunnelSlice);
        read(t, "slicePosition", p.tunnel.slicePosition);
        read(t, "smoke", p.tunnel.smoke);
        read(t, "lines", p.tunnel.lines);
        read(t, "slicePart", p.tunnel.slicePart);
        if (t.contains("test") && t["test"].is_object()) {
            const json& tt = t["test"];
            std::string sweep;
            read(tt, "sweep", sweep);
            if (sweep == "angle") p.tunnel.testWhat = 0;
            if (sweep == "airspeed") p.tunnel.testWhat = 1;
            if (sweep == "altitude") p.tunnel.testWhat = 2;
            read(tt, "seconds", p.tunnel.testSeconds);
            for (const char* key : {"from", "to"}) {
                if (!tt.contains(key) || !tt[key].is_array() || tt[key].size() != 3) continue;
                double* dst = key[0] == 'f' ? p.tunnel.testFrom : p.tunnel.testTo;
                for (std::size_t i = 0; i < 3; ++i) {
                    if (tt[key][i].is_number()) dst[i] = tt[key][i].get<double>();
                }
            }
        }
        if (tunnelSlice == "side") p.tunnel.sliceView = 0;
        if (tunnelSlice == "top") p.tunnel.sliceView = 1;
        read(t, "case", tunnelCase);
        read(t, "view", tunnelView);
        read(t, "cellsPerDiameter", p.tunnel.cellsPerDiameter);
        if (tunnelCase == "cylinder-re20") p.tunnel.testCase = 0;
        if (tunnelCase == "cylinder-re100") p.tunnel.testCase = 1;
        if (tunnelCase == "my-wing") p.tunnel.testCase = 2;
        if (tunnelView == "speed") p.tunnel.view = 0;
        if (tunnelView == "swirl") p.tunnel.view = 1;
    } catch (const std::exception& e) {
        error = std::string("project.json is damaged: ") + e.what() + ".";
        return false;
    }

    if (const std::string problem = checkProject(p); !problem.empty()) {
        error = "project.json has an impossible value: " + problem + ".";
        return false;
    }
    // Drawing detail outside the limits is moved to the nearest one.
    p.airfoilPointsPerSide = std::clamp(p.airfoilPointsPerSide, kMinAirfoilPoints, kMaxAirfoilPoints);
    for (Part& part : p.parts) part.wing.spanStations = std::clamp(part.wing.spanStations, kMinSpanStations, kMaxSpanStations);
    p.mass = std::isfinite(p.mass) ? std::clamp(p.mass, 0.0, 1.0e6) : 0.0;
    p.massScale = std::isfinite(p.massScale) ? std::clamp(p.massScale, kMinMassScale, kMaxMassScale) : 1.0;
    p.loadAt = std::isfinite(p.loadAt) ? std::clamp(p.loadAt, 0.0, 1.0) : kDefaultLoadAt;
    for (Part& part : p.parts) {
        for (int i = 0; i < 3; ++i) part.position[i] = std::clamp(part.position[i], -1.0e4, 1.0e4);  // [m]
        if (part.isBody()) clampBody(part.body);
        if (part.isEngine()) clampEngine(part.engine);
    }
    p.tunnel.cellsPerDiameter = p.tunnel.cellsPerDiameter >= 30 ? 40 : 20;  // the two grids the tunnel offers
    p.tunnel.slicePosition = std::isfinite(p.tunnel.slicePosition) ? std::clamp(p.tunnel.slicePosition, 0.0, 1.0) : 0.3;
    p.tunnel.slicePart = std::clamp(p.tunnel.slicePart, 0, std::max(0, static_cast<int>(p.parts.size()) - 1));
    {
        static constexpr double kLo[3] = {-20.0, 0.5, -500.0}, kHi[3] = {25.0, 300.0, 20000.0}, kDefFrom[3] = {-4.0, 5.0, 0.0},
                                kDefTo[3] = {22.0, 40.0, 5000.0};
        for (int i = 0; i < 3; ++i) {
            double& f = p.tunnel.testFrom[i];
            double& to = p.tunnel.testTo[i];
            f = std::isfinite(f) ? std::clamp(f, kLo[i], kHi[i]) : kDefFrom[i];
            to = std::isfinite(to) ? std::clamp(to, kLo[i], kHi[i]) : kDefTo[i];
        }
        p.tunnel.testWhat = std::clamp(p.tunnel.testWhat, 0, 2);
        p.tunnel.testSeconds = std::isfinite(p.tunnel.testSeconds) ? std::clamp(p.tunnel.testSeconds, 1.0, 600.0) : 10.0;
    }

    out = std::move(p);
    return true;
}

}  // namespace

bool projectFromJson(std::string_view text, Project& out, std::string& error) {
    try {
        return readProjectJson(text, out, error);
    } catch (const std::exception& e) {  // e.g. "format" holding a number instead of text
        error = std::string("project.json is damaged: ") + e.what() + ".";
        return false;
    }
}

bool saveProjectFile(const std::filesystem::path& path, const Project& project, std::string& error) {
    const std::string text = projectToJson(project);

    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 64 * 1024)) {
        error = "out of memory";
        return false;
    }
    void* buffer = nullptr;
    std::size_t size = 0;
    const bool ok = mz_zip_writer_add_mem(&zip, kJsonEntry, text.data(), text.size(), MZ_BEST_COMPRESSION) &&
                    mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size);
    std::string bytes;
    if (ok) bytes.assign(static_cast<const char*>(buffer), size);
    mz_free(buffer);
    mz_zip_writer_end(&zip);
    if (!ok) {
        error = "the project couldn't be packed into a zip";
        return false;
    }
    return fileio::writeFileAtomic(path, bytes, error);
}

bool loadProjectFile(const std::filesystem::path& path, Project& out, std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        error = "The file doesn't exist any more (it may have been moved or deleted).";
        return false;
    }
    const auto bytes = fileio::readFile(path, kMaxFileBytes);
    if (!bytes) {
        error = "The file couldn't be read (it may be open in another program, or too large).";
        return false;
    }

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, bytes->data(), bytes->size(), 0)) {
        error = "This isn't an Aerowright project file (it isn't a zip), or it is damaged.";
        return false;
    }
    std::string text;
    bool found = false, readOk = false;
    const int index = mz_zip_reader_locate_file(&zip, kJsonEntry, nullptr, 0);
    mz_zip_archive_file_stat stat{};
    if (index >= 0 && mz_zip_reader_file_stat(&zip, static_cast<mz_uint>(index), &stat)) {
        found = true;
        if (stat.m_uncomp_size <= kMaxJsonBytes) {
            std::size_t size = 0;
            if (void* data = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(index), &size, 0)) {
                text.assign(static_cast<const char*>(data), size);
                mz_free(data);
                readOk = true;
            }
        }
    }
    mz_zip_reader_end(&zip);
    if (!found) {
        error = "This isn't an Aerowright project file (there's no project.json inside).";
        return false;
    }
    if (!readOk) {
        error = "project.json inside the file is damaged or too large.";
        return false;
    }
    return projectFromJson(text, out, error);
}

bool hasProjectExtension(const std::filesystem::path& path) {
    const auto u8 = path.extension().u8string();
    std::string ext(u8.begin(), u8.end());
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return ext == kProjectExtension;
}

}  // namespace aw
