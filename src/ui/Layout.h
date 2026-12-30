#pragma once
// The names of the panels, and where they go at first.

namespace aw::ui {

inline constexpr const char* kAirframeWindow = "Design";
inline constexpr const char* kPropertiesWindow = "Properties";
inline constexpr const char* kViewportWindow = "3D Editor";
inline constexpr const char* kResultsWindow = "Results";
inline constexpr const char* kPlotsWindow = "Outlines";
inline constexpr const char* kConsoleWindow = "Console";
inline constexpr const char* kTunnelWindow = "Wind Tunnel";
inline constexpr const char* kGraphsWindow = "Tests";
inline constexpr const char* kBalanceWindow = "Balance";
inline constexpr const char* kEnvelopeWindow = "Envelope";
inline constexpr const char* kStructureWindow = "Structure";
inline constexpr const char* kSpanWindow = "Lift along span";

// Makes the area that holds the panels. The first time, or if reset is true, it also puts them in
// place:
//   Design and Properties on the left, 3D Editor and Wind Tunnel in the middle, Tests, Balance,
//   Envelope and Structure on the right.
//   Lift along span, Results, Outlines and Console are hidden at first.
// True if it did.
bool dockSpaceWithDefaultLayout(bool reset);

}  // namespace aw::ui
