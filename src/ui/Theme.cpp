#include "ui/Theme.h"

#include <filesystem>

#include <imgui.h>
#include <implot.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "render/SceneRenderer.h"

namespace aw {
namespace {

constexpr float kUiFontSize = 15.0f;
constexpr float kMonoFontSize = 13.0f;

ImVec4 rgb(int r, int g, int b, float a = 1.0f) { return {r / 255.0f, g / 255.0f, b / 255.0f, a}; }

void setSpacing(ImGuiStyle& s) {
    s.WindowRounding = 0.0f;
    s.ChildRounding = 0.0f;
    s.FrameRounding = 0.0f;
    s.PopupRounding = 0.0f;
    s.ScrollbarRounding = 0.0f;
    s.GrabRounding = 0.0f;
    s.TabRounding = 0.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.PopupBorderSize = 1.0f;
    s.TabBorderSize = 0.0f;
    s.WindowPadding = ImVec2(8, 8);
    s.FramePadding = ImVec2(6, 3);
    s.ItemSpacing = ImVec2(8, 5);
    s.ItemInnerSpacing = ImVec2(5, 4);
    s.CellPadding = ImVec2(6, 3);
    s.IndentSpacing = 16.0f;
    s.ScrollbarSize = 13.0f;
    s.GrabMinSize = 9.0f;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.SeparatorTextBorderSize = 1.0f;
    s.DockingSeparatorSize = 2.0f;
}

void darkColors(ImGuiStyle& s, SceneStyle& scene) {
    ImVec4* c = s.Colors;
    const ImVec4 bg = rgb(30, 31, 34), panel = rgb(37, 38, 42), frame = rgb(46, 48, 53), frameHover = rgb(56, 59, 65),
                 frameActive = rgb(64, 67, 74), border = rgb(58, 60, 66), text = rgb(220, 221, 224),
                 textDim = rgb(128, 131, 139), accent = rgb(76, 139, 245), accentDim = rgb(52, 92, 160);
    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = textDim;
    c[ImGuiCol_WindowBg] = panel;
    c[ImGuiCol_ChildBg] = panel;
    c[ImGuiCol_PopupBg] = rgb(40, 41, 46);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_FrameBg] = frame;
    c[ImGuiCol_FrameBgHovered] = frameHover;
    c[ImGuiCol_FrameBgActive] = frameActive;
    c[ImGuiCol_TitleBg] = bg;
    c[ImGuiCol_TitleBgActive] = bg;
    c[ImGuiCol_TitleBgCollapsed] = bg;
    c[ImGuiCol_MenuBarBg] = bg;
    c[ImGuiCol_ScrollbarBg] = panel;
    c[ImGuiCol_ScrollbarGrab] = frameActive;
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(80, 84, 92);
    c[ImGuiCol_ScrollbarGrabActive] = rgb(96, 100, 110);
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_CheckboxSelectedBg] = frame;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = rgb(110, 162, 250);
    c[ImGuiCol_Button] = frame;
    c[ImGuiCol_ButtonHovered] = frameHover;
    c[ImGuiCol_ButtonActive] = accentDim;
    c[ImGuiCol_Header] = rgb(48, 55, 70);
    c[ImGuiCol_HeaderHovered] = rgb(56, 64, 82);
    c[ImGuiCol_HeaderActive] = accentDim;
    c[ImGuiCol_Separator] = border;
    c[ImGuiCol_SeparatorHovered] = accentDim;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = accentDim;
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = bg;
    c[ImGuiCol_TabHovered] = frameHover;
    c[ImGuiCol_TabSelected] = panel;
    c[ImGuiCol_TabSelectedOverline] = accent;
    c[ImGuiCol_TabDimmed] = bg;
    c[ImGuiCol_TabDimmedSelected] = panel;
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_DockingPreview] = rgb(76, 139, 245, 0.45f);
    c[ImGuiCol_DockingEmptyBg] = bg;
    c[ImGuiCol_PlotLines] = accent;
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_TableHeaderBg] = rgb(42, 44, 49);
    c[ImGuiCol_TableBorderStrong] = border;
    c[ImGuiCol_TableBorderLight] = rgb(48, 50, 55);
    c[ImGuiCol_TableRowBg] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgb(255, 255, 255, 0.025f);
    c[ImGuiCol_TextSelectedBg] = rgb(76, 139, 245, 0.35f);
    c[ImGuiCol_NavCursor] = accent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.45f);

    scene.background = {0.125f, 0.13f, 0.145f, 1.0f};
    scene.gridMinor = {0.27f, 0.28f, 0.31f, 1.0f};
    scene.gridMajor = {0.38f, 0.39f, 0.43f, 1.0f};
    scene.surface = {0.76f, 0.77f, 0.79f};
    scene.edges = {0.06f, 0.06f, 0.07f, 1.0f};
    scene.windArrow = {0.42f, 0.60f, 0.93f, 1.0f};
}

void lightColors(ImGuiStyle& s, SceneStyle& scene) {
    ImVec4* c = s.Colors;
    const ImVec4 bg = rgb(229, 230, 233), panel = rgb(243, 244, 246), frame = rgb(255, 255, 255),
                 frameHover = rgb(235, 238, 244), frameActive = rgb(222, 228, 240), border = rgb(196, 199, 205),
                 text = rgb(32, 33, 36), textDim = rgb(130, 134, 142), accent = rgb(37, 99, 214), accentDim = rgb(170, 196, 240);
    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = textDim;
    c[ImGuiCol_WindowBg] = panel;
    c[ImGuiCol_ChildBg] = panel;
    c[ImGuiCol_PopupBg] = rgb(250, 250, 251);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_FrameBg] = frame;
    c[ImGuiCol_FrameBgHovered] = frameHover;
    c[ImGuiCol_FrameBgActive] = frameActive;
    c[ImGuiCol_TitleBg] = bg;
    c[ImGuiCol_TitleBgActive] = bg;
    c[ImGuiCol_TitleBgCollapsed] = bg;
    c[ImGuiCol_MenuBarBg] = bg;
    c[ImGuiCol_ScrollbarBg] = panel;
    c[ImGuiCol_ScrollbarGrab] = rgb(196, 199, 205);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(170, 174, 182);
    c[ImGuiCol_ScrollbarGrabActive] = rgb(150, 154, 162);
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_CheckboxSelectedBg] = frame;
    c[ImGuiCol_SliderGrab] = accentDim;  // pale, so the value on top can be read
    c[ImGuiCol_SliderGrabActive] = rgb(140, 174, 232);
    c[ImGuiCol_Button] = rgb(232, 234, 238);
    c[ImGuiCol_ButtonHovered] = rgb(220, 224, 232);
    c[ImGuiCol_ButtonActive] = accentDim;
    c[ImGuiCol_Header] = rgb(214, 224, 242);
    c[ImGuiCol_HeaderHovered] = rgb(224, 232, 246);
    c[ImGuiCol_HeaderActive] = accentDim;
    c[ImGuiCol_Separator] = border;
    c[ImGuiCol_SeparatorHovered] = accentDim;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = accentDim;
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = bg;
    c[ImGuiCol_TabHovered] = frameHover;
    c[ImGuiCol_TabSelected] = panel;
    c[ImGuiCol_TabSelectedOverline] = accent;
    c[ImGuiCol_TabDimmed] = bg;
    c[ImGuiCol_TabDimmedSelected] = panel;
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_DockingPreview] = rgb(37, 99, 214, 0.35f);
    c[ImGuiCol_DockingEmptyBg] = bg;
    c[ImGuiCol_PlotLines] = accent;
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_TableHeaderBg] = rgb(232, 234, 238);
    c[ImGuiCol_TableBorderStrong] = border;
    c[ImGuiCol_TableBorderLight] = rgb(220, 222, 227);
    c[ImGuiCol_TableRowBg] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgb(0, 0, 0, 0.025f);
    c[ImGuiCol_TextSelectedBg] = rgb(37, 99, 214, 0.25f);
    c[ImGuiCol_NavCursor] = accent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.25f);

    scene.background = {0.93f, 0.935f, 0.945f, 1.0f};
    scene.gridMinor = {0.80f, 0.81f, 0.83f, 1.0f};
    scene.gridMajor = {0.66f, 0.67f, 0.70f, 1.0f};
    scene.surface = {0.87f, 0.88f, 0.90f};
    scene.edges = {0.12f, 0.12f, 0.14f, 1.0f};
    scene.windArrow = {0.15f, 0.39f, 0.84f, 1.0f};
}

// Our own letters for the name. They are inside the program (resources/Aerowright.rc.in).
ImFont* titleFont() {
#ifdef _WIN32
    HRSRC found = FindResourceA(nullptr, "TITLE_FONT", MAKEINTRESOURCEA(10));  // 10 = plain data
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data) return nullptr;
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;  // it stays in the program's own memory
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, static_cast<int>(SizeofResource(nullptr, found)), kUiFontSize, &config);
#else
    return nullptr;
#endif
}

}  // namespace

Fonts loadFonts(float dpiScale) {
    ImGuiIO& io = ImGui::GetIO();
    Fonts fonts;
    // The fonts that come with Windows.
    const char* uiPath = "C:\\Windows\\Fonts\\segoeui.ttf";
    const char* monoPath = "C:\\Windows\\Fonts\\consola.ttf";
    if (std::filesystem::exists(uiPath)) fonts.ui = io.Fonts->AddFontFromFileTTF(uiPath, kUiFontSize);
    if (!fonts.ui) fonts.ui = io.Fonts->AddFontDefault();
    if (std::filesystem::exists(monoPath)) fonts.mono = io.Fonts->AddFontFromFileTTF(monoPath, kMonoFontSize);
    if (!fonts.mono) fonts.mono = fonts.ui;
    fonts.monoSize = kMonoFontSize;
    fonts.title = titleFont();
    if (!fonts.title) fonts.title = fonts.ui;
    ImGui::GetStyle().FontSizeBase = kUiFontSize;
    ImGui::GetStyle().FontScaleDpi = dpiScale;
    return fonts;
}

void applyTheme(ThemeKind kind, float dpiScale, SceneStyle& scene) {
    ImGuiStyle& style = ImGui::GetStyle();
    const float fontSize = style.FontSizeBase, fontScale = style.FontScaleDpi;
    style = ImGuiStyle();
    style.FontSizeBase = fontSize;
    style.FontScaleDpi = fontScale;
    setSpacing(style);
    if (kind == ThemeKind::Dark) {
        darkColors(style, scene);
        ImPlot::StyleColorsDark();
    } else {
        lightColors(style, scene);
        ImPlot::StyleColorsLight();
    }
    style.ScaleAllSizes(dpiScale);

    ImPlotStyle& plot = ImPlot::GetStyle();
    plot.PlotBorderSize = 1.0f;
    plot.MinorAlpha = 0.35f;
    plot.PlotPadding = ImVec2(8, 8);
    plot.Colors[ImPlotCol_FrameBg] = style.Colors[ImGuiCol_WindowBg];
    plot.Colors[ImPlotCol_PlotBg] = kind == ThemeKind::Dark ? rgb(28, 29, 32) : rgb(255, 255, 255);
    plot.Colors[ImPlotCol_PlotBorder] = style.Colors[ImGuiCol_Border];
    plot.Colors[ImPlotCol_AxisGrid] = kind == ThemeKind::Dark ? rgb(54, 56, 62) : rgb(224, 228, 235);
    plot.Colors[ImPlotCol_LegendBg] = style.Colors[ImGuiCol_PopupBg];
    plot.Colors[ImPlotCol_LegendBorder] = style.Colors[ImGuiCol_Border];
}

}  // namespace aw
