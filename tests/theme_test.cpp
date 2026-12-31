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
} // namespace

int main()
{
    try
    {
        TestTheme();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
