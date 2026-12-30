#pragma once

#include "view/thumbnail_cache.h"

namespace viametric
{
class Localization;
class RecordingList;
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

    MainWindow(const Localization& strings, SDL_Renderer* renderer) : strings_(strings), thumbnails_(renderer) {}
    static void ApplyStyle(float displayScale);
    Action Draw(RemovableDrives& drives, const RecordingList& recordings, bool blocked);
    Action DrawSettingsDialog(RecorderSettings& settings, SettingsError error, const char* firmwareVersion);

private:
    const Localization& strings_;
    ThumbnailCache thumbnails_;
    int recordingTab_ = 0;
    int selectedRow_ = -1;
    bool mapOpen_ = false;
};
} // namespace viametric
