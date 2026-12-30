#pragma once
// The menu bar, the status bar, all panels and the messages.

namespace aw {

struct AppContext;

namespace ui {

void drawMenuBar(AppContext& ctx);
void drawStatusBar(AppContext& ctx);
void drawAirframePanel(AppContext& ctx);
void drawPropertiesPanel(AppContext& ctx);
void drawViewportPanel(AppContext& ctx);
void drawResultsPanel(AppContext& ctx);
void drawPlotsPanel(AppContext& ctx);
void drawConsolePanel(AppContext& ctx);
void drawTunnelPanel(AppContext& ctx);
void drawGraphsPanel(AppContext& ctx);
void drawBalancePanel(AppContext& ctx);
void drawEnvelopePanel(AppContext& ctx);
void drawStructurePanel(AppContext& ctx);
void drawSpanPanel(AppContext& ctx);
void drawDialogs(AppContext& ctx);
// Help > Guide to every value.
void drawGuide(AppContext& ctx);
void handleShortcuts(AppContext& ctx);

}  // namespace ui
}  // namespace aw
