#pragma once
// How the app looks: flat, calm and simple. Light is the normal theme, dark is in View > Theme.

struct ImFont;

namespace aw {

struct SceneStyle;

enum class ThemeKind { Dark, Light };

struct Fonts {
    ImFont* ui = nullptr;    // Segoe UI, the font of Windows
    ImFont* mono = nullptr;  // Consolas for numbers, so they line up
    float monoSize = 13.0f;  // the size of its letters
    ImFont* title = nullptr;     // the name on the home screen, in our own letters
};

// Loads the fonts, once at the start. dpiScale: how much Windows enlarges things on this screen.
Fonts loadFonts(float dpiScale);

// Sets all colours and spacing, also for the graphs and the 3D view.
void applyTheme(ThemeKind kind, float dpiScale, SceneStyle& scene);

}  // namespace aw
