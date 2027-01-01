#include "ui/Home.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <cstdio>
#include <string>
#include <vector>

#include <glad/gl.h>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include "app/App.h"
#include "app/Version.h"
#include "platform/FileDialog.h"
#include "platform/Paths.h"
#include "ui/Layout.h"

namespace aw::ui {
namespace {

ImU32 rgba(float r, float g, float b, float a = 1.0f) { return ImGui::GetColorU32(ImVec4(r, g, b, a)); }

// The flying wing on the home screen, built once.
const Mesh& homeWing() {
    static Mesh mesh;
    if (mesh.positions.empty()) {
        Project p = presetFlyingWing();
        p.airfoilPointsPerSide = 41;
        for (Part& part : p.parts) part.wing.spanStations = std::min(part.wing.spanStations, 8);
        mesh = evaluate(p).wingMesh;
    }
    return mesh;
}

// ---- The sky on the home screen. The app makes this picture itself when it starts, in the
// background. No picture file is needed.

constexpr int kSkyW = 1280, kSkyH = 720;

float hash2(int x, int y) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

float valueNoise(float x, float y) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const float a = hash2(ix, iy), b = hash2(ix + 1, iy), c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
    return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
}

float fbm(float x, float y, int octaves) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(x, y);
        norm += amp;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f + 9.7f;
        amp *= 0.5f;
    }
    return sum / norm;
}

float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The picture's pixels, from the top row down. The clouds lie on a flat layer: big overhead, and
// smaller towards the horizon.
std::vector<std::uint8_t> makeSkyPixels() {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(kSkyW) * kSkyH * 4);
    const float horizon = 1.02f;  // just below the bottom edge
    for (int j = 0; j < kSkyH; ++j) {
        const float v = (j + 0.5f) / kSkyH;
        const float depth = 1.0f / (horizon - v + 0.18f);  // how far away this part of the cloud layer is
        // Sky: deep blue overhead to pale near the horizon.
        const float g = std::pow(v, 1.4f);
        const float skyR = 0.16f + 0.52f * g, skyG = 0.38f + 0.44f * g, skyB = 0.72f + 0.24f * g;
        for (int i = 0; i < kSkyW; ++i) {
            const float u = (i + 0.5f) / kSkyW;
            const float x = (u - 0.5f) * depth * 2.6f * (static_cast<float>(kSkyW) / kSkyH), y = depth * 2.2f;
            const float wx = x + 0.9f * (fbm(x * 0.5f + 3.1f, y * 0.5f, 3) - 0.5f);
            const float wy = y + 0.9f * (fbm(x * 0.5f, y * 0.5f + 7.3f, 3) - 0.5f);
            const float n = fbm(wx, wy, 6);
            const float cover = smooth(0.50f, 0.68f, n);  // how much cloud is here
            float r = skyR, gg = skyG, b = skyB;
            // Sun glow, top right.
            const float du = u - 0.80f, dv = (v - 0.10f) * 0.56f;
            const float sun = std::exp(-(du * du + dv * dv) * 18.0f);
            r += 0.35f * sun;
            gg += 0.30f * sun;
            b += 0.18f * sun;
            if (cover > 0.0f) {
                // Clouds are darker on the side away from the sun.
                const float ahead = fbm(wx + 0.06f, wy - 0.10f, 6);
                const float lit = std::clamp(0.80f + (n - ahead) * 5.0f - (n - 0.6f) * 0.9f, 0.45f, 1.05f);
                const float cr = 0.58f + 0.44f * lit, cg = 0.62f + 0.40f * lit, cb = 0.70f + 0.32f * lit;
                const float haze = smooth(0.55f, 1.0f, v) * 0.45f;  // far clouds fade into the haze
                const float a = cover * (1.0f - haze);
                r += (cr - r) * a;
                gg += (cg - gg) * a;
                b += (cb - b) * a;
            }
            std::uint8_t* o = &px[(static_cast<std::size_t>(j) * kSkyW + i) * 4];
            o[0] = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
            o[1] = static_cast<std::uint8_t>(std::clamp(gg, 0.0f, 1.0f) * 255.0f + 0.5f);
            o[2] = static_cast<std::uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);
            o[3] = 255;
        }
    }
    return px;
}

// The sky as a picture, or 0 while it is still being made.
unsigned skyTexture() {
    static std::future<std::vector<std::uint8_t>> job = std::async(std::launch::async, makeSkyPixels);
    static GLuint tex = 0;
    if (tex == 0 && job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto px = job.get();
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSkyW, kSkyH, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    return tex;
}

void drawSky(ImDrawList* dl, ImVec2 lo, ImVec2 hi) {
    const float w = hi.x - lo.x, h = hi.y - lo.y;
    if (const unsigned tex = skyTexture()) {
        // Fill the window: cut the picture to fit instead of stretching it.
        const float pictureAspect = static_cast<float>(kSkyW) / kSkyH, aspect = w / std::max(h, 1.0f);
        ImVec2 uv0(0, 0), uv1(1, 1);
        if (aspect > pictureAspect) {
            const float keep = pictureAspect / aspect;
            uv0.y = 0.0f;
            uv1.y = keep;  // keep the top (sky), crop the bottom
        } else {
            const float keep = aspect / pictureAspect;
            uv0.x = 0.5f - 0.5f * keep;
            uv1.x = 0.5f + 0.5f * keep;
        }
        // The clouds drift a little, very slowly.
        const float t = static_cast<float>(ImGui::GetTime()), zoom = 0.93f;
        const ImVec2 size((uv1.x - uv0.x) * zoom, (uv1.y - uv0.y) * zoom);
        const ImVec2 spare((uv1.x - uv0.x) - size.x, (uv1.y - uv0.y) - size.y);
        uv0.x += spare.x * (0.5f + 0.5f * std::sin(0.035f * t));
        uv0.y += spare.y * (0.5f + 0.5f * std::sin(0.023f * t + 1.0f));
        uv1 = ImVec2(uv0.x + size.x, uv0.y + size.y);
        dl->AddImage(static_cast<ImTextureID>(tex), lo, hi, uv0, uv1);
    } else {
        const ImU32 top = rgba(0.16f, 0.38f, 0.72f), horizon = rgba(0.66f, 0.82f, 0.96f);
        dl->AddRectFilledMultiColor(lo, hi, top, top, horizon, horizon);
    }
}

// A smooth random value between -1 and 1, which changes `rate` times a second.
float wander(float t, float rate, float seed) { return 2.0f * valueNoise(t * rate, seed * 17.3f + 0.5f) - 1.0f; }

// The wing in rough air. Gusts tilt it and move it up and down, and the wind streams past it and
// curls behind the tips.
void drawWing(AppContext& ctx, ImDrawList* dl, ImVec2 centre, float scale) {
    const Mesh& mesh = homeWing();
    if (mesh.indices.empty() || !ctx.homePicture) return;
    static bool sent = false;
    static glm::vec3 mid(0.0f);
    static float span = 1.0f;
    if (!sent) {
        sent = true;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const auto& p : mesh.positions) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        mid = 0.5f * (lo + hi);
        span = std::max(hi.y - lo.y, 1e-3f);
        ctx.homePicture->setMesh(mesh);
    }
    const float t = static_cast<float>(ImGui::GetTime()) + 40.0f, s = ctx.dpiScale;
    // Slow waves, quicker gusts, and a little shaking on top.
    const float bank = 11.0f * wander(t, 0.30f, 1.0f) + 3.5f * wander(t, 1.1f, 2.0f) + 0.7f * wander(t, 4.0f, 3.0f);
    const float pitch = -4.0f + 3.5f * wander(t, 0.35f, 4.0f) + 1.3f * wander(t, 1.5f, 5.0f) + 0.3f * wander(t, 4.5f, 6.0f);
    const float heave = 0.050f * wander(t, 0.40f, 7.0f) + 0.012f * wander(t, 1.6f, 8.0f);
    constexpr float kHeading = -40.0f;  // flying past, partly side on
    const float heading = kHeading + 8.0f * wander(t, 0.16f, 9.0f) + 1.2f * wander(t, 1.2f, 10.0f);

    const glm::vec3 camPos(-1.5f, -0.45f, 2.35f);
    const glm::mat4 toCard = glm::perspective(glm::radians(35.0f), 1.0f, 0.05f, 20.0f) * glm::lookAt(camPos, glm::vec3(0.0f), glm::vec3(0, 0, 1));
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, heave));
    m = glm::rotate(m, glm::radians(heading), glm::vec3(0, 0, 1));
    m = glm::rotate(m, glm::radians(bank), glm::vec3(1, 0, 0));
    m = glm::rotate(m, glm::radians(pitch), glm::vec3(0, 1, 0));
    m = glm::scale(m, glm::vec3(1.0f / span));
    m = glm::translate(m, -mid);

    // The wind: lines that stream back past the wing, faster in a gust.
    static double travelled = 0.0;
    travelled += static_cast<double>(std::min(ImGui::GetIO().DeltaTime, 0.05f)) * (0.85 + 0.30 * static_cast<double>(wander(t, 0.5f, 11.0f)));
    const glm::mat3 along = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(kHeading), glm::vec3(0, 0, 1)));
    const auto airAt = [&](float x, float y, float z, float seed) {
        // Round the wing: pushed up over it and down under it...
        const float near = std::exp(-(x * x) / 0.075f) * smooth(0.62f, 0.40f, std::abs(y));
        z += (z >= 0.0f ? 0.085f : -0.085f) * near * std::exp(-std::abs(z) / 0.12f);
        // ... and curling up behind each tip.
        if (x > 0.05f) {
            for (const float side : {-1.0f, 1.0f}) {
                const float dy = y - side * 0.49f, r2 = dy * dy + z * z;
                const float turn = side * 7.0f * (x - 0.05f) * std::exp(-r2 / 0.016f);
                const float cs = std::cos(turn), sn = std::sin(turn);
                y = side * 0.49f + dy * cs - z * sn;
                z = dy * sn + z * cs;
            }
        }
        // Rough air.
        z += 0.020f * wander(x - static_cast<float>(travelled), 2.6f, seed) + 0.6f * heave;
        y += 0.012f * wander(x - static_cast<float>(travelled), 2.1f, seed + 50.0f);
        return along * glm::vec3(x, y, z);
    };
    const auto project = [&](const glm::vec3& p) {
        const glm::vec4 c = toCard * glm::vec4(p, 1.0f);
        return ImVec2(centre.x + c.x / c.w * scale, centre.y - c.y / c.w * scale);
    };
    constexpr int kStreaks = 130, kPoints = 14;
    constexpr float kFrom = -1.25f, kTo = 1.45f;
    const auto drawStreaks = [&](bool over) {
        for (int i = 0; i < kStreaks; ++i) {
            const float seed = static_cast<float>(i);
            // Every third one runs close to a tip, to show the curl.
            const float y = i % 3 == 0 ? (i % 2 == 0 ? 1.0f : -1.0f) * (0.42f + 0.14f * hash2(i, 3)) : -0.85f + 1.7f * hash2(i, 1);
            const float z = i % 3 == 0 ? -0.07f + 0.14f * hash2(i, 2) : -0.26f + 0.52f * hash2(i, 2);
            if ((z >= 0.0f) != over) continue;  // seen from above: the air under the wing goes behind it
            const float lengthOf = 0.16f + 0.20f * hash2(i, 4), way = kTo - kFrom + lengthOf;
            const float head = kFrom + static_cast<float>(std::fmod(travelled * (0.85 + 0.3 * static_cast<double>(hash2(i, 5))) + static_cast<double>(hash2(i, 6) * way), static_cast<double>(way)));
            ImVec2 before = project(airAt(head, y, z, seed));
            for (int k = 1; k < kPoints; ++k) {
                const float f = static_cast<float>(k) / static_cast<float>(kPoints - 1);
                const float x = head - f * lengthOf;
                const ImVec2 to = project(airAt(x, y, z, seed));
                const float ends = smooth(kFrom, kFrom + 0.35f, x) * smooth(kTo, kTo - 0.45f, x);
                const float clear = smooth(centre.y - 0.72f * scale, centre.y - 0.45f * scale, to.y);  // not across the title
                dl->AddLine(before, to, rgba(1.0f, 1.0f, 1.0f, 0.50f * (1.0f - f) * ends * clear), (1.7f - 0.9f * f) * s);
                before = to;
            }
        }
    };
    drawStreaks(false);
    const float fb = ImGui::GetIO().DisplayFramebufferScale.x;
    const int px = std::max(16, static_cast<int>(2.0f * scale * fb));
    ctx.homePicture->render(px, px, toCard * m, m, glm::normalize(glm::vec3(-0.35f, -0.3f, 1.0f)), camPos, ModelPicture::Look::Stealth);
    if (ctx.homePicture->ready()) {
        dl->AddImage(static_cast<ImTextureID>(ctx.homePicture->texture()), ImVec2(centre.x - scale, centre.y - scale),
                     ImVec2(centre.x + scale, centre.y + scale), ImVec2(0, 1), ImVec2(1, 0));
    }
    drawStreaks(true);
}

// A line of text in the middle, with a soft shadow below it like on the website. Gives back its
// height.
float titleText(ImDrawList* dl, ImFont* font, float size, float x, float y, float shadow, float alpha, const char* text) {
    ImGui::PushFont(font, size);
    const float width = ImGui::CalcTextSize(text).x;
    const auto draw = [&](float dx, float dy, ImU32 colour) {
        dl->AddText(ImVec2(std::floor(x - 0.5f * width) + dx, std::floor(y) + dy), colour, text);
    };
    // The soft shadow: many faint copies, fainter further out.
    constexpr int kReach = 3;
    const auto weight = [](int i, int j) { return std::exp(-static_cast<float>(i * i + j * j) / 4.5f); };
    float sum = 0.0f;
    for (int i = -kReach; i <= kReach; ++i) {
        for (int j = -kReach; j <= kReach; ++j) sum += weight(i, j);
    }
    for (int i = -kReach; i <= kReach; ++i) {
        for (int j = -kReach; j <= kReach; ++j) {
            const float a = 0.55f * weight(i, j) / sum;
            if (a > 0.004f) draw(0.7f * shadow * static_cast<float>(i), shadow + 0.7f * shadow * static_cast<float>(j), rgba(0.04f, 0.10f, 0.22f, a));
        }
    }
    draw(0.0f, 0.0f, rgba(1.0f, 1.0f, 1.0f, alpha));
    const float h = ImGui::GetTextLineHeight();
    ImGui::PopFont();
    return h;
}

// The home cards are dark in both themes, so everything on them needs dark colours too.
struct DarkCardColours {
    int count = 0;
    DarkCardColours() {
        const auto set = [&](ImGuiCol which, float r, float g, float b, float a) {
            ImGui::PushStyleColor(which, ImVec4(r, g, b, a));
            ++count;
        };
        set(ImGuiCol_Text, 0.96f, 0.97f, 1.0f, 1.0f);
        set(ImGuiCol_TextDisabled, 0.66f, 0.72f, 0.82f, 1.0f);
        set(ImGuiCol_Border, 1.0f, 1.0f, 1.0f, 0.14f);
        set(ImGuiCol_Separator, 1.0f, 1.0f, 1.0f, 0.22f);
        set(ImGuiCol_PopupBg, 0.07f, 0.10f, 0.16f, 0.98f);
        for (const ImGuiCol c : {ImGuiCol_Button, ImGuiCol_FrameBg, ImGuiCol_CheckboxSelectedBg, ImGuiCol_Header}) set(c, 0.15f, 0.21f, 0.32f, 1.0f);
        for (const ImGuiCol c : {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_HeaderHovered}) set(c, 0.20f, 0.30f, 0.46f, 1.0f);
        for (const ImGuiCol c : {ImGuiCol_ButtonActive, ImGuiCol_FrameBgActive, ImGuiCol_HeaderActive}) set(c, 0.25f, 0.38f, 0.58f, 1.0f);
        set(ImGuiCol_CheckMark, 0.55f, 0.75f, 1.0f, 1.0f);
        set(ImGuiCol_SliderGrab, 0.36f, 0.55f, 0.85f, 1.0f);
        set(ImGuiCol_SliderGrabActive, 0.45f, 0.65f, 0.95f, 1.0f);
        set(ImGuiCol_ScrollbarBg, 0.0f, 0.0f, 0.0f, 0.0f);
        set(ImGuiCol_ScrollbarGrab, 1.0f, 1.0f, 1.0f, 0.25f);
        set(ImGuiCol_ScrollbarGrabHovered, 1.0f, 1.0f, 1.0f, 0.35f);
        set(ImGuiCol_ScrollbarGrabActive, 1.0f, 1.0f, 1.0f, 0.45f);
    }
    ~DarkCardColours() { ImGui::PopStyleColor(count); }
    DarkCardColours(const DarkCardColours&) = delete;
    DarkCardColours& operator=(const DarkCardColours&) = delete;
};

// A plain menu button: dark glass.
bool menuButton(const char* label, const char* help, float width, float s) {
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.06f, 0.09f, 0.14f, 0.62f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.16f, 0.26f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.26f, 0.42f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    const bool pressed = ImGui::Button(label, ImVec2(width, 34.0f * s));
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    if (help && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", help);
    return pressed;
}

// A choice row in the Start card: a name and one line about it.
bool choiceRow(const char* name, const char* about, float width, float s) {
    ImGui::PushID(name);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float h = 42.0f * s;
    const bool pressed = ImGui::InvisibleButton("##row", ImVec2(width, h));
    const bool hot = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + h), hot ? rgba(0.16f, 0.26f, 0.42f, 0.92f) : rgba(0.06f, 0.09f, 0.14f, 0.55f));
    dl->AddRect(pos, ImVec2(pos.x + width, pos.y + h), rgba(1.0f, 1.0f, 1.0f, hot ? 0.40f : 0.16f));
    dl->PushClipRect(pos, ImVec2(pos.x + width - 6.0f * s, pos.y + h), true);  // long text stays in its box
    dl->AddText(ImVec2(pos.x + 12.0f * s, pos.y + 3.0f * s), rgba(1.0f, 1.0f, 1.0f), name);
    dl->AddText(ImVec2(pos.x + 12.0f * s, pos.y + 3.0f * s + ImGui::GetTextLineHeight()), rgba(0.80f, 0.86f, 0.95f, 0.85f), about);
    dl->PopClipRect();
    ImGui::PopID();
    return pressed;
}

// The Help card: what to do when something goes wrong.
void helpCard(AppContext& ctx) {
    const float s = ctx.dpiScale;
    ImGui::TextUnformatted("Help and problems");
    ImGui::Separator();
    ImGui::Spacing();
    const auto section = [](const char* title) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.55f, 0.75f, 1.0f, 1.0f), "%s", title);
    };
    section("If Aerowright closed by itself (crashed)");
    ImGui::TextWrapped("Your design is backed up every %d minutes. Open Aerowright again and choose Restore.",
                       std::max(1, ctx.settings.autosaveMinutes));
    if (ImGui::Button("Open the backups folder")) dialogs::openFolder(paths::autosaveDir());
    section("Wind tunnel slow, stuck or black");
    ImGui::TextWrapped("Plug the laptop in, pick Normal detail, or use Real speed. If it stays black, update the graphics driver.");
    section("Windows in the wrong place or missing");
    if (ImGui::Button("Reset the window layout")) {
        ctx.resetLayoutRequested = true;
        ctx.panels = PanelVisibility{};
        ctx.showTunnel = true;
    }
    section("Something else is wrong");
    ImGui::TextWrapped("Include the system info when you report it.");
    if (ImGui::Button("Copy system info")) {
        const std::string info = std::string("Aerowright ") + AEROWRIGHT_VERSION + "\nGraphics: " + ctx.glRenderer + "\nOpenGL: " + ctx.glVersion +
                                 "\nSaves: " + paths::toUtf8(paths::savesDir());
        ImGui::SetClipboardText(info.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Open the saves folder")) dialogs::openFolder(paths::savesDir());
    ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
}

// The Settings card: theme, units, backups and the 3D view.
void settingsCard(AppContext& ctx) {
    ImGui::TextUnformatted("Settings");
    ImGui::Separator();
    ImGui::Spacing();
    int theme = ctx.theme == ThemeKind::Light ? 1 : 0;
    ImGui::TextUnformatted("Colours");
    ImGui::SameLine(160.0f * ctx.dpiScale);
    bool picked = ImGui::RadioButton("Light", &theme, 1);
    ImGui::SameLine();
    picked |= ImGui::RadioButton("Dark", &theme, 0);
    if (picked) {
        ctx.theme = theme == 1 ? ThemeKind::Light : ThemeKind::Dark;
        ctx.themeChanged = true;
    }
    DisplayUnits& units = ctx.settings.units;
    ImGui::TextUnformatted("Speed");
    ImGui::SameLine(160.0f * ctx.dpiScale);
    for (int i = 0; i < kSpeedUnitCount; ++i) {
        const auto unit = static_cast<SpeedUnit>(i);
        if (i > 0) ImGui::SameLine();
        if (ImGui::RadioButton(speedUnitName(unit), units.speed == unit)) {
            units.speed = unit;
            ctx.settingsChanged = true;
        }
    }
    ImGui::TextUnformatted("Altitude");
    ImGui::SameLine(160.0f * ctx.dpiScale);
    for (int i = 0; i < kHeightUnitCount; ++i) {
        const auto unit = static_cast<HeightUnit>(i);
        if (i > 0) ImGui::SameLine();
        if (ImGui::RadioButton(heightUnitName(unit), units.height == unit)) {
            units.height = unit;
            ctx.settingsChanged = true;
        }
    }
    ImGui::TextUnformatted("Save a backup every");
    ImGui::SameLine(160.0f * ctx.dpiScale);
    ImGui::SetNextItemWidth(160.0f * ctx.dpiScale);
    int minutes = ctx.settings.autosaveMinutes;
    if (ImGui::SliderInt("##autosave", &minutes, 0, 15, minutes == 0 ? "off" : "%d min")) {
        ctx.settings.autosaveMinutes = minutes;
        ctx.settingsChanged = true;
    }
    if (ImGui::Checkbox("Open on this home menu", &ctx.settings.showHomeAtStart)) ctx.settingsChanged = true;
    ImGui::Spacing();
    ImGui::TextUnformatted("3D view");
    ImGui::Checkbox("Grid", &ctx.sceneOptions.showGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Axes", &ctx.sceneOptions.showAxes);
    ImGui::SameLine();
    ImGui::Checkbox("Wind arrows", &ctx.sceneOptions.showWind);
    ImGui::Checkbox("Drag handles on the selected part", &ctx.showHandles);
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button("Reset all settings")) {
        const auto recent = ctx.settings.recentFiles;
        ctx.settings = Settings{};
        ctx.settings.recentFiles = recent;
        ctx.theme = ThemeKind::Light;
        ctx.themeChanged = true;
        ctx.settingsChanged = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Recent files are kept.");
}

}  // namespace

namespace {

void startNew(AppContext& ctx, int templateIndex) {
    ctx.newPreset = templateIndex;
    ctx.fileRequest = FileAction::New;  // home closes once it's made (after any "Save changes?")
}

// After Start: Airfoil or Airframe, then a template or nothing.
void startCard(AppContext& ctx, float width) {
    const float s = ctx.dpiScale;
    if (ctx.homeStartKind < 0) {
        ImGui::TextUnformatted("What do you want to make?");
        ImGui::Spacing();
        if (choiceRow("Airfoil", "A wing on its own.", width, s)) ctx.homeStartKind = 0;
        ImGui::Dummy(ImVec2(0.0f, 2.0f * s));
        if (choiceRow("Airframe", "A whole aircraft. You add the wings.", width, s)) ctx.homeStartKind = 1;
        if (!ctx.project.empty() || ctx.projectDirty) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f * s));
            const std::string keep = "Keep working on \"" + ctx.project.name + "\"";
            if (menuButton(keep.c_str(), nullptr, width, s)) {
                ctx.showHome = false;
                ctx.homeCard = 0;
            }
        }
        return;
    }
    const DesignKind kind = ctx.homeStartKind == 1 ? DesignKind::Airframe : DesignKind::Airfoil;
    ImGui::TextUnformatted(kind == DesignKind::Airframe ? "New airframe: start from" : "New wing: start from");
    ImGui::Spacing();
    if (choiceRow("Nothing", "An empty design.", width, s)) {
        startNew(ctx, kind == DesignKind::Airframe ? -2 : -1);
    }
    // The presets, grouped by type, in a list that scrolls if the window is short.
    struct Group {
        const char* title;
        std::vector<const char*> names;
    };
    static const std::vector<Group> kAirframeGroups = {
        {"Airliners and jets", {"Airliner", "Wide-body airliner", "Regional jet", "Turboprop airliner", "Business jet", "Cargo plane", "Jet trainer"}},
        {"Light planes", {"Light plane, high wing", "Light plane, low wing", "Twin light plane", "Aerobatic plane"}},
        {"Gliders, drones and models", {"Glider", "Drone", "Long-endurance drone", "RC model", "Flying wing"}},
    };
    const auto& templates = designTemplates();
    std::vector<std::pair<const char*, std::vector<int>>> groups;
    std::vector<bool> placed(templates.size(), false);
    if (kind == DesignKind::Airframe) {
        for (const Group& g : kAirframeGroups) {
            std::vector<int> in;
            for (const char* name : g.names) {
                for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
                    if (templates[static_cast<std::size_t>(i)].kind == kind && std::string(templates[static_cast<std::size_t>(i)].name) == name) {
                        in.push_back(i);
                        placed[static_cast<std::size_t>(i)] = true;
                    }
                }
            }
            if (!in.empty()) groups.emplace_back(g.title, in);
        }
    }
    std::vector<int> rest;
    for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
        if (templates[static_cast<std::size_t>(i)].kind == kind && !placed[static_cast<std::size_t>(i)]) rest.push_back(i);
    }
    if (!rest.empty()) groups.emplace_back(groups.empty() ? nullptr : "Other", rest);

    const float backRoom = 74.0f * s;  // the Back button under the list
    const float maxH = std::max(120.0f * s, ImGui::GetMainViewport()->Pos.y + ImGui::GetMainViewport()->Size.y - ImGui::GetCursorScreenPos().y - backRoom - 40.0f * s);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, maxH));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##templates", ImVec2(width, 0.0f), ImGuiChildFlags_AutoResizeY);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    for (const auto& [title, list] : groups) {
        if (title) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
            ImGui::TextColored(ImVec4(0.70f, 0.82f, 1.0f, 1.0f), "%s", title);
        }
        const int columns = list.size() > 3 || templates[static_cast<std::size_t>(list.front())].kind == DesignKind::Airfoil ? 2 : 1;
        const float avail = ImGui::GetContentRegionAvail().x;
        const float cellW = (avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
        for (std::size_t n = 0; n < list.size(); ++n) {
            if (n % static_cast<std::size_t>(columns) != 0) ImGui::SameLine(0.0f, gap);
            else ImGui::Dummy(ImVec2(0.0f, 2.0f * s));
            const DesignTemplate& t = templates[static_cast<std::size_t>(list[n])];
            if (choiceRow(t.name, t.about, cellW, s)) startNew(ctx, list[n]);
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 1.0f));  // room for the last row's bottom edge
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

}  // namespace

void drawHome(AppContext& ctx) {
    const float s = ctx.dpiScale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##home", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar(2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 lo = vp->Pos, hi(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    const float w = vp->Size.x, h = vp->Size.y;
    const float cx = lo.x + 0.5f * w;

    drawSky(dl, lo, hi);
    const bool card = ctx.homeCard != 0;
    if (!card) drawWing(ctx, dl, ImVec2(cx, lo.y + 0.385f * h), 0.235f * std::min(w, 1.6f * h));

    // Title, centred.
    const float titleY = lo.y + 0.045f * h;
    const float titleH = titleText(dl, ctx.fonts.title, 70.0f, cx, titleY, 2.0f * s, 1.0f, "AEROWRIGHT");
    titleText(dl, ctx.fonts.ui, 19.0f, cx, titleY + titleH - 4.0f * s, 1.0f * s, 1.0f, "Wind tunnel simulator for airfoils and airframes");

    // The menu, or one card in its place, centred below the wing.
    const float menuW = (ctx.homeCard == 0 ? 260.0f : ctx.homeCard == 3 ? (ctx.homeStartKind >= 0 ? 860.0f : 460.0f) : 560.0f) * s;
    const float menuTop = lo.y + (card ? 0.20f : 0.56f) * h;
    ImGui::SetNextWindowPos(ImVec2(cx, menuTop), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(menuW, 0.0f), ImVec2(menuW, hi.y - menuTop - 30.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * s, 14.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, 7.0f * s));
    {
        const DarkCardColours dark;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.08f, 0.13f, ctx.homeCard == 0 ? 0.45f : 0.86f));
        if (ImGui::Begin("##homeMenu", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                             ImGuiWindowFlags_AlwaysAutoResize)) {
            const float bw = menuW - 32.0f * s;
            ImGui::PushFont(ctx.fonts.ui, 16.0f);
            if (ctx.homeCard == 0) {
                if (menuButton("Start", nullptr, bw, s)) {
                    ctx.homeCard = 3;
                    ctx.homeStartKind = -1;
                }
                if (menuButton("Open a design...", nullptr, bw, s)) {
                    ctx.fileRequest = FileAction::Open;  // home closes once a design has really opened
                }
                if (menuButton("Tutorial", nullptr, bw, s)) {
                    ctx.showHome = false;
                    ctx.tutorialStep = 0;
                    ctx.tutorialFocused = -1;
                }
                if (menuButton("Help", nullptr, bw, s)) ctx.homeCard = 1;
                if (menuButton("Settings", nullptr, bw, s)) ctx.homeCard = 2;
                if (menuButton("Exit", nullptr, bw, s)) ctx.fileRequest = FileAction::Exit;
            } else {
                ImGui::PopFont();
                ImGui::PushFont(ctx.fonts.ui, 15.0f);
                if (ctx.homeCard == 1) helpCard(ctx);
                else if (ctx.homeCard == 2) settingsCard(ctx);
                else startCard(ctx, bw);
                ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
                if (menuButton("Back", nullptr, 110.0f * s, s)) {
                    if (ctx.homeCard == 3 && ctx.homeStartKind >= 0) ctx.homeStartKind = -1;
                    else ctx.homeCard = 0;
                }
            }
            ImGui::PopFont();
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar(2);

    char version[64];
    std::snprintf(version, sizeof(version), "Version %s", AEROWRIGHT_VERSION);
    dl->AddText(ImVec2(lo.x + 16.0f * s, hi.y - ImGui::GetTextLineHeight() - 12.0f * s), rgba(1.0f, 1.0f, 1.0f, 0.75f), version);
    ImGui::End();
}

void drawTutorial(AppContext& ctx) {
    if (ctx.tutorialStep < 0) return;
    // A save prompt (after choosing the sample plane) goes first.
    if (ImGui::GetTopMostPopupModal() != nullptr) return;
    enum Extra { kNone, kSample, kGuide, kHome, kTestPitch, kTestSpeed, kTestAltitude };
    struct Step {
        const char* window;  // the panel to show (nullptr = none)
        const char* target;  // the spot to point at in it (nullptr = the whole panel)
        int select;          // the kind of part to select first (-1 = leave it)
        const char* title;
        const char* text;
        Extra extra;
    };
    constexpr int W = static_cast<int>(PartKind::Wing), B = static_cast<int>(PartKind::Body), E = static_cast<int>(PartKind::Engine);
    // Every step: which panel to show, what to point at, and the text.
    static const Step kSteps[kTutorialSteps] = {
        {nullptr, nullptr, -1, "Welcome to Aerowright",
         "A short tour of the app. Find it again under Help > Tutorial.\n\n"
         "Use the sample light plane, or your own design?",
         kSample},
        {kTunnelWindow, nullptr, -1, "What a wind tunnel does",
         "The plane stays still and air is blown past it.\n"
         "- Lift pushes it up.\n"
         "- Drag holds it back.",
         kNone},
        {kTunnelWindow, "tunnel.controls", -1, "The sliders: set the wind",
         "- Airspeed: how fast the air is.\n"
         "- Pitch: how far the nose is tilted up.\n"
         "- Altitude: higher air is thinner.\n\n"
         "Drag a slider, or click its box to type a value.",
         kNone},
        {kTunnelWindow, "tunnel.views", -1, "Where to look from",
         "- 3D: turn the plane with the mouse.\n"
         "- Left and Right side: the air going past.\n"
         "- Top and Bottom: the pressure on the wings.\n"
         "- Nose and Back: the swirls behind the wing tips.\n"
         "- Lines: shows or hides the air lines.",
         kNone},
        {kTunnelWindow, "tunnel.picture", -1, "Reading the picture",
         "- Plane: red is high pressure, green is normal, blue is suction.\n"
         "- Lines: orange is faster than the wind, blue is slower.\n"
         "- Nose and Back: the colour is how fast the air swirls.",
         kNone},
        {kTunnelWindow, "tunnel.numbers", -1, "The numbers",
         "- Lift / drag: how efficient it is.\n"
         "- Stall: how much of the wing has stalled.\n"
         "- Stall speed: the slowest it can fly.\n\n"
         "Hover any name to see what it means.",
         kNone},
        {kGraphsWindow, "graphs.plots", -1, "Tests: the graphs",
         "How lift and drag change with pitch, airspeed or altitude.\n"
         "- The line and dots are where the sliders are now.\n"
         "- The dashed line is the plane's weight.\n"
         "- Hover a graph to read a point.",
         kNone},
        {kGraphsWindow, "graphs.controls", -1, "Run test: play it in the tunnel",
         "1. Pick what to change, from and to.\n"
         "2. Set how many seconds it takes.\n"
         "3. Select Run test.\n\n"
         "Export CSV or JSON saves the points.",
         kNone},
        {kGraphsWindow, "graphs.plots", -1, "Pitch test: when does it stall?",
         "- Lift peaks, then the wing stalls.\n"
         "- The top of the lift / drag graph is the most efficient pitch.\n"
         "- It flies level where lift crosses the weight.",
         kTestPitch},
        {kGraphsWindow, "graphs.plots", -1, "Airspeed test: how fast to fly?",
         "- Twice the speed is four times the lift and drag.\n"
         "- Below the speed where lift crosses the weight, it sinks.",
         kTestSpeed},
        {kGraphsWindow, "graphs.plots", -1, "Altitude test: how high?",
         "- Thinner air gives less lift and less drag.\n"
         "- Where lift drops below the weight is as high as it can go at this speed and pitch.",
         kTestAltitude},
        {kTunnelWindow, nullptr, -1, "A good order to test in",
         "1. Set the airspeed and altitude it should cruise at.\n"
         "2. Run a pitch test. Note where lift crosses the weight, and where it stalls.\n"
         "3. Set that pitch and read Lift / drag.\n"
         "4. Change one thing and run it again.",
         kNone},
        {kAirframeWindow, "parts", -1, "Your design",
         "Every part is listed here. Click one to select it.\n"
         "The first wing is the main wing.",
         kNone},
        {kAirframeWindow, "size", -1, "Size and mass",
         "- Length, Width, Height: drag one to stretch the whole design.\n"
         "- Mass: on Auto it follows the size of the parts.",
         kNone},
        {kAirframeWindow, "partButtons", -1, "Add, copy, delete",
         "- Add part: a wing, tail, fin, body or engine.\n"
         "- Ctrl+C and Ctrl+V copy and paste. Delete removes.\n"
         "- Save to My wings keeps a wing to use again.\n"
         "- Test in Airfoil opens a wing on its own.",
         kNone},
        {kPropertiesWindow, "prop.Part", W, "Properties: the part",
         "- Mirror: adds a twin on the other side.\n"
         "- Position: x is back, y is right, z is up.",
         kNone},
        {kPropertiesWindow, "prop.Size", W, "Wing size",
         "- Length: front to back at the root.\n"
         "- Width: tip to tip.\n"
         "- Height: how thick it is.",
         kNone},
        {kPropertiesWindow, "prop.Airfoil", W, "Airfoil: the wing's cross-section",
         "- NACA code: 2412 is 2% camber, 40% of the way back, 12% thick.\n"
         "- Camber: how curved it is. More gives more lift and drag.\n"
         "- Thickness: thicker stalls later, thinner has less drag.",
         kNone},
        {kPropertiesWindow, "prop.Shape", W, "Wing shape",
         "- Span: tip to tip. Longer is more efficient.\n"
         "- Root / Tip chord: front to back at each end.\n"
         "- Sweep: angles the wing back.\n"
         "- Dihedral: raises the tips.\n"
         "- Incidence: tilts the whole part.\n"
         "- Twist: negative makes the tips stall last.",
         kNone},
        {kPropertiesWindow, "prop.Body", B, "Body",
         "- Nose: how pointed it is.\n"
         "- Tail cone: how gradually it narrows.\n"
         "- Tail end: 0 is a point.\n"
         "- Tail rise: lifts the tail end.",
         kNone},
        {kPropertiesWindow, "prop.Engine", E, "Engine",
         "- Type: propeller or jet.\n"
         "- Power and Propeller, or Thrust for a jet.\n"
         "- Length and Diameter: the size of the casing.",
         kNone},
        {kPropertiesWindow, "prop.Test conditions", -1, "Test conditions",
         "The same airspeed, pitch and altitude as the sliders.\n"
         "- Temperature offset: a hotter or colder day.",
         kNone},
        {kViewportWindow, nullptr, W, "3D Editor",
         "- Drag the dots to shape the selected part.\n"
         "- Left drag turns the view, right drag moves it, the wheel zooms, F fits.\n"
         "- Click the cube to look from a side.\n"
         "- Ctrl+Z undoes. F1 lists the keys.",
         kNone},
        {nullptr, nullptr, -1, "Tips: more lift, less drag",
         "- More lift: more speed, pitch, wing area or camber.\n"
         "- Less drag: slimmer bodies, a thinner airfoil.\n"
         "- Better lift / drag: longer, slimmer wings.\n"
         "- Lower stall speed: more wing area or less mass.",
         kGuide},
        {nullptr, nullptr, -1, "That's it!",
         "Home, at the right of the menu bar, goes back to the start.",
         kHome},
    };
    const int step = std::clamp(ctx.tutorialStep, 0, kTutorialSteps - 1);
    const Step& st = kSteps[step];
    const float s = ctx.dpiScale;
    Project& project = ctx.project;

    // Once for each step: show its panel, select its part and point at its spot.
    int selected = -1;
    if (st.select >= 0) {
        if (st.select == W && project.hasLiftingPart() && project.main().kind == PartKind::Wing) {
            selected = static_cast<int>(&project.main() - project.parts.data());
        } else {
            for (int i = 0; i < static_cast<int>(project.parts.size()); ++i) {
                if (static_cast<int>(project.parts[static_cast<std::size_t>(i)].kind) == st.select) {
                    selected = i;
                    break;
                }
            }
        }
    }
    const bool missing = st.select >= 0 && selected < 0;
    if (st.window && std::string(st.window) == kTunnelWindow) {
        ctx.showTunnel = true;
        ctx.tunnelLive = false;
    }
    if (st.window && std::string(st.window) == kGraphsWindow) ctx.panels.graphs = true;
    ImGuiWindow* window = st.window ? ImGui::FindWindowByName(st.window) : nullptr;
    if (ctx.tutorialFocused != step) {
        if (selected >= 0) ctx.selectedPart = selected;
        ctx.tutorialTarget = st.target && !missing ? st.target : "";
        ctx.tutorialScroll = true;
        ctx.tutorialSelectTab = true;
        if (st.extra >= kTestPitch && !ctx.tunnelTest.running()) project.tunnel.testWhat = st.extra - kTestPitch;
        if (window) ctx.focusPanel = st.window;  // brings its tab to the front
        if (window || !st.window) ctx.tutorialFocused = step;
    }

    // What to light up: the spot if it was just drawn, or else the whole panel.
    bool lit = false;
    ImRect r;
    if (st.target && !missing) {
        const auto it = ctx.tutorialTargets.find(st.target);
        if (it != ctx.tutorialTargets.end() && it->second.frame >= ImGui::GetFrameCount() - 2 && it->second.y1 > it->second.y0 + 4.0f) {
            r = ImRect(it->second.x0, it->second.y0, it->second.x1, it->second.y1);
            lit = true;
        }
    }
    if (!lit && window && window->WasActive && !missing) {
        r = window->Rect();
        lit = true;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    // Darken the rest of the app, but keep the card bright on top. Clicks still go through to the
    // app.
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##tutorialDim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImDrawList* fg = ImGui::GetWindowDrawList();
    const ImVec2 vlo = vp->Pos, vhi(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    const ImU32 dim = IM_COL32(0, 0, 0, 155);

    // Put the card next to the lit spot, where there is room.
    const float cardW = 420.0f * s;
    const ImGuiWindow* lastCard = ImGui::FindWindowByName("##tutorial");
    const float cardH = lastCard ? lastCard->Size.y : 260.0f * s;
    const float gap = 16.0f * s;
    ImVec2 cardPos(vlo.x + 0.5f * (vp->Size.x - cardW), vlo.y + 0.5f * (vp->Size.y - cardH));
    if (lit) {
        fg->AddRectFilled(vlo, ImVec2(vhi.x, r.Min.y), dim);
        fg->AddRectFilled(ImVec2(vlo.x, r.Max.y), vhi, dim);
        fg->AddRectFilled(ImVec2(vlo.x, r.Min.y), ImVec2(r.Min.x, r.Max.y), dim);
        fg->AddRectFilled(ImVec2(r.Max.x, r.Min.y), ImVec2(vhi.x, r.Max.y), dim);
        fg->AddRect(r.Min, r.Max, IM_COL32(90, 170, 255, 255), 0.0f, 0, 3.0f * s);
        const float y = std::clamp(r.Min.y, vlo.y + 40.0f * s, vhi.y - cardH - gap);
        if (vhi.x - r.Max.x >= cardW + 2.0f * gap) {
            cardPos = ImVec2(r.Max.x + gap, y);
        } else if (r.Min.x - vlo.x >= cardW + 2.0f * gap) {
            cardPos = ImVec2(r.Min.x - gap - cardW, y);
        } else {
            const float x = std::clamp(0.5f * (r.Min.x + r.Max.x) - 0.5f * cardW, vlo.x + gap, vhi.x - cardW - gap);
            if (vhi.y - r.Max.y >= cardH + 2.0f * gap) cardPos = ImVec2(x, r.Max.y + gap);
            else if (r.Min.y - vlo.y >= cardH + 2.0f * gap + 30.0f * s) cardPos = ImVec2(x, r.Min.y - gap - cardH);
            else cardPos = ImVec2(vhi.x - cardW - gap, vhi.y - cardH - gap);
        }
    } else {
        fg->AddRectFilled(vlo, vhi, dim);
    }
    if (st.extra == kHome) {  // point at the Home button
        const ImVec2 home(vhi.x - 40.0f * s, vlo.y + ImGui::GetFrameHeight() * 0.5f);
        fg->AddCircle(home, 26.0f * s, IM_COL32(90, 170, 255, 255), 0, 3.0f * s);
    }
    ImGui::End();  // dimming

    ImGui::SetNextWindowPos(cardPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(cardW, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * s, 14.0f * s));
    ImGui::Begin("##tutorial", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImGui::TextDisabled("Step %d of %d", step + 1, kTutorialSteps);
    ImGui::PushFont(ctx.fonts.ui, 19.0f);
    ImGui::TextUnformatted(st.title);
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(st.text);
    if (missing) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "Your design has no %s, so there's nothing to show here. Go Back to the first step to use the sample plane.",
                           st.select == B ? "body" : st.select == E ? "engine" : "wing");
    }
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    bool finish = false;
    if (st.extra == kSample) {
        if (ImGui::Button("Use the sample plane")) {
            const auto& templates = designTemplates();
            for (int i = 0; i < static_cast<int>(templates.size()); ++i) {
                if (std::string(templates[static_cast<std::size_t>(i)].name) != "Light plane, high wing") continue;
                Project sample = makeDesign(i);
                sample.parts.push_back(makeWingFor(sample));
                ctx.pendingDesign = std::move(sample);
                ctx.fileRequest = FileAction::New;  // asks to save changes first
                break;
            }
            ctx.tutorialStep = step + 1;
        }
        ImGui::SameLine();
        if (ImGui::Button("Use my design")) ctx.tutorialStep = step + 1;
        ImGui::SameLine();
        if (ImGui::Button("Skip")) finish = true;
    } else {
        ImGui::BeginDisabled(step == 0);
        if (ImGui::Button("Back")) ctx.tutorialStep = step - 1;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(step == kTutorialSteps - 1 ? "Finish" : "Next")) {
            if (step == kTutorialSteps - 1) finish = true;
            else ctx.tutorialStep = step + 1;
        }
        if (st.extra >= kTestPitch) {
            ImGui::SameLine();
            ImGui::BeginDisabled(ctx.tunnelTest.running() || project.empty());
            if (ImGui::Button("Run this test")) ctx.tunnelTestRequest = true, ctx.focusPanel = kTunnelWindow;
            ImGui::EndDisabled();
        }
        if (st.extra == kGuide) {
            ImGui::SameLine();
            if (ImGui::Button("Open the guide")) {
                ctx.showGuide = true;
                ctx.guideTab = 1;
            }
        }
        ImGui::SameLine();
        if (step < kTutorialSteps - 1 && ImGui::Button("Skip")) finish = true;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (finish) {
        ctx.tutorialStep = -1;
        ctx.tutorialTarget.clear();
        ctx.settings.tutorialSeen = true;
        ctx.settingsChanged = true;
    }
}

}  // namespace aw::ui
