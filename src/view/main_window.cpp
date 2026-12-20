#include "view/main_window.h"
#include "localization.h"

#include <imgui.h>

namespace viametric
{
MainWindow::MainWindow(float displayScale, const Localization& strings) : strings_(strings)
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = 16.0f;
    style.FramePadding = {8, 6};
    style.WindowRounding = 6;
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.11f, 0.14f, 0.18f, 1.0f);
    if (displayScale > 0)
    {
        style.ScaleAllSizes(displayScale);
        style.FontScaleDpi = displayScale;
    }
}

MainWindow::Action MainWindow::Draw()
{
    Action action = Action::None;
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu(strings_.Get("menu.file")))
        {
            if (ImGui::MenuItem(strings_.Get("menu.exit")))
                action = Action::Exit;
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    return action;
}
} // namespace viametric
