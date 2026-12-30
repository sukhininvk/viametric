#include "view/main_window.h"
#include "localization.h"
#include "model/removable_drives.h"

#include <imgui.h>

#include <algorithm>

namespace viametric
{
namespace
{
constexpr ImU32 panel = IM_COL32(42, 46, 51, 255);
constexpr ImU32 toolbar = IM_COL32(52, 57, 63, 255);
constexpr ImU32 divider = IM_COL32(24, 27, 31, 255);
constexpr ImU32 muted = IM_COL32(163, 172, 182, 255);
constexpr ImU32 accent = IM_COL32(73, 170, 244, 255);

void CenterText(float x, float y, const char* text, ImU32 color = muted)
{
    const ImVec2 size = ImGui::CalcTextSize(text);
    ImGui::GetWindowDrawList()->AddText({x - size.x / 2, y - size.y / 2}, color, text);
}

void DrawVideo(ImVec2 start, ImVec2 end, const Localization& strings)
{
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(start, end, IM_COL32(6, 8, 10, 255));
    const float em = ImGui::GetFontSize();
    const float x = (start.x + end.x) / 2;
    const float y = (start.y + end.y) / 2 - em;
    const ImU32 outline = IM_COL32(92, 103, 115, 255);
    draw->AddRect({x - 1.6f * em, y - em}, {x + 1.6f * em, y + em}, outline, 0.25f * em, 2);
    draw->AddTriangleFilled({x - 0.3f * em, y - 0.5f * em}, {x + 0.5f * em, y},
                            {x - 0.3f * em, y + 0.5f * em}, outline);
    CenterText(x, y + 2.3f * em, strings.Get("viewer.noVideo"));
}

// The timeline and transport controls stay inactive until a recording is loaded.
void DrawPlayback(ImVec2 start, ImVec2 end)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float track = start.y + 0.8f * em;
    const float y = end.y - 1.1f * em;
    const char* time = "00:00:00 / 00:00:00";
    const float timeX = end.x - em - ImGui::CalcTextSize(time).x;
    draw->AddRectFilled(start, end, divider);
    draw->AddLine({start.x + em, track}, {timeX - em, track}, IM_COL32(90, 97, 105, 255), 3);
    draw->AddRectFilled({start.x + em, track - 0.36f * em}, {start.x + em + 4, track + 0.36f * em}, accent);
    draw->AddText({timeX, track - em / 2}, muted, time);
    draw->AddRectFilled({start.x, start.y + 1.6f * em}, {end.x, end.y - 1}, panel);

    const float r = 0.4f * em;
    float x = start.x + 1.6f * em;
    auto triangle = [&](float direction) {
        draw->AddTriangleFilled({x - direction * r, y - r}, {x + direction * r, y},
                                {x - direction * r, y + r}, muted);
    };
    auto bar = [&](float offset) {
        draw->AddRectFilled({x + offset - 0.1f * em, y - r}, {x + offset + 0.1f * em, y + r}, muted);
    };
    triangle(-1);
    bar(-1.3f * r);
    x += 2.6f * em;
    triangle(1);
    x += 2.6f * em;
    bar(-0.5f * r);
    bar(0.5f * r);
    x += 2.6f * em;
    draw->AddRectFilled({x - r, y - r}, {x + r, y + r}, muted);
    x += 2.6f * em;
    triangle(1);
    bar(1.3f * r);
    x += 3 * em;
    draw->AddRectFilled({x - 1.5f * r, y - r}, {x + 1.5f * r, y + r}, muted, 2);
    draw->AddRectFilled({x - 0.7f * r, y - 1.3f * r}, {x + 0.7f * r, y}, muted);
    draw->AddCircleFilled({x, y}, 0.65f * r, panel);

    CenterText(end.x - 4.8f * em, y, "1x");
    x = end.x - 2 * em;
    draw->AddRectFilled({x - 1.3f * r, y - 0.5f * r}, {x - 0.6f * r, y + 0.5f * r}, muted);
    draw->AddQuadFilled({x - 0.7f * r, y - 0.5f * r}, {x, y - r}, {x, y + r},
                        {x - 0.7f * r, y + 0.5f * r}, muted);
    draw->PathArcTo({x, y}, 1.2f * r, -0.8f, 0.8f);
    draw->PathStroke(muted, 2);
}

void DrawTelemetry(ImVec2 start, ImVec2 end, const Localization& strings)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float split = end.x - 8 * em;
    draw->AddRectFilled(start, end, toolbar);
    draw->AddLine({split, start.y}, {split, end.y}, divider);
    const float speedX = (split + end.x) / 2;
    CenterText(speedX, start.y + 1.15f * em, strings.Get("viewer.speed"));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.5f);
    CenterText(speedX, (start.y + end.y) / 2, "0", IM_COL32_WHITE);
    ImGui::PopFont();
    CenterText(speedX, end.y - 1.2f * em, strings.Get("viewer.kmh"));

    const float left = start.x + 3.5f * em;
    const float right = split - em;
    const float top = start.y + 2.5f * em;
    const float bottom = end.y - em;
    const float legendY = start.y + 1.15f * em;
    const char* axes[] = {"viewer.longitudinal", "viewer.lateral", "viewer.vertical"};
    const ImU32 colors[] = {IM_COL32(89, 221, 229, 255), IM_COL32(140, 162, 255, 255),
                            IM_COL32(255, 145, 120, 255)};
    CenterText(start.x + 2 * em, legendY, "G");
    float x = left;
    for (int i = 0; i < 3; ++i)
    {
        const char* label = strings.Get(axes[i]);
        draw->AddLine({x, legendY}, {x + em, legendY}, colors[i], 2);
        x += 1.4f * em;
        draw->AddText({x, legendY - em / 2}, colors[i], label);
        x += ImGui::CalcTextSize(label).x + 1.5f * em;
    }
    const ImU32 grid = IM_COL32(78, 85, 93, 255);
    draw->AddRectFilled({left, top}, {right, bottom}, panel);
    for (int i = 0; i <= 10; ++i)
    {
        const float tick = left + (right - left) * i / 10;
        draw->AddLine({tick, top}, {tick, bottom}, grid);
    }
    const char* ticks[] = {"3", "1.5", "0", "-1.5", "-3"};
    for (int i = 0; i <= 4; ++i)
    {
        const float y = top + (bottom - top) * i / 4;
        CenterText(start.x + 2 * em, y, ticks[i]);
        draw->AddLine({left, y}, {right, y}, i == 2 ? muted : grid);
    }
}

void DrawMapIcon(float x, float y, float size, ImU32 color)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float r = size / 2;
    const float step = size / 3;
    const float thickness = size / 12;
    for (int i = 0; i <= 3; ++i)
    {
        const float left = x - r + i * step;
        const float top = y - r + (i % 2) * step / 2;
        const float bottom = top + size - step / 2;
        draw->AddLine({left, top}, {left, bottom}, color, thickness);
        if (i < 3)
        {
            const float dy = (i % 2 ? -1 : 1) * step / 2;
            draw->AddLine({left, top}, {left + step, top + dy}, color, thickness);
            draw->AddLine({left, bottom}, {left + step, bottom + dy}, color, thickness);
        }
    }
}

void DrawSidebar(ImVec2 start, ImVec2 end, const Localization& strings, int& tab, bool& mapOpen)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float width = end.x - start.x;
    const float row = 2.3f * em;
    const float center = start.x + width / 2;
    draw->AddRectFilled(start, end, panel);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(64, 81, 99, 255));
    struct Tab
    {
        const char* title;
        const char* empty;
    };
    constexpr Tab tabs[] = {{"viewer.files", "viewer.noFiles"}, {"viewer.events", "viewer.noEvents"},
                            {"viewer.photos", "viewer.noPhotos"}};
    const float tabWidth = width / IM_ARRAYSIZE(tabs);
    for (int i = 0; i < IM_ARRAYSIZE(tabs); ++i)
    {
        const float x = start.x + i * tabWidth;
        ImGui::SetCursorScreenPos({x, start.y});
        ImGui::PushStyleColor(ImGuiCol_Button, tab == i ? panel : divider);
        ImGui::PushStyleColor(ImGuiCol_Text, tab == i ? IM_COL32_WHITE : muted);
        if (ImGui::Button(strings.Get(tabs[i].title), {tabWidth, row}))
            tab = i;
        ImGui::PopStyleColor(2);
    }
    const float activeX = start.x + tab * tabWidth;
    draw->AddRectFilled({activeX, start.y + row - 2}, {activeX + tabWidth, start.y + row}, accent);

    const float mapHeight = mapOpen ? (end.y - start.y - 2 * row) * 0.45f : 0;
    const float mapY = end.y - mapHeight - row;
    CenterText(center, (start.y + row + mapY) / 2, strings.Get(tabs[tab].empty));
    ImGui::SetCursorScreenPos({start.x, mapY});
    ImGui::PushStyleColor(ImGuiCol_Button, toolbar);
    const bool toggle = ImGui::Button(strings.Get("viewer.map"), {width, row});
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
    const float y = mapY + row / 2;
    DrawMapIcon(start.x + 1.25f * em, y, em, accent);
    const float x = end.x - 1.25f * em;
    const float dy = (mapOpen ? 1 : -1) * 0.15f * em;
    draw->AddLine({x - 0.35f * em, y - dy}, {x, y + dy}, muted, 2);
    draw->AddLine({x, y + dy}, {x + 0.35f * em, y - dy}, muted, 2);
    if (mapOpen)
    {
        draw->AddRectFilled({start.x, mapY + row}, end, IM_COL32(29, 36, 42, 255));
        const float mid = end.y - mapHeight / 2;
        DrawMapIcon(center, mid - em, 2 * em, muted);
        CenterText(center, mid + 1.35f * em, strings.Get("viewer.noRoute"));
    }
    if (toggle)
        mapOpen = !mapOpen;
}

void DrawStatus(ImVec2 start, ImVec2 end, const RemovableDrives& drives, const Localization& strings)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const auto* drive = drives.Selected();
    const char* source = drive ? drive->root.c_str()
                               : strings.Get(drives.Items().empty() ? "drive.none" : "drive.choose");
    const char* gps = strings.Get("viewer.noGps");
    const float gpsX = end.x - em - ImGui::CalcTextSize(gps).x;
    draw->AddRectFilled({start.x, start.y + 1}, end, panel);
    draw->PushClipRect(start, {gpsX - em, end.y}, true);
    draw->AddText({start.x + em, start.y + 0.3f * em}, muted, source);
    draw->PopClipRect();
    draw->AddText({gpsX, start.y + 0.3f * em}, muted, gps);
}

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
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.13f, 0.30f, 0.43f, 1.0f);
    if (displayScale > 0)
    {
        style.ScaleAllSizes(displayScale);
        style.FontScaleDpi = displayScale;
    }
}

MainWindow::Action MainWindow::Draw(RemovableDrives& drives, bool blocked)
{
    Action action = Action::None;
    const auto* viewport = ImGui::GetMainViewport();
    // Keep room for all three tabs and the chart legend on high-DPI displays.
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const float font = std::min({15.0f, viewport->Size.x / (60 * scale), viewport->Size.y / (32 * scale)});
    ImGui::PushFont(nullptr, font);
    const float em = ImGui::GetFontSize();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0.45f * em, 0.32f * em});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(24, 59, 85, 255));
    if (ImGui::BeginMainMenuBar())
    {
        ImGui::BeginDisabled(blocked);
        if (ImGui::BeginMenu(strings_.Get("menu.file")))
        {
            if (ImGui::MenuItem(strings_.Get("menu.exit")))
                action = Action::Exit;
            ImGui::EndMenu();
        }
        DrawDriveSelector(drives, strings_);
        if (ImGui::BeginMenu(strings_.Get("menu.settings")))
        {
            if (ImGui::MenuItem(strings_.Get("settings.title"), nullptr, false, drives.Selected() != nullptr))
                action = Action::OpenSettings;
            if (!drives.Selected())
                ImGui::TextDisabled("%s", strings_.Get("settings.selectCard"));
            ImGui::EndMenu();
        }
        ImGui::EndDisabled();
        ImGui::EndMainMenuBar();
    }
    ImGui::PopStyleColor();

    const ImVec2 start = {viewport->Pos.x, viewport->Pos.y + ImGui::GetFrameHeight()};
    const ImVec2 size = {viewport->Size.x, viewport->Size.y - ImGui::GetFrameHeight()};
    ImGui::SetNextWindowPos(start);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, divider);
    const bool visible = ImGui::Begin("##viewer", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    if (visible)
    {
        const ImVec2 end = {start.x + size.x, start.y + size.y};
        const float split = end.x - std::max(18 * em, size.x * 0.22f);
        const float statusY = end.y - 1.6f * em;
        const float chartY = statusY - std::max(8 * em, size.y * 0.16f);
        const float controlsY = chartY - 3.8f * em;
        DrawVideo(start, {split, controlsY}, strings_);
        DrawPlayback({start.x, controlsY}, {split, chartY});
        DrawTelemetry({start.x, chartY}, {split, statusY}, strings_);
        ImGui::BeginDisabled(blocked);
        DrawSidebar({split + 2, start.y}, {end.x, statusY}, strings_, recordingTab_, mapOpen_);
        ImGui::EndDisabled();

        DrawStatus({start.x, statusY}, end, drives, strings_);
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopFont();
    return action;
}
} // namespace viametric
