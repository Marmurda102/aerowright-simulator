#pragma once
// The cube in the 3D view's top right corner: shows which way you're looking,
// click a side, edge or corner to look from there, drag it to turn the view.
// Under it: Fit, and the camera and render options menu.

#include <imgui.h>

namespace aw {
struct AppContext;
}

namespace aw::ui {

// Draws it inside the picture [lo, hi]. Call after the picture's own mouse area
// (made with SetNextItemAllowOverlap) and with the picture already drawn.
void drawViewCube(AppContext& ctx, ImVec2 lo, ImVec2 hi);

}  // namespace aw::ui
