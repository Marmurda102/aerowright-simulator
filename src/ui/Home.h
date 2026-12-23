#pragma once
// The home menu (what the app opens on): a flying wing in a sky with clouds,
// with Start, Open, Tutorial, Help and Settings. And the guided tutorial
// drawn over the workspace.

namespace aw {
struct AppContext;
}

namespace aw::ui {

void drawHome(AppContext& ctx);
// Call after every panel has been drawn.
void drawTutorial(AppContext& ctx);
inline constexpr int kTutorialSteps = 25;

}  // namespace aw::ui
