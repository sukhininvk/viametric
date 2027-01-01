#include "view/main_window.h"
#include "view/theme.h"
#include "view/title_bar.h"
#include "localization.h"
#include "model/recordings.h"
#include "model/removable_drives.h"
#include "model/telemetry.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_messagebox.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string_view>

namespace viametric
{
namespace
{
constexpr const char* recordingTypes[] = {"recordings.normal", "recordings.manual", "recordings.event",
                                          "recordings.parking", "recordings.photo"};

void DrawPanel(ImVec2 start, ImVec2 end, ImU32 color)
{
    auto* draw = ImGui::GetWindowDrawList();
    const auto& style = ImGui::GetStyle();
    draw->AddRectFilled(start, end, color, style.ChildRounding);
    draw->AddRect(start, end, theme::panelBorder, style.ChildRounding, style.ChildBorderSize);
}

// SDL video, map tiles and buttons draw right up to the rectangular clip bounds.
// Clip the outside stroke to that rectangle so it masks only the corners.
void FramePanel(ImVec2 start, ImVec2 end)
{
    auto* draw = ImGui::GetWindowDrawList();
    const auto& style = ImGui::GetStyle();
    const float r = style.ChildRounding;
    if (r > 0)
    {
        draw->PushClipRect(start, end, true);
        draw->AddRect(start, end, theme::background, r, r, ImDrawFlags_StrokeOutside);
        draw->PopClipRect();
    }
    draw->AddRect(start, end, theme::panelBorder, r, style.ChildBorderSize);
}

void CenterText(float x, float y, const char* text, ImU32 color = theme::muted)
{
    const ImVec2 size = ImGui::CalcTextSize(text);
    ImGui::GetWindowDrawList()->AddText({x - size.x / 2, y - size.y / 2}, color, text);
}

void TogglePlayback(VideoPlayer& player)
{
    if (player.Playing())
        player.Pause();
    else
        player.Play();
}

void DrawVideo(ImVec2 start, ImVec2 end, VideoPlayer& player, const char* caption)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float x = (start.x + end.x) / 2;
    draw->AddRectFilled(start, end, theme::videoBackground);
    if (auto* texture = player.Texture())
    {
        const float scale = std::min((end.x - start.x) / texture->w, (end.y - start.y) / texture->h);
        const float w = texture->w * scale / 2;
        const float h = texture->h * scale / 2;
        const float mid = (start.y + end.y) / 2;
        // Use SDL's texture blit. The software renderer can overflow its
        // triangle coordinates on a full-resolution ImGui image.
        struct Blit
        {
            SDL_Texture* texture;
            SDL_FRect bounds;
        } blit{texture, {x - w, mid - h, 2 * w, 2 * h}};
        ImGui::SetCursorScreenPos({blit.bounds.x, blit.bounds.y});
        if (ImGui::InvisibleButton("##video", {blit.bounds.w, blit.bounds.h}, ImGuiButtonFlags_MouseButtonLeft))
            TogglePlayback(player);
        draw->AddCallback([](const ImDrawList*, const ImDrawCmd* command) {
            const auto& video = *static_cast<const Blit*>(command->UserCallbackData);
            SDL_RenderTexture(SDL_GetRendererFromTexture(video.texture), video.texture, nullptr, &video.bounds);
        }, &blit, sizeof(blit));
        return;
    }
    const float y = (start.y + end.y) / 2 - em;
    const ImU32 outline = theme::videoPlaceholder;
    draw->AddRect({x - 1.6f * em, y - em}, {x + 1.6f * em, y + em}, outline, 0.25f * em, 2);
    draw->AddTriangleFilled({x - 0.3f * em, y - 0.5f * em}, {x + 0.5f * em, y},
                            {x - 0.3f * em, y + 0.5f * em}, outline);
    draw->PushClipRect(start, end, true);
    CenterText(x, y + 2.3f * em, caption);
    draw->PopClipRect();
}

std::future<bool> SaveSnapshot(SDL_Window* window, VideoPlayer::Surface image)
{
    struct Save
    {
        VideoPlayer::Surface image;
        std::promise<bool> result;
    };
    auto save = std::make_unique<Save>(std::move(image));
    auto result = save->result.get_future();
    if (!save->image)
    {
        save->result.set_value(false);
        return result;
    }
    static const SDL_DialogFileFilter filters[] = {{"PNG", "png"}};
    SDL_ShowSaveFileDialog([](void* data, const char* const* files, int) {
        std::unique_ptr<Save> save(static_cast<Save*>(data));
        if (!files || !files[0])
        {
            save->result.set_value(files != nullptr);
            return;
        }
        std::string path = files[0];
        if (path.size() < 4 || SDL_strcasecmp(path.c_str() + path.size() - 4, ".png") != 0)
        {
            path += ".png";
            // The dialog didn't confirm overwriting this new name.
            if (SDL_GetPathInfo(path.c_str(), nullptr))
            {
                save->result.set_value(false);
                return;
            }
        }
        save->result.set_value(SDL_SavePNG(save->image.get(), path.c_str()));
    }, save.release(), window, filters, 1, "viametric.png");
    return result;
}

void DrawTrack(float left, float right, float y, float x, float radius, bool muted)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float thickness = theme::trackThickness * ImGui::GetStyle().FontScaleDpi;
    draw->AddLine({left, y}, {right, y}, theme::track, thickness);
    draw->AddLine({left, y}, {x, y}, theme::accent, thickness);
    draw->AddCircleFilled({x, y}, radius, muted ? theme::muted : theme::accent);
}

void DrawTimeline(ImVec2 start, ImVec2 end, VideoPlayer& player)
{
    const float em = ImGui::GetFontSize();
    const float y = start.y + 0.8f * em;
    const float timeX = end.x - em - ImGui::CalcTextSize("00:00:00 / 00:00:00").x;
    const float left = start.x + em;
    const float width = timeX - em - left;
    const double duration = player.Duration();
    double fraction = duration > 0 ? player.Position() / duration : 0;
    ImGui::SetCursorScreenPos({left, start.y});
    ImGui::BeginDisabled(duration <= 0 || player.Failed());
    ImGui::InvisibleButton("##seek", {width, 1.6f * em});
    const bool drag = ImGui::IsItemActive();
    const bool release = ImGui::IsItemDeactivated();
    if (drag || release)
    {
        fraction = std::clamp((ImGui::GetMousePos().x - left) / width, 0.0f, 1.0f);
        if (release && duration > 0)
            player.Seek(fraction * duration);
    }
    const bool hover = ImGui::IsItemHovered() || drag;
    ImGui::EndDisabled();
    const float x = left + width * float(fraction);
    DrawTrack(left, left + width, y, x, em * (hover ? 0.4f : 0.3f), duration <= 0);
    char time[64];
    const int now = int(fraction * duration);
    const int total = int(duration);
    std::snprintf(time, sizeof(time), "%02d:%02d:%02d / %02d:%02d:%02d",
                  now / 3600, now / 60 % 60, now % 60, total / 3600, total / 60 % 60, total % 60);
    ImGui::GetWindowDrawList()->AddText({timeX, y - em / 2}, theme::muted, time);
}

void DrawVolume(float left, float right, float y, const Localization& strings, VideoPlayer& player,
                bool speakerHovered)
{
    const float em = ImGui::GetFontSize();
    const float radius = 0.33f * em;
    const float inset = radius + 2;
    int volume = player.Volume();

    // Keep ImGui's slider input and keyboard navigation, but match the timeline.
    ImGui::SetCursorScreenPos({left - inset, y - ImGui::GetFrameHeight() / 2});
    ImGui::SetNextItemWidth(right - left + 2 * inset);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 2 * radius);
    for (auto color : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
                       ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive})
        ImGui::PushStyleColor(color, IM_COL32_BLACK_TRANS);
    ImGui::SliderInt("##volume", &volume, 0, 100, "", ImGuiSliderFlags_NoInput);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar();
    const bool hovered = ImGui::IsItemHovered();
    if (hovered || speakerHovered)
        volume += int(std::round(ImGui::GetIO().MouseWheel * 5));
    if (volume != player.Volume())
        player.SetVolume(volume);
    ui::SetItemTooltip(strings.Get("player.volume"));

    const float x = left + (right - left) * player.Volume() / 100.0f;
    const bool highlight = hovered || ImGui::IsItemActive() || ImGui::IsItemFocused();
    DrawTrack(left, right, y, x, highlight ? 1.2f * radius : radius, player.Muted());
    char label[8];
    std::snprintf(label, sizeof(label), "%d%%", player.Volume());
    CenterText(right + 2 * em, y, label, highlight ? theme::text : theme::muted);
}

void DrawSpeedMenu(float x, VideoPlayer& player)
{
    if (!ImGui::IsPopupOpen("##rates"))
        return;

    const float bottom = ImGui::GetItemRectMin().y;
    const auto& style = ImGui::GetStyle();
    ImGui::SetNextWindowPos({x, bottom}, ImGuiCond_Always, {0.5f, 1.0f});
    ImGui::SetNextWindowSizeConstraints({96 * style.FontScaleDpi, 0},
                                        {FLT_MAX, bottom - ImGui::GetMainViewport()->WorkPos.y});
    ui::PushMenuStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::MenuPadding());
    if (ImGui::BeginPopup("##rates"))
    {
        ui::DrawMenuShadow();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::MenuItemSpacing());
        for (float value : {8.0f, 4.0f, 2.0f, 1.5f, 1.0f, 0.5f})
        {
            char rate[16];
            std::snprintf(rate, sizeof(rate), "%gx", value);
            const bool selected = value == player.Speed();
            if (ImGui::MenuItem(rate, nullptr, selected))
                player.SetSpeed(value);
            if (selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::PopStyleVar();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ui::PopMenuStyle();
}

enum class PlaybackAction { None, Previous, Next, Snapshot };

PlaybackAction DrawPlayback(ImVec2 start, ImVec2 end, const Localization& strings, VideoPlayer& player,
                            int index, int count, bool saving, bool& autoplay)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float y = end.y - 1.1f * em;
    draw->AddRectFilled(start, end, theme::panel);
    DrawTimeline(start, end, player);

    PlaybackAction action = PlaybackAction::None;
    const float r = 0.4f * em;
    float x = start.x + 1.6f * em;
    ImU32 color;
    auto button = [&](const char* id, bool enabled, bool active = false, const char* tooltip = nullptr) {
        const ImVec2 pos{x - 1.2f * em, y - em};
        ImGui::SetCursorScreenPos(pos);
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ImGui::InvisibleButton(id, {2.4f * em, 2 * em}, ImGuiButtonFlags_EnableNav);
        const bool hovered = ImGui::IsItemHovered();
        if (hovered || ImGui::IsItemActive())
            draw->AddRectFilled(pos, {x + 1.2f * em, y + em}, ImGui::GetColorU32(
                ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered), ImGui::GetStyle().FrameRounding);
        color = !enabled ? theme::disabled : active ? theme::accent : theme::text;
        ui::SetItemTooltip(strings.Get(tooltip ? tooltip : id));
        ImGui::EndDisabled();
        return clicked;
    };
    auto triangle = [&](float direction) {
        draw->AddTriangleFilled({x - direction * r, y - r}, {x + direction * r, y},
                                {x - direction * r, y + r}, color);
    };
    auto bar = [&](float offset) {
        draw->AddRectFilled({x + offset - 0.1f * em, y - r}, {x + offset + 0.1f * em, y + r}, color);
    };
    if (button("player.previous", index > 0))
        action = PlaybackAction::Previous;
    triangle(-1);
    bar(-1.3f * r);
    x += 2.6f * em;
    const bool playing = player.Playing();
    if (!saving && !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        ImGui::SetNextItemShortcut(ImGuiKey_Space, ImGuiInputFlags_RouteGlobal);
    if (button("##playPause", index >= 0, playing, playing ? "player.pause" : "player.play"))
        TogglePlayback(player);
    if (player.Playing())
    {
        bar(-0.5f * r);
        bar(0.5f * r);
    }
    else
        triangle(1);
    x += 2.6f * em;
    if (button("player.stop", index >= 0 && !player.Failed()))
        player.Stop();
    draw->AddRectFilled({x - r, y - r}, {x + r, y + r}, color);
    x += 2.6f * em;
    if (button("player.next", index >= 0 && index + 1 < count))
        action = PlaybackAction::Next;
    triangle(1);
    bar(1.3f * r);
    x += 3 * em;
    if (button("player.snapshot", player.Texture() && !player.Buffering() && !saving))
        action = PlaybackAction::Snapshot;
    draw->AddRectFilled({x - 1.5f * r, y - r}, {x + 1.5f * r, y + r}, color, 2);
    draw->AddRectFilled({x - 0.7f * r, y - 1.3f * r}, {x + 0.7f * r, y}, color);
    draw->AddCircleFilled({x, y}, 0.65f * r, theme::panel);

    x += 3 * em;
    if (button("##autoplay", true, autoplay, autoplay ? "player.disableAutoplay" : "player.enableAutoplay"))
        autoplay = !autoplay;
    const float knob = x + (autoplay ? 0.48f : -0.48f) * em;
    draw->AddRectFilled({x - em, y - 0.52f * em}, {x + em, y + 0.52f * em},
                        autoplay ? theme::accent : theme::track, 0.52f * em);
    draw->AddCircleFilled({knob, y}, 0.43f * em, theme::text);
    draw->AddTriangleFilled({knob - 0.15f * em, y - 0.24f * em}, {knob + 0.25f * em, y},
                            {knob - 0.15f * em, y + 0.24f * em}, theme::panel);

    const float volumeRight = end.x - 4.3f * em;
    const float volumeLeft = std::max(volumeRight - 7.5f * em, x + 8 * em);
    x = volumeLeft - 5 * em;
    if (button("player.speed", index >= 0, player.Speed() != 1))
        ImGui::OpenPopup("##rates");
    char rate[16];
    std::snprintf(rate, sizeof(rate), "%gx", player.Speed());
    CenterText(x, y, rate, color);
    DrawSpeedMenu(x, player);
    x = volumeLeft - 2 * em;
    if (button("##mute", true, player.Muted(), player.Muted() ? "player.unmute" : "player.mute"))
        player.SetMuted(!player.Muted());
    DrawVolume(volumeLeft, volumeRight, y, strings, player, ImGui::IsItemHovered());
    draw->AddRectFilled({x - 1.3f * r, y - 0.5f * r}, {x - 0.6f * r, y + 0.5f * r}, color);
    draw->AddQuadFilled({x - 0.7f * r, y - 0.5f * r}, {x, y - r}, {x, y + r},
                        {x - 0.7f * r, y + 0.5f * r}, color);
    if (player.Muted())
        draw->AddLine({x - r, y + r}, {x + r, y - r}, color, 2);
    else
    {
        draw->PathArcTo({x, y}, 0.8f * r, -0.8f, 0.8f);
        draw->PathStroke(color, 2);
        if (player.Volume() > 50)
        {
            draw->PathArcTo({x, y}, 1.45f * r, -0.8f, 0.8f);
            draw->PathStroke(color, 2);
        }
    }
    return action;
}

void DrawTraces(ImVec2 start, ImVec2 end, const Telemetry& data, double duration, double position, float range)
{
    auto* draw = ImGui::GetWindowDrawList();
    const auto xAt = [&](double seconds) { return start.x + float(seconds / duration) * (end.x - start.x); };
    const auto yAt = [&](float g) {
        return (start.y + end.y - std::clamp(g / range, -1.f, 1.f) * (end.y - start.y)) / 2;
    };
    draw->PushClipRect(start, end, true);
    for (int axis = 0; axis < 3; ++axis)
    {
        size_t index = 0;
        for (const auto& block : data.blocks)
        {
            if (index >= duration * Telemetry::samplesPerSecond)
                break;
            for (const auto& sample : block.samples)
            {
                const double seconds = double(index++) / Telemetry::samplesPerSecond;
                if (!sample)
                {
                    draw->PathStroke(theme::axis[axis], 1.4f);
                    continue;
                }
                const ImVec2 point{xAt(seconds), yAt((*sample)[axis])};
                draw->PathLineTo(point);
                // Keep each stroke within the 16-bit draw index range.
                if (index % 1200 == 0)
                {
                    draw->PathStroke(theme::axis[axis], 1.4f);
                    draw->PathLineTo(point);
                }
            }
        }
        draw->PathStroke(theme::axis[axis], 1.4f);
    }
    draw->PopClipRect();
    const float cursor = xAt(position);
    draw->AddLine({cursor, start.y}, {cursor, end.y}, theme::text, 1.5f);
    if (const auto current = data.AccelerationAt(position))
        for (int i = 0; i < 3; ++i)
            draw->AddCircleFilled({cursor, yAt((*current)[i])}, 0.22f * ImGui::GetFontSize(), theme::axis[i]);
}

void DrawTelemetry(ImVec2 start, ImVec2 end, const Localization& strings, VideoPlayer& player)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float split = end.x - 8 * em;
    const float left = start.x + 3.5f * em;
    const float right = split - em;
    const float top = start.y + 2.5f * em;
    const float bottom = end.y - em;
    const auto data = player.GetTelemetry();
    const double duration = player.Duration();
    const bool available = data && !data->blocks.empty() && duration > 0;
    if (available)
    {
        ImGui::SetCursorScreenPos({left, top});
        if (ImGui::InvisibleButton("##chart", {right - left, bottom - top}))
            player.Seek(duration * std::clamp((ImGui::GetMousePos().x - left) / (right - left), 0.0f, 1.0f));
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    // At EOF the last video frame remains visible.
    const double time = std::min(player.Position(), duration - 1e-6);
    const auto speed = available ? data->SpeedAt(time) : std::nullopt;
    const auto current = available ? data->AccelerationAt(time) : std::nullopt;
    DrawPanel(start, end, theme::toolbar);
    const float speedX = (split + end.x) / 2;
    CenterText(speedX, start.y + 1.15f * em, strings.Get("viewer.speed"));
    ImGui::PushFont(nullptr, em * theme::speedScale / ImGui::GetStyle().FontScaleDpi);
    CenterText(speedX, (start.y + end.y) / 2, speed ? std::to_string(*speed).c_str() : "--",
               speed ? theme::text : theme::muted);
    ImGui::PopFont();
    CenterText(speedX, end.y - 1.2f * em, strings.Get("viewer.kmh"));

    const float legendY = start.y + 1.15f * em;
    const char* axes[] = {"viewer.longitudinal", "viewer.lateral", "viewer.vertical"};
    CenterText(start.x + 2 * em, legendY, "G");
    const char* shortLabels[] = {"X", "Y", "Z"};
    const float column = (right - left) / 3;
    const float valueWidth = ImGui::CalcTextSize(" -0.000").x;
    const bool compact = std::any_of(std::begin(axes), std::end(axes), [&](const char* key) {
        return 2 * em + ImGui::CalcTextSize(strings.Get(key)).x + valueWidth > column;
    });
    for (int i = 0; i < 3; ++i)
    {
        float x = left + i * column;
        const char* label = compact ? shortLabels[i] : strings.Get(axes[i]);
        draw->AddLine({x, legendY}, {x + em, legendY}, theme::axis[i], 2);
        x += 1.4f * em;
        draw->AddText({x, legendY - em / 2}, theme::axis[i], label);
        if (current)
        {
            char value[16];
            std::snprintf(value, sizeof(value), "%.3f", (*current)[i]);
            draw->AddText({x + ImGui::CalcTextSize(label).x + 0.5f * em, legendY - em / 2}, theme::text, value);
        }
    }
    const ImU32 grid = theme::chartGrid;
    draw->AddRectFilled({left, top}, {right, bottom}, theme::panel);
    for (int i = 0; i <= 10; ++i)
    {
        const float tick = left + (right - left) * i / 10;
        draw->AddLine({tick, top}, {tick, bottom}, grid);
    }
    const float range = available && data->peakG <= 1.5f ? 1.5f : 3.0f;
    for (int i = 0; i <= 4; ++i)
    {
        const float y = top + (bottom - top) * i / 4;
        char tick[12];
        std::snprintf(tick, sizeof(tick), "%g", (2 - i) * range / 2);
        CenterText(start.x + 1.75f * em, y, tick);
        draw->AddLine({left, y}, {right, y}, i == 2 ? theme::muted : grid);
    }
    if (available)
        DrawTraces({left, top}, {right, bottom}, *data, duration, time, range);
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
    draw->AddRectFilled(start, end, theme::background, ImGui::GetStyle().ImageRounding);
    const ImVec2 center{(start.x + end.x) / 2, (start.y + end.y) / 2};
    if (!texture)
    {
        const float r = (end.y - start.y) * 0.16f;
        draw->AddRect({center.x - 1.6f * r, center.y - r}, {center.x + 1.6f * r, center.y + r}, theme::muted, 2);
        draw->AddLine({center.x - r, center.y + 0.5f * r}, {center.x, center.y - 0.4f * r}, theme::muted);
        draw->AddLine({center.x, center.y - 0.4f * r}, {center.x + r, center.y + 0.5f * r}, theme::muted);
        return;
    }
    const float scale = std::min((end.x - start.x) / texture->w, (end.y - start.y) / texture->h);
    const float x = scale * texture->w / 2;
    const float y = scale * texture->h / 2;
    draw->AddImageRounded(reinterpret_cast<ImTextureID>(texture), {center.x - x, center.y - y},
                          {center.x + x, center.y + y}, {0, 0}, {1, 1}, IM_COL32_WHITE, ImGui::GetStyle().ImageRounding);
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
        ui::SetItemTooltip(item.filename.c_str());
    ImGui::PopID();

    auto* draw = ImGui::GetWindowDrawList();
    const char* type = strings.Get(recordingTypes[static_cast<int>(item.type)]);
    const char* time = item.timestamp.empty() ? strings.Get("recordings.unknownTime") : item.timestamp.c_str();
    char size[48];
    std::snprintf(size, sizeof(size), "%.1f %s", item.bytes / 1048576.0, strings.Get("recordings.mib"));
    draw->PushClipRect(pos, {textEnd, pos.y + height}, true);
    draw->AddText({left, pos.y + 0.45f * em}, theme::text, time);
    draw->AddText({left, pos.y + 1.8f * em}, theme::muted, item.filename.c_str());
    draw->AddText({left, pos.y + 3.15f * em}, item.type == RecordingType::Normal ? theme::muted : theme::accent, type);
    draw->AddText({textEnd - ImGui::CalcTextSize(size).x, pos.y + 3.15f * em}, theme::muted, size);
    draw->PopClipRect();
    DrawPreview(thumbnails.Get(item), {previewX, pos.y + 0.5f * em}, {right, pos.y + height - 0.5f * em});
    draw->AddLine({pos.x, pos.y + height - 1}, {pos.x + width, pos.y + height - 1}, theme::background);
    if (selected == index)
        draw->AddRectFilled(pos, {pos.x + 3, pos.y + height - 1}, theme::accent);
}

void DrawRecordings(ImVec2 start, ImVec2 end, const Localization& strings, const RecordingList& recordings,
                    ThumbnailCache& thumbnails, int tab, const char* empty, int& selected, bool reveal)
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
    if (recordings.Items().readError)
    {
        CenterText(center, start.y + em, strings.Get("recordings.readError"), theme::warning);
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
        ImGuiListClipper clipper;
        const float height = std::round(4.6f * em);
        if (reveal && selected >= 0)
            ImGui::SetScrollFromPosY(ImGui::GetCursorStartPos().y + (selected + 0.5f) * height);
        clipper.Begin(static_cast<int>(items.size()), height);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                DrawRecordingRow(items[i], i, selected, strings, thumbnails, height);
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
}

struct MapPanel
{
    float top;
    float contentY;
};

MapPanel DrawSidebar(ImVec2 start, ImVec2 end, float gap, const Localization& strings, const RecordingList& recordings,
                     ThumbnailCache& thumbnails, int& tab, int& selected, MapMode& mapMode, bool reveal)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float width = end.x - start.x;
    const float row = std::round(2.3f * em);
    const bool detached = mapMode == MapMode::Detached;
    const bool expanded = mapMode == MapMode::Panel;
    const float mapHeight = expanded ? std::round((end.y - start.y - gap - 2 * row) * 0.45f) : 0;
    const float mapY = end.y - mapHeight - row;
    const ImVec2 listEnd{end.x, mapY - gap};
    draw->AddRectFilled(start, listEnd, theme::panel);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetStyle().TabRounding);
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
        ImGui::PushStyleColor(ImGuiCol_Button, tab == i ? theme::panel : theme::toolbar);
        if (ImGui::Button(strings.Get(tabs[i].title), {tabWidth, row}) && tab != i)
        {
            tab = i;
            selected = -1;
        }
        ImGui::PopStyleColor();
    }
    const float activeX = start.x + tab * tabWidth;
    ImGui::PopStyleVar();
    const auto& style = ImGui::GetStyle();
    const float border = style.ChildBorderSize;
    const float indicator = style.TabBarOverlineSize;
    draw->AddRectFilled({activeX + style.ChildRounding, start.y + border},
                        {activeX + tabWidth - style.ChildRounding, start.y + border + indicator}, theme::accent);

    // Child windows render after the parent, so keep the scrollbar inside the frame.
    ImGui::PushID(tab);
    DrawRecordings({start.x + border, start.y + row}, {listEnd.x - border, listEnd.y - style.ChildRounding},
                   strings, recordings, thumbnails, tab, tabs[tab].empty, selected, reveal);
    ImGui::PopID();
    FramePanel(start, listEnd);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0);
    ImGui::SetCursorScreenPos({start.x, mapY});
    const float toggleWidth = detached ? width : width - row;
    if (ImGui::Button(strings.Get(detached ? "map.dock" : "viewer.map"), {toggleWidth, row}))
        mapMode = expanded ? MapMode::Collapsed : MapMode::Panel;
    const float y = mapY + row / 2;
    DrawMapIcon(start.x + 1.25f * em, y, em, theme::accent);
    if (!detached)
    {
        const float x = end.x - row - em;
        const float dy = (expanded ? 1 : -1) * 0.15f * em;
        draw->AddLine({x - 0.35f * em, y - dy}, {x, y + dy}, theme::muted, 2);
        draw->AddLine({x, y + dy}, {x + 0.35f * em, y - dy}, theme::muted, 2);

        ImGui::SetCursorScreenPos({end.x - row, mapY});
        if (ImGui::Button("##detachMap", {row, row}))
            mapMode = MapMode::Detached;
        ui::SetItemTooltip(strings.Get("map.detach"));
        const ImU32 color = ImGui::IsItemHovered() ? theme::text : theme::muted;
        const float cx = end.x - row / 2;
        const float r = em * 0.45f;
        const float stroke = std::max(1.5f, em * 0.1f);
        draw->AddLine({end.x - row, mapY + 0.45f * em}, {end.x - row, mapY + row - 0.45f * em}, theme::background);
        draw->PathLineTo({cx - 0.2f * r, y - r});
        draw->PathLineTo({cx - r, y - r});
        draw->PathLineTo({cx - r, y + r});
        draw->PathLineTo({cx + r, y + r});
        draw->PathLineTo({cx + r, y + 0.2f * r});
        draw->PathStroke(color, stroke);
        draw->AddLine({cx - 0.2f * r, y + 0.2f * r}, {cx + r, y - r}, color, stroke);
        draw->AddLine({cx + 0.15f * r, y - r}, {cx + r, y - r}, color, stroke);
        draw->AddLine({cx + r, y - r}, {cx + r, y - 0.15f * r}, color, stroke);
    }
    ImGui::PopStyleVar();
    return {mapY, mapY + row};
}

void DrawStatus(float height, const char* source)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const auto pos = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    const ImVec2 end{pos.x + size.x, pos.y + size.y};
    const ImVec2 start{pos.x, end.y - height};
    draw->AddRectFilled(start, end, theme::panel);
    draw->PushClipRect(start, {end.x - em, end.y}, true);
    draw->AddText({start.x + em, start.y + 0.3f * em}, theme::muted, source);
    draw->PopClipRect();
}

std::future<std::string> SelectFolder(SDL_Window* window)
{
    // SDL may call back on another thread, even after the view is gone.
    using Selection = std::promise<std::string>;
    auto selection = std::make_unique<Selection>();
    auto result = selection->get_future();
    SDL_ShowOpenFolderDialog([](void* data, const char* const* files, int) {
        std::unique_ptr<Selection> selection(static_cast<Selection*>(data));
        if (!files)
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot open folder dialog: %s", SDL_GetError());
        selection->set_value(files && files[0] ? files[0] : "");
    }, selection.release(), window, nullptr, false);
    return result;
}

void PrepareMenuPopup(bool shortcutPressed)
{
    if (shortcutPressed)
        ImGui::CloseCurrentPopup();

    ui::DrawMenuShadow();
}

bool BeginCommandMenu(const char* label, bool shortcutPressed)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    ImGui::SetNextWindowSizeConstraints({224 * scale, 0}, {FLT_MAX, FLT_MAX});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::MenuPadding());
    const bool open = ImGui::BeginMenu(label);
    ImGui::PopStyleVar();
    if (open)
    {
        PrepareMenuPopup(shortcutPressed);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::MenuItemSpacing());
    }
    return open;
}

void EndCommandMenu()
{
    ImGui::PopStyleVar();
    ImGui::EndMenu();
}

bool CommandItem(const char* label, const char* shortcut, bool enabled = true)
{
    const float em = ImGui::GetFontSize();
    const float hintSize = std::round(em * 12 / 14);
    const float hintWidth = 4 * em;
    const float minOffset = ImGui::CalcTextSize(label).x + 1.5f * em;
    const float offset = std::max(minOffset, ImGui::GetContentRegionAvail().x - hintWidth);
    const auto pos = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::MenuItem(label);
    // Reserve the hint column during auto-sizing. The full row stays clickable.
    ImGui::SameLine(ImGui::GetCursorPosX() + minOffset);
    ImGui::Dummy({hintWidth, 0});
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), hintSize,
        {pos.x + offset, pos.y + std::round((em - hintSize) / 2)}, ImGui::GetColorU32(theme::menuShortcut), shortcut);
    ImGui::EndDisabled();
    return pressed;
}

bool DrawDriveSelector(RemovableDrives& drives, const RecordingList& recordings, const Localization& strings,
                       float menuRight, bool shortcutPressed)
{
    const auto* selected = drives.Selected();
    const bool empty = drives.Items().empty();
    const bool folder = !selected && !recordings.Root().empty();
    const char* preview = selected ? selected->displayName.c_str() : folder ? recordings.Root().c_str()
                                   : strings.Get(empty ? "drive.none" : "drive.choose");

    // Match the height of the menu highlights and keep space to drag the window.
    const auto& style = ImGui::GetStyle();
    const float em = ImGui::GetFontSize();
    const float pad = style.ItemSpacing.y / 2;
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - em - 2 * pad);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float remaining = menuRight - pos.x - style.ItemSpacing.x - 2 * em;
    const float width = std::floor(std::clamp(remaining, 4 * em, 14.5f * em));
    ImGui::SetNextItemWidth(width);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {std::round(0.65f * em), pad});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::menuField);
    ImGui::PushStyleColor(ImGuiCol_Button, theme::menuField);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::menuHover);
    bool selectFolder = false;
    if (ImGui::BeginCombo("##drive", preview))
    {
        PrepareMenuPopup(shortcutPressed);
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
        if (!empty)
            ImGui::Separator();
        selectFolder = CommandItem(strings.Get("menu.selectFolder"), "Ctrl+O");
        ImGui::EndCombo();
    }
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    const float bottom = pos.y + em + 2 * pad - 1;
    ImGui::GetWindowDrawList()->AddLine({pos.x + style.FrameRounding, bottom},
                                        {pos.x + width - style.FrameRounding, bottom},
                                        ImGui::GetColorU32(theme::menuBottomEdge));
    return selectFolder;
}
} // namespace

std::string MainWindow::TakeSelectedFolder()
{
    if (folderSelection_.valid() && folderSelection_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        return folderSelection_.get();
    return {};
}

void MainWindow::SetMapWindow(SDL_Renderer* renderer)
{
    map_.SetRenderer(renderer ? renderer : renderer_);
    mapMode_ = renderer ? MapMode::Detached : MapMode::Panel;
}

bool MainWindow::DrawMap(ImVec2 start, ImVec2 end, float topInset)
{
    return map_.Draw(start, end, strings_, player_.GetTelemetry(),
                     std::min(player_.Position(), player_.Duration() - 1e-6), topInset);
}

void MainWindow::DrawMapWindow()
{
    auto& titleBar = ui::TitleBar::Current();
    // Keep the top strip draggable without painting a caption over the map.
    titleBar.height = titleBar.hiddenTop + titleBar.minimumHeight;
    const auto* viewport = ImGui::GetMainViewport();
    ui::PushFittedFont(20, 11);
    if (ui::BeginWindow("##mapWindow", viewport->Pos, viewport->Size, {}, ImGuiWindowFlags_NoScrollWithMouse))
    {
        const ImVec2 end{viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y};
        const ImVec2 start{viewport->Pos.x, viewport->Pos.y + titleBar.hiddenTop};
        titleBar.mapChanged = DrawMap(start, end, float(titleBar.minimumHeight));
    }
    ImGui::End();
    ImGui::PopFont();
}

MainWindow::Action MainWindow::Draw(RemovableDrives& drives, const RecordingList& recordings, bool blocked)
{
    thumbnails_.BeginFrame(recordings.Loading() || recordings.Root().empty());
    if (saving_.valid() && saving_.wait_for(std::chrono::seconds(0)) == std::future_status::ready && !saving_.get())
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("app.title"),
                                 strings_.Get("player.saveError"), SDL_GetRenderWindow(renderer_));
    Action action = Action::None;
    auto& titleBar = ui::TitleBar::Current();
    // Keep room for all three tabs and the chart legend on high-DPI displays.
    ui::PushFittedFont(60, 32);
    const float em = ImGui::GetFontSize();
    if (titleBar.BeginMenuBar())
    {
        const bool enabled = !blocked && !folderSelection_.valid();
        const bool canConfigure = drives.Selected() != nullptr;
        ImGui::BeginDisabled(!enabled);
        bool selectFolder = enabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal);
        if (enabled && canConfigure && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Comma, ImGuiInputFlags_RouteGlobal))
            action = Action::OpenSettings;
        const bool shortcutPressed = selectFolder || action == Action::OpenSettings;
        if (BeginCommandMenu(strings_.Get("menu.file"), shortcutPressed))
        {
            selectFolder |= CommandItem(strings_.Get("menu.selectFolder"), "Ctrl+O");
            if (CommandItem(strings_.Get("menu.exit"), "Alt+F4"))
                action = Action::Exit;
            EndCommandMenu();
        }
        if (BeginCommandMenu(strings_.Get("menu.edit"), shortcutPressed))
        {
            if (CommandItem(strings_.Get("settings.title"), "Ctrl+,", canConfigure))
                action = Action::OpenSettings;
            EndCommandMenu();
        }
        const float menuRight = ImGui::GetWindowWidth() - titleBar.ButtonsWidth();
        if (DrawDriveSelector(drives, recordings, strings_, menuRight, shortcutPressed) || selectFolder)
            folderSelection_ = SelectFolder(SDL_GetRenderWindow(renderer_));
        ImGui::EndDisabled();
        titleBar.EndMenuBar();
    }

    if (titleBar.BeginContent("##viewer", {theme::panelGap, theme::panelGap}))
    {
        const auto start = ImGui::GetCursorScreenPos();
        const auto size = ImGui::GetContentRegionAvail();
        const auto& style = ImGui::GetStyle();
        const float gap = std::round(theme::panelGap * style.FontScaleDpi);
        const ImVec2 end = {start.x + size.x, start.y + size.y};
        float typeWidth = 0;
        for (const auto* key : recordingTypes)
            typeWidth = std::max(typeWidth, ImGui::CalcTextSize(strings_.Get(key)).x);
        const float textWidth = std::max(ImGui::CalcTextSize("2000-00-00 00:00:00").x,
                                         typeWidth + ImGui::CalcTextSize("  999.9 MiB").x);
        const float rowWidth = textWidth + (previewWidth + 2.3f) * em + style.ScrollbarSize + 2 * style.ChildBorderSize;
        const float sidebarX = end.x - std::ceil(std::max(size.x * 0.22f, rowWidth));
        const float split = sidebarX - gap;
        const float statusHeight = 1.6f * em;
        const float panelBottom = end.y - std::round(statusHeight);
        const float chartY = panelBottom - std::round(std::max(8 * em, size.y * 0.16f));
        const ImVec2 playerEnd{split, chartY - gap};
        const float controlsY = playerEnd.y - std::round(3.8f * em);
        const int previous = selectedRow_;
        ImGui::BeginDisabled(blocked);
        const auto mapPanel = DrawSidebar({sidebarX, start.y}, {end.x, panelBottom}, gap, strings_, recordings,
                                          thumbnails_, recordingTab_, selectedRow_, mapMode_, revealSelection_);
        revealSelection_ = false;
        const auto& items = TabItems(recordings.Items(), recordingTab_);
        const int count = static_cast<int>(items.size());
        if (selectedRow_ >= count)
            selectedRow_ = -1;
        const bool video = selectedRow_ >= 0 && items[selectedRow_].type != RecordingType::Photo;
        if (previous != selectedRow_)
        {
            if (video)
                player_.Open(items[selectedRow_].path);
            else
                player_.Close();
        }
        if (blocked || action == Action::OpenSettings)
            player_.Pause();
        std::string_view nextPath;
        if (autoplay_ && video && selectedRow_ + 1 < count)
            nextPath = items[selectedRow_ + 1].path;
        if (player_.Update(nextPath) && !nextPath.empty())
        {
            ++selectedRow_;
            revealSelection_ = true;
        }
        const auto playback = DrawPlayback({start.x, controlsY}, playerEnd, strings_, player_,
                                           video ? selectedRow_ : -1, count, saving_.valid(), autoplay_);
        if (playback == PlaybackAction::Previous || playback == PlaybackAction::Next)
        {
            selectedRow_ += playback == PlaybackAction::Previous ? -1 : 1;
            player_.Open(items[selectedRow_].path);
            revealSelection_ = true;
        }
        if (playback == PlaybackAction::Snapshot)
            saving_ = SaveSnapshot(SDL_GetRenderWindow(renderer_), player_.Snapshot());

        const char* caption = player_.Failed() ? strings_.Get("player.error") :
            selectedRow_ >= 0 ? items[selectedRow_].filename.c_str() : strings_.Get("viewer.noVideo");
        DrawVideo(start, {split, controlsY}, player_, caption);
        FramePanel(start, playerEnd);
        DrawTelemetry({start.x, chartY}, {split, panelBottom}, strings_, player_);
        if (mapPanel.contentY < panelBottom)
            DrawMap({sidebarX, mapPanel.contentY}, {end.x, panelBottom});
        FramePanel({sidebarX, mapPanel.top}, {end.x, panelBottom});
        ImGui::EndDisabled();

        const char* source = recordings.Root().empty()
            ? strings_.Get(drives.Items().empty() ? "drive.none" : "drive.choose") : recordings.Root().c_str();
        DrawStatus(statusHeight, source);
    }
    ImGui::End();
    ImGui::PopFont();
    return action;
}
} // namespace viametric
