#include "view/main_window.h"
#include "localization.h"
#include "model/frame_timing.h"

#include <imgui.h>
#include <implot.h>

#include <cfloat>
#include <cstdio>

namespace viametric
{
namespace
{
constexpr ImU32 accent = IM_COL32(85, 206, 194, 255);

void DrawWorkspace(const Localization& strings)
{
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    auto* draw = ImGui::GetBackgroundDrawList();
    const float unit = ImGui::GetFontSize();
    const float y = center.y - 2.5f * unit;
    draw->AddRect({center.x - 1.6f * unit, y - unit}, {center.x + 1.6f * unit, y + unit},
                  accent, 0.4f * unit, 0.14f * unit);
    draw->AddTriangleFilled({center.x - 0.3f * unit, y - 0.5f * unit},
                            {center.x - 0.3f * unit, y + 0.5f * unit},
                            {center.x + 0.5f * unit, y}, accent);

    const auto centeredText = [&](const char* text, float top, ImU32 color) {
        draw->AddText({center.x - ImGui::CalcTextSize(text).x * 0.5f, top}, color, text);
    };
    ImGui::PushFont(nullptr, 28.0f);
    centeredText(strings.Get("app.title"), center.y - 0.5f * unit, IM_COL32(232, 238, 244, 255));
    ImGui::PopFont();
    centeredText(strings.Get("workspace.no_recording"), center.y + 1.8f * unit, IM_COL32(145, 159, 175, 255));
}

int FormatMilliseconds(double value, char* buffer, int size, void* data)
{
    const char* unit = *static_cast<const char**>(data);
    return std::snprintf(buffer, size, "%.1f %s", value, unit);
}

void DrawFrameTiming(const FrameTiming& timing, bool& visible, const Localization& strings)
{
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({24 * unit, 16 * unit}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({19 * unit, 15 * unit}, {FLT_MAX, FLT_MAX});
    if (ImGui::Begin(strings.Get("timing.title"), &visible))
    {
        const char* ms = strings.Get("unit.ms");
        ImGui::Text("%.1f %s   %.2f %s", timing.framesPerSecond, strings.Get("unit.fps"),
                    timing.milliseconds.back(), ms);
        if (ImPlot::BeginPlot("##timing", {-1, -1}, ImPlotFlags_CanvasOnly | ImPlotFlags_NoInputs))
        {
            ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_NoDecorations, ImPlotAxisFlags_AutoFit);
            ImPlot::SetupAxisFormat(ImAxis_Y1, FormatMilliseconds, &ms);
            ImPlot::PlotLine(strings.Get("timing.frame_time"), timing.milliseconds.data(),
                             static_cast<int>(timing.milliseconds.size()),
                             1.0, 0.0, {ImPlotProp_LineColor, accent});
            ImPlot::EndPlot();
        }
    }
    ImGui::End();
}
} // namespace

MainWindow::MainWindow(float displayScale, const Localization& strings) : strings_(strings)
{
    ImGui::StyleColorsDark();
    ImPlot::StyleColorsDark();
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

MainWindow::Action MainWindow::Draw(const FrameTiming& timing, bool showTiming)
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
        if (ImGui::BeginMenu(strings_.Get("menu.view")))
        {
            if (ImGui::MenuItem(strings_.Get("timing.title"), nullptr, showTiming))
                action = Action::ToggleFrameTiming;
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    DrawWorkspace(strings_);
    if (showTiming)
    {
        DrawFrameTiming(timing, showTiming, strings_);
        if (!showTiming)
            action = Action::ToggleFrameTiming;
    }
    return action;
}
} // namespace viametric
