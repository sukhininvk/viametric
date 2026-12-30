#pragma once

namespace viametric
{
class Localization;
class RemovableDrives;
struct RecorderSettings;
enum class SettingsError;

class MainWindow
{
public:
    enum class Action
    {
        None,
        OpenSettings,
        SaveSettings,
        CancelSettings,
        Exit
    };

    explicit MainWindow(const Localization& strings) : strings_(strings) {}
    static void ApplyStyle(float displayScale);
    Action Draw(RemovableDrives& drives, bool blocked);
    Action DrawSettingsDialog(RecorderSettings& settings, SettingsError error, const char* firmwareVersion);

private:
    const Localization& strings_;
    int recordingTab_ = 0;
    bool mapOpen_ = false;
};
} // namespace viametric
