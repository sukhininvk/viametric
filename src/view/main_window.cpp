#include "view/main_window.h"
#include "localization.h"
#include "model/recordings.h"
#include "model/removable_drives.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace viametric
{
namespace
{
constexpr ImU32 panel = IM_COL32(42, 46, 51, 255);
constexpr ImU32 toolbar = IM_COL32(52, 57, 63, 255);
constexpr ImU32 divider = IM_COL32(24, 27, 31, 255);
constexpr ImU32 muted = IM_COL32(163, 172, 182, 255);
constexpr ImU32 accent = IM_COL32(73, 170, 244, 255);
constexpr const char* recordingTypes[] = {"recordings.normal", "recordings.manual", "recordings.event",
                                          "recordings.parking", "recordings.photo"};

void CenterText(float x, float y, const char* text, ImU32 color = muted)
{
    const ImVec2 size = ImGui::CalcTextSize(text);
    ImGui::GetWindowDrawList()->AddText({x - size.x / 2, y - size.y / 2}, color, text);
}

void DrawVideo(ImVec2 start, ImVec2 end, const char* caption)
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
    draw->PushClipRect(start, end, true);
    CenterText(x, y + 2.3f * em, caption);
    draw->PopClipRect();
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

const std::vector<Recording>& TabItems(const Recordings& items, int tab)
{
    if (tab == 1)
        return items.events;
    if (tab == 2)
        return items.photos;
    return items.videos;
}

constexpr float previewWidth = 6.4f;

void DrawPreview(SDL_Texture* texture, ImVec2 start, ImVec2 end)
{
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(start, end, divider, 3);
    const ImVec2 center{(start.x + end.x) / 2, (start.y + end.y) / 2};
    if (!texture)
    {
        const float r = (end.y - start.y) * 0.16f;
        draw->AddRect({center.x - 1.6f * r, center.y - r}, {center.x + 1.6f * r, center.y + r}, muted, 2);
        draw->AddLine({center.x - r, center.y + 0.5f * r}, {center.x, center.y - 0.4f * r}, muted);
        draw->AddLine({center.x, center.y - 0.4f * r}, {center.x + r, center.y + 0.5f * r}, muted);
        return;
    }
    const float scale = std::min((end.x - start.x) / texture->w, (end.y - start.y) / texture->h);
    const float x = scale * texture->w / 2;
    const float y = scale * texture->h / 2;
    draw->AddImageRounded(reinterpret_cast<ImTextureID>(texture), {center.x - x, center.y - y},
                          {center.x + x, center.y + y}, {0, 0}, {1, 1}, IM_COL32_WHITE, 3);
}

void DrawRecordingRow(const Recording& item, int index, int& selected, const Localization& strings,
                      ThumbnailCache& thumbnails, float height)
{
    const float em = ImGui::GetFontSize();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float left = pos.x + 0.7f * em;
    const float right = pos.x + width - 0.55f * em;
    const float previewX = right - previewWidth * em;
    const float textEnd = previewX - 0.7f * em;
    ImGui::PushID(index);
    if (ImGui::Selectable("##recording", selected == index, 0, {width, height}))
        selected = index;
    if (ImGui::CalcTextSize(item.filename.c_str()).x > textEnd - left)
        ImGui::SetItemTooltip("%s", item.filename.c_str());
    ImGui::PopID();

    auto* draw = ImGui::GetWindowDrawList();
    const char* type = strings.Get(recordingTypes[static_cast<int>(item.type)]);
    const char* time = item.timestamp.empty() ? strings.Get("recordings.unknownTime") : item.timestamp.c_str();
    char size[48];
    std::snprintf(size, sizeof(size), "%.1f %s", item.bytes / 1048576.0, strings.Get("recordings.mib"));
    draw->PushClipRect(pos, {textEnd, pos.y + height}, true);
    draw->AddText({left, pos.y + 0.45f * em}, IM_COL32_WHITE, time);
    draw->AddText({left, pos.y + 1.8f * em}, muted, item.filename.c_str());
    draw->AddText({left, pos.y + 3.15f * em}, item.type == RecordingType::Normal ? muted : accent, type);
    draw->AddText({textEnd - ImGui::CalcTextSize(size).x, pos.y + 3.15f * em}, muted, size);
    draw->PopClipRect();
    DrawPreview(thumbnails.Get(item), {previewX, pos.y + 0.5f * em}, {right, pos.y + height - 0.5f * em});
    draw->AddLine({pos.x, pos.y + height - 1}, {pos.x + width, pos.y + height - 1}, divider);
    if (selected == index)
        draw->AddRectFilled(pos, {pos.x + 3, pos.y + height - 1}, accent);
}

void DrawRecordings(ImVec2 start, ImVec2 end, const Localization& strings, const RecordingList& recordings,
                    ThumbnailCache& thumbnails, int tab, const char* empty, int& selected)
{
    const float center = (start.x + end.x) / 2;
    const float mid = (start.y + end.y) / 2;
    const float em = ImGui::GetFontSize();
    if (recordings.Root().empty() || recordings.Loading())
    {
        selected = -1;
        if (recordings.Loading())
            CenterText(center, mid, strings.Get("recordings.loading"));
        else
        {
            CenterText(center, mid - 0.7f * em, strings.Get("recordings.select"));
            CenterText(center, mid + 0.7f * em, strings.Get("recordings.drop"));
        }
        return;
    }

    const auto& items = TabItems(recordings.Items(), tab);
    const float barHeight = 2.1f * em;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(start, {end.x, start.y + barHeight}, toolbar);
    ImGui::SetCursorScreenPos({start.x + 0.7f * em, start.y + (barHeight - em) / 2});
    ImGui::Text("%s %zu", strings.Get("recordings.total"), items.size());
    start.y += barHeight;
    if (recordings.Items().readError)
    {
        CenterText(center, start.y + em, strings.Get("recordings.readError"), IM_COL32(255, 190, 115, 255));
        start.y += 2 * em;
    }
    if (items.empty())
    {
        if (!recordings.Items().readError)
            CenterText(center, (start.y + end.y) / 2, strings.Get(empty));
        return;
    }

    ImGui::SetCursorScreenPos(start);
    if (ImGui::BeginChild("##recordings", {end.x - start.x, end.y - start.y}))
    {
        if (ImGui::IsWindowAppearing())
            ImGui::SetScrollY(0);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(56, 75, 93, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(44, 79, 109, 255));
        ImGuiListClipper clipper;
        const float height = std::round(4.6f * em);
        clipper.Begin(static_cast<int>(items.size()), height);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                DrawRecordingRow(items[i], i, selected, strings, thumbnails, height);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
}

void DrawSidebar(ImVec2 start, ImVec2 end, const Localization& strings, const RecordingList& recordings,
                 ThumbnailCache& thumbnails, int& tab, int& selected, bool& mapOpen)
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
        if (ImGui::Button(strings.Get(tabs[i].title), {tabWidth, row}) && tab != i)
        {
            tab = i;
            selected = -1;
        }
        ImGui::PopStyleColor(2);
    }
    const float activeX = start.x + tab * tabWidth;
    draw->AddRectFilled({activeX, start.y + row - 2}, {activeX + tabWidth, start.y + row}, accent);

    const float mapHeight = mapOpen ? (end.y - start.y - 2 * row) * 0.45f : 0;
    const float mapY = end.y - mapHeight - row;
    ImGui::PushID(tab);
    DrawRecordings({start.x, start.y + row}, {end.x, mapY}, strings, recordings,
                   thumbnails, tab, tabs[tab].empty, selected);
    ImGui::PopID();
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

void DrawStatus(ImVec2 start, ImVec2 end, const char* source, const Localization& strings)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const char* gps = strings.Get("viewer.noGps");
    const float gpsX = end.x - em - ImGui::CalcTextSize(gps).x;
    draw->AddRectFilled({start.x, start.y + 1}, end, panel);
    draw->PushClipRect(start, {gpsX - em, end.y}, true);
    draw->AddText({start.x + em, start.y + 0.3f * em}, muted, source);
    draw->PopClipRect();
    draw->AddText({gpsX, start.y + 0.3f * em}, muted, gps);
}

void DrawDriveSelector(RemovableDrives& drives, const RecordingList& recordings, const Localization& strings)
{
    const auto* selected = drives.Selected();
    const bool empty = drives.Items().empty();
    const bool folder = !selected && !recordings.Root().empty();
    const char* preview = selected ? selected->displayName.c_str() : folder ? recordings.Root().c_str()
                                   : strings.Get(empty ? "drive.none" : "drive.choose");

    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(strings.Get(folder ? "recordings.folder" : "drive.title"));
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

MainWindow::Action MainWindow::Draw(RemovableDrives& drives, const RecordingList& recordings, bool blocked)
{
    thumbnails_.BeginFrame(recordings.Loading() || recordings.Root().empty());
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
            ImGui::BeginDisabled();
            ImGui::MenuItem(strings_.Get("menu.selectFolder"));
            ImGui::MenuItem(strings_.Get("menu.exportKmzKml"));
            ImGui::MenuItem(strings_.Get("menu.deleteSelected"));
            ImGui::MenuItem(strings_.Get("menu.toggleProtection"));
            ImGui::MenuItem(strings_.Get("menu.backup"));
            ImGui::EndDisabled();
            if (ImGui::MenuItem(strings_.Get("menu.exit")))
                action = Action::Exit;
            ImGui::EndMenu();
        }
        DrawDriveSelector(drives, recordings, strings_);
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
        float typeWidth = 0;
        for (const auto* key : recordingTypes)
            typeWidth = std::max(typeWidth, ImGui::CalcTextSize(strings_.Get(key)).x);
        const float textWidth = std::max(ImGui::CalcTextSize("2000-00-00 00:00:00").x,
                                         typeWidth + ImGui::CalcTextSize("  999.9 MiB").x);
        const float rowWidth = textWidth + (previewWidth + 2.3f) * em + ImGui::GetStyle().ScrollbarSize;
        const float split = end.x - std::max(size.x * 0.22f, rowWidth);
        const float statusY = end.y - 1.6f * em;
        const float chartY = statusY - std::max(8 * em, size.y * 0.16f);
        const float controlsY = chartY - 3.8f * em;
        const auto& items = TabItems(recordings.Items(), recordingTab_);
        const auto* caption = selectedRow_ >= 0 && selectedRow_ < static_cast<int>(items.size())
            ? items[selectedRow_].filename.c_str() : strings_.Get("viewer.noVideo");
        DrawVideo(start, {split, controlsY}, caption);
        DrawPlayback({start.x, controlsY}, {split, chartY});
        DrawTelemetry({start.x, chartY}, {split, statusY}, strings_);
        ImGui::BeginDisabled(blocked);
        DrawSidebar({split + 2, start.y}, {end.x, statusY}, strings_, recordings,
                    thumbnails_, recordingTab_, selectedRow_, mapOpen_);
        ImGui::EndDisabled();

        const char* source = recordings.Root().empty()
            ? strings_.Get(drives.Items().empty() ? "drive.none" : "drive.choose") : recordings.Root().c_str();
        DrawStatus({start.x, statusY}, end, source, strings_);
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopFont();
    return action;
}
} // namespace viametric
