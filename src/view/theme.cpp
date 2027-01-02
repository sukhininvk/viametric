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
    c[ImGuiCol_WindowBg] = c[ImGuiCol_ScrollbarBg] = ImGui::ColorConvertU32ToFloat4(theme::background);
    c[ImGuiCol_TabSelected] = ImGui::ColorConvertU32ToFloat4(theme::panel);
    c[ImGuiCol_Button] = ImGui::ColorConvertU32ToFloat4(theme::toolbar);
    c[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(theme::menuPopup);
    c[ImGuiCol_MenuBarBg] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Tab] = ImGui::ColorConvertU32ToFloat4(theme::field);
    c[ImGuiCol_Header] = ImGui::ColorConvertU32ToFloat4(theme::selection);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_TabHovered] = c[ImGuiCol_HeaderHovered] =
        c[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(theme::hover);
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] =
        c[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(theme::pressed);
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = ImGui::ColorConvertU32ToFloat4(theme::panelBorder);
    c[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(theme::track);
    c[ImGuiCol_ScrollbarGrabHovered] = c[ImGuiCol_TextDisabled];
    c[ImGuiCol_CheckMark] = c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_NavCursor] =
        c[ImGuiCol_ScrollbarGrabActive] = ImGui::ColorConvertU32ToFloat4(theme::accent);
    // Slider values are drawn over the grab, including while dragging.
    c[ImGuiCol_TextSelectedBg] = c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(theme::primaryButton);
    c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive];
    c[ImGuiCol_SliderGrab].w *= theme::sliderOpacity;

    style.ScaleAllSizes(displayScale);
    style.FontScaleDpi = displayScale;
}

MenuLayout::MenuLayout()
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    rowHeight = std::round(24 * scale);
    inset = std::round(3 * scale);
    // Odd horizontal spacing aligns ImGui's menu anchor with the highlight.
    barItemPadding = 2 * inset + 1;
    rounding = std::round(6 * scale);
    textPadding = std::round(10 * scale);
    labelOffset = std::round(32 * scale);
    maxDriveFieldWidth = std::round(258 * scale);
}

float MenuLayout::ItemWidth(const char* label, const char* shortcut) const
{
    float width = labelOffset + ImGui::CalcTextSize(label).x + textPadding;
    if (shortcut)
        width += 2 * textPadding + ImGui::CalcTextSize(shortcut).x;
    // The highlight extends into the symmetric window padding on both sides.
    return std::max(width, 2 * labelOffset);
}

float MenuLayout::DriveFieldWidth(const char* preview, float fileMenuWidth, float available) const
{
    const float content = textPadding + ImGui::CalcTextSize(preview).x + rowHeight;
    const float width = std::max(fileMenuWidth, std::min(content, maxDriveFieldWidth));
    // Leave room for the window buttons even when the File menu would be too wide.
    return std::min(width, std::max(4 * ImGui::GetFontSize(), std::floor(available)));
}

void PushMenuStyle()
{
    const MenuLayout menu;
    ImGui::PushFont(nullptr, theme::menuFontSize);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, menu.rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_MenuItemRounding, menu.rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, menu.rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, menu.rounding);
    // Put the spare pixel below the baseline when the line height is odd.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        {menu.labelOffset, menu.inset + std::ceil((menu.rowHeight - ImGui::GetFontSize()) / 2)});
    ImGui::PushStyleColor(ImGuiCol_Header, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::menuPressed);
}

void PopMenuStyle()
{
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(6);
    ImGui::PopFont();
}

static void DrawMenuShadow(float clipTop)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const auto pos = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const ImVec2 end{pos.x + size.x, pos.y + size.y};
    auto* draw = ImGui::GetWindowDrawList();
    // Keep the shadow on the popup's layer, outside its rounded corners.
    draw->PushClipRect({0, clipTop}, ImGui::GetIO().DisplaySize);
    const float radius = std::round(10 * scale);
    for (float spread = 1; spread <= radius; ++spread)
    {
        const float opacity = (1 - (spread - 1) / radius) / scale;
        draw->AddRect(pos, end, ImGui::GetColorU32(theme::menuShadow, opacity),
                      ImGui::GetStyle().PopupRounding, spread, ImDrawFlags_StrokeOutside);
    }
    draw->PopClipRect();
}

void BeginMenuRows(float clipTop)
{
    DrawMenuShadow(clipTop);
    const MenuLayout menu;
    // ImGui expands highlights by half the spacing, rounding down at the top.
    const float spacing = menu.rowHeight - ImGui::GetFontSize();
    ImGui::SetCursorPosY(menu.inset + std::floor(spacing / 2));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2 * (menu.labelOffset - menu.inset), spacing});
}

void EndMenuRows()
{
    ImGui::PopStyleVar();
}

std::string ShortenLabel(const char* label, float width)
{
    if (ImGui::CalcTextSize(label).x <= width)
        return {};

    // Reserve the ellipsis and let the font find a UTF-8 boundary.
    constexpr auto ellipsis = "\xe2\x80\xa6";
    const char* end = label;
    ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), width - ImGui::CalcTextSize(ellipsis).x,
                                    0, label, nullptr, &end);
    return std::string(label, end) + ellipsis;
}

void SetItemTooltip(const char* text)
{
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        return;

    const MenuLayout menu;
    PushMenuStyle();
    // Tooltips use window rounding and have no icon column.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, menu.rounding);
    ImGui::PushStyleVarX(ImGuiStyleVar_WindowPadding, menu.textPadding);
    if (ImGui::BeginTooltip())
    {
        BeginMenuRows();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetMainViewport()->Size.x - 4 * menu.textPadding);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        EndMenuRows();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar(2);
    PopMenuStyle();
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
