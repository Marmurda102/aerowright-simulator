#pragma once
// Window names and the default docked layout.

namespace aw::ui {

inline constexpr const char* kAirframeWindow = "Design";
inline constexpr const char* kPropertiesWindow = "Properties";
inline constexpr const char* kViewportWindow = "3D Editor";
inline constexpr const char* kResultsWindow = "Results";
inline constexpr const char* kPlotsWindow = "Outlines";
inline constexpr const char* kConsoleWindow = "Console";
inline constexpr const char* kTunnelWindow = "Wind Tunnel";
inline constexpr const char* kGraphsWindow = "Tests";
inline constexpr const char* kSpanWindow = "Lift along span";

// Creates the main dock space under the menu bar. On first run (or when
// reset is true) arranges the panels:
//   Design / Properties on the left, 3D Editor and Wind Tunnel in the
//   middle, Tests on the right. Lift along span, Results, Outlines and
//   Console are hidden at first and open as tabs on the right.
// Returns true when it did.
bool dockSpaceWithDefaultLayout(bool reset);

}  // namespace aw::ui
