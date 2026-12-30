#pragma once
// The cube at the top right of the 3D view. It shows which way you are looking. Click a side, edge
// or corner to look from there, or drag it to turn the view.

#include <imgui.h>

namespace aw {
struct AppContext;
}

namespace aw::ui {

// Draws it inside the picture. Call this after the picture has been drawn.
void drawViewCube(AppContext& ctx, ImVec2 lo, ImVec2 hi);

}  // namespace aw::ui
