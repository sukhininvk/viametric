#include "view/main_window.h"
#include "localization.h"
#include "model/removable_drives.h"

#include <imgui.h>

namespace viametric
{
namespace
{
void DrawDriveSelector(RemovableDrives& drives, const Localization& strings)
{
    const auto* selected = drives.Selected();
    const bool empty = drives.Items().empty();
    const char* preview = selected ? selected->displayName.c_str()
                                   : strings.Get(empty ? "drive.none" : "drive.choose");

    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(strings.Get("drive.title"));
    ImGui::BeginDisabled(empty);
    ImGui::SetNextItemWidth(16 * ImGui::GetFontSize());
    if (ImGui::BeginCombo("##drive", preview))
    {
        for (const auto& drive : drives.Items())
        {
            const bool active = &drive == selected;
            ImGui::PushID(drive.root.c_str());
            if (ImGui::Selectable(drive.displayName.c_str(), active))
                drives.Select(drive);
            if (active)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
}
} // namespace

void MainWindow::ApplyStyle(float displayScale)
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = 16.0f;
    style.FramePadding = {8, 6};
    style.WindowRounding = 6;
    style.FrameRounding = 4;
    style.GrabRounding = 3;
    style.SeparatorTextBorderSize = 1;
    style.SeparatorTextPadding = {0, 5};
    style.Colors[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.12f, 0.16f, 1.0f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.22f, 0.29f, 1.0f);
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.11f, 0.14f, 0.18f, 1.0f);
    if (displayScale > 0)
    {
        style.ScaleAllSizes(displayScale);
        style.FontScaleDpi = displayScale;
    }
}

MainWindow::Action MainWindow::Draw(RemovableDrives& drives, bool blocked)
{
    Action action = Action::None;
    if (ImGui::BeginMainMenuBar())
    {
        ImGui::BeginDisabled(blocked);
        if (ImGui::BeginMenu(strings_.Get("menu.file")))
        {
            if (ImGui::MenuItem(strings_.Get("menu.exit")))
                action = Action::Exit;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(strings_.Get("menu.settings")))
        {
            if (ImGui::MenuItem(strings_.Get("settings.title"), nullptr, false, drives.Selected() != nullptr))
                action = Action::OpenSettings;
            if (!drives.Selected())
                ImGui::TextDisabled("%s", strings_.Get("settings.selectCard"));
            ImGui::EndMenu();
        }
        DrawDriveSelector(drives, strings_);
        ImGui::EndDisabled();
        ImGui::EndMainMenuBar();
    }

    return action;
}
} // namespace viametric
