#pragma once
// The home screen: a flying wing in the sky, with Start, Open, Tutorial, Help and Settings. Also
// the tutorial that is drawn over the app.

namespace aw {
struct AppContext;
}

namespace aw::ui {

void drawHome(AppContext& ctx);
// Call after every panel has been drawn.
void drawTutorial(AppContext& ctx);
inline constexpr int kTutorialSteps = 25;

}  // namespace aw::ui
