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

// The flying wing shown on the home screen (the Flying wing preset, built once, a little coarser).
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

// ---- The home screen's sky: a still picture of a blue sky with cumulus clouds,
// made once on a worker thread (no image file needed) and shown as a texture.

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

// RGBA pixels, top row first. Clouds sit on a flat layer seen in perspective:
// big and soft overhead, smaller and flatter towards the horizon.
std::vector<std::uint8_t> makeSkyPixels() {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(kSkyW) * kSkyH * 4);
    const float horizon = 1.02f;  // just below the bottom edge
    for (int j = 0; j < kSkyH; ++j) {
        const float v = (j + 0.5f) / kSkyH;
        const float depth = 1.0f / (horizon - v + 0.18f);  // distance along the cloud layer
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
                // Light from the sun's side: denser cloud towards the sun = shadow.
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

// The sky texture, or 0 while it is still being made.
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
        // Fill the window, cropping the picture rather than stretching it.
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

// Smooth random wandering between -1 and 1: `rate` changes a second.
float wander(float t, float rate, float seed) { return 2.0f * valueNoise(t * rate, seed * 17.3f + 0.5f) - 1.0f; }

// The wing, flying through rough air: gusts roll, pitch and heave it, and the
// wind streams past, over and under it, rolling up behind the tips. In 3D, in
// units of its span, nose along -x and z up.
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
    // Slow swells, quicker gusts, and a light shudder on top.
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

    // The wind: streaks carried back past the wing, faster in a gust.
    static double travelled = 0.0;
    travelled += static_cast<double>(std::min(ImGui::GetIO().DeltaTime, 0.05f)) * (0.85 + 0.30 * static_cast<double>(wander(t, 0.5f, 11.0f)));
    const glm::mat3 along = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(kHeading), glm::vec3(0, 0, 1)));
    const auto airAt = [&](float x, float y, float z, float seed) {
        // Round the wing: pushed up over it and down under it...
        const float near = std::exp(-(x * x) / 0.075f) * smooth(0.62f, 0.40f, std::abs(y));
        z += (z >= 0.0f ? 0.085f : -0.085f) * near * std::exp(-std::abs(z) / 0.12f);
        // ...and rolling up behind each tip: under, out, up and in over the top.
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
            // Every third one runs close to a tip, to show the swirl there.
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

// A line of text centred on x, with the website's soft shadow: straight down,
// blurred. Returns its height.
float titleText(ImDrawList* dl, ImFont* font, float size, float x, float y, float shadow, float alpha, const char* text) {
    ImGui::PushFont(font, size);
    const float em = ImGui::GetFontSize();
    const auto widthOf = [&](const char* from, const char* to) { return font->CalcTextSizeA(em, FLT_MAX, 0.0f, from, to).x; };
    // ImGui does not kern, so the text is drawn in pieces, split at the two pairs of
    // "Aerowright" the typeface pulls together (the same as in tools/make-wordmark.py).
    struct Piece {
        const char* from;
        const char* to;
        float at;
    };
    std::vector<Piece> pieces;
    float width = 0.0f;
    const char* from = text;
    for (const char* c = text; *c; ++c) {
        const float kern = c[0] == 'r' && c[1] == 'o' ? -0.01f : c[0] == 'o' && c[1] == 'w' ? -0.02f : 0.0f;
        if (kern == 0.0f && c[1] != '\0') continue;
        pieces.push_back({from, c + 1, width});
        width += widthOf(from, c + 1) + kern * em;
        from = c + 1;
    }
    const auto draw = [&](float dx, float dy, ImU32 colour) {
        for (const Piece& p : pieces) dl->AddText(ImVec2(std::floor(x - 0.5f * width + p.at) + dx, std::floor(y) + dy), colour, p.from, p.to);
    };
    // The blur: faint copies spread round the spot below, thinning out like a bell curve.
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

// The home cards are dark glass with white text in both themes, so everything
// on them (buttons, sliders, tips) needs dark colours too, not the theme's.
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

// A plain menu button: dark glass, square-ish corners.
bool menuButton(const char* label, const char* help, float width, float s) {
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.06f, 0.09f, 0.14f, 0.62f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.16f, 0.26f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.26f, 0.42f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    const bool pressed = ImGui::Button(label, ImVec2(width, 34.0f * s));
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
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
    dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + h), hot ? rgba(0.16f, 0.26f, 0.42f, 0.92f) : rgba(0.06f, 0.09f, 0.14f, 0.55f), 3.0f * s);
    dl->AddRect(pos, ImVec2(pos.x + width, pos.y + h), rgba(1.0f, 1.0f, 1.0f, hot ? 0.40f : 0.16f), 3.0f * s);
    dl->PushClipRect(pos, ImVec2(pos.x + width - 6.0f * s, pos.y + h), true);  // long text stays in its box
    dl->AddText(ImVec2(pos.x + 12.0f * s, pos.y + 3.0f * s), rgba(1.0f, 1.0f, 1.0f), name);
    dl->AddText(ImVec2(pos.x + 12.0f * s, pos.y + 3.0f * s + ImGui::GetTextLineHeight()), rgba(0.80f, 0.86f, 0.95f, 0.85f), about);
    dl->PopClipRect();
    ImGui::PopID();
    return pressed;
}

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
    ImGui::TextWrapped("Your design is saved in the background every %d minutes. Next time Aerowright starts it offers to bring it back: "
                       "choose Restore.",
                       std::max(1, ctx.settings.autosaveMinutes));
    if (ImGui::Button("Open the backups folder")) dialogs::openFolder(paths::autosaveDir());
    section("Wind tunnel slow, stuck or black");
    ImGui::TextWrapped("The Real speed view works on any computer. Live air uses the graphics card: plug a laptop in, pick Normal detail, "
                       "and update the graphics driver (Intel, AMD or NVIDIA website) if it stays black.");
    section("Windows in the wrong place or missing");
    ImGui::TextWrapped("Put every window back where it started:");
    if (ImGui::Button("Reset the window layout")) {
        ctx.resetLayoutRequested = true;
        ctx.panels = PanelVisibility{};
        ctx.showTunnel = true;
    }
    section("Something else is wrong");
    ImGui::TextWrapped("Copy the details of this computer and Aerowright and include them when you report the problem.");
    if (ImGui::Button("Copy system info")) {
        const std::string info = std::string("Aerowright ") + AEROWRIGHT_VERSION + "\nGraphics: " + ctx.glRenderer + "\nOpenGL: " + ctx.glVersion +
                                 "\nSaves: " + paths::toUtf8(paths::savesDir());
        ImGui::SetClipboardText(info.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Open the saves folder")) dialogs::openFolder(paths::savesDir());
    ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
}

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
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Everything back to how it was the first time (recent files are kept).");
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
        if (choiceRow("Airfoil", "A wing on its own, and its cross-section.", width, s)) ctx.homeStartKind = 0;
        ImGui::Dummy(ImVec2(0.0f, 2.0f * s));
        if (choiceRow("Airframe", "An aircraft body with its tail and engines. You add the wings.", width, s)) ctx.homeStartKind = 1;
        if (!ctx.project.empty() || ctx.projectDirty) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f * s));
            const std::string keep = "Keep working on \"" + ctx.project.name + "\"";
            if (menuButton(keep.c_str(), "Back to the design you had open.", width, s)) {
                ctx.showHome = false;
                ctx.homeCard = 0;
            }
        }
        return;
    }
    const DesignKind kind = ctx.homeStartKind == 1 ? DesignKind::Airframe : DesignKind::Airfoil;
    ImGui::TextUnformatted(kind == DesignKind::Airframe ? "New airframe: start from" : "New wing: start from");
    ImGui::Spacing();
    if (choiceRow("Nothing", kind == DesignKind::Airframe ? "An empty airframe." : "An empty design.", width, s)) {
        startNew(ctx, kind == DesignKind::Airframe ? -2 : -1);
    }
    // The templates, grouped by type (any not listed go under "Other"), in a
    // list that scrolls when the window is short.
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
    const float titleH = titleText(dl, ctx.fonts.title, 74.0f, cx, titleY, 2.0f * s, 1.0f, "Aerowright");
    titleText(dl, ctx.fonts.title, 18.0f, cx, titleY + titleH + 1.0f * s, 1.0f * s, 1.0f, "Wind tunnel simulator for airfoils and airframes");

    // The menu, or one card in its place, centred below the wing.
    const float menuW = (ctx.homeCard == 0 ? 260.0f : ctx.homeCard == 3 ? (ctx.homeStartKind >= 0 ? 860.0f : 460.0f) : 560.0f) * s;
    const float menuTop = lo.y + (card ? 0.20f : 0.56f) * h;
    ImGui::SetNextWindowPos(ImVec2(cx, menuTop), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(menuW, 0.0f), ImVec2(menuW, hi.y - menuTop - 30.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * s);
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
                if (menuButton("Start", "Make a new wing or airframe, or keep working on this one.", bw, s)) {
                    ctx.homeCard = 3;
                    ctx.homeStartKind = -1;
                }
                if (menuButton("Open a design...", "Open a saved .awproj design.", bw, s)) {
                    ctx.fileRequest = FileAction::Open;  // home closes once a design has really opened
                }
                if (menuButton("Tutorial", "A short tour: every window, slider and number, and how to get more lift for less drag.", bw, s)) {
                    ctx.showHome = false;
                    ctx.tutorialStep = 0;
                    ctx.tutorialFocused = -1;
                }
                if (menuButton("Help", "If something crashes or looks wrong.", bw, s)) ctx.homeCard = 1;
                if (menuButton("Settings", "Colours, backups, the 3D view.", bw, s)) ctx.homeCard = 2;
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
    ImGui::PopStyleVar(3);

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
        const char* window;  // the panel to bring forward (nullptr: none)
        const char* target;  // the spot to point at in it (nullptr: the whole panel)
        int select;          // the kind of part to select first (-1: leave it)
        const char* title;
        const char* text;
        Extra extra;
    };
    constexpr int W = static_cast<int>(PartKind::Wing), B = static_cast<int>(PartKind::Body), E = static_cast<int>(PartKind::Engine);
    static const Step kSteps[kTutorialSteps] = {
        {nullptr, nullptr, -1, "Welcome to Aerowright",
         "This tour shows every panel, box and number, and what each does to lift and drag. It takes a few minutes; "
         "leave any time with Skip, and find it again under Help > Tutorial.\n\n"
         "It works best on a plane with a wing, a body and an engine. Use the sample light plane, or your own design?",
         kSample},
        {kTunnelWindow, nullptr, -1, "What a wind tunnel does",
         "Flying means moving through still air. A wind tunnel turns that round: the plane stays put and the air is blown at it. "
         "The forces are the same either way, so you can measure how it flies without leaving the ground.\n\n"
         "Two forces matter most:\n"
         "- Lift: the air pushing up. It has to match the plane's weight.\n"
         "- Drag: the air holding it back. The engine has to beat it.\n\n"
         "The sliders at the top set the wind, the picture shows the air, and the Tests panel on the right shows how the forces change.",
         kNone},
        {kTunnelWindow, "tunnel.controls", -1, "The sliders: set the wind",
         "These set the one situation you're looking at right now, like a photo. The picture and numbers below are for exactly these three:\n"
         "- Airspeed: how fast the air comes at the plane.\n"
         "- Pitch: how far the nose is tilted up into the air.\n"
         "- Altitude: how high it's flying. Higher air is thinner.\n\n"
         "Try it: pull Pitch up slowly. Lift grows and grows, then somewhere around 15 to 20 degrees the wing stalls: lift drops and drag shoots up. "
         "Drag a slider, click its box to type a value, or turn the mouse wheel over it.",
         kNone},
        {kTunnelWindow, "tunnel.views", -1, "Where to look from",
         "- 3D: turn the plane with the mouse. One sheet of air passes over and under the wing.\n"
         "- Left and Right side: the air going round the plane.\n"
         "- Top and Bottom: the pressure on the wings. The top is where most of the lift comes from.\n"
         "- Nose and Back: the air just behind the wing, turning round each tip. High-pressure air under the wing slips round the tip "
         "to the top and keeps spinning. Those swirls cost drag, and long slim wings make weaker ones.\n"
         "- Lines: shows or hides the air lines.",
         kNone},
        {kTunnelWindow, "tunnel.picture", -1, "Reading the picture",
         "Colour is pressure: how hard the air pushes on the skin (scale at the top right, in pascals).\n"
         "- Green: the same as the still air around. Red: pressing hard, like at the tip of the nose. Blue: suction.\n"
         "- A wing lifts because its top is blue (sucked up) and its underside is pushed.\n"
         "- The lines are paths the air takes. Orange: faster than the wind. Blue: slower. The dots ride along: faster wind, faster dots.\n"
         "In Nose and Back, colour is how fast the air swirls instead.",
         kNone},
        {kTunnelWindow, "tunnel.numbers", -1, "The numbers",
         "For the situation the sliders set.\n"
         "- Lift: upward force. Drag: backward force.\n"
         "- Lift / drag: how much lift you get for each bit of drag. 12-18 is good for a whole plane.\n"
         "- Stall: how much of the wing has lost its smooth air.\n"
         "- Stall speed, Top speed or Glide: how it flies, once the mass is set.\n"
         "- The table has the rest: the mass it could hold up, the engines' thrust, climb and the air. Hover any name for more. "
         "View > Results lists every value.",
         kNone},
        {kGraphsWindow, "graphs.plots", -1, "Tests: the graphs",
         "Lift, drag and lift / drag, all the way from one pitch to another. The line and dots show where the sliders are now.\n"
         "- They redraw by themselves when you change the design or the wind.\n"
         "- Hover a graph to read any point.\n"
         "- Change, from and to pick what they run along: Pitch, Airspeed or Altitude.\n"
         "- The dashed line is the plane's weight: lift has to reach it to fly.\n"
         "View > Lift along span shows which part of the wing works hardest.",
         kNone},
        {kGraphsWindow, "graphs.controls", -1, "Run test: play it in the tunnel",
         "Run test moves the chosen slider for you, from one value to the other, so you can watch the air change as the graphs draw.\n\n"
         "1. Set the two that stay still with the sliders in the tunnel.\n"
         "2. Pick what to change, from and to.\n"
         "3. Set how many seconds it takes, then Run test.\n\n"
         "Export CSV or JSON saves the points. Each of the three answers its own question. Here they are.",
         kNone},
        {kGraphsWindow, "graphs.plots", -1, "Pitch test: when does it stall?",
         "The nose tilts up bit by bit at one speed and height. It's the first test real wind tunnels run.\n"
         "- Lift climbs in a straight line, bends over and peaks. Past the peak the wing has stalled: the air no longer follows its top.\n"
         "- The top of the lift / drag graph is the most efficient pitch: the best one to cruise or glide at.\n"
         "- Where lift crosses the dashed weight line is the pitch it needs to fly level at this speed.\n"
         "From -4 to 22 degrees shows it all.",
         kTestPitch},
        {kGraphsWindow, "graphs.plots", -1, "Airspeed test: how fast to fly?",
         "The wind speeds up while pitch and height stay the same.\n"
         "- Lift and drag grow with the speed squared: twice as fast, four times as much. That's why the curves bend upwards.\n"
         "- Where lift crosses the dashed weight line, the plane is just held up: any slower at this pitch and it sinks.\n"
         "- Lift / drag stays nearly flat: speed changes how much force there is, not how good the shape is.\n"
         "With more pitch, lift reaches the weight at a lower speed. That's why planes land nose up.",
         kTestSpeed},
        {kGraphsWindow, "graphs.plots", -1, "Altitude test: how high?",
         "The plane climbs while speed and pitch stay the same.\n"
         "- The air thins as it goes up: at 10,000 m about a third of the sea-level air is left. Less air, less lift and less drag.\n"
         "- Where lift falls under the dashed weight line is as high as it can go at this speed and pitch.\n"
         "- Lift / drag hardly changes, because both shrink together. So planes fly faster up high: the same lift, in thinner air.",
         kTestAltitude},
        {kTunnelWindow, nullptr, -1, "A good order to test in",
         "1. Set Airspeed to the speed it should cruise at, and Altitude to its height.\n"
         "2. Run a pitch test. Note the pitch where lift crosses the weight, and where it stalls. A wide gap between them is safe.\n"
         "3. Put the Pitch slider where lift matches the weight and read Lift / drag: that's how good the cruise is.\n"
         "4. Set Pitch a few degrees below the stall and run an airspeed test: that's about how slowly it can land.\n"
         "5. Change one thing about the wing and run the same test again. Change one thing at a time, or you can't tell what helped.\n\n"
         "Export CSV keeps a test as a spreadsheet, to compare later.",
         kNone},
        {kAirframeWindow, "parts", -1, "Your design",
         "Every part of the design. Click one to select it: its settings show in Properties.\n"
         "- Wings, tails and fins make lift. Bodies and engines add drag (engines also push).\n"
         "- The first wing is the main wing: the lift and drag coefficients use its area.\n"
         "- Airframe section: whole planes. Airfoil section: one wing on its own.",
         kNone},
        {kAirframeWindow, "size", -1, "Size and mass",
         "- Length, Width, Height: the whole design's size. Drag one to stretch everything that way: more Width makes longer wings.\n"
         "- Mass: the whole plane ready to fly, with fuel and load. It doesn't change lift or drag, but it sets how much lift is "
         "needed: heavier means a higher stall speed and a slower climb.",
         kNone},
        {kAirframeWindow, "partButtons", -1, "Add, copy, delete",
         "- Add part: a wing, tail, fin, body or engine.\n"
         "- Ctrl+C copies the selected part and Ctrl+V pastes it, also into another design. Duplicate (Ctrl+D) does both.\n"
         "- Delete removes it; Ctrl+Z brings it back.\n"
         "- Click the design's name at the top of the list, then Delete, to remove everything.\n"
         "- Save to My wings keeps a wing to use again. Test in Airfoil opens it on its own.\n"
         "- Add part > From My wings puts a saved wing in place of this plane's wing; the engines move onto it.",
         kNone},
        {kPropertiesWindow, "prop.Part", W, "Properties: the part",
         "Everything about the selected part (here, the main wing).\n"
         "- Name: shown in the list.\n"
         "- Mirror: gives it a twin on the other side.\n"
         "- Position x, y, z: where it sits: x back from the nose, y to the right, z up.",
         kNone},
        {kPropertiesWindow, "prop.Size", W, "Wing size",
         "- Length: front to back at the root (the chord). Longer: more wing area, more lift, a little more drag.\n"
         "- Width: tip to tip (the span). Wider: more lift and less drag from lift.\n"
         "- Height: how thick it is. Thicker stalls later but has more drag.",
         kNone},
        {kPropertiesWindow, "prop.Airfoil", W, "Airfoil: the wing's cross-section",
         "- NACA code: 4 digits. 2412 = 2% camber, at 40% of the way back, 12% thick.\n"
         "- Max camber: how curved. More = more lift at the same pitch, a little more drag.\n"
         "- Camber position: where the curve peaks. Further forward = gentler stall.\n"
         "- Thickness: thicker (up to 15%) stalls later and gentler; thinner has less drag.\n"
         "- Sharp trailing edge, Points per side: small details of the outline.",
         kNone},
        {kPropertiesWindow, "prop.Shape", W, "Wing shape",
         "- Span: tip to tip. Long, slim wings lose less at the tips: the best way to a high lift / drag.\n"
         "- Root / Tip chord: a smaller tip spreads the lift evenly; too small and the tips stall first.\n"
         "- Sweep: angles it back. Needed near the speed of sound; costs a little lift when slow, and stalls sooner.\n"
         "- Dihedral: tips raised (90 degrees = a fin). Incidence: the part's own angle.\n"
         "- Twist: negative (washout) makes the tips stall last.",
         kNone},
        {kPropertiesWindow, "prop.Body", B, "Body",
         "- Length, Width, Height: its size. Long and slim has the least drag for its size.\n"
         "- Nose: how pointed. Tail cone: how gradually it narrows; longer = less drag.\n"
         "- Tail end: a blunt end leaves a wake: more drag. Tail rise: how far the tail end lifts up.",
         kNone},
        {kPropertiesWindow, "prop.Engine", E, "Engine",
         "- Type: propeller (pushes hardest at low speed) or jet (keeps pushing when fast).\n"
         "- Power and Propeller (diameter): a bigger propeller makes more thrust at low speed.\n"
         "- Thrust (jets): push standing still at sea level.\n"
         "- Length, Diameter: the engine casing. Bigger casings add drag.",
         kNone},
        {kPropertiesWindow, "prop.Test conditions", -1, "Test conditions",
         "- Airspeed: lift and drag grow with speed squared: twice as fast, four times the force.\n"
         "- Pitch: how far the nose is tilted up. More pitch, more lift, until the stall (often 12-18 degrees). Drag grows faster.\n"
         "- Altitude: higher air is thinner: less lift and drag at the same speed.\n"
         "- Temperature offset: a hot day thins the air like going higher.",
         kNone},
        {kViewportWindow, nullptr, W, "3D Editor",
         "- Drag the selected part's dots: green = span, blue = chords, orange = sweep, pink = dihedral, red = twist, "
         "cyan = camber, white square = move.\n"
         "- Left drag turns the view, right drag pans, the wheel zooms, F fits.\n"
         "- The cube at the top right: click a side, edge or corner to look from there, or drag it to turn the view.\n"
         "- The small cube under it: ready-made views, zoom, wireframe, a section view that cuts the design open, and the grid.\n"
         "- The arrow keys, Page Up and Page Down move the part a little; with Ctrl, further. Tab picks the next part.\n"
         "- Ctrl+Z undoes anything. F1 lists all the keys.",
         kNone},
        {nullptr, nullptr, -1, "Tips: more lift, less drag",
         "- More lift: more speed, more pitch (below the stall), more wing area or more camber.\n"
         "- Less drag: small, slim bodies and engines, a long tail cone, a thinner airfoil, less pitch.\n"
         "- Better lift / drag: longer, slimmer wings, and fly at the best pitch (the top of the lift / drag graph).\n"
         "- Lower stall speed: more wing area, more camber or less mass.\n\n"
         "Help > Guide to every value has every number and box, with more tips.",
         kGuide},
        {nullptr, nullptr, -1, "That's it!",
         "Home, at the right of the menu bar, takes you back to the start menu. The Airfoil section works the same way for one wing.",
         kHome},
    };
    const int step = std::clamp(ctx.tutorialStep, 0, kTutorialSteps - 1);
    const Step& st = kSteps[step];
    const float s = ctx.dpiScale;
    Project& project = ctx.project;

    // Once a step: show its panel, select its part, point at its spot.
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

    // What to light up: the spot (if drawn just now), else the whole panel.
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
    // The dimming goes in a see-through window brought to the front first, so the card (brought
    // to the front after it) stays bright on top. Clicks pass through to the app.
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##tutorialDim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImDrawList* fg = ImGui::GetWindowDrawList();
    const ImVec2 vlo = vp->Pos, vhi(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    const ImU32 dim = IM_COL32(0, 0, 0, 155);

    // The card goes beside the lit spot, where there's room (its size from last frame).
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
        fg->AddRect(r.Min, r.Max, IM_COL32(90, 170, 255, 255), 4.0f * s, 0, 3.0f * s);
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
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * s);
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
    ImGui::PopStyleVar(2);
    if (finish) {
        ctx.tutorialStep = -1;
        ctx.tutorialTarget.clear();
        ctx.settings.tutorialSeen = true;
        ctx.settingsChanged = true;
    }
}

}  // namespace aw::ui
