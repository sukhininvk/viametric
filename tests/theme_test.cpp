#include "view/theme.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace viametric::ui;
namespace theme = viametric::theme;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void TestTheme()
{
    for (float scale : {1.0f, 2.0f})
    {
        ImGui::CreateContext();
        ApplyTheme(scale);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = {1080, 640};
        ImGui::NewFrame();
        const auto& style = ImGui::GetStyle();
        Check(style.FrameRounding == std::trunc(theme::rounding * scale) &&
              style.ChildRounding == std::trunc(theme::panelRounding * scale) &&
              style.FontSizeBase == theme::fontSize && style.FontScaleDpi == scale, "window DPI");
        Check(ImGui::GetColorU32(ImGuiCol_CheckMark) == theme::accent &&
              ImGui::GetColorU32(ImGuiCol_TabSelectedOverline) == theme::accent, "shared accent");
        Check(ImGui::GetColorU32(ImGuiCol_MenuBarBg) == ImGui::GetColorU32(ImGuiCol_WindowBg) &&
              style.WindowBorderSize == 0 && style.FrameBorderSize == 0, "seamless title bar");
        PushFittedFont(60, 32);
        Check(ImGui::GetFontSize() == std::min(std::round(theme::fontSize * scale), 18.0f), "font fits the viewport");
        if (BeginWindow("##test", {}, io.DisplaySize))
            ImGui::Button("Button");
        ImGui::End();
        ImGui::PopFont();
        ImGui::Render();
        Check(ImGui::GetDrawData()->TotalVtxCount > 0, "window rendered");
        ImGui::DestroyContext();
    }
}

void TestMenuGeometry()
{
    for (float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f})
    {
        ImGui::CreateContext();
        ApplyTheme(scale);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = {1080, 640};
        const MenuLayout menu;
        // The first frame measures the popup, the second uses its fitted size.
        for (int frame = 0; frame < 2; ++frame)
        {
            ImGui::NewFrame();
            const float fontSize = ImGui::GetFontSize();
            PushMenuStyle();
            if (!frame)
                ImGui::OpenPopup("menu");
            ImGui::SetNextWindowPos({16, 16});
            ImGui::SetNextWindowSizeConstraints({menu.width, 0}, {FLT_MAX, FLT_MAX});
            Check(ImGui::BeginPopup("menu"), "menu opens");
            BeginMenuRows();
            ImGui::MenuItem("First");
            const auto first = ImGui::GetItemRectMin();
            const auto firstEnd = ImGui::GetItemRectMax();
            ImGui::MenuItem("Second");
            if (frame)
            {
                const auto pos = ImGui::GetWindowPos();
                const auto size = ImGui::GetWindowSize();
                const auto& style = ImGui::GetStyle();
                Check(style.PopupBorderSize == 0 && style.PopupRounding == style.MenuItemRounding &&
                      style.PopupRounding == style.FrameRounding, "consistent menu corners");
                const float gap = std::round(3 * scale);
                Check(first.x == pos.x + gap && first.y == pos.y + gap &&
                      firstEnd.x == pos.x + size.x - gap && ImGui::GetItemRectMax().y == pos.y + size.y - gap,
                      "equal insets around menu items");
                Check(firstEnd.y - first.y == 24 * scale && ImGui::GetItemRectMin().y == firstEnd.y,
                      "adjacent menu rows on pixel boundaries");
            }
            EndMenuRows();
            ImGui::EndPopup();
            PopMenuStyle();
            Check(ImGui::GetFontSize() == fontSize, "menu restores content font");
            ImGui::Render();
        }
        ImGui::DestroyContext();
    }
}
} // namespace

int main()
{
    try
    {
        TestTheme();
        TestMenuGeometry();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
