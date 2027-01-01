#include "ui/Panels.h"

#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <map>
#include <cfloat>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <future>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>

#include "app/App.h"
#include "app/Balance.h"
#include "app/Envelope.h"
#include "app/FlowLines.h"
#include "app/Guide.h"
#include "app/Mass.h"
#include "app/Summary.h"
#include "platform/FileDialog.h"
#include "app/WingLibrary.h"
#include "app/Log.h"
#include "app/Version.h"
#include "platform/Paths.h"
#include "core/Parallel.h"
#include "core/Units.h"
#include "ui/Layout.h"
#include "ui/ViewCube.h"

namespace aw::ui {
namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

std::string formatThousands(double value);
std::string format(const char* fmt, double value);

// Millions as "11.008 M", so they fit in a narrow column.
std::string bigNumber(double value) {
    return std::abs(value) >= 1e6 ? format("%.3f M", value / 1e6) : formatThousands(value);
}

// A force. Big ones lose their decimals, so they fit in a narrow column.
std::string force(double value, int decimals) {
    if (std::abs(value) >= 1e4) return formatThousands(value);
    char f[8];
    std::snprintf(f, sizeof(f), "%%.%df", decimals);
    return format(f, value);
}

std::string formatThousands(double value) {
    char raw[64];
    std::snprintf(raw, sizeof(raw), "%.0f", value);
    std::string digits = raw, out;
    const bool negative = !digits.empty() && digits[0] == '-';
    if (negative) digits.erase(0, 1);
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
    }
    return negative ? "-" + out : out;
}

std::string format(const char* fmt, double value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), fmt, value);
    return buffer;
}

// A number format with a unit after it: "%.1f" and "kt" -> "%.1f kt".
std::string withUnit(const char* fmt, const char* unit) { return std::string(fmt) + " " + unit; }

void tooltip(const char* text) {
    if (*text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", text);
    }
}

// ---- Where every part of a panel is drawn, so the tutorial can point at it ----
bool tutorialOn(const AppContext& ctx, const char* name) { return ctx.tutorialStep >= 0 && ctx.tutorialTarget == name; }

ImVec2 markStart() { return ImVec2(ImGui::GetCurrentWindow()->WorkRect.Min.x, ImGui::GetCursorScreenPos().y); }

void markRect(AppContext& ctx, const char* name, ImVec2 a, ImVec2 b) {
    if (ctx.tutorialStep < 0) return;
    const ImRect clip = ImGui::GetCurrentWindow()->InnerRect;
    AppContext::ScreenRect& r = ctx.tutorialTargets[name];
    r.x0 = std::max(a.x, clip.Min.x);
    r.y0 = std::max(a.y, clip.Min.y);
    r.x1 = std::min(b.x, clip.Max.x);
    r.y1 = std::min(b.y, clip.Max.y);
    r.frame = ImGui::GetFrameCount();
}

// From start (markStart) to just below the last thing drawn, across the panel.
void markEnd(AppContext& ctx, const char* name, ImVec2 start) {
    const float pad = 3.0f * ctx.dpiScale;
    markRect(ctx, name, ImVec2(start.x - pad, start.y - pad),
             ImVec2(ImGui::GetCurrentWindow()->WorkRect.Max.x + pad, ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y + pad));
}

void scrollIfTutorial(AppContext& ctx, const char* name) {
    if (tutorialOn(ctx, name) && ctx.tutorialScroll) {
        ImGui::SetScrollHereY(0.0f);
        ctx.tutorialScroll = false;
    }
}

// The sections in Properties. The tutorial can point at each one.
std::string gOpenSection;
ImVec2 gSectionStart;

void closeSection(AppContext& ctx) {
    if (gOpenSection.empty()) return;
    markEnd(ctx, ("prop." + gOpenSection).c_str(), gSectionStart);
    gOpenSection.clear();
}

bool sectionHeader(AppContext& ctx, const char* label) {
    closeSection(ctx);
    const char* id = std::strstr(label, "###");  // a longer title keeps its short name for the tutorial
    const char* shortName = id ? id + 3 : label;
    const std::string name = std::string("prop.") + shortName;
    if (tutorialOn(ctx, name.c_str())) ImGui::SetNextItemOpen(true);
    scrollIfTutorial(ctx, name.c_str());
    gOpenSection = shortName;
    gSectionStart = markStart();
    return ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen);
}

void textRightAligned(const std::string& text) {
    const float w = ImGui::CalcTextSize(text.c_str()).x;
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail > w) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - w);
    ImGui::TextUnformatted(text.c_str());
}

// One row in Properties: the name on the left, the value on the right.
bool beginProperties(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) return false;
    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.46f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.54f);
    return true;
}

void propertyRow(const char* label, const char* help) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (help) tooltip(help);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}

// The plane's mass, and how much a drag has changed it. Shown beside the mouse.
bool gMassFollows = false;     // the mass goes with the size of the parts
double gMass = 0.0, gMassBefore = 0.0;  // now, and before the drag [kg]

void followMass(const Project& project) {
    gMassFollows = project.kind == DesignKind::Airframe && project.massAuto && project.mass > 0.0;
    gMass = project.mass;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) gMassBefore = gMass;
}

std::string massLine() {
    std::string line = "Mass " + massText(gMass);
    const double by = std::abs(gMass - gMassBefore);
    std::string change = gMass >= 100.0 && by < 100.0 ? format("%.0f kg", by) : massText(by);  // whole kilograms, like the mass
    change.resize(change.size() - 3);  // without its " kg"
    if (change.find_first_of("123456789") != std::string::npos) line += (gMass > gMassBefore ? " (+" : " (-") + change + ")";
    return line;
}

// While a slider or number is being dragged, its value floats right beside the mouse.
void valueAtCursor(const char* value) {
    if (!ImGui::IsItemActive() || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
    std::string shown = value;
    if (gMassFollows && gMass != gMassBefore) shown += "\n" + massLine();
    const char* text = shown.c_str();
    const ImVec2 m = ImGui::GetIO().MousePos;
    const float s = ImGui::GetFontSize() / 16.0f;
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 p(m.x + 16.0f * s, m.y - size.y - 10.0f * s);
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    fg->AddRectFilled(ImVec2(p.x - 6.0f * s, p.y - 3.0f * s), ImVec2(p.x + size.x + 6.0f * s, p.y + size.y + 3.0f * s), IM_COL32(15, 18, 24, 235));
    fg->AddRect(ImVec2(p.x - 6.0f * s, p.y - 3.0f * s), ImVec2(p.x + size.x + 6.0f * s, p.y + size.y + 3.0f * s), IM_COL32(110, 160, 255, 200));
    fg->AddText(p, IM_COL32(255, 255, 255, 255), text);
}

template <typename T>
void valueAtCursor(const char* fmt, T v) {
    if (!ImGui::IsItemActive()) return;
    char text[96];
    std::snprintf(text, sizeof(text), fmt, v);
    valueAtCursor(text);
}

// Changes a value that is stored in one unit and shown in another, such as metres and millimetres.
bool dragScaled(const char* id, double* si, double displayScale, double speed, double minDisplay, double maxDisplay,
                const char* fmt) {
    double shown = *si * displayScale;
    ImGui::PushID(id);
    const bool changed = ImGui::DragScalar("##v", ImGuiDataType_Double, &shown, static_cast<float>(speed), &minDisplay,
                                           &maxDisplay, fmt, ImGuiSliderFlags_AlwaysClamp);
    valueAtCursor(fmt, shown);
    ImGui::PopID();
    if (changed) *si = shown / displayScale;
    return changed;
}

// The unit after a speed or height is a button with a list of units. The choice counts for the
// whole app.
void unitButton(AppContext& ctx, const char* now, int count, const char* (*nameOf)(int), const std::function<void(int)>& pick) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f * ctx.dpiScale, ImGui::GetStyle().FramePadding.y));
    if (ImGui::Button((std::string(now) + "##unit").c_str())) ImGui::OpenPopup("##units");
    ImGui::PopStyleVar();
    tooltip("Change the unit.");
    if (ImGui::BeginPopup("##units")) {
        for (int i = 0; i < count; ++i) {
            if (!ImGui::Selectable(nameOf(i), std::string(nameOf(i)) == now)) continue;
            pick(i);
            ctx.settingsChanged = true;
        }
        ImGui::EndPopup();
    }
}
void speedUnitButton(AppContext& ctx) {
    DisplayUnits& u = ctx.settings.units;
    ImGui::PushID("speedUnit");
    unitButton(ctx, u.speedName(), kSpeedUnitCount, [](int i) { return speedUnitName(static_cast<SpeedUnit>(i)); }, [&u](int i) { u.speed = static_cast<SpeedUnit>(i); });
    ImGui::PopID();
}
void heightUnitButton(AppContext& ctx) {
    DisplayUnits& u = ctx.settings.units;
    ImGui::PushID("heightUnit");
    unitButton(ctx, u.heightName(), kHeightUnitCount, [](int i) { return heightUnitName(static_cast<HeightUnit>(i)); }, [&u](int i) { u.height = static_cast<HeightUnit>(i); });
    ImGui::PopID();
}
float unitButtonWidth(const AppContext& ctx, const char* name) { return ImGui::CalcTextSize(name).x + 10.0f * ctx.dpiScale; }

bool dragInt(const char* id, int* v, int minV, int maxV, const char* fmt) {
    ImGui::PushID(id);
    const bool changed = ImGui::DragInt("##v", v, 0.25f, minV, maxV, fmt, ImGuiSliderFlags_AlwaysClamp);
    valueAtCursor(fmt, *v);
    ImGui::PopID();
    return changed;
}

// One row in the Results table.
void resultsSection(const char* title) {
    ImGui::TableNextRow(ImGuiTableRowFlags_None);
    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
    ImGui::TableSetColumnIndex(0);
    ImGui::TextDisabled("%s", title);
}

void resultsRow(const AppContext& ctx, const char* quantity, const std::string& value, const char* unit,
                const char* basis, const char* help = nullptr) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextUnformatted(quantity);
    // A narrow panel has no Basis column. The text then shows when you point at the row.
    const bool basisShown = (ImGui::TableGetColumnFlags(3) & ImGuiTableColumnFlags_IsEnabled) != 0;
    if (!basisShown && basis && basis[0]) {
        const std::string text = (help && *help ? std::string(help) + "\n\n" : std::string()) + "Worked out with: " + basis;
        tooltip(text.c_str());
    } else if (help) {
        tooltip(help);
    }
    ImGui::TableSetColumnIndex(1);
    const float wordsBase = ImGui::GetFontBaked()->Ascent;
    ImGui::PushFont(ctx.fonts.mono, ctx.fonts.monoSize);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(wordsBase - ImGui::GetFontBaked()->Ascent));  // on the same line as the words
    textRightAligned(value);
    ImGui::PopFont();
    ImGui::TableSetColumnIndex(2);
    ImGui::TextUnformatted(unit);
    ImGui::TableSetColumnIndex(3);
    ImGui::TextDisabled("%s", basis);
}

// Starts a panel.
bool beginPanel(const char* name, bool* open, ImGuiWindowFlags flags = 0) {
    ImGuiWindowClass windowClass;
    windowClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoCloseButton | ImGuiDockNodeFlags_NoWindowMenuButton;
    ImGui::SetNextWindowClass(&windowClass);
    return ImGui::Begin(name, open, flags);
}

void stressScale(const AppContext& ctx, ImDrawList* dl, ImVec2 corner, float height, bool onLeft = false);  // below

ImVec4 plotColorPrimary(const AppContext& ctx) {
    return ctx.theme == ThemeKind::Dark ? ImVec4(0.42f, 0.62f, 0.96f, 1.0f) : ImVec4(0.15f, 0.39f, 0.84f, 1.0f);
}
ImVec4 plotColorSecondary(const AppContext& ctx) {
    return ctx.theme == ThemeKind::Dark ? ImVec4(0.90f, 0.62f, 0.30f, 1.0f) : ImVec4(0.80f, 0.45f, 0.10f, 1.0f);
}

}  // namespace

// ---------------------------------------------------------------------------
// Parts
// ---------------------------------------------------------------------------

void addPart(AppContext& ctx, PartKind kind) {
    if (ctx.project.parts.size() >= kMaxParts) {
        logWarning("A design can have up to " + std::to_string(kMaxParts) + " parts.");
        return;
    }
    Project& p = ctx.project;
    Part part = kind == PartKind::Wing ? makeWingFor(p) : makePart(kind, p.main());
    if (const Part* body = p.firstBody(); body && (kind == PartKind::Tail || kind == PartKind::Fin)) {
        // Tails go at the back of the body.
        if (!p.hasLiftingPart()) {  // size them from the body when there's no wing to go by
            const double L = body->body.length;
            part.wing.span = kind == PartKind::Fin ? 0.40 * L : 0.36 * L;
            part.wing.rootChord = 0.13 * L;
            part.wing.tipChord = 0.07 * L;
        }
        part.position = pointOnBody(*body, 1.0 - 1.08 * part.wing.rootChord / body->body.length, kind == PartKind::Fin ? 0.85 : 0.0);
    }
    if (kind == PartKind::Body && !p.hasLiftingPart()) part.position = glm::dvec3(0.0);
    const bool firstWing = kind == PartKind::Wing && std::none_of(p.parts.begin(), p.parts.end(), [](const Part& q) { return q.kind == PartKind::Wing; });
    p.parts.push_back(part);
    if (firstWing) fitJetsToWing(p, static_cast<int>(p.parts.size()) - 1);
    ctx.selectedPart = static_cast<int>(ctx.project.parts.size()) - 1;
    ctx.markEdited();
    logInfo(std::string("Added a ") + partKindName(kind) + ".");
}


// Whether a wing that is put on a plane is resized to the span of the plane's own wing.
bool gResizeToPlane = true;

void wingLibraryMenu(AppContext& ctx) {
    const bool airframe = ctx.project.kind == DesignKind::Airframe;
    if (!ImGui::BeginMenu("From My wings")) {
        tooltip(airframe ? "Takes the place of this plane's wing."
                         : "Wings you saved.");
        return;
    }
    const auto wings = listSavedWings(paths::wingsDir());
    if (wings.empty()) ImGui::TextDisabled("None yet. Select a wing and press Save to My wings.");
    if (airframe && !wings.empty()) {
        ImGui::MenuItem("Resize to suit this plane", nullptr, &gResizeToPlane);
        tooltip("Scales the wing to the plane's span.");
        ImGui::Separator();
    }
    for (const SavedWing& w : wings) {
        if (!ImGui::MenuItem(w.name.c_str())) continue;
        Part part;
        std::string error;
        if (!loadWing(w.path, part, error)) {
            logWarning("Could not open " + w.name + ": " + error + ".");
            continue;
        }
        Project& p = ctx.project;
        if (airframe) {
            const bool had = p.hasLiftingPart() && std::any_of(p.parts.begin(), p.parts.end(), [](const Part& q) { return q.kind == PartKind::Wing; });
            if (!had && p.parts.size() >= kMaxParts) {
                logWarning("A design can have up to " + std::to_string(kMaxParts) + " parts.");
                continue;
            }
            useAsMainWing(p, part, gResizeToPlane);
            for (std::size_t k = 0; k < p.parts.size(); ++k) {
                if (p.parts[k].kind == PartKind::Wing) {
                    ctx.selectedPart = static_cast<int>(k);
                    break;
                }
            }
            ctx.markEdited();
            logInfo(had ? "The wing is now " + w.name + "." : "Added " + w.name + " from My wings.");
            continue;
        }
        if (p.parts.size() >= kMaxParts) {
            logWarning("A design can have up to " + std::to_string(kMaxParts) + " parts.");
            continue;
        }
        part.position = p.parts.empty() ? glm::dvec3(0.0) : makeWingFor(p).position;  // above the main wing
        p.parts.push_back(part);
        ctx.selectedPart = static_cast<int>(p.parts.size()) - 1;
        ctx.markEdited();
        logInfo("Added " + w.name + " from My wings.");
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Open the My wings folder")) dialogs::openFolder(paths::wingsDir());
    ImGui::EndMenu();
}

// Buttons for a wing: save it in My wings, put it on a plane, or test it on its own.
void wingTransferButtons(AppContext& ctx) {
    if (ctx.project.parts.empty()) return;
    const Part& part = ctx.project.parts[static_cast<std::size_t>(std::clamp(ctx.selectedPart, 0, static_cast<int>(ctx.project.parts.size()) - 1))];
    if (part.bodyLike()) return;
    if (ImGui::Button("Save to My wings")) {
        std::string error;
        const auto file = saveWing(paths::wingsDir(), part, error);
        if (file.empty()) logWarning("Could not save " + part.name + ": " + error + ".");
        else logInfo("Saved " + part.name + " to My wings.");
    }
    tooltip("Keep this wing to use in any design.");
    ImGui::SameLine();
    if (ctx.project.kind == DesignKind::Airfoil) {
        if (ImGui::Button("Put on a plane")) ImGui::OpenPopup("##putOnPlane");
        tooltip("Open a ready-made plane with this wing.");
        if (ImGui::BeginPopup("##putOnPlane")) {
            ImGui::TextDisabled("Put %s on:", part.name.c_str());
            ImGui::MenuItem("Resize to suit the plane", nullptr, &gResizeToPlane);
            tooltip("Scales the wing to the plane's span.");
            ImGui::Separator();
            const auto& list = designTemplates();
            for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                if (list[static_cast<std::size_t>(i)].kind != DesignKind::Airframe) continue;
                if (!ImGui::MenuItem(list[static_cast<std::size_t>(i)].name)) continue;
                std::string error;
                saveWing(paths::wingsDir(), part, error);  // so it can be brought back later too
                Project plane = makeDesign(i);
                useAsMainWing(plane, part, gResizeToPlane);
                plane.name = std::string(list[static_cast<std::size_t>(i)].name) + " with " + part.name;
                ctx.pendingDesign = plane;
                ctx.fileRequest = FileAction::New;
            }
            ImGui::EndPopup();
        }
    } else {
        if (ImGui::Button("Test in Airfoil")) {
            ctx.pendingDesign = designForWing(part, ctx.project.conditions);
            ctx.fileRequest = FileAction::New;
        }
        tooltip("Open this wing on its own.");
    }
}

// Adds an engine: a propeller on the nose, or two jets under the wing, sized to the plane.
void addEngine(AppContext& ctx, EngineType type) {
    Project& p = ctx.project;
    if (p.parts.size() >= kMaxParts) {
        logWarning("A design can have up to " + std::to_string(kMaxParts) + " parts.");
        return;
    }
    const Part* body = p.firstBody();
    const Part& wing = p.main();
    const double size = body ? body->body.length : std::max(wing.wing.span, 0.2);  // how big the plane is [m]
    Part e = makePart(PartKind::Engine, wing);
    e.engine.type = type;
    if (type == EngineType::Propeller) {
        e.name = "Engine";
        e.mirror = false;
        e.engine.diameter = body ? 0.8 * std::min(body->body.width, body->body.height) : 0.05 * size;
        e.engine.length = 2.0 * e.engine.diameter;
        e.engine.propDiameter = body ? 1.6 * body->body.height : 0.17 * size;
        e.engine.power = 150000.0 * std::pow(size / 8.0, 2.5);  // about 150 kW for an 8 m light plane
        e.position = body ? body->position - glm::dvec3(0.04 * e.engine.length, 0.0, 0.0) : e.position;
    } else {
        e.name = "Jets";
        e.mirror = true;
        e.engine.diameter = 0.06 * size;
        e.engine.length = 0.11 * size;
        e.engine.thrust = 120000.0 * std::pow(size / 37.0, 2.5);  // about 120 kN each on a 37 m airliner
        clampEngine(e.engine);
        // Under the main wing, or where one will go, further out than any jets already there.
        const auto main = std::find_if(p.parts.begin(), p.parts.end(), [](const Part& q) { return q.kind == PartKind::Wing; });
        const Part w = main != p.parts.end() ? *main : makeWingFor(p);
        double beyond = 0.0;
        for (const Part& q : p.parts) {
            if (q.isEngine() && main != p.parts.end() && q.mountedOn == static_cast<int>(main - p.parts.begin())) beyond = std::max(beyond, q.mountShare);
        }
        e.position = jetSpot(w, e, jetShare(p, w, e, beyond));
    }
    clampEngine(e.engine);
    p.parts.push_back(e);
    ctx.selectedPart = static_cast<int>(p.parts.size()) - 1;
    ctx.markEdited();
    logInfo(type == EngineType::Jet ? "Added two jet engines." : "Added a propeller engine.");
}

// What the Add part menu offers. The Airfoil section only makes wings.
void addPartMenuItems(AppContext& ctx) {
    const bool airframe = ctx.project.kind == DesignKind::Airframe;
    if (ImGui::MenuItem("Wing")) addPart(ctx, PartKind::Wing);
    tooltip(airframe && ctx.project.firstBody() && !ctx.project.hasLiftingPart() ? "Sized to suit the body."
                                                                                  : "A copy of the main wing, above it.");
    if (airframe) {
        if (ImGui::MenuItem("Body")) addPart(ctx, PartKind::Body);
        tooltip("The fuselage.");
        if (ImGui::MenuItem("Tail")) addPart(ctx, PartKind::Tail);
        tooltip("Keeps the nose steady.");
        if (ImGui::MenuItem("Fin")) addPart(ctx, PartKind::Fin);
        tooltip("Keeps it pointing into the wind.");
        if (ImGui::MenuItem("Engine: propeller")) addEngine(ctx, EngineType::Propeller);
        tooltip("On the nose, or in front of the wing.");
        if (ImGui::MenuItem("Engines: two jets")) addEngine(ctx, EngineType::Jet);
        tooltip("Under the wings.");
    }
    wingLibraryMenu(ctx);
}

void duplicatePart(AppContext& ctx) {
    auto& parts = ctx.project.parts;
    if (parts.size() >= kMaxParts) {
        logWarning("A design can have up to " + std::to_string(kMaxParts) + " parts.");
        return;
    }
    if (parts.empty() || ctx.wholeSelected) return;
    const int i = std::clamp(ctx.selectedPart, 0, std::max(0, static_cast<int>(parts.size()) - 1));
    if (pasteParts(ctx.project, {parts[static_cast<std::size_t>(i)]}) == 0) return;
    ctx.selectedPart = static_cast<int>(parts.size()) - 1;
    ctx.markEdited();
}

// Copy and paste. The copied parts stay inside the app, also when another design is opened.
void copyPart(AppContext& ctx) {
    const auto& parts = ctx.project.parts;
    if (parts.empty()) return;
    if (ctx.wholeSelected) ctx.clipboard = parts;
    else ctx.clipboard = {parts[static_cast<std::size_t>(std::clamp(ctx.selectedPart, 0, static_cast<int>(parts.size()) - 1))]};
    logInfo("Copied " + (ctx.clipboard.size() == 1 ? ctx.clipboard.front().name : std::to_string(ctx.clipboard.size()) + " parts") + ".");
}

void pasteCopied(AppContext& ctx) {
    if (ctx.clipboard.empty()) return;
    auto& parts = ctx.project.parts;
    const int added = pasteParts(ctx.project, ctx.clipboard);
    if (added == 0) {
        const bool full = parts.size() + ctx.clipboard.size() > kMaxParts;
        ctx.showMessage("Can't paste", full ? "A design can have up to " + std::to_string(kMaxParts) + " parts."
                                            : "Airfoil designs take wings only. Open an airframe to paste this part.");
        return;
    }
    ctx.wholeSelected = false;
    ctx.selectedPart = static_cast<int>(parts.size()) - 1;
    ctx.markEdited();
    logInfo("Pasted " + (added == 1 ? parts.back().name : std::to_string(added) + " parts") + ".");
}

// Deletes the whole design. One undo brings it all back.
void deleteAll(AppContext& ctx) {
    if (ctx.project.parts.empty()) return;
    ctx.project.parts.clear();
    ctx.project.mass = 0.0;
    ctx.project.massAuto = ctx.project.kind == DesignKind::Airframe;  // as in a new, empty design
    ctx.project.massScale = 1.0;
    ctx.selectedPart = 0;
    ctx.wholeSelected = false;
    ctx.markEdited();
    logInfo("Deleted everything in " + ctx.project.name + " (Ctrl+Z brings it back).");
}

void deletePart(AppContext& ctx) {
    auto& parts = ctx.project.parts;
    if (parts.empty()) return;
    if (ctx.wholeSelected) {
        deleteAll(ctx);
        return;
    }
    const int i = std::clamp(ctx.selectedPart, 0, std::max(0, static_cast<int>(parts.size()) - 1));
    logInfo("Deleted " + parts[static_cast<std::size_t>(i)].name + " (Ctrl+Z brings it back).");
    parts.erase(parts.begin() + i);
    for (Part& e : parts) {  // a part before them is gone, so their wing has moved up one place in the list
        if (e.mountedOn == i) e.mountedOn = -1;
        else if (e.mountedOn > i) --e.mountedOn;
    }
    ctx.selectedPart = std::max(0, std::min(i, static_cast<int>(parts.size()) - 1));
    ctx.markEdited();
}

void cutPart(AppContext& ctx) {
    if (ctx.project.parts.empty()) return;
    copyPart(ctx);
    deletePart(ctx);
}

void mirrorPart(AppContext& ctx) {
    auto& parts = ctx.project.parts;
    if (parts.empty() || ctx.wholeSelected) return;
    Part& part = parts[static_cast<std::size_t>(std::clamp(ctx.selectedPart, 0, static_cast<int>(parts.size()) - 1))];
    if (part.isBody()) return;
    part.mirror = !part.mirror;
    if (part.mirror) part.position.y = std::max(0.0, part.position.y);
    ctx.markEdited();
}

// Edit menu, the parts list's menus and the editor's.
void clipboardMenuItems(AppContext& ctx) {
    if (ImGui::MenuItem("Cut", "Ctrl+X", false, !ctx.project.empty())) cutPart(ctx);
    if (ImGui::MenuItem("Copy", "Ctrl+C", false, !ctx.project.empty())) copyPart(ctx);
    if (ImGui::MenuItem("Paste", "Ctrl+V", false, !ctx.clipboard.empty())) pasteCopied(ctx);
}


// ---------------------------------------------------------------------------
// 3D editor: drag handles on the selected part
// ---------------------------------------------------------------------------

namespace {

enum HandleKind { kHandleMove, kHandleSpan, kHandleRootChord, kHandleTipChord, kHandleSweep, kHandleDihedral, kHandleTwist, kHandleCamber, kHandleCount };

struct HandleInfo {
    const char* name;
    const char* help;
    double WingParams::*field;  // the value it changes (nullptr = Move)
    double display;             // what to multiply it by to show it
    const char* unit;
    double lo, hi;              // the limits
    double fine, coarse;        // the steps it snaps to (coarse = with Ctrl)
    ImU32 colour;
    double Naca4Params::*airfoilField = nullptr;  // for the airfoil handles, instead of field
    double BodyParams::*bodyField = nullptr;      // for the body handles, instead of field
};

// The value a handle changes on a part (nullptr = Move).
double* handleValue(Part& part, const HandleInfo& info) {
    if (info.field) return &(part.wing.*info.field);
    if (info.airfoilField) return &(part.airfoil.*info.airfoilField);
    if (info.bodyField) return &(part.body.*info.bodyField);
    return nullptr;
}

const HandleInfo& handleInfo(int kind, const Part& part) {
    // The names of the handles on a body.
    static const HandleInfo kBody[kHandleCount] = {
        {"Move", "Drag to move the body (across the screen).", nullptr, 1000.0, "mm", -100.0, 100.0, 0.001, 0.01, IM_COL32(240, 240, 245, 255)},
        {"Length", "Drag to make the body longer or shorter.", nullptr, 1000.0, "mm", 0.05, 100.0, 0.001, 0.01, IM_COL32(90, 200, 120, 255), nullptr,
         &BodyParams::length},
        {"Width", "Drag to make the body wider or narrower.", nullptr, 1000.0, "mm", 0.005, 20.0, 0.001, 0.01, IM_COL32(80, 160, 255, 255), nullptr,
         &BodyParams::width},
        {"Height", "Drag to make the body taller or flatter.", nullptr, 1000.0, "mm", 0.005, 20.0, 0.001, 0.01, IM_COL32(80, 160, 255, 255), nullptr,
         &BodyParams::height},
        {"Nose", "Drag to make the nose longer (pointed) or shorter (blunt).", nullptr, 100.0, "%", 0.02, 0.6, 0.005, 0.05,
         IM_COL32(240, 180, 60, 255), nullptr, &BodyParams::nose},
        {"Tail rise", "Drag to raise or lower the tail end.", nullptr, 100.0, "%", 0.0, 1.0, 0.01, 0.1, IM_COL32(230, 110, 220, 255), nullptr,
         &BodyParams::tailUp},
        {"Tail end", "Drag to make the tail end blunter or more pointed.", nullptr, 100.0, "%", 0.0, 1.0, 0.01, 0.1, IM_COL32(240, 100, 90, 255),
         nullptr, &BodyParams::tailSize},
        {nullptr, nullptr, nullptr, 1.0, "", 0.0, 1.0, 1.0, 1.0, 0},
    };
    if (part.isBody()) return kBody[kind];
    if (part.isEngine()) return kind == kHandleMove ? kBody[kHandleMove] : kBody[kHandleCamber];  // engines: move only
    const bool mirror = part.mirror;
    static const HandleInfo kSpan{"Span", "Drag to make the part longer or shorter.", &WingParams::span, 1000.0, "mm", 0.02, 120.0, 0.001, 0.01,
                                  IM_COL32(90, 200, 120, 255)};
    static const HandleInfo kLength{"Length", "Drag to make the part longer or shorter.", &WingParams::span, 500.0, "mm", 0.02, 120.0, 0.002, 0.02,
                                    IM_COL32(90, 200, 120, 255)};
    static const HandleInfo kInfo[kHandleCount] = {
        {"Move", "Drag to move the part.", nullptr, 1000.0, "mm", -100.0, 100.0, 0.001, 0.01, IM_COL32(240, 240, 245, 255)},
        kSpan,
        {"Root chord", "Drag to change the root chord.", &WingParams::rootChord, 1000.0, "mm", 0.005, 20.0, 0.001, 0.01,
         IM_COL32(80, 160, 255, 255)},
        {"Tip chord", "Drag to change the tip chord.", &WingParams::tipChord, 1000.0, "mm", 0.001, 20.0, 0.001, 0.01,
         IM_COL32(80, 160, 255, 255)},
        {"Sweep", "Drag to sweep the part back or forward.", &WingParams::sweep, 1.0, "°", -45.0, 70.0, 0.1, 1.0, IM_COL32(240, 180, 60, 255)},
        {"Dihedral", "Drag to raise or lower the tips. 90° stands the part up.", &WingParams::dihedral, 1.0, "°", -90.0, 90.0, 0.1, 1.0,
         IM_COL32(230, 110, 220, 255)},
        {"Twist", "Drag to twist the tip nose up or down.", &WingParams::twist, 1.0, "°", -15.0, 15.0, 0.1, 1.0, IM_COL32(240, 100, 90, 255)},
        {"Camber", "Drag up for more camber.", nullptr, 100.0, "%", 0.0, 0.09, 0.001,
         0.01, IM_COL32(70, 220, 230, 255), &Naca4Params::maxCamber},
    };
    if (kind == kHandleSpan && !mirror) return kLength;
    return kInfo[kind];
}

// Where a handle sits on a part.
glm::dvec3 handlePoint(const Part& part, int kind) {
    if (part.bodyLike()) {
        const BodyParams b = part.bodyShape();
        const double mid = b.nose + 0.5 * std::max(0.0, 1.0 - b.nose - b.tail);
        const BodySection end = bodySection(b, 1.0);
        switch (kind) {
            case kHandleMove: return part.position + glm::dvec3(mid * b.length, 0.0, 0.0);
            case kHandleSpan: return part.position + glm::dvec3(1.04 * b.length, 0.0, end.centreZ);
            case kHandleRootChord: return part.position + glm::dvec3(mid * b.length, 0.5 * b.width, 0.0);
            case kHandleTipChord: return part.position + glm::dvec3(mid * b.length, 0.0, 0.5 * b.height);
            case kHandleSweep: return part.position + glm::dvec3(b.nose * b.length, 0.0, 0.5 * b.height);
            case kHandleDihedral: return part.position + glm::dvec3(b.length, 0.0, end.centreZ + 0.5 * b.height * end.size + 0.06 * b.height);
            case kHandleTwist: return part.position + glm::dvec3(b.length, 0.0, end.centreZ - 0.5 * b.height * end.size - 0.06 * b.height);
            default: return part.position;
        }
    }
    const WingParams& w = part.wing;
    const SectionPose root = sectionPose(w, 0.0, false, part.position);
    const SectionPose tip = sectionPose(w, 1.0, false, part.position);
    switch (kind) {
        case kHandleMove: return root.point(0.25, 0.0);
        case kHandleSpan: return tip.point(0.5, 0.0);
        case kHandleRootChord: return root.point(1.0, 0.0);
        case kHandleTipChord: return tip.point(1.0, 0.0);
        case kHandleSweep: return tip.point(0.0, 0.0);
        case kHandleDihedral: return tip.point(0.25, 0.0) + tip.upDir * std::max(0.6 * tip.chord, 0.04 * w.span);
        case kHandleTwist: return tip.point(1.35, 0.0);
        case kHandleCamber: {  // above the root's highest point; rises as the camber grows
            const SectionPose mid = sectionPose(w, 0.15, false, part.position);
            return mid.point(part.airfoil.maxCamberPosition, part.airfoil.maxCamber + 0.6 * part.airfoil.thickness + 0.12);
        }
        default: return part.position;
    }
}

struct ViewProjector {
    glm::mat4 mvp;
    ImVec2 origin, size;
    // Where a point is on the screen. False if it is behind the camera.
    bool operator()(const glm::dvec3& p, ImVec2& out) const {
        const glm::vec4 c = mvp * glm::vec4(glm::vec3(p), 1.0f);
        if (c.w <= 1e-6f) return false;
        out = ImVec2(origin.x + (c.x / c.w * 0.5f + 0.5f) * size.x, origin.y + (0.5f - c.y / c.w * 0.5f) * size.y);
        return true;
    }
};

// The part under the mouse, or -1.
int pickPart(const AppContext& ctx, const ViewProjector& proj, ImVec2 mouse) {
    const Mesh& mesh = ctx.results.wingMesh;
    std::vector<glm::vec3> screen(mesh.positions.size());  // x, y, depth
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const glm::vec4 c = proj.mvp * glm::vec4(mesh.positions[i], 1.0f);
        screen[i] = c.w > 1e-6f ? glm::vec3(proj.origin.x + (c.x / c.w * 0.5f + 0.5f) * proj.size.x,
                                            proj.origin.y + (0.5f - c.y / c.w * 0.5f) * proj.size.y, c.z / c.w)
                                : glm::vec3(-1e9f);
    }
    int best = -1;
    float bestDepth = 1e9f;
    for (std::size_t p = 0; p < ctx.results.partTriangles.size(); ++p) {
        const auto [first, count] = ctx.results.partTriangles[p];
        for (std::uint32_t k = first; k + 2 < first + count && k + 2 < mesh.indices.size(); k += 3) {
            const glm::vec3 &a = screen[mesh.indices[k]], &b = screen[mesh.indices[k + 1]], &c = screen[mesh.indices[k + 2]];
            const auto edge = [&](const glm::vec3& u, const glm::vec3& v) { return (v.x - u.x) * (mouse.y - u.y) - (v.y - u.y) * (mouse.x - u.x); };
            const float e0 = edge(a, b), e1 = edge(b, c), e2 = edge(c, a);
            const bool in = (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
            if (!in) continue;
            const float depth = (a.z + b.z + c.z) / 3.0f;
            if (depth < bestDepth) {
                bestDepth = depth;
                best = static_cast<int>(p);
            }
        }
    }
    return best;
}

double snapTo(double v, double step) { return std::round(v / step) * step; }

// Shows the wind tunnel with the Tests panel beside it.
void openTunnel(AppContext& ctx) {
    ctx.showTunnel = ctx.panels.graphs = true;
    ctx.focusTests = true;
    ctx.focusPanel = kTunnelWindow;
}

// Starts the test, or stops it.
void runOrStopTest(AppContext& ctx) {
    if (ctx.project.empty()) return;
    if (ctx.tunnelTest.running()) {
        ctx.tunnelTest.stop();
        ctx.tunnelTestKey.clear();
        return;
    }
    ctx.showTunnel = ctx.panels.graphs = true;
    ctx.focusPanel = kTunnelWindow;
    ctx.tunnelLive = false;
    ctx.tunnelTestRequest = true;
}

// Starts or pauses live air on the design's wing. Only in the Airfoil section.
void runLiveAir(AppContext& ctx) {
    if (ctx.project.kind != DesignKind::Airfoil) return;
    ctx.showTunnel = true;
    ctx.focusPanel = kTunnelWindow;
    if (!ctx.tunnel) {
        ctx.project.tunnel.testCase = 2;
        ctx.tunnelRestart = true;
    } else {
        ctx.tunnel->running = !ctx.tunnelLive || !ctx.tunnel->running;
    }
    ctx.tunnelLive = true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Menu bar
// ---------------------------------------------------------------------------

void drawMenuBar(AppContext& ctx) {
    followMass(ctx.project);
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New design...", "Ctrl+N")) {
            ctx.showHome = true;
            ctx.homeCard = 3;
        }
        if (ImGui::BeginMenu("New from template")) {
            const auto& templates = designTemplates();
            for (int section = 0; section < 2; ++section) {
                ImGui::SeparatorText(section == 0 ? "Airfoil (wings)" : "Airframe (whole plane)");
                const DesignKind kind = section == 0 ? DesignKind::Airfoil : DesignKind::Airframe;
                for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
                    if (templates[static_cast<std::size_t>(i)].kind != kind) continue;
                    if (ImGui::MenuItem(templates[static_cast<std::size_t>(i)].name)) {
                        ctx.newPreset = i;
                        ctx.fileRequest = FileAction::New;
                    }
                    tooltip(templates[static_cast<std::size_t>(i)].about);
                }
                if (ImGui::MenuItem(section == 0 ? "Empty wing design" : "Empty airframe")) {
                    ctx.newPreset = section == 0 ? -1 : -2;
                    ctx.fileRequest = FileAction::New;
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Open...", "Ctrl+O")) ctx.fileRequest = FileAction::Open;
        tooltip("You can also drag a design onto the window.");
        if (ImGui::BeginMenu("Open recent", !ctx.settings.recentFiles.empty())) {
            std::filesystem::path chosen;
            for (std::size_t i = 0; i < ctx.settings.recentFiles.size(); ++i) {
                const auto& file = ctx.settings.recentFiles[i];
                const std::string label = std::to_string(i + 1) + "  " + paths::toUtf8(file.filename());
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::MenuItem(label.c_str())) chosen = file;
                ImGui::PopID();
                tooltip(paths::toUtf8(file).c_str());
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Clear recent files")) {
                ctx.settings.recentFiles.clear();
                ctx.settingsChanged = true;
            }
            ImGui::EndMenu();
            if (!chosen.empty()) {
                ctx.fileRequest = FileAction::OpenPath;
                ctx.fileRequestPath = chosen;
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S")) ctx.fileRequest = FileAction::Save;
        tooltip("Designs are kept in the saves folder.");
        if (ImGui::MenuItem("Save as...", "Ctrl+Shift+S")) ctx.fileRequest = FileAction::SaveAs;
        tooltip("Save a copy and keep working on it.");
        ImGui::Separator();
        if (ImGui::MenuItem("Save screenshot", "F12")) ctx.screenshotRequested = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4")) ctx.fileRequest = FileAction::Exit;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !ctx.undoStack.empty() || ctx.editPending)) ctx.undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !ctx.redoStack.empty())) ctx.redo();
        ImGui::Separator();
        if (ImGui::BeginMenu("Add part")) {
            addPartMenuItems(ctx);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        clipboardMenuItems(ctx);
        if (ImGui::MenuItem("Duplicate part", "Ctrl+D", false, !ctx.project.empty() && !ctx.wholeSelected)) duplicatePart(ctx);
        if (ImGui::MenuItem("Select all", "Ctrl+A", false, !ctx.project.empty())) ctx.wholeSelected = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Delete part", "Delete", false, !ctx.project.empty() && !ctx.wholeSelected)) deletePart(ctx);
        if (ImGui::MenuItem(ctx.project.kind == DesignKind::Airframe ? "Delete whole aircraft" : "Delete all parts", ctx.wholeSelected ? "Delete" : nullptr, false,
                            !ctx.project.empty()))
            deleteAll(ctx);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem(kAirframeWindow, nullptr, &ctx.panels.airframe);
        ImGui::MenuItem(kPropertiesWindow, nullptr, &ctx.panels.properties);
        ImGui::MenuItem(kTunnelWindow, nullptr, &ctx.showTunnel);
        ImGui::MenuItem(kViewportWindow, nullptr, &ctx.panels.viewport);
        ImGui::MenuItem(kGraphsWindow, nullptr, &ctx.panels.graphs);
        ImGui::MenuItem(kBalanceWindow, nullptr, &ctx.panels.balance);
        ImGui::MenuItem(kEnvelopeWindow, nullptr, &ctx.panels.envelope);
        ImGui::MenuItem(kStructureWindow, nullptr, &ctx.panels.structure);
        ImGui::Separator();
        ImGui::MenuItem(kSpanWindow, nullptr, &ctx.panels.span);
        ImGui::MenuItem(kResultsWindow, nullptr, &ctx.panels.results);
        ImGui::MenuItem(kPlotsWindow, nullptr, &ctx.panels.plots);
        ImGui::MenuItem(kConsoleWindow, nullptr, &ctx.panels.console);
        ImGui::Separator();
        if (ImGui::BeginMenu("Theme")) {
            if (ImGui::MenuItem("Dark", nullptr, ctx.theme == ThemeKind::Dark)) {
                ctx.theme = ThemeKind::Dark;
                ctx.themeChanged = true;
            }
            if (ImGui::MenuItem("Light", nullptr, ctx.theme == ThemeKind::Light)) {
                ctx.theme = ThemeKind::Light;
                ctx.themeChanged = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Units")) {
            DisplayUnits& u = ctx.settings.units;
            for (int i = 0; i < kSpeedUnitCount; ++i) {
                const auto unit = static_cast<SpeedUnit>(i);
                if (!ImGui::MenuItem((std::string("Speed: ") + speedUnitName(unit)).c_str(), nullptr, u.speed == unit)) continue;
                u.speed = unit;
                ctx.settingsChanged = true;
            }
            ImGui::Separator();
            for (int i = 0; i < kHeightUnitCount; ++i) {
                const auto unit = static_cast<HeightUnit>(i);
                if (!ImGui::MenuItem((std::string("Altitude: ") + heightUnitName(unit)).c_str(), nullptr, u.height == unit)) continue;
                u.height = unit;
                ctx.settingsChanged = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Reset layout")) {
            ctx.panels = PanelVisibility{};
            ctx.showTunnel = true;
            ctx.resetLayoutRequested = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Tunnel")) {
        const bool testing = ctx.tunnelTest.running();
        if (ImGui::MenuItem("Open wind tunnel", "W")) openTunnel(ctx);
        if (ImGui::MenuItem(testing ? "Stop test" : "Run test", ctx.tunnelLive ? nullptr : "Space", false, !ctx.project.empty())) runOrStopTest(ctx);
        tooltip("Plays the test in the wind tunnel.");
        ImGui::Separator();
        const bool running = ctx.tunnel && ctx.tunnel->running;
        if (ImGui::MenuItem(running ? "Pause live air" : "Run live air", ctx.tunnelLive ? "Space" : nullptr, false, ctx.project.kind == DesignKind::Airfoil)) runLiveAir(ctx);
        if (ImGui::MenuItem("Restart live air", "R", false, ctx.tunnel != nullptr)) ctx.tunnelRestart = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Getting started")) ctx.showGettingStarted = true;
        if (ImGui::MenuItem("Tutorial")) {
            ctx.tutorialStep = 0;
            ctx.tutorialFocused = -1;
        }
        if (ImGui::MenuItem("Guide to every value")) {
            ctx.showGuide = true;
            ctx.guideTab = 0;
        }
        if (ImGui::MenuItem("Keyboard shortcuts", "F1")) ctx.showShortcuts = true;
        if (ImGui::MenuItem("Lift and drag tips")) {
            ctx.showGuide = true;
            ctx.guideTab = 1;
        }
        if (ImGui::MenuItem("Help and problems")) {
            ctx.showHome = true;
            ctx.homeCard = 1;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("About Aerowright")) ctx.showAbout = true;
        ImGui::EndMenu();
    }
    // Home, at the far right.
    {
        const float w = ImGui::CalcTextSize("Home").x + 2.0f * ImGui::GetStyle().ItemSpacing.x + 8.0f;
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - w - 8.0f));
        if (ImGui::MenuItem("Home")) {
            ctx.showHome = true;
            ctx.homeCard = 0;
        }
    }
    ImGui::EndMainMenuBar();
}

// ---------------------------------------------------------------------------
// Status bar
// ---------------------------------------------------------------------------

void drawStatusBar(AppContext& ctx) {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
    const float height = ImGui::GetFrameHeight();
    if (ImGui::BeginViewportSideBar("##StatusBar", ImGui::GetMainViewport(), ImGuiDir_Down, height, flags)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::TextUnformatted("Ready");
            ImGui::Separator();
            // The wind tunnel works all the time; a test or live air says so.
            if (ctx.project.empty())
                ImGui::TextDisabled("Tunnel: empty");
            else if (ctx.tunnelTest.running())
                ImGui::Text("Tunnel: test running, %.0f of %.0f s", ctx.tunnelTest.samples().empty() ? 0.0 : ctx.tunnelTest.samples().back().time,
                            ctx.tunnelTest.duration());
            else if (ctx.tunnel && ctx.tunnelLive)
                ImGui::Text("Tunnel: live air %s, %.0f steps/s", ctx.tunnel->running ? "running" : "paused", ctx.tunnel->stepsPerSecond());
            else
                ImGui::Text("Tunnel: running at %s", ctx.settings.units.speedText(ctx.project.conditions.airspeed, 1).c_str());
            ImGui::Separator();
            ImGui::Text("%.1f ms/frame", static_cast<double>(ctx.frameMs));
            ImGui::Separator();
            ImGui::TextDisabled("%s", ctx.glRenderer.c_str());
            ImGui::Separator();
            ImGui::TextDisabled("OpenGL %s", ctx.glVersion.c_str());
            ImGui::Separator();
            ImGui::TextDisabled("Units: %s, %s", ctx.settings.units.speedName(), ctx.settings.units.heightName());
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// The list of parts
// ---------------------------------------------------------------------------

void drawAirframePanel(AppContext& ctx) {
    if (!beginPanel(kAirframeWindow, &ctx.panels.airframe)) {
        ImGui::End();
        return;
    }
    auto& parts = ctx.project.parts;
    ctx.selectedPart = std::clamp(ctx.selectedPart, 0, std::max(0, static_cast<int>(parts.size()) - 1));
    const ImVec2 partsStart = markStart();
    ImGui::TextDisabled(ctx.project.kind == DesignKind::Airframe ? "Airframe" : "Airfoil");
    tooltip(ctx.project.kind == DesignKind::Airframe
                ? "Whole planes. Start with a body, then add a wing."
                : "Wings on their own.");
    // The name at the top stands for the whole design: click it to select everything.
    static int lastSelected = 0;
    if (parts.empty() || ctx.selectedPart != lastSelected) ctx.wholeSelected = false;
    const bool airframe = ctx.project.kind == DesignKind::Airframe;
    const char* deleteAllText = airframe ? "Delete whole aircraft" : "Delete all parts";
    bool removeAll = false, removeOne = false, copyOne = false, cutOne = false, pasteOne = false;  // done after the list is drawn
    const ImGuiTreeNodeFlags rootFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow |
                                         (ctx.wholeSelected ? ImGuiTreeNodeFlags_Selected : 0);
    const bool rootOpen = ImGui::TreeNodeEx("##project", rootFlags, "%s", ctx.project.name.c_str());
    if (!parts.empty() && (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) && !ImGui::IsItemToggledOpen()) ctx.wholeSelected = true;
    if (!parts.empty() && ImGui::BeginPopupContextItem("##wholeMenu")) {
        clipboardMenuItems(ctx);
        ImGui::Separator();
        removeAll = ImGui::MenuItem(deleteAllText, "Delete");
        ImGui::EndPopup();
    }
    tooltip("Click, then Delete, to remove everything.");
    if (rootOpen) {
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const Part& part = parts[i];
            ImGuiTreeNodeFlags leaf = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (ctx.selectedPart == static_cast<int>(i) && !ctx.wholeSelected) leaf |= ImGuiTreeNodeFlags_Selected;
            // A short size: millimetres below 1 m, metres above.
            const auto len = [](double m) { return m < 1.0 ? format("%.0f mm", units::mToMm(m)) : format("%.2f m", m); };
            const std::string label =
                part.isEngine() ? part.name + "   " +
                                      (part.engine.type == EngineType::Jet ? format("jet %.0f kN", part.engine.thrust / 1000.0)
                                                                           : format("prop %.0f kW", part.engine.power / 1000.0)) +
                                      (part.mirror ? " x2" : "")
                : part.isBody() ? part.name + "   " + len(part.body.length) + " long"
                                : part.name + "   " + naca4Code(part.airfoil) + ", " + len(part.mirror ? part.wing.span : part.halfSpan()) +
                                      (part.mirror ? " span" : "");
            ImGui::PushID(static_cast<int>(i));
            ImGui::TreeNodeEx("##part", leaf, "%s", label.c_str());
            if (ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                ctx.selectedPart = static_cast<int>(i);
                ctx.wholeSelected = false;
            }
            if (ImGui::BeginPopupContextItem("##partMenu")) {
                if (ImGui::MenuItem("Cut", "Ctrl+X")) cutOne = true;
                if (ImGui::MenuItem("Copy", "Ctrl+C")) copyPart(ctx);
                if (ImGui::MenuItem("Paste", "Ctrl+V", false, !ctx.clipboard.empty())) pasteOne = true;
                copyOne |= ImGui::MenuItem("Duplicate", "Ctrl+D");
                removeOne |= ImGui::MenuItem("Delete", "Delete");
                ImGui::EndPopup();
            }
            if (part.isEngine()) tooltip(part.engine.type == EngineType::Jet ? "Thrust." : "Power.");
            else if (part.isBody()) tooltip("Length.");
            else tooltip(i == 0 ? "NACA code and span. This is the main wing."
                                : "NACA code and span.");
            ImGui::PopID();
        }
        if (parts.empty()) ImGui::TextDisabled("Empty. Add a part to start.");
        ImGui::TreePop();
    }
    lastSelected = ctx.selectedPart;
    if (removeAll) deleteAll(ctx);
    else if (removeOne) deletePart(ctx);
    else if (cutOne) cutPart(ctx);
    else if (pasteOne) pasteCopied(ctx);
    else if (copyOne) duplicatePart(ctx);
    markEnd(ctx, "parts", partsStart);
    ImGui::Spacing();
    scrollIfTutorial(ctx, "size");
    const ImVec2 sizeStart = markStart();
    if (!parts.empty()) {
        // The size of the whole design. Drag a value to stretch it that way.
        const glm::dvec3 size = designSize(ctx.results);
        ImGui::TextDisabled("Size [m]");
        static const char* kAxis[3] = {"Length", "Width", "Height"};
        static const char* kHelp[3] = {"Nose to tail.", "Tip to tip.",
                                       "Bottom to top."};
        const float w = (ImGui::GetContentRegionAvail().x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
        for (int a = 0; a < 3; ++a) {
            if (a > 0) ImGui::SameLine();
            ImGui::SetNextItemWidth(w);
            double v = size[a];  // metres: short enough to fit for big planes
            const double old = v, lo = 0.005, hi = 200.0;
            ImGui::PushID(a);
            char fmt[32];
            std::snprintf(fmt, sizeof(fmt), "%s %%.2f", kAxis[a]);
            if (ImGui::DragScalar("##size", ImGuiDataType_Double, &v, static_cast<float>(std::max(0.001, 0.002 * old)), &lo, &hi, fmt,
                                  ImGuiSliderFlags_AlwaysClamp) &&
                old > 1e-6 && v > 0.0) {
                glm::dvec3 k(1.0);
                k[a] = v / old;
                scaleDesign(ctx.project, k.x, k.y, k.z);
                ctx.markEdited();
            }
            valueAtCursor(fmt, v);
            tooltip(kHelp[a]);
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    if (ctx.project.kind == DesignKind::Airframe) {
        Project& p = ctx.project;
        const float autoWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Auto").x;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - autoWidth - ImGui::GetStyle().ItemSpacing.x);
        double kg = p.mass;
        const double lo = 0.0, hi = 1.0e6;
        if (ImGui::DragScalar("##mass", ImGuiDataType_Double, &kg, static_cast<float>(std::max(0.01, 0.003 * kg)), &lo, &hi,
                              kg <= 0.0 ? "Mass: not set" : kg >= 100.0 ? "Mass %.0f kg" : "Mass %.1f kg", ImGuiSliderFlags_AlwaysClamp)) {
            p.mass = kg;
            p.massAuto = false;
            ctx.markEdited();
        }
        valueAtCursor(kg >= 100.0 ? "Mass %.0f kg" : "Mass %.1f kg", kg);
        tooltip("The whole plane, with fuel and load.");
        ImGui::SameLine();
        if (bool follows = p.massAuto; ImGui::Checkbox("Auto", &follows)) {
            if (!follows) {
                p.massAuto = false;
            } else {  // start from the mass it has
                p.massAuto = true;
                if (std::abs(partsMass(p) - p.mass) > 1e-6 * p.mass) setAutoMass(p, p.mass, false);
            }
            ctx.markEdited();
        }
        tooltip("The mass follows the parts.");
        ImGui::Spacing();
    }
    markEnd(ctx, "size", sizeStart);
    scrollIfTutorial(ctx, "partButtons");
    const ImVec2 buttonsStart = markStart();
    if (ImGui::Button("Add part")) ImGui::OpenPopup("##addPart");
    if (ImGui::BeginPopup("##addPart")) {
        addPartMenuItems(ctx);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(parts.empty());
    if (ImGui::Button("Duplicate")) duplicatePart(ctx);
    tooltip("Copy the selected part (Ctrl+D).");
    ImGui::SameLine();
    if (ImGui::Button(ctx.wholeSelected ? "Delete all###deletePart" : "Delete###deletePart")) deletePart(ctx);
    ImGui::EndDisabled();
    tooltip("Delete the selected part (Delete).");
    wingTransferButtons(ctx);
    markEnd(ctx, "partButtons", buttonsStart);
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

void drawPropertiesPanel(AppContext& ctx) {
    if (!beginPanel(kPropertiesWindow, &ctx.panels.properties)) {
        ImGui::End();
        return;
    }
    Project& p = ctx.project;
    if (p.parts.empty()) {
        gOpenSection.clear();
        ImGui::TextWrapped(ctx.project.kind == DesignKind::Airframe
                               ? "Nothing here yet. Add a body, then a wing."
                               : "Nothing here yet. Add a wing.");
        ImGui::End();
        return;
    }
    ctx.selectedPart = std::clamp(ctx.selectedPart, 0, std::max(0, static_cast<int>(p.parts.size()) - 1));
    Part& part = p.parts[static_cast<std::size_t>(ctx.selectedPart)];
    bool changed = false;

    if (sectionHeader(ctx, "Part") && beginProperties("part")) {
        propertyRow("Name", "The name in the parts list.");
        static char nameBuffer[64] = "";
        static int nameFor = -1;
        if (!ImGui::IsItemActive() || nameFor != ctx.selectedPart) {
            std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", part.name.c_str());
            nameFor = ctx.selectedPart;
        }
        ImGui::InputText("##name", nameBuffer, sizeof(nameBuffer));
        if (ImGui::IsItemDeactivatedAfterEdit() && nameBuffer[0] != '\0') {
            part.name = nameBuffer;
            changed = true;
        }
        if (!part.isBody()) {
            propertyRow("Mirror", "Adds a twin on the other side.");
            changed |= ImGui::Checkbox("##mirror", &part.mirror);
        }
        propertyRow("Position x", part.bodyLike() ? "Distance back to its front."
                                                : "Distance back to the root's front edge.");
        changed |= dragScaled("px", &part.position.x, 1000.0, 1.0, -100000.0, 100000.0, "%.1f mm");
        propertyRow("Position y", "Sideways. + is right.");
        changed |= dragScaled("py", &part.position.y, 1000.0, 1.0, -100000.0, 100000.0, "%.1f mm");
        propertyRow("Position z", "Height. + is up.");
        changed |= dragScaled("pz", &part.position.z, 1000.0, 1.0, -100000.0, 100000.0, "%.1f mm");
        // Wings, tails and fins on a body: move them along it and up or down.
        const Part* body = p.firstBody();
        if (body && part.lifts()) {
            glm::dvec2 at = placeOnBody(*body, part.position);
            double along = at.x, height = std::clamp(at.y, -1.5, 1.5);
            propertyRow("Along the body", "0% is the nose, 100% is the tail.");
            const bool a = dragScaled("onBodyX", &along, 100.0, 0.2, 0.0, 100.0, "%.1f %%");
            propertyRow("Up / down", "-100% is the bottom of the body, 100% is the top.");
            const bool h = dragScaled("onBodyZ", &height, 100.0, 0.5, -150.0, 150.0, "%.0f %%");
            if (a || h) {
                const glm::dvec3 q = pointOnBody(*body, along, height);
                part.position.x = q.x;
                part.position.z = q.z;
                changed = true;
            }
        }
        // An engine: what it is fixed to, and where on the wing.
        if (part.isEngine()) {
            const bool fixed = part.mountedOn >= 0 && part.mountedOn < static_cast<int>(p.parts.size());
            const bool hung = fixed && p.parts[static_cast<std::size_t>(part.mountedOn)].kind == PartKind::Wing;
            propertyRow("Fixed to", "The engine moves with this part. Drag it away to free it.");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(fixed ? p.parts[static_cast<std::size_t>(part.mountedOn)].name.c_str() : "Nothing");
            if (hung) {
                propertyRow("Along the wing", "0% is the root, 100% is the tip.");
                if (dragScaled("mountShare", &part.mountShare, 100.0, 0.2, 0.0, 100.0, "%.1f %%")) {
                    part.placedAt = part.position;  // it stays on its wing
                    changed = true;
                }
            }
        }
        ImGui::EndTable();
    }

    if (part.isEngine()) {
        if (sectionHeader(ctx, "Engine") && beginProperties("engine")) {
            EngineParams& e = part.engine;
            propertyRow("Type", "Propeller or jet.");
            int type = e.type == EngineType::Jet ? 1 : 0;
            if (ImGui::Combo("##type", &type, "Propeller\0Jet\0")) {
                e.type = type == 1 ? EngineType::Jet : EngineType::Propeller;
                changed = true;
            }
            if (e.type == EngineType::Propeller) {
                propertyRow("Power", "Shaft power at sea level.");
                changed |= dragScaled("power", &e.power, 0.001, 0.5, 0.001, 20000.0, "%.2f kW");
                propertyRow("Propeller", "Diameter.");
                changed |= dragScaled("prop", &e.propDiameter, 1000.0, 2.0, 50.0, 8000.0, "%.0f mm");
            } else {
                propertyRow("Thrust", "At sea level, standing still.");
                changed |= dragScaled("thrust", &e.thrust, 0.001, 0.1, 0.0001, 1000.0, "%.2f kN");
            }
            propertyRow("Length", "The casing, front to back.");
            changed |= dragScaled("elen", &e.length, 1000.0, 2.0, 20.0, 15000.0, "%.0f mm");
            propertyRow("Diameter", "The casing.");
            changed |= dragScaled("edia", &e.diameter, 1000.0, 1.0, 10.0, 5000.0, "%.0f mm");
            ImGui::EndTable();
            if (changed) clampEngine(e);
        }
    } else if (part.isBody()) {
        if (sectionHeader(ctx, "Body") && beginProperties("body")) {
            BodyParams& b = part.body;
            propertyRow("Length", "Nose to tail.");
            changed |= dragScaled("bl", &b.length, 1000.0, 5.0, 50.0, 100000.0, "%.0f mm");
            propertyRow("Width", "Widest, side to side.");
            changed |= dragScaled("bw", &b.width, 1000.0, 1.0, 5.0, 20000.0, "%.0f mm");
            propertyRow("Height", "Tallest, bottom to top.");
            changed |= dragScaled("bh", &b.height, 1000.0, 1.0, 5.0, 20000.0, "%.0f mm");
            propertyRow("Nose", "Share of the length. Longer is more pointed.");
            changed |= dragScaled("bn", &b.nose, 100.0, 0.2, 2.0, 60.0, "%.0f %%");
            propertyRow("Tail cone", "Share of the length that narrows. Longer has less drag.");
            changed |= dragScaled("bt", &b.tail, 100.0, 0.2, 2.0, 80.0, "%.0f %%");
            propertyRow("Tail end", "0 is a point.");
            changed |= dragScaled("bs", &b.tailSize, 100.0, 0.2, 0.0, 100.0, "%.0f %%");
            propertyRow("Tail rise", "100% keeps the top straight.");
            changed |= dragScaled("bu", &b.tailUp, 100.0, 0.5, 0.0, 100.0, "%.0f %%");
            ImGui::EndTable();
            if (changed) clampBody(b);
        }
    } else {
    if (sectionHeader(ctx, "Size") && beginProperties("size")) {
        // The part's length, width and height.
        double length = part.wing.rootChord, width = part.mirror ? part.wing.span : part.halfSpan();
        double height = part.airfoil.thickness * part.wing.rootChord;
        const double oldLength = length, oldWidth = width, oldHeight = height;
        propertyRow("Length", "Front to back at the root.");
        if (dragScaled("sizeL", &length, 1000.0, 1.0, 5.0, 20000.0, "%.0f mm") && length > 0.0) {
            const double k = length / oldLength;
            part.wing.rootChord *= k;
            part.wing.tipChord *= k;
            changed = true;
        }
        propertyRow("Width", part.mirror ? "Tip to tip, both sides together." : "Root to tip.");
        if (dragScaled("sizeW", &width, 1000.0, 1.0, 10.0, 120000.0, "%.0f mm") && width > 0.0) {
            part.wing.span *= width / oldWidth;
            changed = true;
        }
        propertyRow("Height", "Thickness at the root.");
        if (dragScaled("sizeH", &height, 1000.0, 0.1, 0.5, 2000.0, "%.1f mm") && height > 0.0) {
            part.airfoil.thickness = std::clamp(part.airfoil.thickness * height / oldHeight, 0.01, 0.40);
            changed = true;
        }
        ImGui::EndTable();
    }
    if (sectionHeader(ctx, "Airfoil (wing cross-section)###Airfoil") && beginProperties("airfoil")) {
        propertyRow("NACA code", "2412: 2% camber, 40% of the way back, 12% thick.");
        static char codeBuffer[16] = "";
        if (!ImGui::IsItemActive()) std::snprintf(codeBuffer, sizeof(codeBuffer), "%s", naca4Code(part.airfoil).c_str());
        ImGui::InputText("##code", codeBuffer, sizeof(codeBuffer), ImGuiInputTextFlags_CharsDecimal);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (auto parsed = parseNaca4(codeBuffer)) {
                parsed->closedTrailingEdge = part.airfoil.closedTrailingEdge;
                part.airfoil = *parsed;
                changed = true;
                logInfo(std::string("Airfoil set to NACA ") + codeBuffer + ".");
            } else {
                logWarning(std::string("\"") + codeBuffer + "\" is not a valid NACA 4-digit code.");
            }
        }
        propertyRow("Max camber", "How curved the airfoil is, as a share of the chord.");
        changed |= dragScaled("camber", &part.airfoil.maxCamber, 100.0, 0.01, 0.0, 9.5, "%.2f %%");
        propertyRow("Camber position", "Where the curve is highest, from front to back.");
        changed |= dragScaled("camberPos", &part.airfoil.maxCamberPosition, 100.0, 0.1, 5.0, 90.0, "%.1f %%");
        propertyRow("Thickness", "Share of the chord.");
        changed |= dragScaled("thickness", &part.airfoil.thickness, 100.0, 0.01, 1.0, 40.0, "%.2f %%");
        propertyRow("Sharp trailing edge", "Closes the back edge to a point.");
        changed |= ImGui::Checkbox("##closedTE", &part.airfoil.closedTrailingEdge);
        propertyRow("Points per side", "More points follow the curve more closely.");
        changed |= dragInt("points", &p.airfoilPointsPerSide, kMinAirfoilPoints, kMaxAirfoilPoints, "%d");
        ImGui::EndTable();
    }

    if (sectionHeader(ctx, "Shape") && beginProperties("wing")) {
        WingParams& w = part.wing;
        if (part.mirror) {
            propertyRow("Span", "Tip to tip, both sides together.");
            changed |= dragScaled("span", &w.span, 1000.0, 1.0, 20.0, 120000.0, "%.1f mm");
        } else {
            propertyRow("Length", "Root to tip.");
            changed |= dragScaled("span", &w.span, 500.0, 1.0, 10.0, 60000.0, "%.1f mm");
        }
        propertyRow("Root chord", "Front to back at the root.");
        changed |= dragScaled("root", &w.rootChord, 1000.0, 0.5, 5.0, 20000.0, "%.1f mm");
        propertyRow("Tip chord", "Front to back at the tip.");
        changed |= dragScaled("tip", &w.tipChord, 1000.0, 0.5, 1.0, 20000.0, "%.1f mm");
        propertyRow("Sweep", "How far the wing angles back.");
        changed |= dragScaled("sweep", &w.sweep, 1.0, 0.1, -45.0, 70.0, "%.2f°");
        propertyRow("Dihedral", "How far the tips rise. 90° makes a fin.");
        changed |= dragScaled("dihedral", &w.dihedral, 1.0, 0.1, -90.0, 90.0, "%.2f°");
        propertyRow("Incidence", "The part's own angle. + is nose up.");
        changed |= dragScaled("incidence", &w.incidence, 1.0, 0.05, -15.0, 15.0, "%.2f°");
        propertyRow("Twist", "The tip's angle. Negative makes the tips stall last.");
        changed |= dragScaled("twist", &w.twist, 1.0, 0.05, -15.0, 15.0, "%.2f°");
        propertyRow("Span stations", "Smoothness of the drawing.");
        changed |= dragInt("stations", &w.spanStations, kMinSpanStations, kMaxSpanStations, "%d");
        ImGui::EndTable();
    }

    }  // wing-like parts

    if (sectionHeader(ctx, "Test conditions") && beginProperties("conditions")) {
        TestConditions& c = p.conditions;
        propertyRow("Airspeed", "How fast the air flows past.");
        const DisplayUnits& u = ctx.settings.units;
        const float unitGap = 2.0f * ctx.dpiScale;
        const float unitW = std::max(unitButtonWidth(ctx, u.speedName()), unitButtonWidth(ctx, u.heightName())) + unitGap;
        ImGui::SetNextItemWidth(-unitW);
        changed |= dragScaled("speed", &c.airspeed, u.perSpeed(), 0.1 * u.perSpeed(), 0.5 * u.perSpeed(), 300.0 * u.perSpeed(), "%.2f");
        ImGui::SameLine(0.0f, unitGap);
        speedUnitButton(ctx);
        propertyRow("Pitch", "The angle of attack. + is nose up.");
        changed |= dragScaled("aoa", &c.angleOfAttack, 1.0, 0.05, -20.0, 25.0, "%.2f°");
        propertyRow("Altitude", "Height above sea level. Higher air is thinner.");
        ImGui::SetNextItemWidth(-unitW);
        changed |= dragScaled("alt", &c.altitude, u.perHeight(), 10.0 * u.perHeight(), -500.0 * u.perHeight(), 20000.0 * u.perHeight(), "%.0f");
        ImGui::SameLine(0.0f, unitGap);
        heightUnitButton(ctx);
        propertyRow("Temperature offset", "A hotter or colder day than standard.");
        changed |= dragScaled("dT", &c.temperatureOffset, 1.0, 0.1, -60.0, 60.0, "%+.1f K");
        ImGui::EndTable();
    }

    closeSection(ctx);
    if (changed) ctx.markEdited();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// 3D editor
// ---------------------------------------------------------------------------

void drawViewportPanel(AppContext& ctx) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool open = beginPanel(kViewportWindow, &ctx.panels.viewport, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!open) {
        ImGui::End();
        return;
    }
    ctx.editorShown = true;
    ctx.editorActive = ImGui::IsWindowFocused() || ImGui::IsWindowHovered();

    // Toolbar
    ImGui::SetCursorPos(ImVec2(ImGui::GetStyle().WindowPadding.x + 6.0f, ImGui::GetCursorPosY() + 4.0f));
    // Editing: handles, and the selected part.
    {
        ImGui::Checkbox("Handles", &ctx.showHandles);
        tooltip("White: move. Green: span. Blue: chords. Orange: sweep.\nPink: dihedral. Red: twist. Cyan: camber.");
        ImGui::SameLine();
        if (ImGui::Button("Add part")) ImGui::OpenPopup("##viewportAdd");
        if (ImGui::BeginPopup("##viewportAdd")) {
            addPartMenuItems(ctx);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(ctx.project.parts.empty());
        if (ImGui::Button("Duplicate")) duplicatePart(ctx);
        tooltip("Copy the selected part (Ctrl+D).");
        ImGui::SameLine();
        if (ImGui::Button("Delete")) deletePart(ctx);
        ImGui::EndDisabled();
        tooltip("Delete the selected part (Delete).");
        ImGui::SameLine();
        if (!ctx.project.parts.empty()) {
            Part& part = ctx.project.parts[static_cast<std::size_t>(std::clamp(ctx.selectedPart, 0, static_cast<int>(ctx.project.parts.size()) - 1))];
            if (!part.isBody() && ImGui::Checkbox("Mirror", &part.mirror)) {
                if (part.mirror) part.position.y = std::max(0.0, part.position.y);
                ctx.markEdited();
            }
        }
        tooltip("Adds a twin on the other side.");
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f));

    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 8.0f || size.y < 8.0f) {
        ImGui::End();
        return;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    // The design is tilted by its pitch, about a point 25% back on the wing.
    const auto& wing = ctx.project.main().wing;
    const glm::vec3 pivot = glm::vec3(ctx.project.main().position) + glm::vec3(static_cast<float>(0.25 * wing.rootChord), 0.0f, 0.0f);
    glm::mat4 model = glm::translate(glm::mat4(1.0f), pivot);
    model = glm::rotate(model, glm::radians(static_cast<float>(ctx.project.conditions.angleOfAttack)), glm::vec3(0, 1, 0));
    model = glm::translate(model, -pivot);
    const float floorZ = -0.25f * static_cast<float>(std::max(wing.span, 0.4));
    const ViewProjector proj{ctx.camera.projection(size.x / size.y) * ctx.camera.view() * model, origin, size};

    auto& parts = ctx.project.parts;
    ctx.selectedPart = std::clamp(ctx.selectedPart, 0, std::max(0, static_cast<int>(parts.size()) - 1));
    static Part noPart;  // used when the design is empty
    const bool canEdit = !parts.empty();
    const bool structureView = ctx.wing.active && ctx.wing.onScreen && (ctx.wing.bent || ctx.wing.coloured);  // to look at, not to edit
    Part& sel = canEdit ? parts[static_cast<std::size_t>(ctx.selectedPart)] : noPart;
    const ImGuiIO& io = ImGui::GetIO();
    const float s = ctx.dpiScale;

    // Coming back from another tab: make sure the design can still be seen, and forget any
    // scrolling that was meant for that tab.
    static int lastFrame = -10;
    static double shownAt = 0.0;
    if (ImGui::GetFrameCount() > lastFrame + 1) {
        shownAt = ImGui::GetTime();
        if (ctx.camera.lostSubject()) ctx.fitCameraRequested = true;
    }
    lastFrame = ImGui::GetFrameCount();

    // An invisible button over the picture, so that dragging in it never moves the window.
    ImGui::SetNextItemAllowOverlap();  // the view cube sits on top of it
    ImGui::InvisibleButton("##canvas", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    int hoverHandle = -1;
    if (canEdit && !structureView && ctx.showHandles && !ctx.wholeSelected && ctx.dragHandle < 0 && hovered) {
        float bestDist = 11.0f * s;
        for (int k = 0; k < kHandleCount; ++k) {
            if (!handleInfo(k, sel).name) continue;
            ImVec2 q;
            if (!proj(handlePoint(sel, k), q)) continue;
            const float d = std::hypot(q.x - io.MousePos.x, q.y - io.MousePos.y);
            if (d < bestDist) {
                bestDist = d;
                hoverHandle = k;
            }
        }
    }
    if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hoverHandle >= 0) {
        ctx.dragHandle = hoverHandle;
        const HandleInfo& info = handleInfo(hoverHandle, sel);
        const double* v = handleValue(sel, info);
        ctx.dragRaw = v ? *v : 0.0;
        ctx.dragRawPos = sel.position;
    } else if (ImGui::IsItemActivated()) {
        ctx.camera.remember();
    }
    if (ImGui::IsItemActive()) {
        if (ctx.dragHandle >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const HandleInfo& info = handleInfo(ctx.dragHandle, sel);
            const ImVec2 md = io.MouseDelta;
            if (md.x != 0.0f || md.y != 0.0f) {
                if (!handleValue(sel, info)) {
                    // Move: follows the mouse, at the distance the handle is at.
                    const glm::dvec3 h = handlePoint(sel, kHandleMove);
                    const glm::mat4 inv = glm::inverse(proj.mvp);
                    ImVec2 hs;
                    if (proj(h, hs)) {
                        const glm::vec4 c = proj.mvp * glm::vec4(glm::vec3(h), 1.0f);
                        const float depth = c.z / c.w;
                        const auto unproject = [&](float sx, float sy) {
                            const glm::vec4 ndc((sx - origin.x) / size.x * 2.0f - 1.0f, 1.0f - (sy - origin.y) / size.y * 2.0f, depth, 1.0f);
                            const glm::vec4 w = inv * ndc;
                            return glm::dvec3(glm::vec3(w) / w.w);
                        };
                        const glm::dvec3 delta = unproject(hs.x + md.x, hs.y + md.y) - unproject(hs.x, hs.y);
                        const double step = io.KeyCtrl ? info.coarse : info.fine;
                        ctx.dragRawPos += delta;
                        const glm::dvec3& raw = ctx.dragRawPos;
                        // A part with a twin never crosses the middle.
                        sel.position = glm::dvec3(snapTo(raw.x, step), sel.mirror ? std::max(0.0, snapTo(raw.y, step)) : snapTo(raw.y, step),
                                                  snapTo(raw.z, step));
                        ctx.markEdited();
                    }
                } else {
                    // Other handles: only the movement along the handle's own direction counts.
                    const double eps = std::max(1e-4, 1e-3 * std::abs(info.hi - info.lo));
                    Part bumped = sel;
                    *handleValue(bumped, info) += eps;
                    ImVec2 a, b;
                    if (proj(handlePoint(sel, ctx.dragHandle), a) && proj(handlePoint(bumped, ctx.dragHandle), b)) {
                        const double dx = (b.x - a.x) / eps, dy = (b.y - a.y) / eps;
                        const double len2 = dx * dx + dy * dy;
                        if (len2 > 1e-6) {
                            ctx.dragRaw = std::clamp(ctx.dragRaw + (md.x * dx + md.y * dy) / len2, info.lo, info.hi);
                            const double step = io.KeyCtrl ? info.coarse : info.fine;
                            const double v = std::clamp(snapTo(ctx.dragRaw, step), info.lo, info.hi);
                            if (double* target = handleValue(sel, info); v != *target) {
                                *target = v;
                                ctx.markEdited();
                            }
                        }
                    }
                }
            }
        } else if (ctx.dragHandle < 0) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) ctx.camera.orbit(io.MouseDelta.x, io.MouseDelta.y);
            if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                ctx.camera.pan(io.MouseDelta.x, io.MouseDelta.y, size.y);
            }
        }
    }
    if (ImGui::IsItemDeactivated()) {
        // A click that didn't drag selects the part under the mouse.
        const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
        if (ctx.dragHandle < 0 && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && std::abs(drag.x) + std::abs(drag.y) < 4.0f * s) {
            const int picked = pickPart(ctx, proj, io.MousePos);
            if (picked >= 0) ctx.selectedPart = picked, ctx.wholeSelected = false;
        }
        ctx.dragHandle = -1;
    }
    if (hovered && io.MouseWheel != 0.0f && ImGui::GetTime() - shownAt > 0.4) ctx.camera.zoom(io.MouseWheel);

    const int pxW = static_cast<int>(size.x * io.DisplayFramebufferScale.x);
    const int pxH = static_cast<int>(size.y * io.DisplayFramebufferScale.y);
    ctx.viewportBuffer->resize(pxW, pxH, ctx.sceneOptions.highQuality ? 8 : 4);
    ctx.viewportBuffer->bind();
    const float modelSize = static_cast<float>(std::max(wing.span, wing.rootChord));
    float halfWidth = 0.05f;
    for (const auto& part : parts) {
        halfWidth = std::max(halfWidth, static_cast<float>(std::abs(part.position.y) + (part.bodyLike() ? 0.5 * part.bodyShape().width : part.halfSpan())));
    }
    ctx.scene->render(ctx.camera, pxW, pxH, model, floorZ, modelSize, halfWidth, ctx.sceneStyle, ctx.sceneOptions);
    ctx.viewportBuffer->resolve();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    draw->AddImage(static_cast<ImTextureID>(ctx.viewportBuffer->texture()), origin, end, ImVec2(0, 1), ImVec2(1, 0));
    draw->PushClipRect(origin, end, true);

    // The outline and handles belong to the straight wing, so hide them while it is drawn bent.
    if (ctx.wing.stressShown()) stressScale(ctx, draw, ImVec2(origin.x + 10.0f, origin.y + 8.0f + 1.8f * ImGui::GetTextLineHeight()), std::min(140.0f * s, 0.30f * size.y), true);
    // The outline of the selected part, and of its twin.
    if (canEdit && !structureView) {
        const ImU32 accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
        for (int side = 0; side < (!sel.bodyLike() ? 0 : sel.isEngine() && sel.mirror ? 2 : 1); ++side) {
            // The lines along a body or engine, and its widest ring.
            const BodyParams b = sel.bodyShape();
            const glm::dvec3 at = side == 1 ? sel.position * glm::dvec3(1.0, -1.0, 1.0) : sel.position;
            const double mid = b.nose + 0.5 * std::max(0.0, 1.0 - b.nose - b.tail);
            for (int line = 0; line < 4; ++line) {
                std::vector<ImVec2> q;
                for (int i = 0; i <= 60; ++i) {
                    const double t = i / 60.0;
                    const BodySection bs = bodySection(b, t);
                    const double cy = line == 2 ? 0.5 : line == 3 ? -0.5 : 0.0, cz = line == 0 ? 0.5 : line == 1 ? -0.5 : 0.0;
                    ImVec2 v;
                    if (proj(at + glm::dvec3(t * b.length, cy * b.width * bs.size, bs.centreZ + cz * b.height * bs.size), v)) q.push_back(v);
                }
                if (q.size() > 1) draw->AddPolyline(q.data(), static_cast<int>(q.size()), accent, 0, 2.0f * s);
            }
            std::vector<ImVec2> ring;
            for (int j = 0; j < 40; ++j) {
                const double phi = 6.283185307179586 * j / 40.0;
                ImVec2 v;
                if (proj(at + glm::dvec3(mid * b.length, 0.5 * b.width * std::cos(phi), 0.5 * b.height * std::sin(phi)), v)) ring.push_back(v);
            }
            if (ring.size() > 2) draw->AddPolyline(ring.data(), static_cast<int>(ring.size()), accent, ImDrawFlags_Closed, 1.5f * s);
        }
        const auto section = naca4Outline(sel.airfoil, 31);
        for (int side = 0; side < (sel.bodyLike() ? 0 : sel.mirror ? 2 : 1); ++side) {
            const SectionPose r = sectionPose(sel.wing, 0.0, side == 1, sel.position);
            const SectionPose t = sectionPose(sel.wing, 1.0, side == 1, sel.position);
            for (const SectionPose* pose : {&r, &t}) {  // the airfoil shape at the root and the tip
                std::vector<ImVec2> q;
                q.reserve(section.size());
                ImVec2 v;
                for (const auto& pt : section) {
                    if (proj(pose->point(pt.x, pt.y), v)) q.push_back(v);
                }
                if (q.size() > 2) draw->AddPolyline(q.data(), static_cast<int>(q.size()), accent, ImDrawFlags_Closed, 2.0f * s);
            }
            ImVec2 a, b;  // leading and trailing edges
            if (proj(r.point(0.0, 0.0), a) && proj(t.point(0.0, 0.0), b)) draw->AddLine(a, b, accent, 2.0f * s);
            if (proj(r.point(1.0, 0.0), a) && proj(t.point(1.0, 0.0), b)) draw->AddLine(a, b, accent, 2.0f * s);
        }
    }
    // Handles.
    if (canEdit && !structureView && ctx.showHandles && !ctx.wholeSelected) {
        for (int k = 0; k < kHandleCount; ++k) {
            const HandleInfo& info = handleInfo(k, sel);
            if (!info.name) continue;
            ImVec2 q;
            if (!proj(handlePoint(sel, k), q)) continue;
            const bool hot = k == hoverHandle || k == ctx.dragHandle;
            const float r = (hot ? 7.5f : 5.5f) * s;
            if (k == kHandleDihedral && !sel.isBody()) {
                ImVec2 base;
                const SectionPose t = sectionPose(sel.wing, 1.0, false, sel.position);
                if (proj(t.point(0.25, 0.0), base)) draw->AddLine(base, q, info.colour, 1.5f * s);
            }
            if (k == kHandleTwist && !sel.isBody()) {
                ImVec2 te;
                const SectionPose t = sectionPose(sel.wing, 1.0, false, sel.position);
                if (proj(t.point(1.0, 0.0), te)) draw->AddLine(te, q, info.colour, 1.5f * s);
            }
            if (k == kHandleMove) {
                draw->AddRectFilled(ImVec2(q.x - r, q.y - r), ImVec2(q.x + r, q.y + r), info.colour);
                draw->AddRect(ImVec2(q.x - r, q.y - r), ImVec2(q.x + r, q.y + r), IM_COL32(20, 20, 24, 255), 0.0f, 0, 1.5f * s);
            } else {
                draw->AddCircleFilled(q, r, info.colour);
                draw->AddCircle(q, r, IM_COL32(20, 20, 24, 255), 0, 1.5f * s);
            }
        }
        const int shown = ctx.dragHandle >= 0 ? ctx.dragHandle : hoverHandle;
        if (shown >= 0) {
            const HandleInfo& info = handleInfo(shown, sel);
            if (const double* v = handleValue(sel, info)) {
                const double now = *v * info.display;
                const std::string value = std::string(info.name) + (now >= 1000.0 && std::string_view(info.unit) == "mm" ? format(" %.2f m", now / 1000.0)
                                                                                                                         : format(" %.1f ", now) + info.unit);
                if (ctx.dragHandle >= 0) ImGui::SetTooltip("%s%s%s", value.c_str(), gMassFollows ? "\n" : "", gMassFollows ? massLine().c_str() : "");
                else ImGui::SetTooltip("%s\n%s\nHold Ctrl for bigger steps.", value.c_str(), info.help);
            } else {
                ImGui::SetTooltip("Move %s\nx %.0f  y %.0f  z %.0f mm\n%s\nHold Ctrl for 10 mm steps.", sel.name.c_str(), sel.position.x * 1000.0,
                                  sel.position.y * 1000.0, sel.position.z * 1000.0, ctx.dragHandle >= 0 ? "" : info.help);
            }
        }
    }
    draw->PopClipRect();

    // Text over the picture: the wind at the top left, mouse help at the bottom left.
    const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const ImU32 txt = ImGui::GetColorU32(ImGuiCol_Text);
    char line[200];
    std::snprintf(line, sizeof(line), "Wind  %s along +x     Pitch  %.2f°     Altitude  %s     Selected: %s",
                  ctx.settings.units.speedText(ctx.project.conditions.airspeed, 2).c_str(), ctx.project.conditions.angleOfAttack, ctx.settings.units.heightText(ctx.project.conditions.altitude).c_str(), ctx.project.parts.empty() ? "nothing" : sel.name.c_str());
    draw->AddText(ImVec2(origin.x + 10.0f, origin.y + 8.0f), txt, line);
    draw->AddText(ImVec2(origin.x + 10.0f, end.y - ImGui::GetTextLineHeight() - 8.0f), dim,
                  ctx.showHandles && !structureView ? "Click: select a part    Drag a dot: change it    Left drag: orbit    Right drag: pan    Wheel: zoom    F: fit"
                                  : "Left drag: orbit    Right drag: pan    Wheel: zoom    F: fit");
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    drawViewCube(ctx, origin, end);
    ImGui::SetCursorScreenPos(cursor);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Results
// ---------------------------------------------------------------------------

void drawResultsPanel(AppContext& ctx) {
    if (!beginPanel(kResultsWindow, &ctx.panels.results)) {
        ImGui::End();
        return;
    }
    if (ctx.project.empty()) {
        ImGui::TextWrapped("Results appear once the design has a wing.");
        ImGui::End();
        return;
    }
    const auto& r = ctx.results;
    const auto& c = ctx.project.conditions;
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuterH |
                                  ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable;
    const bool wide = ImGui::GetContentRegionAvail().x > 470.0f * ctx.dpiScale;  // room for the Basis column
    if (ImGui::BeginTable("results", 4, flags)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Quantity", ImGuiTableColumnFlags_WidthStretch, 0.40f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.29f);
        ImGui::TableSetupColumn("Unit", ImGuiTableColumnFlags_WidthStretch, 0.13f);
        ImGui::TableSetupColumn("Basis", ImGuiTableColumnFlags_WidthStretch, 0.18f);
        ImGui::TableSetColumnEnabled(3, wide);
        ImGui::TableHeadersRow();

        resultsSection("Air");
        resultsRow(ctx, "Temperature", format("%.2f", units::kelvinToCelsius(r.air.temperature)), "°C", "ISA 1976");
        resultsRow(ctx, "Pressure", format("%.3f", r.air.pressure / 1000.0), "kPa", "ISA 1976");
        resultsRow(ctx, "Density", format("%.4f", r.air.density), "kg/m³", "Ideal gas", "");
        resultsRow(ctx, "Viscosity", format("%.4f", r.air.viscosity * 1e6), "µPa·s", "Sutherland",
                   "How sticky the air is.");
        resultsRow(ctx, "Speed of sound", format("%.2f", r.air.speedOfSound * ctx.settings.units.perSpeed()), ctx.settings.units.speedName(), "√(γRT)");

        resultsSection("Flow");
        resultsRow(ctx, "Airspeed", format("%.2f", c.airspeed * ctx.settings.units.perSpeed()), ctx.settings.units.speedName(), "Input");
        resultsRow(ctx, "Dynamic pressure", format("%.2f", r.dynamicPressure), "Pa", "½ρV²",
                   "The push of the moving air.");
        resultsRow(ctx, "Reynolds (MAC)", bigNumber(r.reynoldsMac), "-", "ρVc/μ",
                   "Speed and size, compared with how sticky the air is.");
        resultsRow(ctx, "Reynolds (root)", bigNumber(r.reynoldsRoot), "-", "ρVc/μ");
        resultsRow(ctx, "Reynolds (tip)", bigNumber(r.reynoldsTip), "-", "ρVc/μ");
        resultsRow(ctx, "Mach number", format("%.4f", r.mach), "-", "V / a");

        resultsSection("Main wing");
        resultsRow(ctx, "Wing area", format(r.referenceArea < 10.0 ? "%.5f" : "%.3f", r.referenceArea), "m²", "Main wing");
        resultsRow(ctx, "Aspect ratio", format("%.3f", r.geometry.aspectRatio), "-", "b²/S");
        resultsRow(ctx, "Taper ratio", format("%.3f", r.geometry.taperRatio), "-", "c tip / c root");
        resultsRow(ctx, "Mean aero. chord", format(r.geometry.meanAeroChord < 1.0 ? "%.2f" : "%.1f", units::mToMm(r.geometry.meanAeroChord)), "mm", "Exact");
        resultsRow(ctx, "Surface triangles", formatThousands(static_cast<double>(r.wingMesh.triangleCount())), "-", "Mesh");

        resultsSection("Forces (whole design)");
        const auto& a = ctx.aero;
        if (!a.ok) {
            resultsRow(ctx, "Lift", "--", "N", "");
        } else {
            resultsRow(ctx, "Lift", force(a.lift, 2), "N", format(a.lift < 1e4 ? "≈ %.2f kg" : "≈ %.0f kg", a.lift / 9.80665).c_str(),
                       "The mass this lift can hold up.");
            resultsRow(ctx, "Drag", force(a.drag, 3), "N", "", "");
            resultsRow(ctx, "  from lift (induced)", force(a.inducedDrag, 3), "N", "",
                       "Comes with making lift. Less with a longer wing.");
            resultsRow(ctx, "  from the surface (profile)", force(a.profileDrag, 3), "N", "",
                       "Friction and pressure drag.");
            resultsRow(ctx, "Lift / drag", std::abs(a.drag) > 1e-9 ? format("%.1f", a.lift / a.drag) : "-", "-", "",
                       "Lift for each newton of drag.");
            resultsRow(ctx, "Lift coefficient CL", format("%.3f", a.cl), "-", "on wing area");
            resultsRow(ctx, "Drag coefficient CD", format("%.4f", a.cd), "-", "on wing area");
            resultsRow(ctx, "Pitching moment", force(a.pitchingMoment, 3), "N·m", format("Cm %.3f", a.cm).c_str(),
                       "How hard the air turns the nose. Negative is nose down.");
            resultsRow(ctx, "Stalling", a.stalledShare > 0.02 ? format("%.0f %% of span", 100.0 * a.stalledShare) : "no", "", "",
                       "How much of the wing has stalled.");
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Outlines
// ---------------------------------------------------------------------------

// The design drawn flat, from the same shape as the 3D view: view 0 = from above, 1 = from the
// left, 2 = from the nose. The selected part is blue.
// place: 0 to 2 = the tabs in the Outlines panel, 3 = the Balance panel. over: draws something on
// top.
void designView(AppContext& ctx, int view, const char* id, int place, ImVec2 size, const std::function<void(double)>& over = {}) {
    const Mesh& mesh = ctx.results.wingMesh;
    const auto& ranges = ctx.results.partTriangles;
    if (mesh.indices.empty() || mesh.positions.empty()) return;
    // Where a point is on the picture, and how far away it is.
    const auto toUV = [view](const glm::dvec3& q) {
        return view == 0 ? glm::dvec2(q.x, -q.y) : view == 1 ? glm::dvec2(q.x, q.z) : glm::dvec2(-q.y, q.z);
    };
    const glm::dvec3 toViewer = view == 0 ? glm::dvec3(0, 0, 1) : view == 1 ? glm::dvec3(0, -1, 0) : glm::dvec3(-1, 0, 0);
    struct Tri {
        glm::dvec2 a, b, c;
        double depth;
        float shade;
        bool selected;
    };
    static std::vector<Tri> allTris[4];
    static glm::dvec2 allLo[4], allHi[4];
    static long long allKeys[4] = {-1, -1, -1, -1};
    std::vector<Tri>& tris = allTris[place];
    glm::dvec2 &lo = allLo[place], &hi = allHi[place];
    long long& key = allKeys[place];
    const long long nowKey = static_cast<long long>(ctx.meshRevision) * 64 + view * 16 + (place == 3 ? 0 : std::clamp(ctx.selectedPart, -1, 14) + 1);
    const bool refit = nowKey / 16 != key / 16 || (key % 16) != (nowKey % 16);
    if (nowKey != key) {
        key = nowKey;
        tris.clear();
        lo = glm::dvec2(1e300);
        hi = glm::dvec2(-1e300);
        for (std::size_t pi = 0; pi < ranges.size(); ++pi) {
            const auto [first, count] = ranges[pi];
            for (std::uint32_t k = first; k + 2 < first + count && k + 2 < mesh.indices.size(); k += 3) {
                const glm::dvec3 p0(mesh.positions[mesh.indices[k]]), p1(mesh.positions[mesh.indices[k + 1]]), p2(mesh.positions[mesh.indices[k + 2]]);
                glm::dvec3 n = glm::cross(p1 - p0, p2 - p0);
                if (glm::length(n) < 1e-18) continue;
                n = glm::normalize(n);
                const double facing = std::abs(glm::dot(n, toViewer));
                if (facing < 1e-3) continue;  // seen exactly from its edge
                Tri t{toUV(p0), toUV(p1), toUV(p2), -glm::dot((p0 + p1 + p2) / 3.0, toViewer), static_cast<float>(0.50 + 0.50 * facing),
                      place != 3 && static_cast<int>(pi) == ctx.selectedPart};
                for (const glm::dvec2& q : {t.a, t.b, t.c}) {
                    lo = glm::min(lo, q);
                    hi = glm::max(hi, q);
                }
                tris.push_back(t);
            }
        }
        std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.depth > b.depth; });
    }
    if (tris.empty()) return;
    // Millimetres for a small design, metres for a plane.
    const double extent = std::max(hi.x - lo.x, hi.y - lo.y);
    const bool mm = extent < 3.0;
    const double k = mm ? 1000.0 : 1.0;
    const char* xLabel = view == 2 ? (mm ? "side to side [mm]" : "side to side [m]") : (mm ? "front to back [mm]" : "front to back [m]");
    const char* yLabel = view == 0 ? (mm ? "side to side [mm]" : "side to side [m]") : (mm ? "height [mm]" : "height [m]");
    // Fit the whole design in the picture. Do it again when the design or the picture changes
    // size.
    static ImVec2 areaSize[4] = {};
    static bool fitted[4] = {};
    if (refit) fitted[place] = false;
    const double pad = 0.06 * extent;
    const double dx = (hi.x - lo.x) + 2.0 * pad, dy = (hi.y - lo.y) + 2.0 * pad;
    const double areaW = std::max(areaSize[place].x, 20.0f), areaH = std::max(areaSize[place].y, 20.0f);
    const double perPixel = std::max(dx / areaW, dy / areaH);
    const glm::dvec2 mid = 0.5 * (lo + hi);
    const double halfX = 0.5 * areaW * perPixel, halfY = 0.5 * areaH * perPixel;
    if (ImPlot::BeginPlot(id, size, ImPlotFlags_NoMenus | ImPlotFlags_NoLegend)) {
        ImPlot::SetupAxes(xLabel, yLabel);
        ImPlot::SetupAxesLimits((mid.x - halfX) * k, (mid.x + halfX) * k, (mid.y - halfY) * k, (mid.y + halfY) * k,
                                fitted[place] ? ImPlotCond_Once : ImPlotCond_Always);
        const ImVec2 now = ImPlot::GetPlotSize();
        if (std::abs(now.x - areaSize[place].x) > 0.5f || std::abs(now.y - areaSize[place].y) > 0.5f) {
            areaSize[place] = now;
            fitted[place] = false;  // fit again next frame with the right size
        } else {
            fitted[place] = true;
        }
        ImPlot::PushPlotClipRect();
        ImDrawList* dl = ImPlot::GetPlotDrawList();
        const ImDrawListFlags flags = dl->Flags;
        dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;  // no thin lines between the triangles
        const ImVec4 accent = plotColorPrimary(ctx);
        const bool dark = ctx.theme == ThemeKind::Dark;
        for (const Tri& t : tris) {
            const float g = t.shade;
            const ImVec4 c = t.selected ? ImVec4(accent.x * g, accent.y * g, accent.z * g, 1.0f)
                                        : (dark ? ImVec4(0.55f * g, 0.57f * g, 0.61f * g, 1.0f) : ImVec4(0.45f + 0.35f * g, 0.46f + 0.35f * g, 0.50f + 0.35f * g, 1.0f));
            dl->AddTriangleFilled(ImPlot::PlotToPixels(t.a.x * k, t.a.y * k), ImPlot::PlotToPixels(t.b.x * k, t.b.y * k),
                                  ImPlot::PlotToPixels(t.c.x * k, t.c.y * k), ImGui::GetColorU32(c));
        }
        dl->Flags = flags;
        if (over) over(k);
        ImPlot::PopPlotClipRect();
        ImPlot::EndPlot();
    }
}

void drawPlotsPanel(AppContext& ctx) {
    if (ctx.plotsTab >= 0) ImGui::SetNextWindowFocus();
    if (!beginPanel(kPlotsWindow, &ctx.panels.plots)) {
        ImGui::End();
        return;
    }
    if (ctx.project.empty()) {
        ImGui::TextWrapped("The views appear once the design has a part.");
        ImGui::End();
        return;
    }
    const Part& part = ctx.project.parts[static_cast<std::size_t>(std::clamp(ctx.selectedPart, 0, static_cast<int>(ctx.project.parts.size()) - 1))];
    const auto& af = part.airfoil;

    if (ImGui::BeginTabBar("plots")) {
        static const char* const kViews[] = {"Top", "Side", "Front"};
        static const char* const kIds[] = {"##above", "##side", "##front"};
        const int force = ctx.plotsTab;
        for (int v = 0; v < 3; ++v) {
            if (!ImGui::BeginTabItem(kViews[v], nullptr, force == v ? ImGuiTabItemFlags_SetSelected : 0)) continue;
            designView(ctx, v, kIds[v], v, ImVec2(-1, -1));
            ImGui::EndTabItem();
        }
        if (!part.bodyLike() && ImGui::BeginTabItem("Airfoil", nullptr, force == 3 ? ImGuiTabItemFlags_SetSelected : 0)) {
            // The airfoil at both ends of the part, at its real size and angle.
            const auto outline = naca4Outline(af, 81);
            const double root = part.wing.rootChord * 1000.0, tip = part.wing.tipChord * 1000.0;  // mm
            const auto turned = [](glm::dvec2 q, double deg) {  // turn it nose up
                const double t = glm::radians(deg);
                return glm::dvec2(q.x * std::cos(t) + q.y * std::sin(t), -q.x * std::sin(t) + q.y * std::cos(t));
            };
            const double rootAngle = part.wing.incidence, tipAngle = part.wing.incidence + part.wing.twist;
            std::vector<double> xs, ys, tx, ty, cx, cy;
            for (const auto& pt : outline) {
                const glm::dvec2 r = turned(glm::dvec2(pt) * root, rootAngle), q = turned(glm::dvec2(pt) * tip, tipAngle);
                xs.push_back(r.x);
                ys.push_back(r.y);
                tx.push_back(q.x);
                ty.push_back(q.y);
            }
            for (int i = 0; i <= 100; ++i) {
                const double x = i / 100.0;
                const glm::dvec2 r = turned(glm::dvec2(x, naca4Camber(af, x)) * root, rootAngle);
                cx.push_back(r.x);
                cy.push_back(r.y);
            }
            static double lastKey = -1.0;
            const double key = root * 7.0 + tip * 3.0 + af.thickness * 1e4 + af.maxCamber * 1e5 + af.maxCamberPosition * 1e3 + rootAngle * 31.0 +
                               tipAngle * 37.0 + ctx.selectedPart * 1e7;
            if (key != lastKey) {
                ImPlot::SetNextAxesToFit();
                lastKey = key;
            }
            ImGui::TextDisabled("NACA %s: root %.0f mm (blue), tip %.0f mm (grey), thickest %.1f mm", naca4Code(af).c_str(), root, tip,
                                af.thickness * root);
            if (ImPlot::BeginPlot("##airfoil", ImVec2(-1, -1), ImPlotFlags_Equal | ImPlotFlags_NoMenus)) {
                ImPlot::SetupAxes("front to back [mm]", "height [mm]");
                ImPlotSpec tipSpec;
                tipSpec.LineColor = ImVec4(0.6f, 0.6f, 0.65f, 0.8f);
                tipSpec.LineWeight = 1.0f;
                ImPlot::PlotLine("Tip", tx.data(), ty.data(), static_cast<int>(tx.size()), tipSpec);
                ImPlotSpec outlineSpec;
                outlineSpec.LineColor = plotColorPrimary(ctx);
                outlineSpec.LineWeight = 1.8f;
                ImPlot::PlotLine("Root", xs.data(), ys.data(), static_cast<int>(xs.size()), outlineSpec);
                ImPlotSpec camberSpec;
                camberSpec.LineColor = plotColorSecondary(ctx);
                camberSpec.LineWeight = 1.0f;
                ImPlot::PlotLine("Camber line", cx.data(), cy.data(), static_cast<int>(cx.size()), camberSpec);
                ImPlot::EndPlot();
            }
            ImGui::EndTabItem();
        }
        if (!part.bodyLike() && ImGui::BeginTabItem("Thickness")) {
            std::vector<double> x, t, cam;
            for (int i = 0; i <= 200; ++i) {
                const double xi = i / 200.0;
                x.push_back(xi);
                t.push_back(2.0 * naca4Thickness(af, xi) * 100.0);
                cam.push_back(naca4Camber(af, xi) * 100.0);
            }
            if (ImPlot::BeginPlot("##thickness", ImVec2(-1, -1), ImPlotFlags_NoMenus)) {
                ImPlot::SetupAxes("x / c", "% of chord", ImPlotAxisFlags_None, ImPlotAxisFlags_AutoFit);
                ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, 1.0, ImPlotCond_Once);
                ImPlotSpec thick;
                thick.LineColor = plotColorPrimary(ctx);
                thick.LineWeight = 1.5f;
                ImPlot::PlotLine("Thickness", x.data(), t.data(), static_cast<int>(x.size()), thick);
                ImPlotSpec camber;
                camber.LineColor = plotColorSecondary(ctx);
                ImPlot::PlotLine("Camber", x.data(), cam.data(), static_cast<int>(x.size()), camber);
                ImPlot::EndPlot();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Console
// ---------------------------------------------------------------------------

void drawConsolePanel(AppContext& ctx) {
    if (!beginPanel(kConsoleWindow, &ctx.panels.console)) {
        ImGui::End();
        return;
    }
    static bool autoScroll = true;
    static unsigned long long lastRevision = 0;
    if (ImGui::Button("Clear")) logClear();
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &autoScroll);
    ImGui::Separator();

    ImGui::BeginChild("##log", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(ctx.fonts.mono, ctx.fonts.monoSize);
    const ImVec4 warn = ctx.theme == ThemeKind::Dark ? ImVec4(0.95f, 0.75f, 0.30f, 1.0f) : ImVec4(0.70f, 0.45f, 0.0f, 1.0f);
    const ImVec4 err = ctx.theme == ThemeKind::Dark ? ImVec4(0.95f, 0.40f, 0.40f, 1.0f) : ImVec4(0.75f, 0.10f, 0.10f, 1.0f);
    for (const auto& e : logSnapshot()) {
        ImGui::TextDisabled("[%7.2f]", e.time);
        ImGui::SameLine();
        if (e.level == LogLevel::Warning) {
            ImGui::TextColored(warn, "Warning: %s", e.text.c_str());
        } else if (e.level == LogLevel::Error) {
            ImGui::TextColored(err, "Error: %s", e.text.c_str());
        } else {
            ImGui::TextUnformatted(e.text.c_str());
        }
    }
    ImGui::PopFont();
    const auto revision = logRevision();
    if (autoScroll && revision != lastRevision) ImGui::SetScrollHereY(1.0f);
    lastRevision = revision;
    ImGui::EndChild();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Wind tunnel
// ---------------------------------------------------------------------------

namespace {

// A row of buttons where one is always chosen. True when that changes.
bool switchButtons(AppContext& ctx, const char* id, int& value, const char* const* labels, const char* const* help, int count, float width) {
    const float s = ctx.dpiScale;
    bool changed = false;
    ImGui::PushID(id);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(1.0f * s, ImGui::GetStyle().ItemSpacing.y));
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine();
        const bool chosen = value == i;
        if (chosen) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::Button(labels[i], ImVec2(width * s, 0)) && !chosen) {
            value = i;
            changed = true;
        }
        if (chosen) ImGui::PopStyleColor(2);
        if (help) tooltip(help[i]);
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}

// The colours for speed and pressure: a rainbow from dark blue (low) through green to red (high),
// as other air flow programs use. ("Turbo", Mikhailov 2019)
ImU32 speedColour(float t, float alpha = 1.0f) {
    const double x = std::clamp(static_cast<double>(t), 0.0, 1.0);
    const double r = 0.13572138 + x * (4.61539260 + x * (-42.66032258 + x * (132.13108234 + x * (-152.94239396 + x * 59.28637943))));
    const double g = 0.09140261 + x * (2.19418839 + x * (4.84296658 + x * (-14.18503333 + x * (4.27729857 + x * 2.82956604))));
    const double b = 0.10667330 + x * (12.64194608 + x * (-60.58204836 + x * (110.36276771 + x * (-89.90310912 + x * 27.34824973))));
    return ImGui::GetColorU32(ImVec4(static_cast<float>(std::clamp(r, 0.0, 1.0)), static_cast<float>(std::clamp(g, 0.0, 1.0)),
                                     static_cast<float>(std::clamp(b, 0.0, 1.0)), alpha));
}

// Moves `shown` towards `target`, most of the way in `seconds`.
template <class T>
void glide(const AppContext& ctx, T& shown, T target, double seconds) {
    shown += static_cast<T>((target - shown) * (1.0 - std::exp(-static_cast<double>(ctx.motionDt) / seconds)));
}

// How fast the dots on the wind lines move across the screen [px/s]. Much slower than real air, but
// faster for a faster wind. A change of wind speeds them up or slows them down smoothly.
float dotPace(const AppContext& ctx, double windSpeed) {
    static double pace = -1.0;
    const double target = std::clamp(14.0 * std::pow(std::max(windSpeed, 0.0), 0.7), 16.0, 760.0);
    static int lastFrame = -1;
    if (lastFrame != ImGui::GetFrameCount()) {
        if (pace < 0.0) pace = target;
        glide(ctx, pace, target, 0.12);
        lastFrame = ImGui::GetFrameCount();
    }
    return static_cast<float>(pace);
}

// A thin line through many points with a colour for each, in one piece. Separate short lines would
// overlap at their ends, which shows as grains.
void drawRibbon(ImDrawList* dl, const std::vector<ImVec2>& pts, const std::vector<ImU32>& colours, float thick) {
    static std::vector<std::size_t> kept;  // without points that are almost on top of each other
    kept.clear();
    for (std::size_t i = 0; i < pts.size(); ++i) {
        if (!kept.empty()) {
            const ImVec2 d(pts[i].x - pts[kept.back()].x, pts[i].y - pts[kept.back()].y);
            if (d.x * d.x + d.y * d.y < 1.0f) continue;
        }
        kept.push_back(i);
    }
    const int n = static_cast<int>(kept.size());
    if (n < 2) return;
    const float inner = std::max(0.5f * thick - 0.5f, 0.0f), outer = 0.5f * thick + 0.5f;  // solid up to here, and gone by here
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(18 * (n - 1), 4 * n);
    const unsigned int first = dl->_VtxCurrentIdx;
    for (int i = 0; i < n; ++i) {
        const ImVec2 a = pts[kept[static_cast<std::size_t>(std::max(i - 1, 0))]], b = pts[kept[static_cast<std::size_t>(std::min(i + 1, n - 1))]];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(std::sqrt(dx * dx + dy * dy), 1e-4f);
        const ImVec2 side(-dy / l, dx / l), p = pts[kept[static_cast<std::size_t>(i)]];
        const ImU32 solid = colours[colours.size() == 1 ? 0 : kept[static_cast<std::size_t>(i)]], clear = solid & ~IM_COL32_A_MASK;
        dl->PrimWriteVtx(ImVec2(p.x - side.x * outer, p.y - side.y * outer), uv, clear);
        dl->PrimWriteVtx(ImVec2(p.x - side.x * inner, p.y - side.y * inner), uv, solid);
        dl->PrimWriteVtx(ImVec2(p.x + side.x * inner, p.y + side.y * inner), uv, solid);
        dl->PrimWriteVtx(ImVec2(p.x + side.x * outer, p.y + side.y * outer), uv, clear);
        if (i == 0) continue;
        const unsigned int now = first + 4 * static_cast<unsigned int>(i), before = now - 4;
        for (unsigned int k = 0; k < 3; ++k) {
            for (const unsigned int v : {before + k, before + k + 1, now + k + 1, before + k, now + k + 1, now + k}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(v));
        }
    }
}

// Turns a speed (1 = the wind's) into a place on the colour scale. The wind's own speed is teal,
// slower is blue, and faster is yellow to red.
struct SpeedMap {
    float slow = 0.0f, fast = 2.0f;
    bool linear = false;  // plain, from slow to fast
    [[nodiscard]] float operator()(float r) const {
        constexpr float kWind = 0.36f;
        if (linear) return 0.12f + 0.88f * std::clamp((r - slow) / std::max(fast - slow, 1e-4f), 0.0f, 1.0f);
        constexpr float kSlowest = 0.07f;  // dark blue instead of black, so it can still be seen
        return r <= 1.0f ? kSlowest + (kWind - kSlowest) * std::clamp((r - slow) / std::max(1.0f - slow, 1e-4f), 0.0f, 1.0f)
                         : kWind + (1.0f - kWind) * std::clamp((r - 1.0f) / std::max(fast - 1.0f, 1e-4f), 0.0f, 1.0f);
    }
};

// The colours of the wind lines: pale at the wind's own speed, blue where the air is slower,
// orange where it is faster. They are different from the pressure colours, so the two can't be
// mixed up. shaders/airlines.frag has the same.
struct LineMap {
    float slow = 0.8f, fast = 1.2f;  // the speeds at the ends (1 = the wind's)
    // -1 = slowest, 0 = the wind's speed, 1 = fastest. Small differences are made easier to see.
    [[nodiscard]] float operator()(float r) const {
        const float t = r < 1.0f ? (1.0f - r) / (1.0f - slow) : (r - 1.0f) / (fast - 1.0f);
        const float brought = std::sqrt(std::clamp(t, 0.0f, 1.0f));
        return r < 1.0f ? -brought : brought;
    }
};
// `lighter` (0 to 1) makes it whiter, for the dots on the lines.
ImU32 lineColour(float t, float alpha = 1.0f, float lighter = 0.0f) {
    const glm::vec3 pale(0.84f, 0.86f, 0.88f), blue(0.16f, 0.48f, 1.0f), orange(1.0f, 0.40f, 0.05f);
    const glm::vec3 c = glm::mix(glm::mix(pale, t < 0.0f ? blue : orange, std::clamp(std::abs(t), 0.0f, 1.0f)), glm::vec3(1.0f), lighter);
    return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, alpha));
}

// The slowest and fastest air on these lines, without the odd extreme point. In steps of 5%, so it
// doesn't jump around in a test.
LineMap lineMapFor(const std::vector<FlowLine>& lines) {
    std::vector<float> all;
    for (const FlowLine& line : lines) all.insert(all.end(), line.speed.begin(), line.speed.end());
    if (all.empty()) return {};
    std::sort(all.begin(), all.end());
    const auto at = [&](double share) { return all[static_cast<std::size_t>(share * static_cast<double>(all.size() - 1))]; };
    return {std::clamp(std::floor(at(0.02) * 20.0f) / 20.0f, 0.0f, 0.9f), std::clamp(std::ceil(at(0.98) * 20.0f) / 20.0f, 1.1f, 3.0f)};
}

std::string tunnelNumber(double v);  // below

// Round numbers for a scale that holds lo to hi, in steps of 1, 2 or 5.
void niceRange(double& lo, double& hi, double& step) {
    const double span = std::max(hi - lo, 1e-9);
    const double raw = span / 4.0, mag = std::pow(10.0, std::floor(std::log10(raw)));
    step = raw / mag < 1.5 ? mag : raw / mag < 3.5 ? 2.0 * mag : raw / mag < 7.5 ? 5.0 * mag : 10.0 * mag;
    lo = std::floor(lo / step + 1e-9) * step;
    hi = std::ceil(hi / step - 1e-9) * step;
}

// The colour for a pressure: dark blue = the strongest suction, green = the same as the air
// outside, red = the full push of the wind. shaders/picture.frag has the same.
struct PressureMap {
    float lowest = -1.0f;
    [[nodiscard]] float operator()(float cp) const {
        return cp < 0.0f ? 0.5f - 0.46f * std::min(cp / std::min(lowest, -1e-4f), 1.0f) : 0.5f + 0.46f * std::min(cp, 1.0f);
    }
};

// The colour scale in the corner of a picture, from lo to hi.
void colourBar(ImDrawList* dl, ImVec2 corner, float height, double lo, double hi, const std::function<ImU32(double)>& colour,
               const char* title, float s, const char* topWord = nullptr, const char* bottomWord = nullptr, bool onLeft = false) {
    // The bar ends at the lowest and highest values. The labels between them are round numbers.
    double round0 = lo, round1 = hi, step = 1.0;
    niceRange(round0, round1, step);
    const double a = lo, b = std::max(hi, lo + 1e-9);
    const float barW = 10.0f * s, pad = 8.0f * s;
    const float labelW = ImGui::CalcTextSize("-00,000").x;
    float titleW = ImGui::CalcTextSize(title).x;
    if (topWord) titleW = std::max(titleW, ImGui::CalcTextSize(topWord).x);
    if (bottomWord) titleW = std::max(titleW, ImGui::CalcTextSize(bottomWord).x);
    const float boxW = std::max(barW + 6.0f * s + labelW, titleW) + 2.0f * pad;
    const float lineH = ImGui::GetTextLineHeight();
    const float words = (topWord ? lineH + 0.5f * pad : 0.0f) + (bottomWord ? lineH + 0.5f * pad : 0.0f);
    const float left = onLeft ? corner.x : corner.x - boxW;
    const ImVec2 boxLo(left, corner.y), boxHi(left + boxW, corner.y + height + lineH + 3.0f * pad + words);
    dl->AddRectFilled(boxLo, boxHi, IM_COL32(12, 14, 19, 200));
    dl->AddText(ImVec2(boxLo.x + pad, boxLo.y + pad), IM_COL32(220, 225, 232, 240), title);
    const ImU32 wordColour = IM_COL32(165, 172, 184, 235);
    float top = boxLo.y + 2.0f * pad + lineH;
    if (topWord) {
        dl->AddText(ImVec2(boxLo.x + pad, top - 0.5f * pad), wordColour, topWord);
        top += lineH + 0.5f * pad;
    }
    const float y0 = top, y1 = y0 + height, x0 = boxLo.x + pad;
    if (bottomWord) dl->AddText(ImVec2(boxLo.x + pad, y1 + 0.5f * pad), wordColour, bottomWord);
    constexpr int kSteps = 48;
    const auto at = [&](float f) { return colour(a + (b - a) * f); };
    for (int i = 0; i < kSteps; ++i) {
        const float f0 = static_cast<float>(i) / kSteps, f1 = static_cast<float>(i + 1) / kSteps;
        dl->AddRectFilledMultiColor(ImVec2(x0, y1 - (y1 - y0) * f1), ImVec2(x0 + barW, y1 - (y1 - y0) * f0), at(f1), at(f1), at(f0), at(f0));
    }
    dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + barW, y1), IM_COL32(255, 255, 255, 60));
    char buf[32];
    const auto yOf = [&](double v) { return y1 - static_cast<float>((v - a) / (b - a)) * (y1 - y0); };
    const auto label = [&](double v) {
        const float y = yOf(v);
        if (std::abs(v) >= 1000.0) std::snprintf(buf, sizeof(buf), "%s", tunnelNumber(v).c_str());
        else std::snprintf(buf, sizeof(buf), step < 0.1 ? "%.2f" : step < 1.0 ? "%.1f" : "%.0f", std::abs(v) < 1e-3 * step ? 0.0 : v);
        dl->AddLine(ImVec2(x0 + barW, y), ImVec2(x0 + barW + 3.0f * s, y), IM_COL32(220, 225, 232, 200));
        dl->AddText(ImVec2(x0 + barW + 6.0f * s, y - 0.5f * lineH), IM_COL32(220, 225, 232, 230), buf);
    };
    label(a);
    label(b);
    for (double v = std::ceil(a / step) * step; v < b; v += step) {
        const float y = yOf(v);
        if (y1 - y > 0.95f * lineH && y - y0 > 0.95f * lineH) label(v);  // not on top of the ends
    }
}

// The same for speeds.
void speedScale(ImDrawList* dl, ImVec2 topRight, float height, const SpeedMap& map, double windSpeed, const char* title, float s) {
    colourBar(dl, topRight, height, map.slow * windSpeed, map.fast * windSpeed,
              [&](double v) { return speedColour(map(static_cast<float>(v / windSpeed))); }, title, s);
}

// The same for the wind lines, at the top left.
void lineScale(ImDrawList* dl, ImVec2 topLeft, float height, const LineMap& map, double windSpeed, const DisplayUnits& units, float s) {
    const double wind = std::max(windSpeed, 0.1) * units.perSpeed();
    colourBar(dl, topLeft, height, map.slow * wind, map.fast * wind, [&](double v) { return lineColour(map(static_cast<float>(v / wind))); },
              (std::string("Air speed, ") + units.speedName()).c_str(), s, "faster", "slower", true);
}

// The same for pressures, in pascals above (+) or below (-) the air outside.
void pressureScale(ImDrawList* dl, ImVec2 topRight, float height, const PressureMap& map, double q, float s) {
    colourBar(dl, topRight, height, map.lowest * q, q, [&](double v) { return speedColour(map(static_cast<float>(v / std::max(q, 1e-9)))); },
              "Pressure, Pa", s, "pressing", "suction");
}

// The same for stress in the wing, from none to breaking.
ImU32 stressColour(double share) { return speedColour(static_cast<float>(0.10 + 0.82 * std::clamp(share, 0.0, 1.0))); }
void stressScale(const AppContext& ctx, ImDrawList* dl, ImVec2 corner, float height, bool onLeft) {
    const double most = materialData(ctx.project.spar.material).ultimate * 1e-6;
    colourBar(dl, corner, height, 0.0, most, [&](double v) { return stressColour(v / most); }, "Stress, MPa", ctx.dpiScale, format("breakage at %.0f", most).c_str(), nullptr, onLeft);
}

const char* kFlowLinesHelp =
    "Colour: red is high pressure, green is normal, blue is suction.\nLines: the paths of the air.\nA dark patch behind the wing is stalled air.";

// "(?) Colours" under a tunnel picture. Its help only shows when you point at it.
void pictureHelp(AppContext& ctx, ImVec2 pictureEnd, float captionY, const char* help) {
    const float s = ctx.dpiScale;
    const char* label = "(?) Colours";
    const ImVec2 sz = ImGui::CalcTextSize(label);
    const ImVec2 at(pictureEnd.x - sz.x - 8.0f * s, captionY);
    const bool over = ImGui::IsMouseHoveringRect(ImVec2(at.x - 4.0f * s, at.y - 4.0f * s), ImVec2(pictureEnd.x, pictureEnd.y)) &&
                      ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::GetWindowDrawList()->AddText(at, over ? IM_COL32(250, 220, 140, 255) : IM_COL32(160, 170, 185, 230), label);
    if (over) ImGui::SetTooltip("%s", help);
}

// The normal picture of the Airfoil tunnel: the air around one slice of a wing. Pressure as
// colours, dark air lines, a grey airfoil and a colour scale.
// This part fills the airfoil in grey, with strips from top to bottom, so it also works for a very
// curved one.
void fillAirfoil(ImDrawList* dl, const std::vector<ImVec2>& pts, ImU32 colour) {
    const int n = static_cast<int>(pts.size());
    if (n < 3) return;
    int le = 0;
    for (int i = 0; i < n; ++i) {
        if (pts[static_cast<std::size_t>(i)].x < pts[static_cast<std::size_t>(le)].x) le = i;
    }
    const ImDrawListFlags flags = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;  // no thin lines between the strips
    const int upperCount = le, lowerCount = n - 1 - le;
    int u = 0, l = 0;
    while (u < upperCount || l < lowerCount) {
        const bool stepUpper = l >= lowerCount || (u < upperCount && (u + 1) * lowerCount <= (l + 1) * upperCount);
        const ImVec2 a = pts[static_cast<std::size_t>(le - u)], b = pts[static_cast<std::size_t>(le + l)];
        const ImVec2 c = stepUpper ? pts[static_cast<std::size_t>(le - u - 1)] : pts[static_cast<std::size_t>(le + l + 1)];
        dl->AddTriangleFilled(a, b, c, colour);
        if (stepUpper) ++u;
        else ++l;
    }
    dl->Flags = flags;
}

void drawSectionPicture(AppContext& ctx, const SectionPicture& pic, ImVec2 lo, ImVec2 size, const std::string& caption) {
    const float s = ctx.dpiScale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 hi(lo.x + size.x, lo.y + size.y);
    dl->PushClipRect(lo, hi, true);
    dl->AddRectFilled(lo, hi, IM_COL32(20, 23, 30, 255));
    // The full width; a shorter picture shows less of the air above and below.
    const float scale = size.x / (pic.x1 - pic.x0), middle = 0.5f * (pic.y0 + pic.y1);
    const auto toScreen = [&](float x, float y) { return ImVec2(lo.x + (x - pic.x0) * scale, 0.5f * (lo.y + hi.y) - (y - middle) * scale); };
    // The pressure at each point of the picture. Points inside the airfoil copy the one next to
    // them, so the colour goes right up to the skin. A finer picture is made from it and sent to
    // the graphics card. When the pressure changes, the colours glide to the new ones.
    constexpr int kFineW = 481, kFineH = 309;
    static std::vector<float> speed;  // (this is the pressure)
    static std::vector<float> fine, shown;  // the finer picture: where it is going, and what is on screen
    static GLuint texture = 0;
    static float shownLowest = -1.0f;
    static bool gliding = false;
    static double speedKey[4] = {-1.0, -1.0, -1.0, -1.0};
    static float lowestCp = -1.0f;
    // Used to notice when the picture has changed.
    const double key[4] = {pic.alphaDeg, pic.reynolds, static_cast<double>(pic.cp.size()),
                           pic.cp.empty() ? 0.0 : static_cast<double>(pic.cp[pic.cp.size() / 3]) + 7.0 * pic.cp[pic.cp.size() / 2]};
    if (!std::equal(key, key + 4, speedKey) || speed.size() != pic.cp.size()) {
        std::copy(key, key + 4, speedKey);
        speed.assign(pic.cp.size(), std::numeric_limits<float>::quiet_NaN());
        std::vector<float> sorted;
        for (std::size_t i = 0; i < pic.cp.size(); ++i) {
            if (std::isnan(pic.cp[i])) continue;
            speed[i] = pic.cp[i];
            sorted.push_back(speed[i]);
        }
        for (int pass = 0; pass < 4; ++pass) {  // go a few points into the airfoil
            std::vector<float> grown = speed;
            for (int j = 0; j < pic.gh; ++j) {
                for (int i = 0; i < pic.gw; ++i) {
                    const std::size_t k = static_cast<std::size_t>(j) * pic.gw + i;
                    if (!std::isnan(speed[k])) continue;
                    float sum = 0.0f;
                    int n = 0;
                    for (const auto& [di, dj] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
                        const int ii = i + di, jj = j + dj;
                        if (ii < 0 || jj < 0 || ii >= pic.gw || jj >= pic.gh) continue;
                        const float v = speed[static_cast<std::size_t>(jj) * pic.gw + ii];
                        if (!std::isnan(v)) {
                            sum += v;
                            ++n;
                        }
                    }
                    if (n > 0) grown[k] = sum / static_cast<float>(n);
                }
            }
            speed = std::move(grown);
        }
        // The scale goes down to the strongest suction, but skips a single extreme point at the
        // nose.
        if (!sorted.empty()) {
            const std::size_t at = static_cast<std::size_t>(0.0015 * static_cast<double>(sorted.size() - 1));
            std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(at), sorted.end());
            lowestCp = std::clamp(std::floor(sorted[at] * 10.0f) / 10.0f, -6.0f, -0.5f);
        }
        if (pic.gw > 3 && pic.gh > 3) {
            // Fill in the points between with smooth curves (Catmull-Rom), first along, then up.
            const auto stretch = [](const float* from, int n, int stride, float* to, int count, int toStride) {
                for (int k = 0; k < count; ++k) {
                    const float at = static_cast<float>(k) * static_cast<float>(n - 1) / static_cast<float>(count - 1);
                    const int i = std::min(static_cast<int>(at), n - 2);
                    const float f = at - static_cast<float>(i);
                    const auto v = [&](int j) { return from[std::clamp(j, 0, n - 1) * stride]; };
                    const float p0 = v(i - 1), p1 = v(i), p2 = v(i + 1), p3 = v(i + 2);
                    const float curve = p1 + 0.5f * f * (p2 - p0 + f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + f * (3.0f * (p1 - p2) + p3 - p0)));
                    to[k * toStride] = std::clamp(curve, std::min(p1, p2), std::max(p1, p2));
                }
            };
            for (float& v : speed) v = std::isfinite(v) ? std::clamp(v, -1000.0f, 1.0f) : 0.0f;
            std::vector<float> wide(static_cast<std::size_t>(kFineW) * pic.gh);
            for (int j = 0; j < pic.gh; ++j) stretch(&speed[static_cast<std::size_t>(j) * pic.gw], pic.gw, 1, &wide[static_cast<std::size_t>(j) * kFineW], kFineW, 1);
            fine.resize(static_cast<std::size_t>(kFineW) * kFineH);
            for (int i = 0; i < kFineW; ++i) stretch(&wide[static_cast<std::size_t>(i)], pic.gh, kFineW, &fine[static_cast<std::size_t>(i)], kFineH, kFineW);
            gliding = true;
        }
    }
    if (gliding) {
        float furthest = 0.0f;
        if (shown.size() != fine.size()) {
            shown = fine;
            shownLowest = lowestCp;
        } else {
            const float share = static_cast<float>(1.0 - std::exp(-static_cast<double>(ctx.motionDt) / 0.05));
            for (std::size_t i = 0; i < fine.size(); ++i) {
                const float d = fine[i] - shown[i];
                shown[i] += share * d;
                furthest = std::max(furthest, std::abs(d));
            }
            glide(ctx, shownLowest, lowestCp, 0.05);
            furthest = std::max(furthest, std::abs(lowestCp - shownLowest));
        }
        if (furthest < 0.004f) {
            shown = fine;
            shownLowest = lowestCp;
            gliding = false;
        }
        // The colours, from a list of 2,048 made ahead.
        constexpr int kColours = 2048;
        static std::vector<ImU32> list;
        if (list.empty()) {
            for (int i = 0; i < kColours; ++i) list.push_back(speedColour(static_cast<float>(i) / (kColours - 1)));
        }
        static std::vector<ImU32> pixels;
        pixels.resize(shown.size());
        const PressureMap to{shownLowest};
        for (std::size_t i = 0; i < shown.size(); ++i) pixels[i] = list[static_cast<std::size_t>(to(shown[i]) * (kColours - 1) + 0.5f)];
        if (texture == 0) {
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kFineW, kFineH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        } else {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kFineW, kFineH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    const PressureMap pmap{shownLowest};
    if (texture != 0) {
        // The middles of the first and last pixels sit on the picture's edges.
        const float u = 0.5f / kFineW, v = 0.5f / kFineH;
        dl->AddImage(static_cast<ImTextureID>(texture), toScreen(pic.x0, pic.y1), toScreen(pic.x1, pic.y0), ImVec2(u, 1.0f - v), ImVec2(1.0f - u, v));
    }
    // In a stall: the slow, swirling dead air behind the wing. It fades out further back, like a
    // real wake.
    std::vector<ImVec2> bottom, top;  // its two edges, front to back
    if (pic.deadAir.size() > 5) {
        const std::size_t n = pic.deadAir.size();
        for (std::size_t i = 0; i + 4 < n; ++i) bottom.push_back(toScreen(pic.deadAir[i].x, pic.deadAir[i].y));
        bottom.push_back(toScreen(pic.deadAir[n - 4].x, pic.deadAir[n - 4].y));
        top.push_back(bottom.front());
        for (std::size_t i = n - 1; i >= n - 3; --i) top.push_back(toScreen(pic.deadAir[i].x, pic.deadAir[i].y));
        // Round off the corner at the front of the top edge.
        const ImVec2 from = top[0], corner = top[2], to(0.5f * (top[2].x + top[3].x), 0.5f * (top[2].y + top[3].y));
        top.erase(top.begin(), top.begin() + 3);
        std::vector<ImVec2> round;
        for (int i = 0; i <= 24; ++i) {
            const float f = static_cast<float>(i) / 24.0f, a = (1.0f - f) * (1.0f - f), b = 2.0f * f * (1.0f - f), c = f * f;
            round.emplace_back(a * from.x + b * corner.x + c * to.x, a * from.y + b * corner.y + c * to.y);
        }
        top.insert(top.begin(), round.begin(), round.end());
        const float x0 = bottom.front().x, x1 = std::max(bottom.back().x, x0 + 1.0f);
        const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
        const auto colour = [&](ImVec2 p) {
            const float f = std::clamp((p.x - x0) / (x1 - x0), 0.0f, 1.0f);
            return IM_COL32(16, 18, 24, static_cast<int>(165.0f * (1.0f - f) * (1.0f - 0.4f * f)));
        };
        const auto tri = [&](ImVec2 a, ImVec2 b, ImVec2 c) {
            dl->PrimReserve(3, 3);
            const auto idx = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
            dl->PrimWriteIdx(idx);
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 2));
            dl->PrimWriteVtx(a, uv, colour(a));
            dl->PrimWriteVtx(b, uv, colour(b));
            dl->PrimWriteVtx(c, uv, colour(c));
        };
        // Join the two edges with triangles, from front to back.
        std::size_t b = 0, t = 0;
        while (b + 1 < bottom.size() || t + 1 < top.size()) {
            const bool stepBottom = t + 1 >= top.size() || (b + 1 < bottom.size() && bottom[b + 1].x <= top[t + 1].x);
            if (stepBottom) {
                tri(bottom[b], bottom[b + 1], top[t]);
                ++b;
            } else {
                tri(bottom[b], top[t + 1], top[t]);
                ++t;
            }
        }
    }
    if (ctx.project.tunnel.lines) {
        // Dark lines, with small light dots that ride along them.
        static float phase = 0.0f;  // how far the wind has gone [px]
        const float spacing = 150.0f * s;
        phase = std::fmod(phase + ctx.motionDt * dotPace(ctx, ctx.project.conditions.airspeed) * s, spacing);
        const std::vector<ImU32> dark{IM_COL32(8, 10, 16, 105)};
        // No dots in the dead air: the wind doesn't go through it.
        const auto heightAt = [](const std::vector<ImVec2>& edge, float x) {
            std::size_t i = 1;
            while (i + 1 < edge.size() && edge[i].x < x) ++i;
            const float f = std::clamp((x - edge[i - 1].x) / std::max(edge[i].x - edge[i - 1].x, 1e-3f), 0.0f, 1.0f);
            return edge[i - 1].y + f * (edge[i].y - edge[i - 1].y);
        };
        const auto inDeadAir = [&](ImVec2 at) {
            return top.size() > 1 && bottom.size() > 1 && at.x > top.front().x && at.x < std::max(top.back().x, bottom.back().x) &&
                   at.y > heightAt(top, at.x) - 2.0f * s && at.y < heightAt(bottom, at.x) + 2.0f * s;
        };
        std::vector<ImVec2> pts;
        for (std::size_t li = 0; li < pic.lines.size(); ++li) {
            pts.clear();
            for (const auto& q : pic.lines[li]) pts.push_back(toScreen(q.x, q.y));
            drawRibbon(dl, pts, dark, 1.1f * s);
            const auto& time = pic.times[li];
            // The dots start at a different place on each line, so they don't form rows.
            const float every = spacing / scale, offset = phase / scale + every * std::fmod(0.6180339887f * static_cast<float>(li), 1.0f);
            float next = offset - every * std::floor(offset / every);
            for (std::size_t k = 1; k < time.size(); ++k) {
                for (; next < time[k]; next += every) {
                    const float f = (next - time[k - 1]) / std::max(time[k] - time[k - 1], 1e-9f);
                    const ImVec2 at(pts[k - 1].x + (pts[k].x - pts[k - 1].x) * f, pts[k - 1].y + (pts[k].y - pts[k - 1].y) * f);
                    if (!inDeadAir(at)) dl->AddCircleFilled(at, 1.35f * s, IM_COL32(255, 255, 255, 200), 10);
                }
            }
        }
    }
    std::vector<ImVec2> pts;
    for (const auto& q : pic.outline) pts.push_back(toScreen(q.x, q.y));
    if (pts.size() > 2) {
        fillAirfoil(dl, pts, IM_COL32(128, 133, 142, 255));
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(20, 22, 28, 255), ImDrawFlags_Closed, 1.4f * s);
    }
    const double v = ctx.project.conditions.airspeed;
    pressureScale(dl, ImVec2(hi.x - 8.0f * s, lo.y + 8.0f * s), std::min(150.0f * s, 0.45f * size.y), pmap,
                  std::max(0.5 * ctx.results.air.density * v * v, 1e-6), s);
    const ImVec2 capSize = ImGui::CalcTextSize(caption.c_str());
    const ImVec2 capPos(lo.x + 8.0f * s, hi.y - capSize.y - 6.0f * s);
    dl->AddRectFilled(ImVec2(lo.x, capPos.y - 4.0f * s), hi, IM_COL32(20, 23, 30, 235));
    dl->AddText(capPos, IM_COL32(200, 205, 215, 230), caption.c_str());
    dl->PopClipRect();
}

// Picks the slice of wing to show, and keeps its picture up to date in the background.
const aero::StripResult* sectionAtCut(AppContext& ctx, const aero::AeroResult& now, int partIndex, double spanShare) {
    const Part& part = ctx.project.parts[static_cast<std::size_t>(partIndex)];
    const double target = spanShare * part.halfSpan();
    const aero::StripResult* strip = nullptr;
    for (const auto& st : now.strips) {
        if (st.surface != partIndex || st.left) continue;
        if (!strip || std::abs(st.spanPosition - target) < std::abs(strip->spanPosition - target)) strip = &st;
    }
    if (ctx.sectionJob.valid() && ctx.sectionJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        SectionPicture made = ctx.sectionJob.get();
        if (!ctx.sectionStop) {
            ctx.sectionPicture = std::move(made);
            ctx.sectionKey = ctx.sectionJobKey;
        }
    }
    if (!strip) return nullptr;
    const double alpha = std::round(strip->alphaEffective * 20.0) / 20.0;
    const double re = std::max(1e3, strip->reynolds);
    const double reRounded = std::round(re / std::pow(10.0, std::floor(std::log10(re)) - 2.0));
    char key[160];
    const bool quick = ctx.tunnelBusy;
    std::snprintf(key, sizeof(key), "%.9g/%.9g/%.9g/%d|%.2f|%.0f/%d|%d", part.airfoil.maxCamber, part.airfoil.maxCamberPosition,
                  part.airfoil.thickness, part.airfoil.closedTrailingEdge ? 1 : 0, alpha, reRounded, static_cast<int>(std::floor(std::log10(re))),
                  quick ? 1 : 0);
    if (ctx.sectionJob.valid() && quick && ctx.sectionJobKey.ends_with("|0")) ctx.sectionStop = true;  // a fine picture that is already out of date
    if (!ctx.sectionJob.valid() && ctx.sectionKey != key) {
        auto section = ctx.aeroModel.section(part.airfoil);
        ctx.sectionJobKey = key;
        ctx.sectionStop = false;
        ctx.sectionJob = std::async(std::launch::async, [section, alpha, re, quick, stop = &ctx.sectionStop] {
            setUrgency(Urgency::Normal);
            return computeSectionPicture(*section, alpha, re, 62, quick, stop);
        });
        if (!ctx.sectionPicture.ok) {  // the very first picture: wait for it (a split second)
            ctx.sectionPicture = ctx.sectionJob.get();
            ctx.sectionKey = ctx.sectionJobKey;
        }
    }
    return strip;
}

// A force for the table: big ones rounded, small ones with decimals. Then the numbers beside a
// graph: 1.8M for millions, 20,000 for thousands.
std::string tunnelNumber(double v);
int axisNumber(double v, char* out, int size, void* data) {
    const double top = *static_cast<const double*>(data);
    if (std::abs(v) < 1e-6 * top) return std::snprintf(out, static_cast<std::size_t>(size), "0");
    if (top >= 1e6) return std::snprintf(out, static_cast<std::size_t>(size), "%.4gM", v / 1e6);
    if (top >= 1000.0) return std::snprintf(out, static_cast<std::size_t>(size), "%s", std::abs(v) < 1000.0 ? format("%.0f", v).c_str() : tunnelNumber(std::round(v)).c_str());
    return std::snprintf(out, static_cast<std::size_t>(size), "%.4g", v);
}

std::string tunnelNumber(double v) {
    const double a = std::abs(v);
    char buf[48];
    if (a >= 1000.0) {
        const long long n = std::llround(v);
        std::string digits = std::to_string(std::llabs(n)), out;
        for (std::size_t i = 0; i < digits.size(); ++i) {
            if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
            out += digits[i];
        }
        return (n < 0 ? "-" : "") + out;
    }
    std::snprintf(buf, sizeof(buf), a >= 100.0 ? "%.1f" : a >= 1.0 ? "%.2f" : "%.3f", v);
    return buf;
}

// The flat picture of the Airframe tunnel: the whole design seen from one side, tilted to its
// pitch, with air lines.
struct ViewMap {
    TunnelView view = TunnelView::LeftSide;
    double ca = 1.0, sa = 0.0;
    glm::dvec3 pivot{0.0};
    // Turns a point of the design into a place on the picture, and how near it is.
    [[nodiscard]] glm::dvec3 operator()(const glm::dvec3& p) const {
        const glm::dvec3 d = p - pivot;
        const glm::dvec3 w(pivot.x + d.x * ca + d.z * sa, p.y, pivot.z - d.x * sa + d.z * ca);  // nose up by the angle
        switch (view) {
            case TunnelView::LeftSide: return {w.x, w.z, -w.y};
            case TunnelView::RightSide: return {-w.x, w.z, w.y};
            case TunnelView::Top: return {w.x, w.y, w.z};
            case TunnelView::Bottom: return {w.x, -w.y, -w.z};
            case TunnelView::Back: return {w.y, w.z, w.x};
            case TunnelView::Nose: return {-w.y, w.z, -w.x};
            case TunnelView::Sheet3d: return w;  // as it stands in the wind
        }
        return w;
    }
};

// Small specks of air that drift around behind the wing with a fading tail, so you can see the
// tips' swirls turn. They move slower than real air. The colour shows the real speed.
void drawSwirl(const AppContext& ctx, ImDrawList* dl, const SwirlSlice& slice, const SpeedMap& colours, double windSpeed, double pxPerMetre, float s,
               const std::function<ImVec2(const glm::dvec3&)>& toScreen) {
    if (slice.empty() || slice.fastest < 1e-6f) return;
    constexpr int kSpecks = 1100, kTail = 12;
    constexpr float kTailStep = 0.045f;  // seconds between the points of a tail
    struct Speck {
        glm::vec2 at{0.0f};  // where it is, 0 to 1 each way
        std::array<glm::vec2, kTail> tail{};
        int tailLength = 0;
        float age = 0.0f, life = 0.0f;
    };
    static std::vector<Speck> specks;
    static std::mt19937 rng(7);
    static float tailClock = 0.0f;
    std::uniform_real_distribution<float> any(0.0f, 1.0f);
    const auto start = [&](Speck& p) {
        for (int tries = 0; tries < 8; ++tries) {
            p.at = glm::vec2(any(rng), any(rng));
            if (!slice.isSolid(p.at.x, p.at.y)) break;
        }
        p.age = 0.0f;
        p.life = 1.6f + 2.6f * any(rng);
        p.tailLength = 0;
    };
    // How fast the fastest one moves on screen. A faster wind moves them faster.
    const float fastestPx = 105.0f * s * static_cast<float>(std::clamp(std::sqrt(windSpeed / 60.0), 0.45, 1.7));
    const glm::vec2 perPx(static_cast<float>(0.5 / (slice.reachY * pxPerMetre)), static_cast<float>(0.5 / (slice.reachUp * pxPerMetre)));
    const auto step = [&](float dt) {
        tailClock += dt;
        const bool mark = tailClock >= kTailStep;
        if (mark) tailClock = 0.0f;
        for (Speck& p : specks) {
            p.age += dt;
            const auto velocity = [&](const glm::vec2& at) {
                const glm::vec2 v = slice.at(at.x, at.y);
                const float speed = glm::length(v);
                if (speed < 1e-7f) return glm::vec2(0.0f);
                return v / speed * fastestPx * std::pow(std::min(speed / slice.fastest, 1.0f), 0.65f) * perPx;
            };
            const glm::vec2 half = p.at + 0.5f * dt * velocity(p.at);
            const glm::vec2 next = p.at + dt * velocity(half);  // look half a step ahead, so circles stay circles
            if (p.age > p.life || next.x < 0.0f || next.x > 1.0f || next.y < 0.0f || next.y > 1.0f || slice.isSolid(next.x, next.y)) {
                start(p);
                continue;
            }
            if (mark || p.tailLength == 0) {
                for (int k = kTail - 1; k > 0; --k) p.tail[static_cast<std::size_t>(k)] = p.tail[static_cast<std::size_t>(k - 1)];
                p.tail[0] = p.at;
                p.tailLength = std::min(p.tailLength + 1, kTail);
            }
            p.at = next;
        }
    };
    if (specks.empty()) {
        specks.resize(kSpecks);
        for (Speck& p : specks) start(p);
        for (int k = 0; k < 70; ++k) step(kTailStep);  // already flowing when first seen
    }
    step(ctx.motionDt);
    for (const Speck& p : specks) {
        const float fade = std::min({1.0f, p.age / 0.4f, (p.life - p.age) / 0.5f});
        if (p.tailLength < 2 || fade <= 0.0f) continue;
        const float t = colours(glm::length(slice.at(p.at.x, p.at.y)));
        ImVec2 before = toScreen(slice.place(p.at.x, p.at.y));
        for (int k = 0; k < p.tailLength; ++k) {
            const glm::vec2& q = p.tail[static_cast<std::size_t>(k)];
            const ImVec2 to = toScreen(slice.place(q.x, q.y));
            const float along = 1.0f - static_cast<float>(k) / static_cast<float>(kTail);
            dl->AddLine(before, to, speedColour(t, 0.95f * fade * along), (0.7f + 1.1f * along) * s);
            before = to;
        }
    }
}

// Whether these air lines belong to this view.
bool flowIsFor(const AppContext& ctx, TunnelView view) {
    return ctx.flowKey.find("|view" + std::to_string(static_cast<int>(view)) + "|") != std::string::npos;
}

// The balance point, drawn the way engineers do: a circle with black and white quarters.
void balanceMark(ImDrawList* dl, ImVec2 at, float r) {
    const ImU32 black = IM_COL32(20, 24, 32, 255), white = IM_COL32(255, 255, 255, 255);
    dl->AddCircleFilled(at, r, white);
    for (const float from : {0.0f, IM_PI}) {
        dl->PathLineTo(at);
        dl->PathArcTo(at, r, from, from + 0.5f * IM_PI);
        dl->PathFillConvex(black);
    }
    dl->AddCircle(at, r, black, 0, 1.5f);
}

void neutralMark(ImDrawList* dl, ImVec2 at, float r, ImU32 colour, bool hollow = false) {
    if (hollow) dl->AddCircle(at, r - 1.0f, IM_COL32(255, 255, 255, 255), 0, 6.0f);
    else dl->AddCircleFilled(at, r, IM_COL32(255, 255, 255, 255));
    dl->AddCircle(at, r - 1.0f, colour, 0, 3.0f);
}

void loadMark(ImDrawList* dl, ImVec2 at, float r, ImU32 colour) {
    dl->AddRectFilled(ImVec2(at.x - r, at.y - r), ImVec2(at.x + r, at.y + r), colour);
    dl->AddRect(ImVec2(at.x - r, at.y - r), ImVec2(at.x + r, at.y + r), IM_COL32(255, 255, 255, 255));
}

// The marks of the Balance panel. toPixels tells where a point of the design is on screen.
void balanceMarks(const AppContext& ctx, ImDrawList* dl, const MassBalance& mass, const Stability& st, const std::function<ImVec2(const glm::dvec3&)>& toPixels) {
    const float r = 6.0f * ctx.dpiScale;
    loadMark(dl, toPixels(mass.loadAt), 0.7f * r, ImGui::GetColorU32(plotColorPrimary(ctx)));
    const ImVec2 centre = toPixels(mass.centre);
    if (st.ok) {
        const ImVec2 neutral = toPixels(glm::dvec3(st.neutralX, mass.centre.y, mass.centre.z));
        const bool close = std::hypot(neutral.x - centre.x, neutral.y - centre.y) < 1.2f * r;
        neutralMark(dl, neutral, close ? 1.7f * r : r, ImGui::GetColorU32(plotColorSecondary(ctx)), close);  // around the balance point when it is that close
    }
    balanceMark(dl, centre, r);
}

Stability stabilityNow(const AppContext& ctx) {
    const auto& parts = ctx.project.parts;
    if (std::none_of(parts.begin(), parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; })) return {};
    return stability(ctx.project, ctx.polar, ctx.project.conditions.airspeed, ctx.results.air.density);
}

// The same marks on the plane in the wind tunnel, while the Balance panel is in front.
void tunnelBalanceMarks(const AppContext& ctx, ImDrawList* dl, const std::function<ImVec2(const glm::dvec3&)>& toPixels) {
    if (!ctx.balanceShown || ctx.project.kind != DesignKind::Airframe || ctx.project.mass <= 0.0) return;
    if (const MassBalance mass = massBalance(ctx.project); mass.ok) balanceMarks(ctx, dl, mass, stabilityNow(ctx), toPixels);
}

// The Airframe tunnel in 3D: the plane with its pressure colours in a sheet of air lines. Turn,
// move and zoom it with the mouse. centre and radius tell where the design is and how big.
void drawAirframe3d(AppContext& ctx, const glm::dvec3& pivot, double alphaDeg, double speed, ImVec2 size, const glm::dvec3& centre, double radius,
                    const PressureMap* pressure) {
    const float s = ctx.dpiScale;
    const ImGuiIO& io = ImGui::GetIO();
    ModelPicture& picture = *ctx.tunnelPicture;
    OrbitCamera& cam = ctx.tunnelCamera;

    // Show the whole design the first time, when F is pressed, and when it changes a lot.
    static double framedRadius = 0.0;
    const glm::vec3 middle(centre);
    const float reach = static_cast<float>(radius);
    cam.setSubject(middle, reach);
    if (framedRadius <= 0.0 || radius > 1.5 * framedRadius || radius < framedRadius / 1.5 || cam.lostSubject()) {
        cam.fit(middle, 0.8f * reach);  // (the picture is wide, so there is room)
        framedRadius = radius;
    } else if (ctx.fitTunnelCamera) {
        cam.fit(middle, 0.8f * reach, true);
        framedRadius = radius;
    }
    ctx.fitTunnelCamera = false;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    ImGui::InvisibleButton("##tunnel3d", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);  // the wheel zooms here and doesn't scroll the panel
    if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) cam.orbit(io.MouseDelta.x / s, io.MouseDelta.y / s);
        else cam.pan(io.MouseDelta.x, io.MouseDelta.y, size.y);
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) cam.zoom(io.MouseWheel);
    cam.update(std::min(io.DeltaTime, 0.05f));

    // Send the lines to the graphics card when they change. The dots on them move faster in a
    // faster wind.
    const float spacing = 0.40f * reach;
    static std::string sentKey;
    static float sentSpacing = 0.0f;
    static LineMap colours;
    const bool haveLines = flowIsFor(ctx, TunnelView::Sheet3d);
    if (haveLines && (sentKey != ctx.flowKey || sentSpacing != spacing)) {
        sentKey = ctx.flowKey;
        sentSpacing = spacing;
        std::vector<ModelPicture::AirPiece> pieces;
        colours = lineMapFor(ctx.flow.lines);
        double last = 1e-9;
        for (const FlowLine& line : ctx.flow.lines) last = std::max(last, line.time.empty() ? 0.0 : line.time.back());
        for (const FlowLine& line : ctx.flow.lines) {
            // The lines fade in and out at their ends.
            const auto show = [&](double time) {
                const double in = std::clamp(time / (0.14 * last), 0.0, 1.0), out = std::clamp((line.time.back() - time) / (0.30 * last), 0.0, 1.0);
                return static_cast<float>(in * in * (3.0 - 2.0 * in) * out * out * (3.0 - 2.0 * out));
            };
            // The dots start at a different place on each line, so they don't form rows. The two
            // halves of a split line start together.
            const double offset = spacing * std::fmod(0.6180339887 * static_cast<double>(line.rake), 1.0);
            for (std::size_t k = 1; k < line.points.size() && k < line.time.size() && k < line.speed.size(); ++k) {
                pieces.push_back({glm::vec4(glm::vec3(line.points[k - 1]), static_cast<float>(line.time[k - 1] + offset)),
                                  glm::vec4(glm::vec3(line.points[k]), static_cast<float>(line.time[k] + offset)),
                                  glm::vec2(colours(line.speed[k - 1]), colours(line.speed[k])), glm::vec2(show(line.time[k - 1]), show(line.time[k]))});
            }
        }
        picture.setAirLines(pieces);
    }
    static float phase = 0.0f;  // as a share of the spacing
    phase = std::fmod(phase + ctx.motionDt * dotPace(ctx, speed) / 140.0f, 1.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(origin, end, true);
    dl->AddRectFilledMultiColor(origin, end, IM_COL32(74, 78, 86, 255), IM_COL32(74, 78, 86, 255), IM_COL32(33, 36, 42, 255),
                                IM_COL32(33, 36, 42, 255));
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(pivot));
    model = glm::rotate(model, glm::radians(static_cast<float>(alphaDeg)), glm::vec3(0, 1, 0));
    model = glm::translate(model, -glm::vec3(pivot));
    const glm::mat4 toEye = cam.view() * model;  // lit from beside the viewer
    const glm::mat4 toCard = cam.projection(size.x / size.y) * toEye;
    const ImVec2 fb = io.DisplayFramebufferScale;
    ModelPicture::AirDots air;
    air.lineWidth = 1.2f * s * fb.x;
    air.dotSize = 2.8f * s * fb.x;
    air.spacing = spacing;
    air.phase = phase * spacing;
    air.distance = cam.distance;
    picture.render(static_cast<int>(size.x * fb.x), static_cast<int>(size.y * fb.y), toCard, toEye,
                   glm::normalize(glm::vec3(-0.35f, 0.55f, 0.76f)), glm::vec3(0.0f, 0.0f, 1.0f),
                   ctx.wing.stressShown() ? ModelPicture::Look::Stress : pressure ? ModelPicture::Look::Pressure : ModelPicture::Look::Grey, pressure ? pressure->lowest : -1.0f,
                   ctx.project.tunnel.lines && haveLines ? &air : nullptr);
    if (picture.ready()) dl->AddImage(static_cast<ImTextureID>(picture.texture()), origin, end, ImVec2(0, 1), ImVec2(1, 0));
    tunnelBalanceMarks(ctx, dl, [&](const glm::dvec3& p) {
        const glm::vec4 q = toCard * glm::vec4(glm::vec3(p), 1.0f);
        if (q.w <= 1e-6f) return ImVec2(-1e4f, -1e4f);  // behind you
        return ImVec2(origin.x + size.x * (0.5f + 0.5f * q.x / q.w), origin.y + size.y * (0.5f - 0.5f * q.y / q.w));
    });
    if (ctx.wing.stressShown()) {
        stressScale(ctx, dl, ImVec2(end.x - 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y));
    } else if (pressure) {
        pressureScale(dl, ImVec2(end.x - 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y), *pressure,
                      std::max(0.5 * ctx.results.air.density * speed * speed, 1e-6), s);
    }
    if (ctx.project.tunnel.lines && haveLines && !ctx.flow.lines.empty()) {
        lineScale(dl, ImVec2(origin.x + 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y), colours, speed, ctx.settings.units, s);
    }
    const ImVec2 capPos(origin.x + 8.0f * s, end.y - ImGui::GetTextLineHeight() - 6.0f * s);
    dl->AddRectFilled(ImVec2(origin.x, capPos.y - 4.0f * s), end, IM_COL32(20, 23, 30, 235));
    dl->AddText(capPos, IM_COL32(200, 205, 215, 230), "Left drag: turn     Right drag: move     Wheel: zoom     F: fit");
    dl->PopClipRect();
    pictureHelp(ctx, end, capPos.y,
                "Plane: red is high pressure, green is normal, blue is suction.\nLines: orange is faster than the wind, blue is slower.");
}

void drawAirframePicture(AppContext& ctx, const aero::AeroResult& now, double alphaDeg, double speed, ImVec2 size) {
    if (size.x < 8.0f || size.y < 8.0f) return;
    const float s = ctx.dpiScale;
    const Project& project = ctx.project;
    const bool in3d = ctx.tunnel3d;
    const TunnelView view = in3d ? TunnelView::Sheet3d : static_cast<TunnelView>(std::clamp(ctx.tunnelView, 0, kTunnelViewCount - 1));
    const bool sideView = view == TunnelView::LeftSide || view == TunnelView::RightSide;
    const bool swirl = view == TunnelView::Nose || view == TunnelView::Back;

    // The air lines, worked out in the background when something changes.
    if (ctx.flowJob.valid() && ctx.flowJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        TunnelFlow made = ctx.flowJob.get();
        if (!ctx.flowStop) {
            ctx.flow = std::move(made);
            ctx.flowKey = ctx.flowJobKey;
        }
    }
    if (ctx.flowJob.valid() && ctx.tunnelBusy && ctx.flowJobKey.ends_with("|0")) ctx.flowStop = true;  // fine lines that are already out of date
    if (project.tunnel.lines && !ctx.flowJob.valid()) {
        std::string key = ctx.aeroModel.shapeKey();
        char buf[96];
        for (const Part& p : project.parts) {
            std::snprintf(buf, sizeof(buf), "|%.4g,%.4g,%.4g,%d", p.position.x, p.position.y, p.position.z, p.mirror ? 1 : 0);
            key += buf;
        }
        const bool quick = ctx.tunnelBusy;
        std::snprintf(buf, sizeof(buf), "|a%.1f|v%.3g|view%d|%d", alphaDeg, project.conditions.airspeed, static_cast<int>(view), quick ? 1 : 0);
        key += buf;
        if (key != ctx.flowKey) {
            ctx.flowJobKey = key;
            const bool first = ctx.flowKey.empty();
            ctx.flowStop = false;
            ctx.flowJob = std::async(std::launch::async, [p = project, v = liftingVortices(now), alphaDeg, view, quick, stop = &ctx.flowStop] {
                setUrgency(Urgency::Normal);
                TunnelFlow f;
                if (view == TunnelView::Nose || view == TunnelView::Back) f.swirl = swirlSlice(p, v, alphaDeg, quick);
                else f.lines = tunnelFlowLines(p, v, alphaDeg, view, quick, stop);
                return f;
            });
            if (first) {  // the first picture: wait for it (a split second)
                ctx.flow = ctx.flowJob.get();
                ctx.flowKey = ctx.flowJobKey;
            }
        }
    }

    // The design seen from this side, and how much room it takes.
    const Mesh& mesh = ctx.results.wingMesh;
    ViewMap map;
    map.view = view;
    map.ca = std::cos(glm::radians(alphaDeg));
    map.sa = std::sin(glm::radians(alphaDeg));
    const Part& wing = project.main();
    map.pivot = project.hasLiftingPart() ? wing.position + glm::dvec3(0.25 * wing.wing.rootChord, 0.0, 0.0) : glm::dvec3(0.0);
    static glm::dvec3 boxLo(0.0), boxHi(1.0);
    static std::string boxKey;
    char key3[96];
    std::snprintf(key3, sizeof(key3), "%d|%.2f|%d", ctx.meshRevision, alphaDeg, static_cast<int>(view));
    if (boxKey != key3) {
        boxKey = key3;
        boxLo = glm::dvec3(1e30);
        boxHi = glm::dvec3(-1e30);
        for (const glm::vec3& p : mesh.positions) {
            const glm::dvec3 q = map(glm::dvec3(p));
            boxLo = glm::min(boxLo, q);
            boxHi = glm::max(boxHi, q);
        }
        if (mesh.positions.empty()) {
            boxLo = glm::dvec3(-1.0);
            boxHi = glm::dvec3(1.0);
        }
    }

    // The pressure on the plane's skin, worked out in the background, for its colours.
    static std::future<std::vector<float>> cpJob;
    static std::vector<float> skinCp;  // per point of the mesh
    static std::vector<float> shownCp;  // what is on screen: it glides to skinCp when that changes
    static float shownLowest = -1.0f;
    static bool cpGliding = false;
    static std::string cpKey, cpJobKey;
    static float lowestSkinCp = -1.0f;
    static int pictureMesh = -1;  // the shape the graphics card has now
    ModelPicture& picture = *ctx.tunnelPicture;
    const bool bent = ctx.wing.bendShown(), stressed = ctx.wing.stressShown();
    static int pictureWing = -1;
    const int wingNow = bent || stressed ? 4 * ctx.wing.revision + (bent ? 1 : 0) + (stressed ? 2 : 0) : -1;
    if (pictureMesh != ctx.meshRevision || pictureWing != wingNow) {
        pictureMesh = ctx.meshRevision;
        pictureWing = wingNow;
        picture.setMesh(bent ? ctx.wing.mesh : mesh);
        picture.setPressure(stressed ? ctx.wing.colours : shownCp);  // pressure: the last colours until the new ones are ready (if they fit)
    }
    const auto takePressure = [&] {
        skinCp = cpJob.get();
        cpKey = cpJobKey;
        std::vector<float> sorted = skinCp;
        if (!sorted.empty()) {
            const std::size_t at = static_cast<std::size_t>(0.01 * static_cast<double>(sorted.size() - 1));
            std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(at), sorted.end());
            lowestSkinCp = std::clamp(std::floor(sorted[at] * 10.0f) / 10.0f, -6.0f, -0.4f);
        }
        cpGliding = true;
    };
    if (cpJob.valid() && cpJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) takePressure();
    {
        char key[96];
        std::snprintf(key, sizeof(key), "%d|%d|%.1f|%zu|%.3g", ctx.meshRevision, ctx.aeroRevision, alphaDeg, mesh.indices.size(), project.conditions.airspeed);
        if (!cpJob.valid() && cpKey != key && now.ok) {
            cpJobKey = key;
            std::vector<std::shared_ptr<const aero::PanelAirfoil>> sections;
            for (const Part& part : project.parts) sections.push_back(part.bodyLike() ? nullptr : ctx.aeroModel.section(part.airfoil));
            const bool first = cpKey.empty();
            cpJob = std::async(std::launch::async, [p = project, r = now, sections, m = mesh, parts = ctx.results.partTriangles, alphaDeg] {
                setUrgency(Urgency::Normal);
                return smoothToVertices(m, surfacePressure(p, r, sections, m, parts, alphaDeg));
            });
            if (first) takePressure();  // the first picture: wait for it
        }
    }
    if (cpGliding) {
        float furthest = 0.0f;
        if (shownCp.size() != skinCp.size()) {
            shownCp = skinCp;
            shownLowest = lowestSkinCp;
        } else {
            const float share = static_cast<float>(1.0 - std::exp(-static_cast<double>(ctx.motionDt) / 0.05));
            for (std::size_t i = 0; i < skinCp.size(); ++i) {
                const float d = skinCp[i] - shownCp[i];
                shownCp[i] += share * d;
                furthest = std::max(furthest, std::abs(d));
            }
            glide(ctx, shownLowest, lowestSkinCp, 0.05);
            furthest = std::max(furthest, std::abs(lowestSkinCp - shownLowest));
        }
        if (furthest < 0.004f) {
            shownCp = skinCp;
            shownLowest = lowestSkinCp;
            cpGliding = false;
        }
        if (!stressed) picture.setPressure(shownCp);
    }
    const PressureMap pmap{shownLowest};

    if (in3d) {
        drawAirframe3d(ctx, map.pivot, alphaDeg, speed, size, 0.5 * (boxLo + boxHi), 0.5 * glm::length(boxHi - boxLo),
                       skinCp.size() == mesh.positions.size() ? &pmap : nullptr);
        return;
    }

    // Fit the design in the picture with room around it for the air.
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    const float captionH = ImGui::GetTextLineHeight() + 10.0f * s;
    const glm::dvec3 mid = 0.5 * (boxLo + boxHi);
    const glm::dvec3 extent = glm::max(boxHi - boxLo, glm::dvec3(1e-6));
    const float scaleRoom = swirl ? 118.0f * s : 0.0f;  // keeps the colour scale off the wing tip and its swirl
    const double scale = std::min((size.x - scaleRoom - 24.0f * s) / (extent.x * (sideView || view == TunnelView::Top || view == TunnelView::Bottom ? 1.45 : 1.2)),
                                  (size.y - captionH - 24.0f * s) / (extent.y * 1.35));
    const ImVec2 centre(origin.x + 0.5f * (size.x - scaleRoom), origin.y + 0.5f * (size.y - captionH));
    const auto toScreen = [&](const glm::dvec2& q) {
        return ImVec2(centre.x + static_cast<float>((q.x - mid.x) * scale), centre.y - static_cast<float>((q.y - mid.y) * scale));
    };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(origin, end, true);
    // A grey background, lighter at the top.
    dl->AddRectFilledMultiColor(origin, end, IM_COL32(74, 78, 86, 255), IM_COL32(74, 78, 86, 255), IM_COL32(33, 36, 42, 255),
                                IM_COL32(33, 36, 42, 255));
    // The dots move in slow motion, and faster in a faster wind, so you can see a speed test speed
    // up.
    static double phasePx = 0.0;
    const double spacingPx = 90.0 * s;
    phasePx = std::fmod(phasePx + ctx.motionDt * dotPace(ctx, speed) * s, spacingPx);
    const double spacing = spacingPx / scale, phase = phasePx / scale;  // how far the wind goes in that time [m]
    // The colour scale goes from the slowest to the fastest air on these lines.
    static SpeedMap smap;
    static LineMap colours;
    static std::string smapKey = "-";
    if (smapKey != ctx.flowKey) {
        smapKey = ctx.flowKey;
        if (swirl) smap = SpeedMap{0.0f, std::max(ctx.flow.swirl.fastest, 0.005f), true};
        else colours = lineMapFor(ctx.flow.lines);
    }
    const auto drawLines = [&] {
        if (!project.tunnel.lines || !flowIsFor(ctx, view)) return;  // (not the ones from the last view)
        if (swirl) {
            drawSwirl(ctx, dl, ctx.flow.swirl, smap, speed, scale, s, [&](const glm::dvec3& p) { return toScreen(glm::dvec2(map(p))); });
            return;
        }
        const float thick = 1.3f * s;
        std::vector<ImVec2> pts;
        std::vector<ImU32> tints;
        for (std::size_t li = 0; li < ctx.flow.lines.size(); ++li) {
            const FlowLine& line = ctx.flow.lines[li];
            const bool dots = line.time.size() == line.points.size();
            // The dots start at a different place on each line, so they don't form rows.
            const double offset = phase + spacing * std::fmod(0.6180339887 * static_cast<double>(li), 1.0);
            pts.clear();
            tints.clear();
            for (std::size_t k = 0; k < line.points.size(); ++k) {
                pts.push_back(toScreen(glm::dvec2(map(line.points[k]))));
                tints.push_back(lineColour(colours(k < line.speed.size() ? line.speed[k] : 1.0f), 0.85f));
            }
            drawRibbon(dl, pts, tints, thick);
            for (std::size_t k = 1; dots && k < pts.size(); ++k) {
                const ImVec2 a = pts[k - 1], b = pts[k];
                const float speedHere = k < line.speed.size() ? 0.5f * (line.speed[k - 1] + line.speed[k]) : 1.0f;
                const double t0 = line.time[k - 1], t1 = line.time[k];
                for (double t = offset + std::ceil((t0 - offset) / spacing) * spacing; t < t1; t += spacing) {
                    const float f = static_cast<float>((t - t0) / std::max(t1 - t0, 1e-12));
                    dl->AddCircleFilled(ImVec2(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f), 1.35f * s,
                                        lineColour(colours(speedHere), 1.0f, 0.60f), 10);
                }
            }
        }
    };
    const auto drawPlane = [&] {
        // The graphics card draws the plane straight into the picture.
        const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
        glm::dmat4 toPicture(1.0);
        const glm::dvec3 zero = map(glm::dvec3(0.0));
        for (int c = 0; c < 3; ++c) {
            glm::dvec3 unit(0.0);
            unit[c] = 1.0;
            toPicture[c] = glm::dvec4(map(unit) - zero, 0.0);
        }
        toPicture[3] = glm::dvec4(zero, 1.0);
        const double sx = 2.0 * scale / size.x, sy = 2.0 * scale / size.y, sz = -1.8 / extent.z;
        glm::dmat4 toCard(1.0);
        toCard[0][0] = sx;
        toCard[1][1] = sy;
        toCard[2][2] = sz;
        toCard[3] = glm::dvec4(2.0 * (centre.x - origin.x) / size.x - 1.0 - mid.x * sx, 1.0 - 2.0 * (centre.y - origin.y) / size.y - mid.y * sy, -mid.z * sz, 1.0);
        // The light comes from the upper left.
        const bool pressure = !swirl && skinCp.size() == mesh.positions.size();
        picture.render(static_cast<int>(size.x * fb.x), static_cast<int>(size.y * fb.y), glm::mat4(toCard * toPicture), glm::mat4(toPicture),
                       glm::normalize(glm::vec3(-0.35f, 0.55f, 0.76f)), glm::vec3(0.0f, 0.0f, 1.0f),
                       !swirl && stressed ? ModelPicture::Look::Stress : pressure ? ModelPicture::Look::Pressure : ModelPicture::Look::Grey, shownLowest);
        if (picture.ready()) dl->AddImage(static_cast<ImTextureID>(picture.texture()), origin, end, ImVec2(0, 1), ImVec2(1, 0));
    };
    // From the side and the nose, the plane is drawn over the air. From the other sides, the air
    // is between you and the plane, so it is drawn on top.
    if (sideView || view == TunnelView::Nose) {
        drawLines();
        drawPlane();
    } else {
        drawPlane();
        drawLines();
    }
    tunnelBalanceMarks(ctx, dl, [&](const glm::dvec3& p) { return toScreen(glm::dvec2(map(p))); });
    if (swirl) {
        if (project.tunnel.lines && !ctx.flow.swirl.empty()) {
            speedScale(dl, ImVec2(end.x - 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y), smap, std::max(speed, 0.1) * ctx.settings.units.perSpeed(),
                       (std::string("Swirl speed, ") + ctx.settings.units.speedName()).c_str(), s);
        }
    } else if (stressed) {
        stressScale(ctx, dl, ImVec2(end.x - 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y));
    } else if (!skinCp.empty()) {
        pressureScale(dl, ImVec2(end.x - 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y), pmap,
                      std::max(0.5 * ctx.results.air.density * speed * speed, 1e-6), s);
    }
    if (!swirl && project.tunnel.lines && flowIsFor(ctx, view) && !ctx.flow.lines.empty()) {
        lineScale(dl, ImVec2(origin.x + 8.0f * s, origin.y + 8.0f * s), std::min(140.0f * s, 0.40f * size.y), colours, speed, ctx.settings.units, s);
    }
    const char* kCaptions[kTunnelViewCount] = {
        "Air flows left to right", "Air flows right to left", "Air flows left to right", "Air flows left to right",
        "Air flows towards you", "Air flows away from you"};
    const ImVec2 capPos(origin.x + 8.0f * s, end.y - ImGui::GetTextLineHeight() - 6.0f * s);
    dl->AddRectFilled(ImVec2(origin.x, capPos.y - 4.0f * s), end, IM_COL32(20, 23, 30, 235));
    dl->AddText(capPos, IM_COL32(200, 205, 215, 230), kCaptions[static_cast<int>(view)]);
    dl->PopClipRect();
    static const char* kHelp[kTunnelViewCount] = {
        "Plane: red is high pressure, green is normal, blue is suction.\nLines: orange is faster than the wind, blue is slower.",
        nullptr,
        "Plane: red is high pressure, green is normal, blue is suction.\nLines: orange is faster than the wind, blue is slower.",
        "Plane: red is high pressure, green is normal, blue is suction.\nLines: orange is faster than the wind, blue is slower.",
        "The swirls behind the wing tips. Red spins fastest.",
        nullptr};
    const char* help = kHelp[static_cast<int>(view)] ? kHelp[static_cast<int>(view)]
                                                     : kHelp[view == TunnelView::RightSide ? 0 : 4];
    pictureHelp(ctx, end, capPos.y, help);
}

// Live air, seen from the side with air lines.
void drawLiveAir(AppContext& ctx) {
    const float s = ctx.dpiScale;
    TunnelSettings& ts = ctx.project.tunnel;
    TunnelSession* t = ctx.tunnel.get();
    const bool wingCase = ts.testCase == 2;
    if (!wingCase && !t) ts.testCase = 2;  // the cylinder tests can only be started from the command line
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    static const char* kDetail[] = {"Normal detail", "Fine detail"};
    ImGui::SetNextItemWidth(130.0f * s);
    int grid = ts.cellsPerDiameter == 40 ? 1 : 0;
    if (ImGui::Combo("##tunnelGrid", &grid, kDetail, 2)) {
        ts.cellsPerDiameter = grid == 1 ? 40 : 20;
        ctx.markEdited();
        if (t) ctx.tunnelRestart = true;
    }
    tooltip("Fine is sharper, but about 3x slower.");
    ImGui::SameLine();
    if (!t) {
        if (ImGui::Button("Start")) {
            ts.testCase = 2;
            ctx.tunnelRestart = true;
        }
        tooltip("Start (Space).");
    } else {
        if (ImGui::Button(t->running ? "Pause" : "Run", ImVec2(60.0f * s, 0))) t->running = !t->running;
        tooltip("Run or pause (Space).");
        ImGui::SameLine();
        if (ImGui::Button("Reset")) ctx.tunnelRestart = true;
        tooltip("Start again from still air (R).");
    }
    if (t && t->isShape()) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(170.0f * s);
        float pct = static_cast<float>(ts.slicePosition * 100.0);
        if (ImGui::SliderFloat("##slicePos", &pct, 0.0f, 100.0f, "Cut at %.0f%% of span")) {
            ts.slicePosition = pct / 100.0;
            ctx.markEdited();
        }
        valueAtCursor("Cut at %.0f%% of span", pct);
        tooltip("0% is the root, 100% is the tip.");
    }

    if (!t) {
        ImGui::Spacing();
        if (!ctx.tunnelError.empty()) ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", ctx.tunnelError.c_str());
        ImGui::TextDisabled("Not running.");
        return;
    }

    const auto& d = t->domain();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    // Make the picture as big as fits, without stretching it.
    const TunnelSession::Crop crop = t->pictureCrop();
    const float aspect = (crop.v1 - crop.v0) / std::max(crop.x1 - crop.x0, 1.0f);
    float w = avail.x;
    float h = w * aspect;
    const float maxH = std::max(60.0f * s, avail.y - ImGui::GetTextLineHeightWithSpacing() * 7.5f);
    if (h > maxH) {
        h = maxH;
        w = h / aspect;
    }
    const float tw = static_cast<float>(t->textureWidth()), th = static_cast<float>(t->textureHeight());
    ImGui::Image(static_cast<ImTextureID>(t->picture()), ImVec2(w, h), ImVec2(crop.x0 / tw, crop.v1 / th), ImVec2(crop.x1 / tw, crop.v0 / th));
    tooltip("Colour: how fast the air moves. Dark is slow, pale yellow is fastest.");
    {
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(lo, hi, true);
        const auto toScreen = [&](float x, float v) {
            return ImVec2(lo.x + (x + 0.5f - crop.x0) / (crop.x1 - crop.x0) * (hi.x - lo.x),
                          hi.y - (v + 0.5f - crop.v0) / (crop.v1 - crop.v0) * (hi.y - lo.y));
        };
        const float fade = static_cast<float>(std::clamp((t->startProgress() - TunnelSession::kLinesFrom) /
                                                             (TunnelSession::kLinesFull - TunnelSession::kLinesFrom), 0.0, 1.0));
        const std::size_t stride = crop.x1 - crop.x0 > 250.0f ? 4 : 2;
        for (const auto& line : t->flowLines()) {
            for (std::size_t n = stride; n < line.size(); n += stride) {
                const auto& a = line[n - stride];
                const auto& b = line[n];
                dl->AddLine(toScreen(a.x, a.y), toScreen(b.x, b.y), IM_COL32(235, 240, 250, static_cast<int>(120.0f * fade)), 1.0f * s);
            }
        }
        std::vector<ImVec2> pts;
        for (const auto& loop : t->outline()) {
            pts.clear();
            for (const auto& q : loop) pts.push_back(toScreen(q.x, q.y));
            dl->AddConcavePolyFilled(pts.data(), static_cast<int>(pts.size()), IM_COL32(158, 163, 171, 255));
            dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(215, 219, 225, 255), ImDrawFlags_Closed, 1.5f * s);
        }
        dl->PopClipRect();
    }

    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
    if (t->isShape()) {
        const auto& run = t->shape();
        if (t->blewUp()) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f),
                               "The simulation became unstable and stopped. Try less pitch.");
        }
        ImGui::TextDisabled("Tunnel %.2f x %.2f x %.2f m, %d x %d x %d cells of %.1f mm.", d.nx() * run.dx,
                            d.ny() * run.dx, d.nz() * run.dx, d.nx(), d.ny(), d.nz(), run.dx * 1000.0);
        const bool settled = t->chordsTravelled() >= 10.0;
        if (ImGui::BeginTable("##liveNumbers", 4, tf)) {
            ImGui::TableSetupColumn("Particle tunnel", ImGuiTableColumnFlags_WidthStretch, 1.6f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Unit", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableHeadersRow();
            resultsRow(ctx, "Simulated time", format("%.3f", t->simulatedTime()), "s",
                       settled ? "settled: the numbers hold steady" : "settling...",
                       "The numbers hold steady once it has settled.");
            static const char* kThickAir =
                "Live air is thicker than real air, so it has less lift and more drag.";
            resultsRow(ctx, "Lift", format("%.2f", t->liftN()), "N", "in thick air", kThickAir);
            resultsRow(ctx, "Drag", format("%.3f", t->dragN()), "N", "in thick air", kThickAir);
            resultsRow(ctx, "Real speed, for comparison", format("%.2f", ctx.aero.lift), "N", format("drag %.3f N", ctx.aero.drag).c_str(),
                       "From Real speed.");
            ImGui::EndTable();
        }
        if (ctx.tunnelStale) ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "The design changed since this run started. Press Reset to test the new one.");
    } else {
        const bool shedding = t->cylinder().setup.which == lbm::CylinderCase::Dfg2D2;
        ImGui::TextDisabled("Cylinder check (Schäfer & Turek 1996): 2.2 m channel, %d x %d cells.", d.nx(), d.ny());
        if (ImGui::BeginTable("##cylNumbers", 4, tf)) {
            ImGui::TableSetupColumn("Quantity", ImGuiTableColumnFlags_WidthStretch, 1.6f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Unit", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            ImGui::TableSetupColumn("Paper", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableHeadersRow();
            resultsRow(ctx, "Simulated time", format("%.2f", t->simulatedTime()), "s", "");
            if (!shedding) {
                resultsRow(ctx, "Drag coefficient Cd", format("%.4f", t->cd()), "-", "5.57 - 5.59");
                resultsRow(ctx, "Lift coefficient Cl", format("%.4f", t->cl()), "-", "0.0104 - 0.0110");
            } else {
                const bool ok = t->settled();
                resultsRow(ctx, "Peak drag Cd max", ok ? format("%.4f", t->cdMax()) : "-", "-", "3.22 - 3.24");
                resultsRow(ctx, "Peak lift Cl max", ok ? format("%.4f", t->clMax()) : "-", "-", "0.99 - 1.01");
                resultsRow(ctx, "Shedding rate St", ok ? format("%.4f", t->strouhal()) : "-", "-", "0.295 - 0.305");
            }
            ImGui::EndTable();
        }
    }
}

}  // namespace

namespace {

// One of the big numbers under the picture, with its name above it.
struct Tile {
    const char* name;
    std::string value;
    std::string unit;
    std::string help;
};

void drawTiles(AppContext& ctx, const std::vector<Tile>& tiles) {
    const float s = ctx.dpiScale, padX = 9.0f * s, padY = 5.0f * s, gap = 4.0f * s;
    const float width = ImGui::GetContentRegionAvail().x, each = width / static_cast<float>(tiles.size());
    ImFont* font = ctx.fonts.ui;
    // All of them have the same size, small enough for the longest.
    const float unitSize = ImGui::GetFontSize();
    float size = 1.75f * unitSize;
    for (const Tile& t : tiles) {
        const float unitW = t.unit.empty() ? 0.0f : ImGui::CalcTextSize(t.unit.c_str()).x + gap;
        const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, t.value.c_str()).x;
        const float room = each - 2.0f * padX - unitW;
        if (w > room) size = std::max(unitSize, size * room / w);
    }
    const float lineH = ImGui::GetTextLineHeight(), height = 2.0f * padY + lineH + 1.75f * unitSize;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + width, at.y + height), ImGui::GetColorU32(ImGuiCol_FrameBg));
    dl->AddRect(at, ImVec2(at.x + width, at.y + height), ImGui::GetColorU32(ImGuiCol_Border));
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const Tile& t = tiles[i];
        const float x = at.x + each * static_cast<float>(i);
        if (i > 0) dl->AddLine(ImVec2(x, at.y), ImVec2(x, at.y + height), ImGui::GetColorU32(ImGuiCol_Border));
        dl->AddText(ImVec2(x + padX, at.y + padY), ImGui::GetColorU32(ImGuiCol_TextDisabled), t.name);
        const float base = at.y + height - padY;
        dl->AddText(font, size, ImVec2(x + padX, base - size), ImGui::GetColorU32(ImGuiCol_Text), t.value.c_str());
        const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, t.value.c_str()).x;
        dl->AddText(ImVec2(x + padX + w + gap, base - unitSize - 0.12f * (size - unitSize)), ImGui::GetColorU32(ImGuiCol_TextDisabled), t.unit.c_str());
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        ImGui::PushID(static_cast<int>(i));
        ImGui::InvisibleButton("##tile", ImVec2(each, height));
        ImGui::PopID();
        tooltip(t.help.c_str());
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

}  // namespace

void drawTunnelPanel(AppContext& ctx) {
    if (!beginPanel(kTunnelWindow, &ctx.showTunnel)) {
        ImGui::End();
        return;
    }
    ctx.tunnelShown = true;
    const float s = ctx.dpiScale;
    TunnelSettings& ts = ctx.project.tunnel;
    Project& project = ctx.project;
    TunnelTest& test = ctx.tunnelTest;

    // Airfoil section: a slice of the wing, or live air. Airframe section: the whole plane.
    const bool airframe = project.kind == DesignKind::Airframe;
    if (airframe) ctx.tunnelLive = false;
    {
        // Something has just changed: draw rougher pictures often, and a fine one once it is quiet.
        const TestConditions& c = project.conditions;
        const std::string state = ctx.aeroModel.shapeKey() + format("|%.9g", c.airspeed) + format("|%.9g", c.angleOfAttack) + format("|%.9g", c.altitude);
        static std::string before;
        static double changedAt = -1.0;
        if (!before.empty() && state != before) changedAt = ImGui::GetTime();
        before = state;
        ctx.tunnelBusy = test.running() || ctx.aeroWanted || ctx.aeroJob.valid() || (changedAt >= 0.0 && ImGui::GetTime() - changedAt < 0.2);
    }
    // The wind: speed, pitch and height.
    const ImVec2 controlsStart = markStart();
    TestConditions& cond = project.conditions;
    const bool testing = test.running();
    // During a test, the slider for what is being tested moves along.
    double shownSpeed = cond.airspeed, shownPitch = cond.angleOfAttack, shownAltitude = cond.altitude;
    if (testing && !test.samples().empty()) {
        const auto& at = test.samples().back();
        (test.what() == SweepWhat::Airspeed ? shownSpeed : test.what() == SweepWhat::Altitude ? shownAltitude : shownPitch) = at.swept(test.what());
    }
    ImGui::BeginDisabled(testing);
    // Each one has a name, a slider and a box to type in. The mouse wheel works on both.
    bool firstOne = true;  // on a row of their own
    const auto condition = [&](const char* name, double& value, double shown, double lo, double hi, const char* fmt, double minV, double maxV,
                               double wheelStep, float boxW, const char* help, double per = 1.0, const std::function<void()>& unitPicker = nullptr) {
        const float gap = 5.0f * s, sliderW = 74.0f * s, unitW = unitPicker ? 46.0f * s : 0.0f;
        const float nameW = ImGui::CalcTextSize(name).x;
        if (!firstOne) {
            ImGui::SameLine(0.0f, 14.0f * s);
            if (ImGui::GetContentRegionAvail().x < nameW + sliderW + boxW * s + unitW + 2.0f * gap) ImGui::NewLine();
        }
        firstOne = false;
        const auto change = [&](double v) {  // changes v from the shown unit to metres
            v = std::clamp(v / per, minV, maxV);
            if (v == value) return;
            value = v;
            ctx.markEdited();
        };
        const auto wheel = [&] {
            // Only after the mouse has rested on it, so scrolling past doesn't change anything.
            if (testing || !ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary | ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_NoSharedDelay)) return;
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            static float turned = 0.0f;  // a touchpad sends many small steps
            turned += ImGui::GetIO().MouseWheel;
            const float steps = std::trunc(turned);
            if (steps == 0.0f) return;
            turned -= steps;
            if (ImGui::IsItemActive()) ImGui::ClearActiveID();  // done typing
            change((std::round(value * per / wheelStep) + static_cast<double>(steps)) * wheelStep);
        };
        ImGui::PushID(name);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        tooltip(help);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(sliderW);
        float v = static_cast<float>(shown * per);
        if (ImGui::SliderFloat("##slide", &v, static_cast<float>(lo * per), static_cast<float>(hi * per), "", ImGuiSliderFlags_NoInput)) {
            char rounded[48];
            std::snprintf(rounded, sizeof(rounded), "%.*f", wheelStep >= 10.0 ? 0 : 1, static_cast<double>(v));
            change(std::strtod(rounded, nullptr));
        }
        valueAtCursor(fmt, v);
        tooltip(help);
        wheel();
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(boxW * s);
        char text[48];
        std::snprintf(text, sizeof(text), fmt, shown * per);
        ImGui::InputText("##type", text, sizeof(text), ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemDeactivatedAfterEdit() && !ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            double typed = 0.0;
            if (readNumber(text, typed)) change(typed);
        }
        tooltip("Click to type a value.");
        wheel();
        if (unitPicker) {
            ImGui::SameLine(0.0f, 2.0f * s);
            unitPicker();
        }
        ImGui::PopID();
    };
    const DisplayUnits& units = ctx.settings.units;
    const auto speedPicker = [&] { speedUnitButton(ctx); };
    const auto heightPicker = [&] { heightUnitButton(ctx); };
    condition("Airspeed", cond.airspeed, shownSpeed, 1.0, airframe ? 280.0 : 120.0, "%.1f", 0.5, 300.0, 1.0, 50.0f,
              "How fast the air flows past.", units.perSpeed(), speedPicker);
    condition("Pitch", cond.angleOfAttack, shownPitch, -10.0, 25.0, "%.1f°", -20.0, 25.0, 0.5, 50.0f,
              "The angle of attack.");
    condition("Altitude", cond.altitude, shownAltitude, 0.0, 15000.0, "%.0f", -500.0, 20000.0, units.height == HeightUnit::Feet ? 500.0 : 100.0, 50.0f,
              "Height above sea level. Higher air is thinner.", units.perHeight(), heightPicker);
    ImGui::EndDisabled();
    markEnd(ctx, "tunnel.controls", controlsStart);

    if (!airframe) {
        static const char* kModes[] = {"Real speed", "Live air"};
        static const char* kModeHelp[] = {
            "Lift and drag at the real speed.",
            "Shows the air moving and the wake forming.\nIts numbers are lower than the real ones."};
        int mode = ctx.tunnelLive ? 1 : 0;
        if (switchButtons(ctx, "mode", mode, kModes, kModeHelp, 2, 92.0f)) ctx.tunnelLive = mode == 1;
        if (ctx.tunnelLive) {
            drawLiveAir(ctx);
            ImGui::End();
            return;
        }
    }

    if (project.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped(airframe ? "Add a body or a wing to test it here."
                                    : "Add a wing to test it here.");
        ImGui::End();
        return;
    }
    // Airfoil section: a slice of the selected wing (or the main one), a little way out from the
    // middle.
    int foilPart = -1;
    if (ctx.selectedPart >= 0 && ctx.selectedPart < static_cast<int>(project.parts.size()) &&
        project.parts[static_cast<std::size_t>(ctx.selectedPart)].lifts()) {
        foilPart = ctx.selectedPart;
    } else {
        for (int i = 0; i < static_cast<int>(project.parts.size()); ++i) {
            if (&project.parts[static_cast<std::size_t>(i)] == &project.main() && project.main().lifts()) foilPart = i;
        }
    }

    // The numbers and picture follow the test while it runs.
    const aero::AeroResult& now = testing ? test.currentResult() : ctx.aero;
    const double alphaNow = testing ? test.currentFlow().alphaDeg : cond.angleOfAttack;
    const aero::StripResult* strip = !airframe && foilPart >= 0 ? sectionAtCut(ctx, now, foilPart, 0.4) : nullptr;

    // Airframe: which side to see the plane from. The lines switch sits at the right end of the row.
    const float linesW = ImGui::CalcTextSize("Lines").x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    if (airframe) {
        static const char* kViews[] = {"3D", "Left side", "Right side", "Top", "Bottom", "Nose", "Back"};
        static const char* kViewHelp[] = {"Turn it with the mouse.",
                                          "From the left.",
                                          "From the right.",
                                          "From above.",
                                          "From below.",
                                          "The swirls behind the wing tips, from the front.",
                                          "The swirls behind the wing tips, from behind."};
        const ImVec2 viewsStart = markStart();
        const float room = (ImGui::GetContentRegionAvail().x - linesW - 10.0f * s) / static_cast<float>(IM_ARRAYSIZE(kViews)) - s;
        int view = ctx.tunnel3d ? 0 : 1 + std::clamp(ctx.tunnelView, 0, kTunnelViewCount - 1);
        if (switchButtons(ctx, "view", view, kViews, kViewHelp, IM_ARRAYSIZE(kViews), std::clamp(room / s, 44.0f, 76.0f))) {
            ctx.tunnel3d = view == 0;
            if (view > 0) ctx.tunnelView = view - 1;
        }
        markEnd(ctx, "tunnel.views", viewsStart);
    }
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - linesW));
    if (ImGui::Checkbox("Lines", &ts.lines)) ctx.markEdited();
    tooltip(kFlowLinesHelp);

    // The picture gets the height that is left over, but at least half the panel. After that, the
    // panel scrolls.
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const SectionPicture& pic = ctx.sectionPicture;
    const float aspect = airframe ? 0.75f : (pic.y1 - pic.y0) / (pic.x1 - pic.x0);
    static float numbersH = 0.0f;
    const float maxPicH = std::max({150.0f * s, avail.y * 0.5f, avail.y - numbersH});
    const float picW = avail.x, picH = std::min(avail.x * aspect, maxPicH);
    const ImVec2 picPos = ImGui::GetCursorScreenPos();
    if (airframe) {
        drawAirframePicture(ctx, now, alphaNow, testing ? test.currentFlow().speed : project.conditions.airspeed, ImVec2(picW, picH));
    } else {
        ImGui::Dummy(ImVec2(picW, picH));
        if (pic.ok && strip) {
            const std::string caption = "Air flows left to right";
            drawSectionPicture(ctx, pic, picPos, ImVec2(picW, picH), caption);
        } else {
            ImGui::GetWindowDrawList()->AddText(ImVec2(picPos.x + 8.0f * s, picPos.y + 8.0f * s), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                                foilPart < 0 ? "Add a wing to see the air flowing around its airfoil." : "Working out the flow...");
        }
        if (pic.ok && strip) {
            pictureHelp(ctx, ImVec2(picPos.x + picW, picPos.y + picH), picPos.y + picH - ImGui::GetTextLineHeight() - 6.0f * s,
                        "Colour: red is high pressure, green is normal, blue is suction.\nLines: the paths of the air.\nA dark patch behind the wing is stalled air.");
        }
    }

    markRect(ctx, "tunnel.picture", picPos, ImVec2(picPos.x + picW, picPos.y + picH));

    // Flight numbers (Airframe designs with a mass).
    const aero::FlowConditions flowNow = testing ? test.currentFlow() : ctx.aeroModel.conditions(project, ctx.results);
    const double sound = ctx.results.air.speedOfSound;
    const FlightNumbers fl = project.mass > 0.0 && !testing ? flightNumbers(project, ctx.polar, flowNow.speed, flowNow.density, sound) : FlightNumbers{};

    // The main numbers, large, right under the picture.
    const ImVec2 numbersStart = markStart();
    scrollIfTutorial(ctx, "tunnel.numbers");
    const bool ratio = now.ok && std::abs(now.drag) > 1e-9;
    std::vector<Tile> tiles = {
        {"Lift", now.ok ? tunnelNumber(now.lift) : "-", "N", ""},
        {"Drag", now.ok ? tunnelNumber(now.drag) : "-", "N", ""},
        {"Lift / drag", ratio ? format("%.1f", now.lift / now.drag) : "-", "", ""},
        {"Stall", !now.ok ? "-" : now.stalledShare > 0.02 ? format("%.0f%%", 100.0 * now.stalledShare) : "No", now.stalledShare > 0.02 ? "of wing" : "",
         "Share of the wing that is stalled."}};
    // These numbers wait while a test plays, so nothing jumps around.
    static FlightNumbers flight;
    if (!testing) flight = fl;
    const bool flies = airframe && project.mass > 0.0 && flight.ok;
    // The same speed in another unit, shown when you point at it.
    const auto otherSpeed = [&](double v) { return units.speed == SpeedUnit::KilometresPerHour ? format("%.1f m/s", v) : format("%.0f km/h", 3.6 * v); };
    if (flies) {
        tiles.push_back({"Stall speed", format("%.1f", flight.stallSpeed * units.perSpeed()), units.speedName(),
                         otherSpeed(flight.stallSpeed) + ". Slowest level flight."});
        if (flight.hasEngines) {
            const std::string help = flight.topSpeedLimited ? "Fastest level flight. The search stops at Mach 0.85." : "Fastest level flight.";
            if (flight.canFlyLevel) {
                tiles.push_back({"Top speed", format(flight.topSpeedLimited ? "> %.0f" : "%.1f", flight.topSpeed * units.perSpeed()), units.speedName(),
                                 otherSpeed(flight.topSpeed) + ". " + help});
            } else {
                tiles.push_back({"Top speed", "None", "", "The engines are too weak for level flight."});
            }
        } else {
            tiles.push_back({"Glide", format("%.1f : 1", flight.bestGlide), "", "Distance for each metre of height lost, at the best speed."});
        }
    }
    ImGui::Spacing();
    drawTiles(ctx, tiles);

    // Says in one line whether it flies. Empty during a test.
    static float sentenceH = 0.0f;
    if (testing) {
        if (sentenceH > 0.0f) ImGui::Dummy(ImVec2(0.0f, sentenceH));
    } else {
        const std::string sentence = describeNow(project, now, fl.ok ? &fl : nullptr);
        if (!sentence.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(sentence.c_str());
            ImGui::PopTextWrapPos();
        }
        sentenceH = sentence.empty() ? 0.0f : ImGui::GetItemRectSize().y;
    }

    // The rest in one table.
    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
    if (now.ok && ImGui::BeginTable("##realNumbers", 4, tf)) {
        ImGui::TableSetupColumn("Quantity", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.75f);
        ImGui::TableSetupColumn("Unit", ImGuiTableColumnFlags_WidthStretch, 0.45f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        const double holds = now.lift / 9.80665;
        resultsRow(ctx, "Lift it can hold", holds >= 10000.0 ? format("%.1f", holds / 1000.0) : tunnelNumber(holds), holds >= 10000.0 ? "t" : "kg", "",
                   "The mass this lift can hold up.");
        if (engineCount(project) > 0) {
            const double thrust = totalThrust(project, flowNow.speed, flowNow.density, sound);
            resultsRow(ctx, "Thrust", tunnelNumber(thrust), "N", (std::to_string(engineCount(project)) + (engineCount(project) == 1 ? " engine" : " engines")).c_str(),
                       "The engines' push at this speed and altitude.");
            resultsRow(ctx, "Thrust - drag", (thrust >= now.drag ? "+" : "") + tunnelNumber(thrust - now.drag), "N", thrust >= now.drag ? "speeds up" : "slows down",
                       "Above zero it can speed up or climb.");
        }
        if (flies) {
            const bool feet = units.height == HeightUnit::Feet;
            if (flight.hasEngines) {
                resultsRow(ctx, "Climb", flight.canHoldUp ? format(feet ? "%+.0f" : "%+.1f", flight.climbRate * units.perClimb()) : "too slow", flight.canHoldUp ? units.climbName() : "",
                           flight.canHoldUp ? format(withUnit(feet ? "best %.0f" : "best %.1f", units.climbName()).c_str(), flight.bestClimb * units.perClimb()).c_str() : "",
                           "At this speed, with full power.");
            } else {
                resultsRow(ctx, "Sink rate", format(feet ? "%.0f" : "%.2f", flight.sinkRate * units.perClimb()), units.climbName(), "", "In its best glide.");
            }
            if (flight.canHoldUp) resultsRow(ctx, "Pitch to fly level", format("%.1f", flight.angleNeeded), "°", "", "Where lift equals the weight.");
        }
        resultsRow(ctx, "Air density", format("%.4f", flowNow.density), "kg/m³", format("%.0f%% of sea level", 100.0 * flowNow.density / 1.225).c_str(),
                   "At this altitude.");
        resultsRow(ctx, "Dynamic pressure", tunnelNumber(0.5 * flowNow.density * flowNow.speed * flowNow.speed), "Pa", "",
                   "The push of the moving air.");
        resultsRow(ctx, "Reynolds number (mean chord)", bigNumber(flowNow.speed * ctx.results.geometry.meanAeroChord / flowNow.kinematicViscosity), "", "",
                   "Speed and size, compared with how sticky the air is.");
        resultsRow(ctx, "Wing area", format(ctx.results.referenceArea < 10.0 ? "%.4f" : "%.2f", ctx.results.referenceArea), "m²", "", "The main wing, seen from above.");
        ImGui::EndTable();
    }
    if (airframe && project.mass <= 0.0) ImGui::TextDisabled("No mass set.");
    markEnd(ctx, "tunnel.numbers", numbersStart);
    numbersH = ImGui::GetCursorScreenPos().y - numbersStart.y + ImGui::GetStyle().ItemSpacing.y;
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Tests: the graphs, and the timed test that plays them
// ---------------------------------------------------------------------------

void drawGraphsPanel(AppContext& ctx) {
    if (!beginPanel(kGraphsWindow, &ctx.panels.graphs)) {
        ImGui::End();
        return;
    }
    const float s = ctx.dpiScale;
    Project& project = ctx.project;
    if (project.empty()) {
        ImGui::TextWrapped("Tests start once the design has a part.");
        ImGui::End();
        return;
    }
    TunnelSettings& ts = project.tunnel;
    TunnelTest& test = ctx.tunnelTest;
    const TestConditions& cond = project.conditions;
    const DisplayUnits& units = ctx.settings.units;
    const bool testing = test.running();
    const ImVec2 controlsStart = markStart();

    // What to test, and from where to where. The graphs follow by themselves.
    static const char* kWhat[] = {"Pitch", "Airspeed", "Altitude"};
    // Next on the same line if it fits, else on a new line.
    const auto sameLineIfFits = [&](float width) {
        ImGui::SameLine();
        if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
    };
    ImGui::BeginDisabled(testing);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Change");
    ImGui::SameLine(0.0f, 5.0f * s);
    ImGui::SetNextItemWidth(82.0f * s);
    if (ImGui::Combo("##sweepWhat", &ts.testWhat, kWhat, 3)) ctx.markEdited();
    tooltip("What changes in the test.");
    const int w = std::clamp(ts.testWhat, 0, 2);
    static constexpr double kLo[3] = {-20.0, 0.5, -500.0}, kHi[3] = {25.0, 300.0, 20000.0};
    static constexpr float kSpeed[3] = {0.1f, 0.2f, 20.0f};
    const double shownPer[3] = {1.0, units.perSpeed(), units.perHeight()};  // turns metres into the shown unit
    const std::string shownFmt[3] = {"%.1f°", "%.1f", "%.0f"};
    const float boxW = (w == 0 ? 58.0f : 50.0f) * s, gap = 5.0f * s;
    const auto valueBox = [&](const char* label, const char* id, double& v) {
        ImGui::SameLine(0.0f, gap);
        if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(label).x + gap + boxW) ImGui::NewLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(boxW);
        const double per = shownPer[w];
        float f = static_cast<float>(v * per);
        if (ImGui::DragFloat(id, &f, kSpeed[w] * static_cast<float>(per), static_cast<float>(kLo[w] * per), static_cast<float>(kHi[w] * per), shownFmt[w].c_str(),
                             ImGuiSliderFlags_AlwaysClamp)) {
            v = std::clamp(f / per, kLo[w], kHi[w]);
            ctx.markEdited();
        }
        valueAtCursor(shownFmt[w].c_str(), f);
    };
    valueBox("from", "##from", ts.testFrom[w]);
    valueBox("to", "##to", ts.testTo[w]);
    if (w != 0) {  // pitch has only one unit
        ImGui::SameLine(0.0f, 2.0f * s);
        if (ImGui::GetContentRegionAvail().x < unitButtonWidth(ctx, w == 1 ? units.speedName() : units.heightName())) ImGui::NewLine();
        if (w == 1) speedUnitButton(ctx);
        else heightUnitButton(ctx);
    }
    ImGui::EndDisabled();

    // Runs the test in the tunnel.
    if (!testing) {
        if (ImGui::Button("Run test")) {
            ctx.tunnelTestRequest = true;
            ctx.showTunnel = true;  // to watch it
            ctx.focusPanel = kTunnelWindow;
        }
        tooltip("Plays the test in the wind tunnel.");
    } else if (ImGui::Button("Stop")) {
        test.stop();
        ctx.tunnelTestKey.clear();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(testing);
    ImGui::SetNextItemWidth(46.0f * s);
    float secs = static_cast<float>(ts.testSeconds);
    if (ImGui::DragFloat("##secs", &secs, 0.2f, 1.0f, 600.0f, "%.0f s", ImGuiSliderFlags_AlwaysClamp)) {
        ts.testSeconds = secs;
        ctx.markEdited();
    }
    valueAtCursor("%.0f s", secs);
    tooltip("How long the test takes.");
    const TunnelTest& sweep = ctx.shownTest();
    sameLineIfFits(ImGui::CalcTextSize("Export CSV").x + 2.0f * ImGui::GetStyle().FramePadding.x);
    ImGui::BeginDisabled(sweep.empty());
    if (ImGui::Button("Export CSV")) ctx.exportRequest = 1;
    tooltip("Opens in Excel or Google Sheets.");
    sameLineIfFits(ImGui::CalcTextSize("Export JSON").x + 2.0f * ImGui::GetStyle().FramePadding.x);
    if (ImGui::Button("Export JSON")) ctx.exportRequest = 2;
    tooltip("For scripts and other programs.");
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    {
        // The settings that stay the same, so it is clear what the graphs show. During a test: how
        // far it is.
        std::vector<std::string> held;
        if (w != 0) held.push_back("pitch " + format("%.1f°", cond.angleOfAttack));
        if (w != 1) held.push_back(units.speedText(cond.airspeed, 1));
        if (w != 2) held.push_back("altitude " + units.heightText(cond.altitude));
        const std::string at = held[0] + " and " + held[1];
        if (testing) {
            const double done = test.samples().empty() ? 0.0 : test.samples().back().time;
            ImGui::ProgressBar(static_cast<float>(done / test.duration()), ImVec2(-1, ImGui::GetTextLineHeight()), format("%.1f", done).append(format(" / %.0f s", test.duration())).c_str());
        } else {
            ImGui::TextDisabled("At %s%s", at.c_str(), ctx.tunnelLive && project.kind == DesignKind::Airfoil ? ", real speed" : "");
        }
    }
    markEnd(ctx, "graphs.controls", controlsStart);

    const auto& smp = sweep.samples();
    if (smp.size() < 2) {
        ImGui::TextDisabled("Working out the graphs...");
        ImGui::End();
        return;
    }
    const SweepWhat what = sweep.what();
    const int wi = static_cast<int>(what);
    std::vector<double> x(smp.size()), lift(smp.size()), drag(smp.size()), ld(smp.size());
    for (std::size_t i = 0; i < smp.size(); ++i) {
        x[i] = smp[i].swept(what) * shownPer[wi];
        lift[i] = smp[i].lift;
        drag[i] = smp[i].drag;
        ld[i] = std::abs(smp[i].drag) > 1e-9 ? smp[i].lift / smp[i].drag : 0.0;
    }
    // Where the tunnel is now: a line through all three graphs, with a dot on each.
    const aero::AeroResult& now = testing ? test.currentResult() : ctx.aero;
    const double nowAt = testing ? x.back() : (wi == 0 ? cond.angleOfAttack : wi == 1 ? cond.airspeed : cond.altitude) * shownPer[wi];
    const bool nowShown = now.ok && nowAt >= std::min(x.front(), x.back()) - 1e-9 && nowAt <= std::max(x.front(), x.back()) + 1e-9;
    const double nowRatio = std::abs(now.drag) > 1e-9 ? now.lift / now.drag : 0.0;
    const std::string xLabel = std::string(sweepName(what)) + " [" + (wi == 1 ? units.speedName() : wi == 2 ? units.heightName() : "°") + "]";
    const double weight = project.mass > 0.0 ? project.mass * 9.80665 : 0.0;
    const bool light = ctx.theme == ThemeKind::Light;
    const ImVec4 lineColour = light ? ImVec4(0.11f, 0.17f, 0.29f, 1.0f) : ImVec4(0.86f, 0.89f, 0.95f, 1.0f);
    const ImVec4 weightColour = light ? ImVec4(0.45f, 0.48f, 0.55f, 1.0f) : ImVec4(0.70f, 0.73f, 0.80f, 1.0f);

    // One line under the graphs.
    const std::string words = testing ? "" : describeCurve(project, sweep, units);
    const float wordsH = words.empty() ? 0.0f : ImGui::CalcTextSize(words.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y + ImGui::GetStyle().ItemSpacing.y;

    const ImVec2 graphsStart = markStart();
    const float headH = ImGui::GetTextLineHeight() + 2.0f * ImGui::GetStyle().ItemSpacing.y;
    const float each = std::max(130.0f * s, (ImGui::GetContentRegionAvail().y - wordsH - 4.0f * s) / 3.0f - headH);
    // During a test, use the scale it will end with.
    const TunnelTest* whole = testing && ctx.curveKey == ctx.tunnelTestKey && ctx.curve.what() == what ? &ctx.curve : nullptr;
    const std::string against = std::string(" against ") + (wi == 0 ? "pitch" : wi == 1 ? "airspeed" : "altitude");
    // Where part of the wing is stalled: shaded in all three graphs.
    std::vector<std::pair<double, double>> stalled;
    for (std::size_t i = 0; i < smp.size(); ++i) {
        if (smp[i].stalledShare < kStalling) continue;
        if (i > 0 && smp[i - 1].stalledShare >= kStalling) stalled.back().second = x[i];
        else stalled.emplace_back(x[i], x[i]);
    }
    // Pointing at one graph marks the same place in the others.
    static double pointedAt = 0.0;
    static int pointedFrame = -10;
    const bool pointing = pointedFrame >= ImGui::GetFrameCount() - 1;
    const auto graph = [&](const char* name, const std::vector<double>& y, ImVec4 colour, double nowValue, const std::string& nowText, const char* unit) {
        // From the lowest to the highest value, with room to spare at the top.
        double lo = nowShown ? nowValue : y.front(), hi = lo;
        const auto cover = [&](double v) { lo = std::min(lo, v), hi = std::max(hi, v); };
        for (const double v : y) cover(v);
        if (whole) {
            for (const auto& p : whole->samples()) cover(&y == &lift ? p.lift : &y == &drag ? p.drag : std::abs(p.drag) > 1e-9 ? p.lift / p.drag : 0.0);
        }
        // The weight as a line, unless it is so high above the lift that it would squash the
        // curve.
        const bool weightFits = weight > 0.0 && &y == &lift && weight <= 1.8 * hi;
        if (weightFits) cover(weight);
        const double room = hi > lo ? hi - lo : std::max(1.0, std::abs(hi));
        lo -= 0.06 * room;
        hi += 0.15 * room;
        // The scale glides to its new range, so a change can be followed by eye.
        {
            struct Range { double lo = 0.0, hi = 0.0; int what = -1; };
            static std::map<std::string, Range> ranges;
            Range& r = ranges[name];
            const double span = hi - lo, was = r.hi - r.lo;
            if (r.what != wi || was <= 0.0 || was > 8.0 * span || span > 8.0 * was) r = {lo, hi, wi};
            glide(ctx, r.lo, lo, 0.06);
            glide(ctx, r.hi, hi, 0.06);
            if (std::abs(r.lo - lo) + std::abs(r.hi - hi) < 1e-3 * span) r = {lo, hi, wi};
            lo = r.lo;
            hi = r.hi;
        }
        ImGui::TextUnformatted((name + against).c_str());
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(nowText.c_str()).x);
        ImGui::TextUnformatted(nowText.c_str());
        const std::string id = std::string("##") + name;
        const std::string yLabel = std::string(name) + (*unit ? std::string(" [") + unit + "]" : "");
        double top = std::max(std::abs(lo), std::abs(hi));
        if (!ImPlot::BeginPlot(id.c_str(), ImVec2(-1, each), ImPlotFlags_NoMenus | ImPlotFlags_NoLegend | ImPlotFlags_NoMouseText | ImPlotFlags_NoBoxSelect)) return;
        ImPlot::SetupAxes(xLabel.c_str(), yLabel.c_str());
        ImPlot::SetupAxisFormat(ImAxis_Y1, axisNumber, &top);
        ImPlot::SetupAxisLimits(ImAxis_Y1, lo, hi, ImPlotCond_Always);
        {
            // Round numbers, and as many as there is room for.
            double a = lo, b = hi, step = 1.0;
            niceRange(a, b, step);
            std::vector<double> ticks;
            for (double v = std::ceil(lo / step) * step; v <= hi; v += step) ticks.push_back(v);
            if (!ticks.empty()) ImPlot::SetupAxisTicks(ImAxis_Y1, ticks.data(), static_cast<int>(ticks.size()));
        }
        // From end to end, also while a test is still on its way.
        const double from = testing ? ts.testFrom[wi] * shownPer[wi] : x.front(), to = testing ? ts.testTo[wi] * shownPer[wi] : x.back();
        const double x0 = std::min(from, to), x1 = std::max(from, to);
        ImPlot::SetupAxisLimits(ImAxis_X1, x0, x1 > x0 ? x1 : x0 + 1.0, ImPlotCond_Always);
        for (const auto& [a, b] : stalled) {
            const ImVec2 p0 = ImPlot::PlotToPixels(a, hi), p1 = ImPlot::PlotToPixels(b, lo);
            ImDrawList* dl = ImPlot::GetPlotDrawList();
            ImPlot::PushPlotClipRect();
            dl->AddRectFilled(p0, p1, light ? IM_COL32(40, 50, 75, 18) : IM_COL32(200, 215, 245, 20));
            const char* word = "stalling";
            const ImVec2 size = ImGui::CalcTextSize(word);
            if (p1.x - p0.x > size.x + 12.0f * s && p1.y - p0.y > 3.0f * size.y) {
                dl->AddText(ImVec2(p0.x + 6.0f * s, p1.y - size.y - 4.0f * s), ImGui::GetColorU32(ImGuiCol_TextDisabled), word);
            }
            ImPlot::PopPlotClipRect();
        }
        if (weightFits) {
            ImPlotSpec dash;
            dash.LineColor = weightColour;
            dash.LineWeight = 1.2f * s;
            for (int k = 0; k < 60; k += 2) {
                const double xs[2] = {x0 + (x1 - x0) * k / 60.0, x0 + (x1 - x0) * (k + 1) / 60.0};
                const double ys[2] = {weight, weight};
                ImPlot::PlotLine("##weight", xs, ys, 2, dash);
            }
            ImPlot::Annotation(x1, weight, ImVec4(0, 0, 0, 0), ImVec2(-4.0f * s, -3.0f * s), true, "weight");
        }
        if (nowShown) {
            ImPlotSpec at;
            at.LineColor = lineColour;
            at.LineWeight = 1.0f * s;
            ImPlot::PlotInfLines("##now", &nowAt, 1, at);
        }
        ImPlotSpec spec;
        spec.LineColor = colour;
        spec.LineWeight = 2.0f * s;
        ImPlot::PlotLine(name, x.data(), y.data(), static_cast<int>(x.size()), spec);
        if (nowShown) {
            ImPlotSpec dot;
            dot.Marker = ImPlotMarker_Circle;
            dot.MarkerSize = 4.0f * s;
            dot.LineColor = colour;
            dot.FillColor = colour;
            ImPlot::PlotScatter("##dot", &nowAt, &nowValue, 1, dot);
        }
        const bool hovered = ImPlot::IsPlotHovered();
        if (hovered || pointing) {
            // The values of the nearest point, with a ring around it.
            if (hovered) {
                pointedAt = ImPlot::GetPlotMousePos().x;
                pointedFrame = ImGui::GetFrameCount();
            }
            std::size_t k = 0;
            for (std::size_t i = 1; i < x.size(); ++i) {
                if (std::abs(x[i] - pointedAt) < std::abs(x[k] - pointedAt)) k = i;
            }
            ImPlotSpec ring;
            ring.Marker = ImPlotMarker_Circle;
            ring.MarkerSize = 5.0f * s;
            ring.LineColor = lineColour;
            ring.FillColor = ImVec4(0, 0, 0, 0);
            ImPlot::PlotScatter("##hover", &x[k], &y[k], 1, ring);
            const std::string value = &y == &ld ? format("%.1f", y[k]) : tunnelNumber(y[k]) + " " + unit;
            if (hovered) ImGui::SetTooltip("%s %s\n%s %s", sweepName(what), format(shownFmt[wi].c_str(), x[k]).c_str(), name, value.c_str());
        }
        // Click or drag in a graph to take the tunnel there.
        if (hovered && !testing && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            double& value = wi == 0 ? project.conditions.angleOfAttack : wi == 1 ? project.conditions.airspeed : project.conditions.altitude;
            const double fine = wi == 0 ? 0.1 : wi == 1 ? 0.5 : 50.0;
            const double wanted = std::clamp(std::round(std::clamp(pointedAt, x0, x1) / shownPer[wi] / fine) * fine, kLo[wi], kHi[wi]);
            if (wanted != value) {
                value = wanted;
                ctx.markEdited();
            }
        }
        ImPlot::EndPlot();
    };
    const ImVec4 ratioColour = light ? ImVec4(0.18f, 0.56f, 0.27f, 1.0f) : ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
    ImPlot::PushStyleVar(ImPlotStyleVar_PlotPadding, ImVec2(11.0f * s, 3.0f * s));  // room for the last number along the bottom
    if (ImPlot::BeginAlignedPlots("##tunnelGraphs")) {
        graph("Lift", lift, plotColorPrimary(ctx), now.lift, now.ok ? tunnelNumber(now.lift) + " N" : "", "N");
        graph("Drag", drag, plotColorSecondary(ctx), now.drag, now.ok ? tunnelNumber(now.drag) + " N" : "", "N");
        graph("Lift / drag", ld, ratioColour, nowRatio, now.ok ? format("%.1f", nowRatio) : "", "");
        ImPlot::EndAlignedPlots();
    }
    ImPlot::PopStyleVar();
    markEnd(ctx, "graphs.plots", graphsStart);
    if (!words.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(words.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
}

void drawBalancePanel(AppContext& ctx) {
    if (ImGuiWindow* tests = ImGui::FindWindowByName(kGraphsWindow); tests && tests->DockId) {  // for layouts that were saved before this panel existed
        ImGui::SetNextWindowDockID(tests->DockId, ImGuiCond_FirstUseEver);
    }
    ctx.balanceShown = beginPanel(kBalanceWindow, &ctx.panels.balance);
    if (!ctx.balanceShown) {
        ImGui::End();
        return;
    }
    Project& project = ctx.project;
    const float s = ctx.dpiScale;
    const char* missing = project.kind != DesignKind::Airframe ? "Balance is for airframes."
                          : project.empty()                    ? "The balance appears once the design has a part."
                          : project.mass <= 0.0                ? "No mass set."
                                                               : nullptr;
    if (missing) {
        ImGui::TextWrapped("%s", missing);
        ImGui::End();
        return;
    }
    const MassBalance mass = massBalance(project);
    const bool hasWing = std::any_of(project.parts.begin(), project.parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; });
    const Stability st = stabilityNow(ctx);
    const DisplayUnits& units = ctx.settings.units;
    const ImU32 orange = ImGui::GetColorU32(plotColorSecondary(ctx)), blue = ImGui::GetColorU32(plotColorPrimary(ctx));

    // From the left side, with the points marked.
    const float r = 6.0f * s;
    designView(ctx, 1, "##balanceSide", 3, ImVec2(-1, std::max(150.0f * s, 0.30f * ImGui::GetContentRegionAvail().y)), [&](double k) {
        balanceMarks(ctx, ImPlot::GetPlotDrawList(), mass, st, [&](const glm::dvec3& p) { return ImPlot::PlotToPixels(p.x * k, p.z * k); });
    });
    // What the marks are.
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const auto entry = [&](const char* name, const char* help, const auto& mark) {
            const float h = ImGui::GetTextLineHeight();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            mark(dl, ImVec2(at.x + r, at.y + 0.5f * h));
            ImGui::Dummy(ImVec2(2.0f * r, h));
            ImGui::SameLine(0.0f, 5.0f * s);
            ImGui::TextUnformatted(name);
            tooltip(help);
        };
        entry("Balance point", "Where the plane's mass centres.", [&](ImDrawList* d, ImVec2 at) { balanceMark(d, at, 0.9f * r); });
        ImGui::SameLine(0.0f, 14.0f * s);
        entry("Neutral point", "Where the lift from a gust acts. Stable when it is behind the balance point.", [&](ImDrawList* d, ImVec2 at) { neutralMark(d, at, 0.9f * r, orange); });
        ImGui::SameLine(0.0f, 14.0f * s);
        entry("Load", "Pilot, passengers, freight, fuel or battery.", [&](ImDrawList* d, ImVec2 at) { loadMark(d, at, 0.6f * r, blue); });
    }
    ImGui::Spacing();

    float at = static_cast<float>(100.0 * project.loadAt);
    ImGui::Text("Load %s at %.0f%% of the %s", massText(mass.load).c_str(), at, project.firstBody() ? "body" : "chord");
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderFloat("##loadAt", &at, 0.0f, 100.0f, "", ImGuiSliderFlags_AlwaysClamp)) {
        project.loadAt = at / 100.0;
        ctx.markEdited();
    }
    tooltip("0% is the nose. The total mass stays the same.");
    ImGui::Spacing();

    if (!st.ok) {
        ImGui::TextWrapped("%s", hasWing ? "Working out the balance..." : "Add a wing to see if it is stable.");
        ImGui::End();
        return;
    }
    const double front = loadSpace(project).front.x;
    const bool mm = designSize(ctx.results).x < 3.0;  // as in the picture
    const char* lengthUnit = mm ? "mm" : "m";
    const auto fromNose = [&](double x) { return mm ? format("%.0f", 1000.0 * (x - front)) : format("%.2f", x - front); };
    if (ImGui::BeginTable("balance", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        const auto row = [&](const char* name, const std::string& value, const char* unit, const char* help) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name);
            tooltip(help);
            ImGui::TableNextColumn();
            ImGui::PushFont(ctx.fonts.mono, ctx.fonts.monoSize);
            textRightAligned(value);
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(unit);
        };
        const std::string none = "None";
        row("Stable", st.margin < 0.0 ? "No" : st.margin < 0.05 ? "Barely" : "Yes", "", "Whether the nose comes back by itself after a gust.");
        row("Margin", format("%.1f", 100.0 * st.margin), "% chord", "Most planes fly with 5 to 25%.");
        row("Balance point", fromNose(mass.centre.x), lengthUnit, "Behind the nose.");
        row("Neutral point", fromNose(st.neutralX), lengthUnit, "Behind the nose.");
        row("Hands-off pitch", st.trimPitch ? format("%.1f", *st.trimPitch) : none, st.trimPitch ? "°" : "", "The pitch it settles at by itself.");
        row("Hands-off speed", st.trimSpeed ? format("%.1f", *st.trimSpeed * units.perSpeed()) : none, st.trimSpeed ? units.speedName() : "", "The speed at which that pitch holds it level.");
        if (const auto tilt = tailTilt(project)) {
            row("Tail tilt now", format("%.1f", *tilt), "°", "The tail's incidence, in Properties.");
            row("Tail tilt to fly level", st.tailTilt ? format("%.1f", *st.tailTilt) : none, st.tailTilt ? "°" : "",
                "At this airspeed and altitude.\nNone: too slow, or more than 15° is needed.");
        }
        ImGui::EndTable();
    }
    if (const auto tilt = tailTilt(project)) {
        ImGui::BeginDisabled(!st.tailTilt || std::abs(*st.tailTilt - *tilt) < 0.05 || ctx.polarJob.valid());
        if (ImGui::Button("Trim the tail")) {
            setTailTilt(project, *st.tailTilt);
            ctx.markEdited();
        }
        ImGui::EndDisabled();
        tooltip("Tilts the tail to fly level at this airspeed.");
    }

    // The twist about the balance point. On a stable plane this line goes down.
    std::vector<double> x, y;
    double now = 0.0;
    const double pitch = project.conditions.angleOfAttack;
    bool nowShown = false;
    for (const PolarPoint& p : ctx.polar.points) {
        x.push_back(p.alpha);
        y.push_back(momentAbout(p, ctx.polar, st.mass, st.chord));
        const std::size_t n = x.size();
        if (n > 1 && pitch >= x[n - 2] && pitch <= x[n - 1]) {
            now = y[n - 2] + (y[n - 1] - y[n - 2]) * (pitch - x[n - 2]) / (x[n - 1] - x[n - 2]);
            nowShown = true;
        }
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Pitching moment against pitch");
    if (ImPlot::BeginPlot("##moment", ImVec2(-1, std::max(140.0f * s, ImGui::GetContentRegionAvail().y)), ImPlotFlags_NoMenus | ImPlotFlags_NoLegend | ImPlotFlags_NoMouseText)) {
        const auto [lo, hi] = std::minmax_element(y.begin(), y.end());
        const double low = std::min(*lo, 0.0), high = std::max(*hi, 0.0), room = std::max(high - low, 0.01);
        ImPlot::SetupAxes("Pitch [°]", "Moment coefficient");
        ImPlot::SetupAxisLimits(ImAxis_X1, x.front(), x.back(), ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, low - 0.10 * room, high + 0.10 * room, ImPlotCond_Always);
        const ImVec4 grey = ctx.theme == ThemeKind::Light ? ImVec4(0.45f, 0.48f, 0.55f, 1.0f) : ImVec4(0.70f, 0.73f, 0.80f, 1.0f);
        ImPlotSpec zero;
        zero.LineColor = grey;
        zero.LineWeight = 1.2f * s;
        const double none = 0.0;
        zero.Flags = ImPlotInfLinesFlags_Horizontal;
        ImPlot::PlotInfLines("##zero", &none, 1, zero);
        ImPlotSpec line;
        line.LineColor = plotColorPrimary(ctx);
        line.LineWeight = 2.0f * s;
        ImPlot::PlotLine("Moment", x.data(), y.data(), static_cast<int>(x.size()), line);
        if (nowShown) {
            ImPlotSpec dot;
            dot.Marker = ImPlotMarker_Circle;
            dot.MarkerSize = 4.0f * s;
            dot.LineColor = plotColorPrimary(ctx);
            dot.FillColor = plotColorPrimary(ctx);
            ImPlot::PlotScatter("##dot", &pitch, &now, 1, dot);
        }
        if (ImPlot::IsPlotHovered()) {
            const double mx = ImPlot::GetPlotMousePos().x;
            std::size_t k = 0;
            for (std::size_t i = 1; i < x.size(); ++i) {
                if (std::abs(x[i] - mx) < std::abs(x[k] - mx)) k = i;
            }
            ImGui::SetTooltip("Pitch %.1f°\nMoment coefficient %.3f", x[k], y[k]);
        }
        ImPlot::EndPlot();
    }
    ImGui::End();
}

void drawEnvelopePanel(AppContext& ctx) {
    if (ImGuiWindow* tests = ImGui::FindWindowByName(kGraphsWindow); tests && tests->DockId) {  // for layouts that were saved before this panel existed
        ImGui::SetNextWindowDockID(tests->DockId, ImGuiCond_FirstUseEver);
    }
    if (!beginPanel(kEnvelopeWindow, &ctx.panels.envelope)) {
        ImGui::End();
        return;
    }
    Project& project = ctx.project;
    const float s = ctx.dpiScale;
    const bool hasWing = std::any_of(project.parts.begin(), project.parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; });
    const char* missing = project.kind != DesignKind::Airframe ? "The envelope is for airframes."
                          : project.empty()                    ? "The envelope appears once the design has a part."
                          : project.mass <= 0.0                ? "No mass set."
                          : !hasWing                           ? "Add a wing to see the envelope."
                                                               : nullptr;
    if (missing) {
        ImGui::TextWrapped("%s", missing);
        ImGui::End();
        return;
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Built as");
    ImGui::SameLine();
    int strength = static_cast<int>(project.strength);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::Combo("##strength", &strength, "Normal, 3.8 g\0Aerobatic, 6 g\0Airliner, 2.5 g\0")) {
        project.strength = static_cast<StrengthClass>(strength);
        ctx.markEdited();
    }
    tooltip("The load the structure must be certified for.");
    ImGui::Spacing();

    const auto& air = ctx.results.air;
    const FlightEnvelope e = flightEnvelope(project, ctx.polar, project.conditions.airspeed, air.density, air.speedOfSound);
    if (!e.ok) {
        ImGui::TextUnformatted("Working out the envelope...");
        ImGui::End();
        return;
    }
    // Where the plane is now, or where the test is.
    const bool testing = ctx.tunnelTest.running();
    const aero::AeroResult& now = testing ? ctx.tunnelTest.currentResult() : ctx.aero;
    const double speed = testing ? ctx.tunnelTest.currentFlow().speed : project.conditions.airspeed;
    const double pitch = testing ? ctx.tunnelTest.currentFlow().alphaDeg : project.conditions.angleOfAttack;
    const double load = now.ok ? now.lift / (project.mass * 9.80665) : 0.0;
    const EnvelopePlace place = placeIn(e, ctx.polar, pitch, speed, load);
    const DisplayUnits& units = ctx.settings.units;
    const double k = units.perSpeed();

    if (ImGui::BeginTable("envelope", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        const auto row = [&](const char* name, const std::string& value, const char* unit, const char* help) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name);
            tooltip(help);
            ImGui::TableNextColumn();
            ImGui::PushFont(ctx.fonts.mono, ctx.fonts.monoSize);
            textRightAligned(value);
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(unit);
        };
        const auto speedRow = [&](const char* name, const std::optional<double>& v, const char* help, const char* form = "%.1f") {
            row(name, v ? format(form, *v * k) : "None", v ? units.speedName() : "", help);
        };
        row("Now", !now.ok ? "-" : place == EnvelopePlace::Stalled ? "Stalled" : place == EnvelopePlace::Overloaded ? "Overloaded" : place == EnvelopePlace::TooFast ? "Too fast" : "Inside", "",
            "Overloaded: past the strength limit.\nToo fast: past its top speed in level flight.");
        row("Load now", now.ok ? format("%.2f", load) : "-", now.ok ? "g" : "", "Lift divided by weight. Level flight is 1 g.");
        speedRow("Stall speed", e.stallSpeed, "Slowest level flight.");
        speedRow("Stall speed, inverted", e.stallSpeedInverted, "Slowest level flight upside down.");
        speedRow("Manoeuvring speed", e.manoeuvringSpeed, "Below it the wing stalls before the load passes the strength limit.\nNone: it cannot fly fast enough to reach that limit.");
        const WingStrength& own = ctx.wing.strength;
        row("Your wing's limit", !own.ok ? "-" : own.limit > 100.0 ? "> 100" : format("%.2f", own.limit), own.ok ? "g" : "", "From the Structure tab: the most its spar is allowed.");
        speedRow("Top speed", e.topSpeed, e.topSpeedLimited ? "Fastest level flight. The search stops at Mach 0.85." : "Fastest level flight.\nNone: no engines, or not enough thrust.", e.topSpeedLimited ? "> %.0f" : "%.1f");
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Load against airspeed");
    const ImPlotFlags flags = ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    if (ImPlot::BeginPlot("##envelope", ImVec2(-1, std::max(220.0f * s, ImGui::GetContentRegionAvail().y)), flags)) {
        ImPlot::SetupAxes((std::string("Airspeed [") + units.speedName() + "]").c_str(), "Load [g]");
        ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal | ImPlotLegendFlags_NoButtons);
        const double right = 1.08 * std::max(e.fastest, speed) * k;
        ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, right, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, std::min(1.25 * e.limits.down, load - 0.5), std::max(1.15 * e.limits.up, load + 0.5), ImPlotCond_Always);
        const ImVec4 grey = ctx.theme == ThemeKind::Light ? ImVec4(0.45f, 0.48f, 0.55f, 1.0f) : ImVec4(0.70f, 0.73f, 0.80f, 1.0f);
        const ImVec4 stallColour = plotColorPrimary(ctx), strengthColour = plotColorSecondary(ctx);
        // The area it can fly in.
        std::vector<double> x, top, bottom;
        const auto at = [](const std::vector<glm::dvec2>& line, double v) {
            for (std::size_t i = 1; i < line.size(); ++i) {
                if (v <= line[i].x) return line[i - 1].y + (line[i].y - line[i - 1].y) * (v - line[i - 1].x) / (line[i].x - line[i - 1].x);
            }
            return line.empty() ? 0.0 : line.back().y;
        };
        constexpr int kSteps = 160;
        for (int i = 0; i <= kSteps; ++i) {
            const double v = e.fastest * i / kSteps;
            x.push_back(v * k);
            top.push_back(at(e.up, v));
            bottom.push_back(at(e.down, v));
        }
        ImPlotSpec inside;
        inside.FillColor = stallColour;
        inside.FillAlpha = 0.10f;
        ImPlot::PlotShaded("##inside", x.data(), top.data(), bottom.data(), static_cast<int>(x.size()), inside);
        ImPlotSpec zero;
        zero.LineColor = grey;
        zero.LineWeight = 1.2f * s;
        zero.Flags = ImPlotInfLinesFlags_Horizontal;
        const double none = 0.0;
        ImPlot::PlotInfLines("##zero", &none, 1, zero);
        ImPlotSpec stall, limit, end;
        stall.LineColor = stallColour;
        limit.LineColor = strengthColour;
        end.LineColor = grey;
        stall.LineWeight = limit.LineWeight = end.LineWeight = 2.0f * s;
        for (const auto* line : {&e.up, &e.down}) {
            const double g = line == &e.up ? e.limits.up : e.limits.down;
            std::vector<double> sx, sy;
            for (const glm::dvec2& p : *line) {
                if (!sx.empty() && std::abs(sy.back() - g) < 1e-9) break;  // the load limit starts here
                sx.push_back(p.x * k);
                sy.push_back(p.y);
            }
            if (sx.empty()) continue;
            ImPlot::PlotLine("Stall", sx.data(), sy.data(), static_cast<int>(sx.size()), stall);
            if (std::abs(sy.back() - g) < 1e-9) {
                const double lx[2] = {sx.back(), e.fastest * k}, ly[2] = {g, g};
                ImPlot::PlotLine("Strength", lx, ly, 2, limit);
            }
        }
        if (e.topSpeed) {
            const double tx[2] = {e.fastest * k, e.fastest * k}, ty[2] = {bottom.back(), top.back()};
            ImPlot::PlotLine("Top speed", tx, ty, 2, end);
        }
        if (const WingStrength& own = ctx.wing.strength; own.ok) {  // the wing as it is built
            ImPlotSpec spar;
            spar.LineColor = ctx.theme == ThemeKind::Light ? ImVec4(0.10f, 0.55f, 0.35f, 1.0f) : ImVec4(0.35f, 0.80f, 0.58f, 1.0f);
            spar.LineWeight = 2.0f * s;
            for (const double side : {1.0, -1.0}) {
                const double lx[2] = {0.0, e.fastest * k}, ly[2] = {side * own.limit, side * own.limit};
                ImPlot::PlotLine("Your wing", lx, ly, 2, spar);
            }
        }
        const auto dot = [&](const char* name, double v, double g, ImPlotMarker marker, float size, const ImVec4& colour, const ImVec4& fill) {
            ImPlotSpec spec;
            spec.Marker = marker;
            spec.MarkerSize = size * s;
            spec.MarkerLineColor = colour;
            spec.MarkerFillColor = fill;  // also the colour in the key
            spec.LineWeight = 2.0f * s;
            v *= k;
            ImPlot::PlotScatter(name, &v, &g, 1, spec);
        };
        const ImVec4 white(1.0f, 1.0f, 1.0f, 1.0f);
        dot("##stall", e.stallSpeed, 1.0, ImPlotMarker_Circle, 4.0f, stallColour, white);
        if (e.manoeuvringSpeed) dot("##manoeuvring", *e.manoeuvringSpeed, e.limits.up, ImPlotMarker_Circle, 4.0f, strengthColour, white);
        const ImVec4 ink = ImGui::GetStyleColorVec4(ImGuiCol_Text);
        if (now.ok) dot("Now", speed, load, ImPlotMarker_Diamond, 6.0f, ink, ink);
        if (ImPlot::IsPlotHovered()) {
            const double v = ImPlot::GetPlotMousePos().x / k;
            if (v >= 0.0 && v <= e.fastest) ImGui::SetTooltip("Airspeed %.1f %s\nMost load %.1f g\nLeast load %.1f g", v * k, units.speedName(), at(e.up, v), at(e.down, v));
        }
        ImPlot::EndPlot();
    }
    ImGui::End();
}

void drawStructurePanel(AppContext& ctx) {
    if (ImGuiWindow* tests = ImGui::FindWindowByName(kGraphsWindow); tests && tests->DockId) {  // for layouts that were saved before this panel existed
        ImGui::SetNextWindowDockID(tests->DockId, ImGuiCond_FirstUseEver);
    }
    const bool open = beginPanel(kStructureWindow, &ctx.panels.structure);
    ctx.wing.onScreen = open;
    if (!open) {
        ImGui::End();
        return;
    }
    Project& project = ctx.project;
    auto& view = ctx.wing;
    const float s = ctx.dpiScale;
    const bool hasWing = std::any_of(project.parts.begin(), project.parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; });
    const char* missing = project.kind != DesignKind::Airframe ? "The structure is for airframes."
                          : project.empty()                    ? "The structure appears once the design has a part."
                          : project.mass <= 0.0                ? "No mass set."
                          : !hasWing                           ? "Add a wing to see if it holds."
                          : !view.spar.ok || !view.strength.ok || !view.bend.ok ? "Working out the structure..."
                                                               : nullptr;
    if (missing) {
        ImGui::TextWrapped("%s", missing);
        ImGui::End();
        return;
    }
    const WingSpar& spar = view.spar;
    const WingBend& bend = view.bend;
    const WingStrength& strength = view.strength;
    const MaterialData& material = materialData(project.spar.material);
    const double needed = loadLimits(project.strength).up;
    const bool mm = spar.length < 1.5;  // as the size in the other panels

    // The spar, the strong beam inside the wing.
    if (beginProperties("spar")) {
        propertyRow("Material", "What the spar is made of.");
        int kind = static_cast<int>(project.spar.material);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##material", &kind, "Aluminium\0Carbon fibre\0Wood\0Steel\0")) {
            project.spar.material = static_cast<WingMaterial>(kind);
            ctx.markEdited();
        }
        propertyRow("Spar width", "Share of the chord. Light planes about 10%, airliners about 40%.");
        if (dragScaled("sparWidth", &project.spar.width, 100.0, 0.1, 2.0, 60.0, "%.0f %%")) ctx.markEdited();
        propertyRow("Spar thickness", "Where the wing meets the body.");
        if (dragScaled("sparCap", &project.spar.cap, 1000.0, 0.02, 1000.0 * kThinnestCap, 1000.0 * thickestCap(project), "%.1f mm")) ctx.markEdited();
        ImGui::EndTable();
    }
    static double fit = 0.0;  // the thinnest that holds
    static std::string fitFor;
    if (!ctx.polarJob.valid() && !ImGui::IsAnyItemActive()) {
        const std::string key = ctx.polarKey + format("|%.6g", project.mass) + format("|%.4g", project.spar.width) + "|" + std::to_string(static_cast<int>(project.spar.material)) + format("|%.1f", needed);
        if (key != fitFor) {
            fitFor = key;
            fit = fittingCap(project, ctx.polar.wingLoad);
        }
    }
    ImGui::BeginDisabled(fit <= 0.0 || std::abs(fit - project.spar.cap) < 1e-6);
    if (ImGui::Button("Size the spar")) {
        project.spar.cap = fit;
        ctx.markEdited();
    }
    ImGui::EndDisabled();
    if (fit <= 0.0) tooltip("No spar of this material and width holds. Try another, or a thicker wing.");
    else tooltip(format("The thinnest that holds %.1f g.", needed).c_str());
    ImGui::Spacing();

    if (ImGui::BeginTable("structure", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        const auto row = [&](const char* name, const std::string& value, const char* unit, const char* help) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name);
            tooltip(help);
            ImGui::TableNextColumn();
            ImGui::PushFont(ctx.fonts.mono, ctx.fonts.monoSize);
            textRightAligned(value);
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(unit);
        };
        const auto load = [](double g) { return g > 100.0 ? std::string("> 100") : format("%.2f", g); };
        const bool trouble = bend.state != WingState::Holds;
        if (trouble) ImGui::PushStyleColor(ImGuiCol_Text, bend.state == WingState::Broken ? ImVec4(0.80f, 0.20f, 0.20f, 1.0f) : plotColorSecondary(ctx));
        row("Now", bend.state == WingState::Broken ? "Breakage" : bend.state == WingState::Bent ? "Stays bent" : "Holds", "",
            "Stays bent: the metal gives and does not spring back.");
        if (trouble) ImGui::PopStyleColor();
        row("Load on the wing", format("%.2f", bend.load), "g", "The wing's lift divided by the plane's weight.");
        row("Tip rises", mm ? format("%.1f", 1000.0 * bend.tip) : format("%.2f", bend.tip), mm ? "mm" : "m", "How far the tip moves from its unloaded place.");
        row("Highest stress", format("%.0f", bend.highest * 1e-6), "MPa", "In the spar, where it is worst.");
        row("Allowed load", load(strength.limit), "g", format("For this kind of plane it has to be %.1f g or more.", needed).c_str());
        row("Breakage load", load(strength.breaks), "g", format("First at %.0f%% of the way to the tip.", 100.0 * strength.weakest).c_str());
        row("Spar mass", spar.mass < 1.0 ? format("%.3f", spar.mass) : format("%.1f", spar.mass), "kg", "Both sides, the caps only. The plane's mass does not follow it.");
        ImGui::EndTable();
    }
    if (strength.limit < needed * 0.999) {
        ImGui::PushStyleColor(ImGuiCol_Text, plotColorSecondary(ctx));
        if (fit > 0.0) ImGui::Text("Too weak: %.1f g is needed.", needed);
        else ImGui::TextWrapped("Too weak at any thickness. Try a wider spar or a stronger material.");
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();

    // On the plane itself.
    ImGui::Checkbox("Bend", &view.bent);
    tooltip("Bend the wing in the 3D editor and the wind tunnel.");
    ImGui::SameLine();
    ImGui::Checkbox("Stress colours", &view.coloured);
    tooltip("Colour the wing by its stress while this tab is in front.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!view.bent);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##bendScale", &view.scale, 1.0f, 5.0f, view.scale > 1.05f ? "drawn x %.0f" : "true size", ImGuiSliderFlags_AlwaysClamp);
    view.scale = std::round(view.scale);
    ImGui::EndDisabled();
    tooltip("Draws the bend larger. The numbers stay the same.");
    ImGui::Spacing();

    ImGui::TextUnformatted("Stress along the wing");
    if (ImPlot::BeginPlot("##stress", ImVec2(-1, std::max(180.0f * s, ImGui::GetContentRegionAvail().y)), ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText)) {
        const double k = mm ? 1000.0 : 1.0;
        std::vector<double> x, now, limit;
        for (std::size_t i = 0; i < bend.stress.size() && i < strength.stress.size(); ++i) {
            x.push_back(k * 0.5 * (spar.along[i] + spar.along[i + 1]));
            now.push_back(1e-6 * bend.stress[i]);
            limit.push_back(1e-6 * needed * strength.stress[i]);
        }
        const double breaks = 1e-6 * material.ultimate, allowed = 1e-6 * material.allowed();
        const double most = std::max({breaks, *std::max_element(now.begin(), now.end()), *std::max_element(limit.begin(), limit.end())});
        ImPlot::SetupAxes(mm ? "From the root [mm]" : "From the root [m]", "Stress [MPa]");
        ImPlot::SetupLegend(ImPlotLocation_North, ImPlotLegendFlags_Outside | ImPlotLegendFlags_Horizontal | ImPlotLegendFlags_NoButtons);
        ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, k * spar.length, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, 1.10 * std::min(most, 2.0 * breaks), ImPlotCond_Always);
        const ImVec4 grey = ctx.theme == ThemeKind::Light ? ImVec4(0.45f, 0.48f, 0.55f, 1.0f) : ImVec4(0.70f, 0.73f, 0.80f, 1.0f);
        const auto line = [&](const char* name, const std::vector<double>& y, const ImVec4& colour) {
            ImPlotSpec spec;
            spec.LineColor = colour;
            spec.LineWeight = 2.0f * s;
            ImPlot::PlotLine(name, x.data(), y.data(), static_cast<int>(x.size()), spec);
        };
        const auto level = [&](const char* name, double y, const ImVec4& colour) {
            ImPlotSpec spec;
            spec.LineColor = colour;
            spec.LineWeight = 1.5f * s;
            const double lx[2] = {0.0, k * spar.length}, ly[2] = {y, y};
            ImPlot::PlotLine(name, lx, ly, 2, spec);
        };
        line("Now", now, plotColorPrimary(ctx));
        line(format("At %.1f g", needed).c_str(), limit, grey);
        level("Allowed", allowed, plotColorSecondary(ctx));
        level("Breakage", breaks, ImVec4(0.80f, 0.20f, 0.20f, 1.0f));
        if (ImPlot::IsPlotHovered()) {
            const double at = ImPlot::GetPlotMousePos().x;
            std::size_t i = 0;
            for (std::size_t j = 1; j < x.size(); ++j) {
                if (std::abs(x[j] - at) < std::abs(x[i] - at)) i = j;
            }
            ImGui::SetTooltip("%.2f %s from the root\nNow %.0f MPa\nAt %.1f g: %.0f MPa\nCap %.1f mm thick", x[i], mm ? "mm" : "m", now[i], needed, limit[i], 1000.0 * spar.capThickness[i]);
        }
        ImPlot::EndPlot();
    }
    ImGui::End();
}

void drawSpanPanel(AppContext& ctx) {
    if (!beginPanel(kSpanWindow, &ctx.panels.span)) {
        ImGui::End();
        return;
    }
    const Project& project = ctx.project;
    if (!project.hasLiftingPart()) {
        ImGui::TextWrapped("This graph appears once the design has a wing.");
        ImGui::End();
        return;
    }
    const aero::AeroResult& now = ctx.tunnelTest.running() ? ctx.tunnelTest.currentResult() : ctx.aero;
    ImGui::TextUnformatted("Lift along the span");
    ImPlot::PushStyleVar(ImPlotStyleVar_FitPadding, ImVec2(0.02f, 0.07f));
    if (ImPlot::BeginPlot("##spanPlot", ImVec2(-1, -1), ImPlotFlags_NoMenus)) {
        ImPlot::SetupAxes("Distance from the middle [m]", "Lift coefficient", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupLegend(ImPlotLocation_NorthEast);  // the curves fall towards the tip: that corner is free
        for (int p = 0; p < static_cast<int>(project.parts.size()); ++p) {
            std::vector<double> y, cl;
            for (const auto& st : now.strips) {
                if (st.surface != p || st.left) continue;
                y.push_back(std::abs(0.5 * (st.edgeA.y + st.edgeB.y)));  // from the middle of the plane, so the pieces of a wing join up
                cl.push_back(st.cl);
            }
            if (y.empty() || std::abs(y.back() - y.front()) < 1e-6) continue;  // a fin stands upright, so it has no place in this graph
            ImPlotSpec spec;
            spec.LineWeight = 2.0f;
            ImPlot::PlotLine(project.parts[static_cast<std::size_t>(p)].name.c_str(), y.data(), cl.data(), static_cast<int>(y.size()), spec);
        }
        ImPlot::EndPlot();
    }
    ImPlot::PopStyleVar();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Dialogs and shortcuts
// ---------------------------------------------------------------------------

void drawGuide(AppContext& ctx) {
    if (!ctx.showGuide) return;
    const float s = ctx.dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(560.0f * s, std::min(640.0f * s, 0.8f * vp->Size.y)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    static int shownTab = -1;
    if (!ImGui::Begin("Guide", &ctx.showGuide, ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        return;
    }
    // Darker colours in the light theme, so they can be read on white.
    const bool light = ctx.theme == ThemeKind::Light;
    const ImVec4 accent = light ? ImVec4(0.10f, 0.38f, 0.80f, 1.0f) : ImVec4(0.45f, 0.72f, 1.0f, 1.0f);
    const ImVec4 effect = light ? ImVec4(0.10f, 0.48f, 0.20f, 1.0f) : ImVec4(0.55f, 0.85f, 0.60f, 1.0f);
    if (ImGui::BeginTabBar("##guideTabs")) {
        const bool pick = shownTab != ctx.guideTab;
        if (ImGui::BeginTabItem("Every value", nullptr, pick && ctx.guideTab == 0 ? ImGuiTabItemFlags_SetSelected : 0)) {
            static ImGuiTextFilter filter;
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputTextWithHint("##find", "Search, e.g. camber, stall, drag", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf))) filter.Build();
            ImGui::BeginChild("##entries");
            const auto& entries = guideEntries();
            std::vector<std::string> groups;
            for (const GuideEntry& e : entries) {
                if (std::find(groups.begin(), groups.end(), e.group) == groups.end()) groups.emplace_back(e.group);
            }
            for (const std::string& g : groups) {
                std::vector<const GuideEntry*> shown;
                for (const GuideEntry& e : entries) {
                    if (g != e.group) continue;
                    const std::string all = std::string(e.group) + " " + e.name + " " + e.what + " " + e.effect;
                    if (filter.PassFilter(all.c_str())) shown.push_back(&e);
                }
                if (shown.empty()) continue;
                if (filter.IsActive()) ImGui::SetNextItemOpen(true);
                if (!ImGui::CollapsingHeader(g.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
                for (const GuideEntry* e : shown) {
                    ImGui::TextColored(accent, "%s", e->name);
                    ImGui::Indent(12.0f * s);
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(e->what);
                    if (e->effect[0] != '\0') ImGui::TextColored(effect, "%s", e->effect);
                    ImGui::PopTextWrapPos();
                    ImGui::Unindent(12.0f * s);
                    ImGui::Spacing();
                }
            }
            ImGui::EndChild();
            if (!pick) ctx.guideTab = 0;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Lift and drag tips", nullptr, pick && ctx.guideTab == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
            ImGui::BeginChild("##tips");
            for (const GuideTip& t : guideTips()) {
                ImGui::SeparatorText(t.goal);
                std::string how = t.how;
                std::size_t at = 0;
                while (at < how.size()) {
                    const std::size_t end = std::min(how.find('\n', at), how.size());
                    ImGui::Bullet();
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(how.c_str() + at, how.c_str() + end);
                    ImGui::PopTextWrapPos();
                    at = end + 1;
                }
            }
            ImGui::EndChild();
            if (!pick) ctx.guideTab = 1;
            ImGui::EndTabItem();
        }
        shownTab = ctx.guideTab;
        ImGui::EndTabBar();
    }
    ImGui::End();
}

namespace {

// Every key, for Help > Keyboard shortcuts. The documentation has the same list.
struct ShortcutLine {
    const char* group;
    const char* keys;
    const char* what;
};
constexpr ShortcutLine kShortcutList[] = {
    {"File", "Ctrl+N", "New design"},
    {"File", "Ctrl+O", "Open"},
    {"File", "Ctrl+S", "Save"},
    {"File", "Ctrl+Shift+S", "Save as"},
    {"File", "F12", "Save a screenshot"},
    {"Edit", "Ctrl+Z", "Undo"},
    {"Edit", "Ctrl+Y or Ctrl+Shift+Z", "Redo"},
    {"Edit", "Ctrl+X", "Cut the part"},
    {"Edit", "Ctrl+C", "Copy the part"},
    {"Edit", "Ctrl+V", "Paste, also into another design"},
    {"Edit", "Ctrl+D", "Duplicate the part"},
    {"Edit", "Ctrl+A", "Select all parts"},
    {"Edit", "Delete", "Delete what is selected"},
    {"3D editor", "Tab or Shift+Tab", "Select the next or previous part"},
    {"3D editor", "Up or Down", "Move the part forward or back"},
    {"3D editor", "Left or Right", "Move the part left or right"},
    {"3D editor", "Page Up or Page Down", "Move the part up or down"},
    {"3D editor", "Ctrl + those keys", "Move it 10 times as far"},
    {"3D editor", "M", "Mirror on or off"},
    {"3D editor", "H", "Handles on or off"},
    {"Views", "E", "3D Editor"},
    {"Views", "W", "Wind Tunnel and Tests"},
    {"Views", "1", "3D"},
    {"Views", "2 or 3", "Left or right side"},
    {"Views", "4 or 5", "Top or bottom"},
    {"Views", "6 or 7", "Nose or back"},
    {"Views", "F", "Fit the design in the view"},
    {"Wind tunnel", "Space", "Run or stop the test (live air: run or pause)"},
    {"Wind tunnel", "L", "Lines on or off"},
    {"Wind tunnel", "R", "Restart live air"},
    {"Help", "F1", "This list"},
};

void drawShortcutsWindow(AppContext& ctx) {
    if (ctx.showShortcuts) {
        ImGui::OpenPopup("Keyboard shortcuts");
        ctx.showShortcuts = false;
    }
    const float s = ctx.dpiScale;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, 0.92f * ImGui::GetMainViewport()->Size.y));
    if (!ImGui::BeginPopupModal("Keyboard shortcuts", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    // Two columns of groups, so it fits a small screen.
    const auto column = [&](std::initializer_list<const char*> groups) {
        ImGui::BeginGroup();
        for (const char* group : groups) {
            ImGui::TextDisabled("%s", group);
            if (ImGui::BeginTable(group, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit, ImVec2(480.0f * s, 0.0f))) {
                ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 170.0f * s);
                ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthFixed, 280.0f * s);
                for (const ShortcutLine& line : kShortcutList) {
                    if (std::string_view(line.group) != group) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(line.keys);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(line.what);
                }
                ImGui::EndTable();
            }
            ImGui::Spacing();
        }
        ImGui::EndGroup();
    };
    column({"File", "Edit"});
    ImGui::SameLine(0.0f, 20.0f * s);
    column({"3D editor", "Views", "Wind tunnel", "Help"});
    if (ImGui::Button("Close", ImVec2(120.0f * s, 0)) || (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_F1, false)) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

}  // namespace

void drawDialogs(AppContext& ctx) {
    if (ctx.showAbout) {
        ImGui::OpenPopup("About Aerowright");
        ctx.showAbout = false;
    }
    if (ctx.showGettingStarted) {
        ImGui::OpenPopup("Getting started");
        ctx.showGettingStarted = false;
    }
    const ImVec2 centre = ImGui::GetMainViewport()->GetCenter();

    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About Aerowright", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Aerowright %s", AEROWRIGHT_VERSION);
        ImGui::TextDisabled("Built %s", AEROWRIGHT_BUILD_DATE);
        ImGui::Spacing();
        ImGui::TextUnformatted("Wind tunnel simulator for airfoils and airframes.");
        ImGui::Separator();
        ImGui::TextDisabled("Graphics");
        ImGui::Text("%s", ctx.glRenderer.c_str());
        ImGui::Text("OpenGL %s", ctx.glVersion.c_str());
        ImGui::Separator();
        ImGui::TextDisabled("Physics in this build");
        ImGui::BulletText("International Standard Atmosphere (U.S. Standard Atmosphere 1976), 0 to 47 km");
        ImGui::BulletText("Sutherland's law for air viscosity");
        ImGui::BulletText("NACA 4-digit airfoils (Abbott & von Doenhoff, 1959)");
        ImGui::BulletText("Airfoil flow: Hess-Smith panel method");
        ImGui::BulletText("Skin friction and stall: Thwaites, Michel and Head's boundary layer, Squire-Young drag");
        ImGui::BulletText("Wings and whole planes: vortex lattice method, body and engine drag");
        ImGui::BulletText("Live air view: D3Q19 lattice Boltzmann on the GPU");
        ImGui::Separator();
        ImGui::TextDisabled("Open-source libraries");
        ImGui::TextUnformatted("GLFW, Dear ImGui, ImPlot, GLM, glad, stb, nlohmann/json, miniz.");
        ImGui::TextUnformatted("Licences: THIRD_PARTY_LICENSES.txt");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Getting started", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::BulletText("Airfoil section: one wing on its own.");
        ImGui::BulletText("Airframe section: a whole aircraft.");
        ImGui::BulletText("Left: the parts and their settings.");
        ImGui::BulletText("Middle: the wind tunnel and the 3D editor.");
        ImGui::BulletText("Right: the tests and their graphs.");
        ImGui::Spacing();
        ImGui::TextDisabled("Help > Tutorial shows each of them.");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    drawShortcutsWindow(ctx);

    // --- Save changes? (before New / Open / Exit throws away edits) ----------
    const float buttonW = 120.0f * ctx.dpiScale;
    if (ctx.openUnsavedPrompt) {
        ImGui::OpenPopup("Save changes?");
        ctx.openUnsavedPrompt = false;
    }
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::Text("Save the changes to \"%s\" first?", ctx.project.name.c_str());
        ImGui::TextDisabled("If you don't, the changes since the last save are lost.");
        ImGui::Spacing();
        if (ImGui::Button("Save", ImVec2(buttonW, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
            ctx.unsavedChoice = UnsavedChoice::Save;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't save", ImVec2(buttonW, 0))) {
            ctx.unsavedChoice = UnsavedChoice::DontSave;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(buttonW, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ctx.unsavedChoice = UnsavedChoice::Cancel;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // --- Restore unsaved work? (after a crash) --------------------------------
    // Throwing the copy away can't be undone, so it must not happen by accident. The buttons only
    // work after a moment, and Discard asks twice.
    static double recoveryStepShownAt = 0.0;
    static bool recoveryConfirmDiscard = false;
    constexpr double kRecoveryButtonDelay = 1.0;  // seconds
    if (ctx.openRecoveryPrompt) {
        ImGui::OpenPopup("Restore unsaved work?");
        ctx.openRecoveryPrompt = false;
        recoveryStepShownAt = ImGui::GetTime();
        recoveryConfirmDiscard = false;
    }
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Restore unsaved work?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const bool ready = ImGui::GetTime() - recoveryStepShownAt >= kRecoveryButtonDelay;
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34.0f);
        if (!recoveryConfirmDiscard) {
            ImGui::TextUnformatted(ctx.recoveryText.c_str());
        } else {
            ImGui::TextUnformatted("Delete the autosaved copy for good?");
            ImGui::TextDisabled("This can't be undone. The changes in it will be lost.");
        }
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        ImGui::BeginDisabled(!ready);
        if (!recoveryConfirmDiscard) {
            if (ImGui::Button("Restore", ImVec2(buttonW, 0))) {
                ctx.recoveryChoice = RecoveryChoice::Restore;
                ImGui::CloseCurrentPopup();
            }
            tooltip("Open the autosaved copy. Save it with File > Save to keep it.");
            ImGui::SameLine();
            if (ImGui::Button("Discard...", ImVec2(buttonW, 0))) {
                recoveryConfirmDiscard = true;
                recoveryStepShownAt = ImGui::GetTime();  // so a double click can't answer both questions
            }
            tooltip("Delete the autosaved copy and start with the sample wing (asks again first).");
        } else {
            if (ImGui::Button("Keep it", ImVec2(buttonW, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                recoveryConfirmDiscard = false;
                recoveryStepShownAt = ImGui::GetTime();
            }
            tooltip("Go back without deleting anything.");
            ImGui::SameLine();
            if (ImGui::Button("Delete", ImVec2(buttonW, 0))) {
                ctx.recoveryChoice = RecoveryChoice::Discard;
                recoveryConfirmDiscard = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }

    // --- Messages (errors when opening or saving) -----------------------------
    if (ctx.openMessage) {
        ImGui::OpenPopup("##message");
        ctx.openMessage = false;
    }
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("##message", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted(ctx.messageTitle.c_str());
        ImGui::Separator();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34.0f);
        ImGui::TextUnformatted(ctx.messageText.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(buttonW, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void handleShortcuts(AppContext& ctx) {
    const ImGuiIO& io = ImGui::GetIO();
    ctx.nudging = false;
    // Not while typing, and not behind a menu or a dialog.
    if (io.WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
    const auto pressed = [](ImGuiKey key, bool repeat = false) { return ImGui::IsKeyPressed(key, repeat); };
    // Keeps a key for the app, so it doesn't also press the last button again.
    const auto own = [](ImGuiKey key) { ImGui::SetKeyOwner(key, ImGui::GetID("##shortcuts")); };
    auto& parts = ctx.project.parts;
    const bool inEditor = ctx.editorShown && ctx.editorActive && !io.KeyAlt;

    if (io.KeyCtrl && !io.KeyAlt) {
        if (pressed(ImGuiKey_N)) {
            ctx.showHome = true;
            ctx.homeCard = 3;
        }
        if (pressed(ImGuiKey_O)) ctx.fileRequest = FileAction::Open;
        if (pressed(ImGuiKey_S)) ctx.fileRequest = io.KeyShift ? FileAction::SaveAs : FileAction::Save;
        if (pressed(ImGuiKey_Z, true)) {
            if (io.KeyShift) ctx.redo();
            else ctx.undo();
        }
        if (pressed(ImGuiKey_Y, true)) ctx.redo();
        if (!io.KeyShift && ctx.dragHandle < 0) {
            if (pressed(ImGuiKey_X)) cutPart(ctx);
            if (pressed(ImGuiKey_C)) copyPart(ctx);
            if (pressed(ImGuiKey_V)) pasteCopied(ctx);
            if (pressed(ImGuiKey_D)) duplicatePart(ctx);
            if (pressed(ImGuiKey_A)) ctx.wholeSelected = !parts.empty();
        }
    }

    // The 3D editor: arrows and Page Up / Down move the part, Tab picks another.
    if (inEditor && !parts.empty() && ctx.dragHandle < 0) {
        static constexpr struct {
            ImGuiKey key;
            double x, y, z;  // back, right, up
        } kMoves[] = {{ImGuiKey_UpArrow, -1, 0, 0}, {ImGuiKey_DownArrow, 1, 0, 0}, {ImGuiKey_LeftArrow, 0, -1, 0},
                      {ImGuiKey_RightArrow, 0, 1, 0}, {ImGuiKey_PageUp, 0, 0, 1}, {ImGuiKey_PageDown, 0, 0, -1}};
        ctx.selectedPart = std::clamp(ctx.selectedPart, 0, static_cast<int>(parts.size()) - 1);
        const double step = nudgeStep(ctx.results) * (io.KeyCtrl ? 10.0 : 1.0);
        for (const auto& m : kMoves) {
            own(m.key);
            if (ctx.wholeSelected || io.KeyShift) continue;
            ctx.nudging |= ImGui::IsKeyDown(m.key);
            if (!pressed(m.key, true)) continue;
            nudgePart(parts[static_cast<std::size_t>(ctx.selectedPart)], step * glm::dvec3(m.x, m.y, m.z));
            ctx.markEdited();
        }
        own(ImGuiKey_Tab);
        if (!io.KeyCtrl && pressed(ImGuiKey_Tab, true)) {
            const int n = static_cast<int>(parts.size());
            ctx.selectedPart = ctx.wholeSelected ? 0 : (ctx.selectedPart + (io.KeyShift ? n - 1 : 1)) % n;
            ctx.wholeSelected = false;
        }
    }

    if (io.KeyCtrl || io.KeyAlt || io.KeyShift) return;
    if (pressed(ImGuiKey_F1)) ctx.showShortcuts = true;
    if (pressed(ImGuiKey_F12)) ctx.screenshotRequested = true;
    if (pressed(ImGuiKey_Delete) && ctx.dragHandle < 0) deletePart(ctx);
    if (pressed(ImGuiKey_E)) {
        ctx.panels.viewport = true;
        ctx.focusPanel = kViewportWindow;
    }
    if (pressed(ImGuiKey_W)) openTunnel(ctx);
    if (pressed(ImGuiKey_F)) ctx.fitCameraSmoothly = ctx.fitTunnelCamera = true;
    if (ctx.editorShown && ctx.dragHandle < 0) {
        if (pressed(ImGuiKey_M)) mirrorPart(ctx);
        if (pressed(ImGuiKey_H)) ctx.showHandles = !ctx.showHandles;
    }

    // 1 to 7: look from the same sides in the 3D editor and in the tunnel.
    static constexpr ViewAngles kSides[7] = {views::kIsometric, views::kLeft, views::kRight, views::kTop, views::kBottom, views::kFront, views::kBack};
    const bool forEditor = ctx.editorShown && (!ctx.tunnelShown || ctx.editorActive);
    for (int i = 0; i < 7; ++i) {
        if (!pressed(static_cast<ImGuiKey>(ImGuiKey_1 + i)) && !pressed(static_cast<ImGuiKey>(ImGuiKey_Keypad1 + i))) continue;
        if (forEditor) {
            ctx.camera.lookFrom(kSides[i]);
        } else if (ctx.tunnelShown && ctx.project.kind == DesignKind::Airframe) {
            ctx.tunnel3d = i == 0;
            if (i > 0) ctx.tunnelView = i - 1;
        }
    }

    if (ctx.showTunnel) {
        own(ImGuiKey_Space);
        if (pressed(ImGuiKey_Space)) {
            if (ctx.tunnelLive && ctx.project.kind == DesignKind::Airfoil) runLiveAir(ctx);
            else runOrStopTest(ctx);
        }
    }
    if (ctx.tunnelShown && pressed(ImGuiKey_L) && !ctx.tunnelLive) {
        ctx.project.tunnel.lines = !ctx.project.tunnel.lines;
        ctx.markEdited();
    }
    if (pressed(ImGuiKey_R) && ctx.tunnel && ctx.tunnelLive) ctx.tunnelRestart = true;
}

}  // namespace aw::ui
