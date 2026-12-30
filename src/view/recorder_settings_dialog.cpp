#include "view/main_window.h"
#include "localization.h"
#include "model/recorder_settings.h"

#include <imgui.h>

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
    ImGui::SliderInt("##level", &value, minimum, 5, "%d", ImGuiSliderFlags_AlwaysClamp);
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
} // namespace

MainWindow::Action MainWindow::DrawSettingsDialog(RecorderSettings& settings, SettingsError error,
                                                 const char* firmwareVersion)
{
    if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        return Action::CancelSettings;

    const auto* viewport = ImGui::GetMainViewport();
    const float em = ImGui::GetFontSize();
    const bool editable = error == SettingsError::None || error == SettingsError::Write;
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {em, 0.75f * em});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
    const bool visible = ImGui::Begin("##recorder", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    Action action = Action::None;
    if (visible)
    {
        if (error != SettingsError::None)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 170, 134, 255));
            ImGui::TextWrapped("%s", strings_.Get(ErrorKey(error)));
            ImGui::PopStyleColor();
        }
        const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y + 2;
        if (ImGui::BeginChild("##content", {0, -footer}) && editable)
            DrawTabs(strings_, settings, firmwareVersion);
        ImGui::EndChild();
        ImGui::Separator();
        const float width = 7.5f * em;
        const float buttons = editable ? 2 * width + ImGui::GetStyle().ItemSpacing.x : width;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttons);
        if (editable)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(29, 101, 166, 255));
            if (ImGui::Button(strings_.Get("settings.save"), {width, 0}))
                action = Action::SaveSettings;
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        if (ImGui::Button(strings_.Get(editable ? "settings.cancel" : "settings.close"), {width, 0}))
            action = Action::CancelSettings;
    }
    ImGui::End();
    return action;
}
} // namespace viametric
