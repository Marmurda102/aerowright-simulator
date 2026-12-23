#pragma once
// Aerowright look: flat, quiet, professional.
// Light is the default; dark is available from View > Theme.

struct ImFont;

namespace aw {

struct SceneStyle;

enum class ThemeKind { Dark, Light };

struct Fonts {
    ImFont* ui = nullptr;    // Segoe UI (system font) or ImGui's default
    ImFont* mono = nullptr;  // Consolas for numbers, so columns line up
    float monoSize = 13.0f;  // unscaled size to pass to PushFont
    ImFont* title = nullptr;     // home page: Bahnschrift, the DIN lettering of road signs and aircraft
};

// Loads fonts at the given DPI scale. Call once after ImGui::CreateContext().
Fonts loadFonts(float dpiScale);

// Applies ImGui + ImPlot colours and spacing, and fills the 3D scene colours.
void applyTheme(ThemeKind kind, float dpiScale, SceneStyle& scene);

}  // namespace aw
