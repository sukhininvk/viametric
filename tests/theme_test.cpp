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
              ImGui::GetColorU32(ImGuiCol_NavCursor) == theme::accent, "shared accent");
        Check(ImGui::GetColorU32(ImGuiCol_TabSelected) != ImGui::GetColorU32(ImGuiCol_Tab),
              "selected tab has a distinct background");
        Check(ImGui::GetColorU32(ImGuiCol_MenuBarBg) == ImGui::GetColorU32(ImGuiCol_WindowBg) &&
              style.WindowBorderSize == 0 && style.FrameBorderSize == 0, "seamless title bar");
        Check(ImGui::GetFontSize() == std::round(theme::font::secondary * scale), "fixed secondary font at window DPI");
        if (BeginWindow("##test", {}, io.DisplaySize))
            ImGui::Button("Button");
        ImGui::End();
        ImGui::Render();
        Check(ImGui::GetDrawData()->TotalVtxCount > 0, "window rendered");
        ImGui::DestroyContext();
    }
}

void TestPanelSplitters()
{
    auto& io = CreateTestContext(1);
    io.ConfigInputTrickleEventQueue = false;
    bool mapOpen = false;
    float mapTop = 0;
    auto frame = [&](float mouseX, float mouseY, bool down, float right = 814, float bottom = 414) {
        io.AddMousePosEvent(mouseX, mouseY);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
        ImGui::NewFrame();
        Check(BeginWindow("viewer", {}, io.DisplaySize), "viewer opens");
        const int vertices = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        const float x = PanelSplitter("sidebar", SplitAxis::X, {10, 10}, {right, bottom}, 4, (right - 14) / 4, 300, 150);
        const float y = PanelSplitter("chart", SplitAxis::Y, {10, 10}, {x - 4, bottom}, 4, (bottom - 14) / 4, 150, 80);
        if (mapOpen)
            mapTop = PanelSplitter("map", SplitAxis::Y, {x, 10}, {right, bottom}, 4, (bottom - 14) / 2, 120, 120);
        Check(ImGui::GetWindowDrawList()->VtxBuffer.Size == vertices, "splitters remain invisible");
        ImGui::End();
        ImGui::Render();
        return ImVec2{x, y};
    };
    const auto initial = frame(612, 200, false);
    Check(initial.x == 614 && initial.y == 314, "initial panel sizes");
    const auto enlarged = frame(0, 0, false, 1014, 514);
    Check(enlarged.x == 814 && enlarged.y == 414, "keep initial sidebar width and chart height on resize");
    frame(612, 200, false);
    frame(612, 200, true);
    Check(frame(12, 200, true).x == 314, "left panel minimum");
    Check(frame(800, 200, true).x == 664, "sidebar minimum");
    Check(frame(412, 200, true).x == 414, "drag tracks the original grab point");
    frame(412, 200, false);
    Check(frame(0, 0, false, 1014).x == 614, "keep dragged sidebar width on resize");
    frame(200, 312, true);
    const auto moved = frame(200, 212, true);
    Check(moved.x == 414 && moved.y == 214, "horizontal and vertical drags are independent");
    frame(200, 212, false);
    Check(frame(0, 0, false, 814, 514).y == 314, "keep dragged chart height on resize");
    frame(200, 212, true);
    frame(200, 212, false);
    Check(frame(200, 212, true).y == 314, "double-click restores default height");
    frame(200, 212, false);
    mapOpen = true;
    frame(600, 212, true);
    frame(600, 152, true);
    frame(600, 152, false);
    Check(mapTop == 154, "resize map panel");
    const auto resized = frame(0, 0, false, 1014, 514);
    Check(resized.x == 614 && resized.y == 414 && mapTop == 254, "only player and list grow with map open");
    Check(frame(0, 0, false, 614, 314).x == 314 && mapTop == 134, "respect minimum player and list sizes");
    Check(frame(0, 0, false).x == 414 && mapTop == 154, "restore preferred dimensions when space returns");
    mapOpen = false;
    frame(600, 152, false);
    mapOpen = true;
    Check(frame(600, 152, false).y == 314 && mapTop == 154, "reopening map preserves both panel heights");
    ImGui::DestroyContext();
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
            Check(ImGui::GetFontSize() == fontSize, "menu and content share the same size");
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
        TestPanelSplitters();
        TestMenuGeometry();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
