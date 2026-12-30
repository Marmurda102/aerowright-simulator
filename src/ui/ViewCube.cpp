#include "ui/ViewCube.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/glm.hpp>
#include <imgui.h>

#include "app/App.h"

namespace aw::ui {
namespace {

// One side of the cube: the way it faces, and the way its name reads.
struct Side {
    const char* name;
    glm::vec3 out, right, up;
};
constexpr int kSides = 6;
const std::array<Side, kSides>& sides() {
    static const std::array<Side, kSides> s = {{
        {"Front", {-1, 0, 0}, {0, -1, 0}, {0, 0, 1}},
        {"Back", {1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
        {"Left", {0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {"Right", {0, 1, 0}, {-1, 0, 0}, {0, 0, 1}},
        {"Top", {0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
        {"Bottom", {0, 0, -1}, {1, 0, 0}, {0, -1, 0}},
    }};
    return s;
}

// The view from this side, edge or corner.
ViewAngles anglesFrom(const glm::vec3& from) {
    if (std::abs(from.x) < 0.01f && std::abs(from.y) < 0.01f) return from.z > 0.0f ? views::kTop : views::kBottom;
    const glm::vec3 d = glm::normalize(from);
    return {glm::degrees(std::atan2(-d.y, -d.x)), glm::degrees(std::asin(std::clamp(d.z, -1.0f, 1.0f)))};
}

bool insideQuad(const ImVec2* q, ImVec2 p) {
    bool pos = false, neg = false;
    for (int i = 0; i < 4; ++i) {
        const ImVec2 a = q[i], b = q[(i + 1) % 4];
        const float e = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        pos |= e > 0.0f;
        neg |= e < 0.0f;
    }
    return !(pos && neg);
}

// A small round button. kind 0 = an arrow (dir 0 up, 1 right, 2 down, 3 left).
bool arrowButton(const char* id, ImVec2 centre, float r, int dir, bool light) {
    ImGui::SetCursorScreenPos(ImVec2(centre.x - r, centre.y - r));
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(2.0f * r, 2.0f * r));
    const bool hot = ImGui::IsItemHovered();
    const ImU32 colour = hot ? ImGui::GetColorU32(ImGuiCol_CheckMark) : light ? IM_COL32(120, 126, 138, 255) : IM_COL32(150, 156, 168, 255);
    const float a = 0.62f * r;
    ImVec2 p[3] = {{0.0f, -a}, {a, 0.55f * a}, {-a, 0.55f * a}};
    for (ImVec2& v : p) {
        for (int k = 0; k < dir; ++k) v = ImVec2(-v.y, v.x);  // a quarter turn clockwise on screen
        v = ImVec2(centre.x + v.x, centre.y + v.y);
    }
    ImGui::GetWindowDrawList()->AddTriangleFilled(p[0], p[1], p[2], colour);
    return pressed;
}

void help(const char* text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", text);
}

// The middle and size of one part, or of the whole design (part = -1).
void designSphere(const AppContext& ctx, int part, glm::vec3& centre, float& radius) {
    glm::vec3 lo(1e9f), hi(-1e9f);
    const Mesh& mesh = ctx.results.wingMesh;
    std::size_t from = 0, to = mesh.indices.size();
    if (part >= 0 && part < static_cast<int>(ctx.results.partTriangles.size())) {
        from = ctx.results.partTriangles[static_cast<std::size_t>(part)].first;
        to = std::min<std::size_t>(to, from + ctx.results.partTriangles[static_cast<std::size_t>(part)].second);
    }
    for (std::size_t k = from; k < to; ++k) {
        lo = glm::min(lo, mesh.positions[mesh.indices[k]]);
        hi = glm::max(hi, mesh.positions[mesh.indices[k]]);
    }
    if (from >= to) return;
    centre = 0.5f * (lo + hi);
    radius = 0.5f * glm::length(hi - lo);
}

// The menu behind the small cube: views, drawing styles, and what to show.
void optionsMenu(AppContext& ctx) {
    OrbitCamera& cam = ctx.camera;
    SceneOptions& o = ctx.sceneOptions;
    if (ImGui::MenuItem("Isometric")) cam.lookFrom(views::kIsometric);
    if (ImGui::MenuItem("Dimetric")) cam.lookFrom(views::kDimetric);
    if (ImGui::MenuItem("Trimetric")) cam.lookFrom(views::kTrimetric);
    if (ImGui::BeginMenu("Straight on")) {
        if (ImGui::MenuItem("Front")) cam.lookFrom(views::kFront);
        if (ImGui::MenuItem("Back")) cam.lookFrom(views::kBack);
        if (ImGui::MenuItem("Left")) cam.lookFrom(views::kLeft);
        if (ImGui::MenuItem("Right")) cam.lookFrom(views::kRight);
        if (ImGui::MenuItem("Top")) cam.lookFrom(views::kTop);
        if (ImGui::MenuItem("Bottom")) cam.lookFrom(views::kBottom);
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Previous view", nullptr, false, cam.hasPrevious())) cam.previous();
    if (ImGui::MenuItem("Zoom to fit", "F")) ctx.fitCameraSmoothly = true;
    if (ImGui::MenuItem("Zoom to selected part", nullptr, false, !ctx.project.parts.empty())) {
        glm::vec3 centre(0.0f);
        float radius = 0.0f;
        designSphere(ctx, ctx.selectedPart, centre, radius);
        if (radius > 0.0f) cam.fit(centre, radius, true);
    }
    ImGui::Separator();
    ImGui::MenuItem("Perspective view", nullptr, &cam.perspective);
    ImGui::Separator();
    const auto style = [&](const char* name, DrawStyle value) {
        if (ImGui::MenuItem(name, nullptr, o.style == value)) o.style = value;
    };
    style("Shaded with edges", DrawStyle::ShadedEdges);
    style("Shaded", DrawStyle::Shaded);
    style("Hidden edges removed", DrawStyle::HiddenRemoved);
    style("Wireframe", DrawStyle::Wireframe);
    ImGui::Separator();
    ImGui::MenuItem("High quality", nullptr, &o.highQuality);
    help("Smoother edges. Turn off if the 3D view feels slow.");
    ImGui::MenuItem("Section view", nullptr, &o.section);
    help("Cut the design open along its length to see its airfoils and inside.");
    if (o.section) {
        float pct = 100.0f * o.sectionAt;
        ImGui::SetNextItemWidth(150.0f * ctx.dpiScale);
        if (ImGui::SliderFloat("##cutAt", &pct, -100.0f, 100.0f, "Cut at %.0f%%")) o.sectionAt = pct / 100.0f;
        help("0% = down the middle, 100% = the right wing tip, -100% = the left.");
    }
    ImGui::Separator();
    ImGui::MenuItem("Grid", nullptr, &o.showGrid);
    ImGui::MenuItem("Axes", nullptr, &o.showAxes);
    ImGui::MenuItem("Wind arrows", nullptr, &o.showWind);
}

}  // namespace

void drawViewCube(AppContext& ctx, ImVec2 lo, ImVec2 hi) {
    const float s = ctx.dpiScale;
    const bool light = ctx.theme == ThemeKind::Light;
    if (hi.x - lo.x < 260.0f * s || hi.y - lo.y < 230.0f * s) return;  // no room
    OrbitCamera& cam = ctx.camera;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::PushID("viewCube");

    const float half = 27.0f * s;            // half the cube's side
    const float reach = 1.75f * half;        // the round area it turns in
    const ImVec2 c(hi.x - reach - 30.0f * s, lo.y + reach + 26.0f * s);

    const glm::mat4 v = cam.view();
    const auto turn = [&](const glm::vec3& p) { return glm::vec3(v * glm::vec4(p, 0.0f)); };  // x right, y up, z towards you
    const auto screen = [&](const glm::vec3& p) {
        const glm::vec3 q = turn(p);
        return ImVec2(c.x + q.x * half, c.y - q.y * half);
    };

    // A drag turns the view, and a click goes to what is under the mouse.
    ImGui::SetCursorScreenPos(ImVec2(c.x - reach, c.y - reach));
    ImGui::InvisibleButton("##cube", ImVec2(2.0f * reach, 2.0f * reach));
    const bool hovered = ImGui::IsItemHovered();
    static bool dragged = false;
    if (ImGui::IsItemActivated()) dragged = false;
    if (ImGui::IsItemActive()) {
        const ImVec2 d = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
        if (!dragged && std::abs(d.x) + std::abs(d.y) > 4.0f * s) {
            dragged = true;
            cam.remember();
        }
        // The cube is small, so it turns a bit faster than the view itself.
        if (dragged) cam.orbit(1.8f * io.MouseDelta.x / s, 1.8f * io.MouseDelta.y / s);
    }
    const bool clicked = ImGui::IsItemDeactivated() && !dragged;

    // Which side, edge or corner is under the mouse. Each side is split into 3 x 3 boxes: the
    // outer ones are the edges and corners.
    constexpr float kEdge = 0.56f;  // where the edge boxes start
    const float cuts[4] = {-1.0f, -kEdge, kEdge, 1.0f};
    glm::vec3 hot(0.0f);
    if ((hovered && !ImGui::IsItemActive()) || clicked) {
        for (const Side& side : sides()) {
            if (turn(side.out).z < 0.02f) continue;
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    const auto at = [&](int a, int b) { return screen(side.out + side.right * cuts[a] + side.up * cuts[b]); };
                    const ImVec2 q[4] = {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
                    if (insideQuad(q, io.MousePos)) hot = side.out + side.right * static_cast<float>(i - 1) + side.up * static_cast<float>(j - 1);
                }
            }
        }
    }
    const bool any = glm::dot(hot, hot) > 0.5f;
    if (clicked && any) cam.lookFrom(anglesFrom(hot));

    // The axes, from the cube's far lower corner: x back, y right, z up.
    struct Axis {
        glm::vec3 d;
        ImU32 colour;
        const char* name;
    };
    const Axis axes[3] = {{{1, 0, 0}, IM_COL32(214, 66, 66, 255), "X"}, {{0, 1, 0}, IM_COL32(62, 160, 74, 255), "Y"}, {{0, 0, 1}, IM_COL32(62, 116, 226, 255), "Z"}};
    const glm::vec3 corner(-1.08f, -1.08f, -1.08f);
    const auto drawAxes = [&](bool front) {
        for (const Axis& a : axes) {
            const glm::vec3 tip = corner + a.d * 2.35f;
            if ((turn(corner + a.d * 1.1f).z > 0.0f) != front) continue;
            const ImVec2 p0 = screen(corner), p1 = screen(tip);
            dl->AddLine(p0, p1, a.colour, 1.6f * s);
            if (std::hypot(p1.x - p0.x, p1.y - p0.y) < 12.0f * s) continue;  // pointing at you: no room for a letter
            const ImVec2 sz = ImGui::CalcTextSize(a.name);
            const ImVec2 q = screen(corner + a.d * 2.62f);
            dl->AddText(ImVec2(q.x - 0.5f * sz.x, q.y - 0.5f * sz.y), a.colour, a.name);
        }
    };
    drawAxes(false);

    // The sides that face us, each a little lighter or darker.
    const ImU32 outline = light ? IM_COL32(120, 126, 138, 255) : IM_COL32(20, 22, 27, 255);
    const ImU32 textColour = light ? IM_COL32(52, 58, 70, 255) : IM_COL32(228, 232, 240, 255);
    const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    for (const Side& side : sides()) {
        const float facing = turn(side.out).z;
        if (facing < 0.02f) continue;
        const auto at = [&](float a, float b) { return screen(side.out + side.right * a + side.up * b); };
        const float shade = 0.82f + 0.18f * facing;
        const ImU32 fill = light ? IM_COL32(static_cast<int>(250 * shade), static_cast<int>(251 * shade), static_cast<int>(254 * shade), 245)
                                 : IM_COL32(static_cast<int>(78 * shade), static_cast<int>(84 * shade), static_cast<int>(96 * shade), 245);
        dl->AddQuadFilled(at(-1, -1), at(1, -1), at(1, 1), at(-1, 1), fill);
        if (any) {
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    const glm::vec3 cell = side.out + side.right * static_cast<float>(i - 1) + side.up * static_cast<float>(j - 1);
                    if (glm::length(cell - hot) > 0.1f) continue;
                    dl->AddQuadFilled(at(cuts[i], cuts[j]), at(cuts[i + 1], cuts[j]), at(cuts[i + 1], cuts[j + 1]), at(cuts[i], cuts[j + 1]),
                                      ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, 0.45f)));
                }
            }
        }
        dl->AddQuad(at(-1, -1), at(1, -1), at(1, 1), at(-1, 1), outline, 1.2f * s);
        if (facing < 0.22f) continue;
        // The name on the side: written flat first, and then every letter is moved onto the cube.
        ImGui::PushFont(nullptr, 15.5f);
        const ImVec2 sz = ImGui::CalcTextSize(side.name);
        const int before = dl->VtxBuffer.Size;
        dl->AddText(c, textColour, side.name);  // (it has to be inside the picture, or nothing is written)
        for (int k = before; k < dl->VtxBuffer.Size; ++k) {
            ImDrawVert& vert = dl->VtxBuffer[k];
            vert.pos = at((vert.pos.x - c.x - 0.5f * sz.x) / half, -(vert.pos.y - c.y - 0.5f * sz.y) / half);
        }
        ImGui::PopFont();
    }
    drawAxes(true);

    // The arrows around it: an eighth of a turn each.
    const float ar = 7.5f * s, off = reach + 8.0f * s;
    if (arrowButton("##up", ImVec2(c.x, c.y - off), ar, 0, light)) cam.lookFrom({cam.yaw, std::min(90.0f, cam.pitch + 45.0f)});
    if (arrowButton("##right", ImVec2(c.x + off, c.y), ar, 1, light)) cam.lookFrom({cam.yaw + 45.0f, cam.pitch});
    if (arrowButton("##down", ImVec2(c.x, c.y + off), ar, 2, light)) cam.lookFrom({cam.yaw, std::max(-90.0f, cam.pitch - 45.0f)});
    if (arrowButton("##left", ImVec2(c.x - off, c.y), ar, 3, light)) cam.lookFrom({cam.yaw - 45.0f, cam.pitch});

    // Below it: Fit, and a menu with options.
    const float bh = ImGui::GetFrameHeight(), fitW = 40.0f * s, menuW = 46.0f * s, gap = 6.0f * s;
    const ImVec2 row(c.x - 0.5f * (fitW + gap + menuW), c.y + off + 14.0f * s);
    ImGui::SetCursorScreenPos(row);
    if (ImGui::Button("Fit", ImVec2(fitW, bh))) ctx.fitCameraSmoothly = true;
    help("Frame the whole design (F).");
    ImGui::SetCursorScreenPos(ImVec2(row.x + fitW + gap, row.y));
    if (ImGui::Button("##options", ImVec2(menuW, bh))) ImGui::OpenPopup("##cameraOptions");
    help("Camera and render options");
    {
        const ImVec2 b = ImGui::GetItemRectMin();
        const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
        const ImVec2 m(b.x + 0.36f * menuW, b.y + 0.5f * bh);
        const float r = 0.33f * bh, dx = 0.87f * r;
        const ImVec2 top(m.x, m.y - r), bottom(m.x, m.y + r), ul(m.x - dx, m.y - 0.5f * r), ur(m.x + dx, m.y - 0.5f * r), ll(m.x - dx, m.y + 0.5f * r),
            lr(m.x + dx, m.y + 0.5f * r);
        dl->AddQuadFilled(top, ur, m, ul, ImGui::GetColorU32(ImGuiCol_CheckMark, 0.55f));
        const ImVec2 rim[6] = {top, ur, lr, bottom, ll, ul};
        dl->AddPolyline(rim, 6, ink, ImDrawFlags_Closed, 1.2f * s);
        dl->AddLine(m, ul, ink, 1.2f * s);
        dl->AddLine(m, ur, ink, 1.2f * s);
        dl->AddLine(m, bottom, ink, 1.2f * s);
        const ImVec2 t(b.x + 0.76f * menuW, m.y);
        dl->AddTriangleFilled(ImVec2(t.x - 4.0f * s, t.y - 2.0f * s), ImVec2(t.x + 4.0f * s, t.y - 2.0f * s), ImVec2(t.x, t.y + 3.0f * s), ink);
    }
    if (ImGui::BeginPopup("##cameraOptions")) {
        optionsMenu(ctx);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

}  // namespace aw::ui
