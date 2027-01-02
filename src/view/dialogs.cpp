#include "view/main_window.h"
#include "view/theme.h"
#include "view/title_bar.h"
#include "localization.h"
#include "model/recorder_settings.h"

#include <imgui.h>

#include <cmath>
#include <initializer_list>

namespace viametric
{
namespace
{
struct Option
{
    int value;
    const char* label;
};

void Choices(const Localization& strings, const char* title, int& value,
             std::initializer_list<Option> options, int columns = 2)
{
    ImGui::PushID(title);
    ImGui::SeparatorText(strings.Get(title));
    const float available = ImGui::GetContentRegionAvail().x;
    for (const auto& option : options)
    {
        const float itemWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                                ImGui::CalcTextSize(strings.Get(option.label)).x;
        while (columns > 1 && itemWidth > available / columns)
            columns /= 2;
    }
    const float width = available / columns;
    const float start = ImGui::GetCursorPosX();
    int index = 0;
    for (const auto& option : options)
    {
        const int column = index++ % columns;
        if (column)
            ImGui::SameLine(start + column * width);
        ImGui::RadioButton(strings.Get(option.label), &value, option.value);
    }
    ImGui::PopID();
}

void Level(const Localization& strings, const char* title, int& value, int minimum)
{
    ImGui::PushID(title);
    ImGui::SeparatorText(strings.Get(title));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(minimum ? strings.Get("settings.low") : strings.Get("settings.off"));
    ImGui::SameLine();
    const char* high = minimum ? strings.Get("settings.high") : "5";
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize(high).x - ImGui::GetStyle().ItemSpacing.x - 1);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::primaryText);
    ImGui::SliderInt("##level", &value, minimum, 5, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextUnformatted(high);
    ImGui::PopID();
}

void DrawTabs(const Localization& strings, RecorderSettings& s, const char* firmwareVersion)
{
    if (!ImGui::BeginTabBar("##settings"))
        return;

    const std::initializer_list<Option> toggle = {{0, "settings.off"}, {1, "settings.on"}};
    if (ImGui::BeginTabItem(strings.Get("settings.parking")))
    {
        if (ImGui::BeginChild("##parking"))
        {
            Choices(strings, "settings.duration", s.parkingDuration,
                    {{0, "settings.off"}, {1, "settings.15s"}, {2, "settings.30s"}, {3, "settings.1m"}}, 4);
            Choices(strings, "settings.start", s.parkingStart,
                    {{0, "settings.immediate"}, {1, "settings.30s"}, {2, "settings.1m"}, {3, "settings.3m"}}, 4);
            Choices(strings, "settings.end", s.parkingEnd,
                    {{0, "settings.noDelay"}, {1, "settings.30s"}, {2, "settings.1m"}, {3, "settings.3m"}}, 4);
            Choices(strings, "settings.parkingOverwrite", s.parkingOverwrite, toggle);
            Level(strings, "settings.parkingSensitivity", s.parkingSensitivity, 1);
        }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(strings.Get("settings.video")))
    {
        if (ImGui::BeginChild("##video"))
        {
            Choices(strings, "settings.quality", s.quality,
                    {{0, "settings.uxp"}, {1, "settings.xp"}, {2, "settings.sp"}, {3, "settings.lp"}});
            // DRIVE REVIEWER presents these in a different order from their file codes.
            Choices(strings, "settings.audio", s.audio,
                    {{0, "settings.off"}, {3, "settings.continuous"}, {2, "settings.special"}, {1, "settings.all"}});
            Choices(strings, "settings.manualOverwrite", s.manualOverwrite, toggle);
            Choices(strings, "settings.eventOverwrite", s.eventOverwrite, toggle);
            Level(strings, "settings.eventSensitivity", s.eventSensitivity, 1);
        }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(strings.Get("settings.system")))
    {
        if (ImGui::BeginChild("##system"))
        {
            Level(strings, "settings.notifications", s.notificationVolume, 0);
            Level(strings, "settings.playback", s.playbackVolume, 0);
            ImGui::SeparatorText(strings.Get("settings.firmware"));
            ImGui::TextUnformatted(*firmwareVersion ? firmwareVersion : strings.Get("settings.unknown"));
        }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

const char* ErrorKey(SettingsError error)
{
    switch (error)
    {
    case SettingsError::Read: return "settings.error.read";
    case SettingsError::Invalid: return "settings.error.invalid";
    case SettingsError::Changed: return "settings.error.changed";
    case SettingsError::CardRemoved: return "settings.error.removed";
    case SettingsError::Write: return "settings.error.write";
    case SettingsError::Cleanup: return "settings.error.cleanup";
    case SettingsError::None: return "";
    }
    return "";
}

MainWindow::Action DrawDialog(const Localization& strings, const char* title, bool framed, auto drawContent,
                              bool editable = false, const char* error = nullptr)
{
    using Action = MainWindow::Action;
    auto& titleBar = ui::TitleBar::Current();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || titleBar.DrawCaption(title))
        return Action::CloseDialog;

    const float em = ImGui::GetFontSize();
    Action action = Action::None;
    if (titleBar.BeginContent("##dialog", theme::dialogPadding))
    {
        if (error)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::error);
            ImGui::TextWrapped("%s", error);
            ImGui::PopStyleColor();
        }
        // Match the About button's bottom inset to its right inset without moving the heading.
        const float scale = ImGui::GetStyle().FontScaleDpi;
        const float footer = ImGui::GetFrameHeightWithSpacing() + (framed ? ImGui::GetStyle().ItemSpacing.y + 2
            : std::round(theme::dialogPadding.x * scale) - std::round(theme::dialogPadding.y * scale));
        if (framed)
        {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::panel);
            ImGui::PushStyleColor(ImGuiCol_Border, theme::panelBorder);
        }
        const bool visible = ImGui::BeginChild("##content", {0, -footer}, framed ? ImGuiChildFlags_Borders : 0);
        if (framed)
            ImGui::PopStyleColor(2);
        if (visible)
            drawContent();
        ImGui::EndChild();
        if (framed)
            ImGui::Separator();
        const float width = 7.5f * em;
        const float buttons = editable ? 2 * width + ImGui::GetStyle().ItemSpacing.x : width;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttons);
        if (editable)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::primaryButton);
            ImGui::PushStyleColor(ImGuiCol_Text, theme::primaryText);
            if (ImGui::Button(strings.Get("settings.save"), {width, 0}))
                action = Action::SaveSettings;
            ImGui::PopStyleColor(2);
            ImGui::SameLine();
        }
        if (ImGui::Button(strings.Get(editable ? "settings.cancel" : "dialog.close"), {width, 0}))
            action = Action::CloseDialog;
    }
    ImGui::End();
    return action;
}
} // namespace

MainWindow::Action MainWindow::DrawSettingsDialog(RecorderSettings& settings, SettingsError error,
                                                 const char* firmwareVersion)
{
    const bool editable = error == SettingsError::None || error == SettingsError::Write;
    const char* message = error == SettingsError::None ? nullptr : strings_.Get(ErrorKey(error));
    return DrawDialog(strings_, strings_.Get("settings.title"), true, [&] {
        if (editable)
            DrawTabs(strings_, settings, firmwareVersion);
    }, editable, message);
}

MainWindow::Action MainWindow::DrawAboutDialog()
{
    return DrawDialog(strings_, strings_.Get("about.title"), false, [&] {
        ImGui::PushFont(nullptr, 1.4f * theme::fontSize);
        ImGui::PushStyleColor(ImGuiCol_Text, theme::accentText);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(strings_.Get("app.title"));
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::TextWrapped("%s", strings_.Get("about.description"));
        ImGui::Spacing();

        if (ImGui::BeginTable("##details", 2, ImGuiTableFlags_SizingFixedFit))
        {
            auto detail = [&](const char* key, const char* value) {
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", strings_.Get(key));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(value);
            };
            detail("about.version", VIAMETRIC_VERSION);
            detail("about.license", "Apache License 2.0");
            ImGui::EndTable();
        }
    });
}
} // namespace viametric
