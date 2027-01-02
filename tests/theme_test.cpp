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

ImGuiIO& CreateTestContext(float scale)
{
    ImGui::CreateContext();
    ApplyTheme(scale);
    auto& io = ImGui::GetIO();
    Check(LoadInterfaceFont(*io.Fonts), "system font with Cyrillic support");
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {1080, 640};
    return io;
}

void TestTheme()
{
    for (float scale : {1.0f, 2.0f})
    {
        auto& io = CreateTestContext(scale);
        ImGui::NewFrame();
        auto* font = ImGui::GetFontBaked();
        for (ImWchar c = 0x0410; c <= 0x044F; ++c)
            Check(font->FindGlyphNoFallback(c), "missing Russian letter");
        Check(font->FindGlyphNoFallback(0x0401) && font->FindGlyphNoFallback(0x0451), "missing Yo");
        constexpr auto filename = "\xd1\x84\xd0\xbe\xd1\x82\xd0\xbe.jpeg";
        constexpr auto ellipsis = "\xe2\x80\xa6";
        Check(ShortenLabel(filename, ImGui::CalcTextSize(filename).x).empty(), "exact fit keeps full filename");
        const float width = ImGui::CalcTextSize("\xd1\x84\xd0\xbe").x + ImGui::CalcTextSize(ellipsis).x + 1;
        const auto shortened = ShortenLabel(filename, width);
        Check(shortened == std::string("\xd1\x84\xd0\xbe") + ellipsis && ImGui::CalcTextSize(shortened.c_str()).x <= width,
              "shortened filename fits and preserves UTF-8");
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
        CreateTestContext(scale);
        const MenuLayout menu;
        // Resize the same popup from a command menu to a compact speed menu.
        for (int frame = 0; frame < 4; ++frame)
        {
            ImGui::NewFrame();
            const float fontSize = ImGui::GetFontSize();
            PushMenuStyle();
            if (!frame)
                ImGui::OpenPopup("menu");
            ImGui::SetNextWindowPos({16, 16});
            const bool speed = frame >= 2;
            const char* firstLabel = speed ? "1x" : "Exit";
            const char* secondLabel = speed ? "0.5x" : "Select folder";
            const float width = std::max(menu.ItemWidth(firstLabel, speed ? nullptr : "Alt+F4"),
                                         menu.ItemWidth(secondLabel, speed ? nullptr : "Ctrl+O"));
            ImGui::SetNextWindowSizeConstraints({width, 0}, {width, FLT_MAX});
            Check(ImGui::BeginPopup("menu"), "menu opens");
            BeginMenuRows();
            ImGui::MenuItem(firstLabel);
            const auto first = ImGui::GetItemRectMin();
            const auto firstEnd = ImGui::GetItemRectMax();
            ImGui::MenuItem(secondLabel);
            if (frame)
            {
                const auto pos = ImGui::GetWindowPos();
                const auto size = ImGui::GetWindowSize();
                const auto& style = ImGui::GetStyle();
                const float labelEnd = menu.labelOffset + ImGui::CalcTextSize(secondLabel).x;
                if (speed)
                    Check(size.x >= labelEnd + menu.textPadding && size.x < 96 * scale, "compact speed menu");
                else
                {
                    Check(size.x == labelEnd + 3 * menu.textPadding + ImGui::CalcTextSize("Ctrl+O").x,
                          "command menu fits label and shortcut");
                    const float available = ImGui::GetIO().DisplaySize.x;
                    Check(menu.DriveFieldWidth("E:", size.x, available) == size.x, "drive field matches File menu");
                    std::string path = "E:/";
                    while (ImGui::CalcTextSize(path.c_str()).x < size.x)
                        path += "a";
                    const float fitted = menu.DriveFieldWidth(path.c_str(), size.x, available);
                    Check(fitted == menu.textPadding + ImGui::CalcTextSize(path.c_str()).x + menu.rowHeight,
                          "drive field fits path and arrow");
                    path.append(100, 'a');
                    Check(menu.DriveFieldWidth(path.c_str(), size.x, available) == menu.maxDriveFieldWidth,
                          "long path respects maximum width");
                    Check(menu.DriveFieldWidth(path.c_str(), size.x, size.x - 1) == size.x - 1,
                          "drive field respects available space");
                }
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
