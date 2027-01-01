#include "view/theme.h"

#include <algorithm>
#include <cmath>

namespace viametric::ui
{
void ApplyTheme(float displayScale)
{
    auto& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    style.FontSizeBase = theme::fontSize;
    style.FramePadding = theme::framePadding;
    style.ItemSpacing = theme::itemSpacing;
    style.FrameRounding = style.PopupRounding = style.GrabRounding = style.ImageRounding = theme::rounding;
    style.ChildRounding = theme::panelRounding;
    style.TabRounding = theme::tabRounding;
    style.TabBarOverlineSize = theme::tabIndicator;
    style.ScrollbarSize = theme::scrollbarSize;
    style.SeparatorTextBorderSize = theme::separatorThickness;
    style.SeparatorTextPadding = {0, theme::framePadding.y};
    style.WindowBorderSize = theme::windowBorder;

    auto& c = style.Colors;
    c[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(theme::text);
    c[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(theme::muted);
    c[ImGuiCol_WindowBg] = c[ImGuiCol_Tab] = c[ImGuiCol_ScrollbarBg] = ImGui::ColorConvertU32ToFloat4(theme::background);
    c[ImGuiCol_TabSelected] = ImGui::ColorConvertU32ToFloat4(theme::panel);
    c[ImGuiCol_Button] = ImGui::ColorConvertU32ToFloat4(theme::toolbar);
    c[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(theme::popup);
    c[ImGuiCol_MenuBarBg] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_FrameBg] = ImGui::ColorConvertU32ToFloat4(theme::field);
    c[ImGuiCol_Header] = ImGui::ColorConvertU32ToFloat4(theme::selection);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_TabHovered] = c[ImGuiCol_HeaderHovered] =
        c[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(theme::hover);
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] =
        c[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(theme::pressed);
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = c[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(theme::track);
    c[ImGuiCol_ScrollbarGrabHovered] = c[ImGuiCol_TextDisabled];
    c[ImGuiCol_CheckMark] = c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_NavCursor] =
        c[ImGuiCol_ScrollbarGrabActive] = ImGui::ColorConvertU32ToFloat4(theme::accent);
    // Slider values are drawn over the grab, including while dragging.
    c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(theme::primaryButton);
    c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive];
    c[ImGuiCol_SliderGrab].w *= theme::sliderOpacity;

    style.ScaleAllSizes(displayScale);
    style.FontScaleDpi = displayScale;
}

void PushMenuStyle()
{
    const auto& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_MenuItemRounding, style.FrameRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, style.FrameRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, theme::menuRounding * style.FontScaleDpi);
    ImGui::PushStyleColor(ImGuiCol_Header, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::menuPressed);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::menuPopup);
    ImGui::PushStyleColor(ImGuiCol_Border, theme::menuBorder);
}

void PopMenuStyle()
{
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}

ImVec2 MenuPadding()
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    return {16 * scale, 12 * scale};
}

ImVec2 MenuItemSpacing()
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    return {24 * scale, 32 * scale - ImGui::GetFontSize()};
}

void DrawMenuShadow()
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const auto pos = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const ImVec2 end{pos.x + size.x, pos.y + size.y};
    auto* draw = ImGui::GetWindowDrawList();
    // Keep the shadow on the popup's layer, outside its rounded corners.
    draw->PushClipRectFullScreen();
    const float radius = std::round(14 * scale);
    for (float spread = 1; spread <= radius; ++spread)
    {
        const float opacity = (1 - (spread - 1) / radius) / scale;
        draw->AddRect(pos, end, ImGui::GetColorU32(theme::menuShadow, opacity),
                      theme::menuRounding * scale, spread, ImDrawFlags_StrokeOutside);
    }
    draw->PopClipRect();
}

void SetItemTooltip(const char* text)
{
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        return;

    // ImGui uses window rounding but popup borders and background for tooltips.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, theme::menuRounding * ImGui::GetStyle().FontScaleDpi);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, MenuPadding());
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::menuPopup);
    if (ImGui::BeginTooltip())
    {
        DrawMenuShadow();
        ImGui::TextUnformatted(text);
        ImGui::EndTooltip();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void PushFittedFont(float columns, float rows)
{
    const auto& style = ImGui::GetStyle();
    const auto size = ImGui::GetMainViewport()->Size;
    ImGui::PushFont(nullptr, std::min({style.FontSizeBase, size.x / (columns * style.FontScaleDpi),
                                      size.y / (rows * style.FontScaleDpi)}));
}

bool BeginWindow(const char* id, ImVec2 pos, ImVec2 size, ImVec2 padding, ImGuiWindowFlags flags)
{
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
    const bool visible = ImGui::Begin(id, nullptr, flags | ImGuiWindowFlags_NoDecoration |
                                                  ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    return visible;
}
} // namespace viametric::ui
