#include "ui/Layout.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <initializer_list>

namespace aw::ui {

bool dockSpaceWithDefaultLayout(bool reset) {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID dockId = ImGui::GetID("AerowrightDockSpace");

    ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockId);
    const bool arrange = reset || node == nullptr || !node->IsSplitNode();
    if (arrange) {
        ImGui::DockBuilderRemoveNode(dockId);
        ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockId, viewport->WorkSize);

        ImGuiID left = 0, right = 0, centre = 0, leftTop = 0, leftBottom = 0;
        // The middle (wind tunnel and 3D editor) gets most of the room.
        ImGui::DockBuilderSplitNode(dockId, ImGuiDir_Left, 0.19f, &left, &centre);
        ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.34f, &right, &centre);
        ImGui::DockBuilderSplitNode(left, ImGuiDir_Up, 0.42f, &leftTop, &leftBottom);

        ImGui::DockBuilderDockWindow(kAirframeWindow, leftTop);
        ImGui::DockBuilderDockWindow(kPropertiesWindow, leftBottom);
        ImGui::DockBuilderDockWindow(kViewportWindow, centre);
        ImGui::DockBuilderDockWindow(kTunnelWindow, centre);
        for (const char* window : {kGraphsWindow, kBalanceWindow, kEnvelopeWindow, kStructureWindow, kSpanWindow, kResultsWindow, kPlotsWindow, kConsoleWindow}) ImGui::DockBuilderDockWindow(window, right);
        ImGui::DockBuilderFinish(dockId);
    }
    ImGui::DockSpaceOverViewport(dockId, viewport, ImGuiDockNodeFlags_None);
    return arrange;
}

}  // namespace aw::ui
