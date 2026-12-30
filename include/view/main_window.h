#pragma once

#include "view/thumbnail_cache.h"
#include "view/video_player.h"

#include <future>
#include <string>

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

    MainWindow(const Localization& strings, SDL_Renderer* renderer)
        : strings_(strings), renderer_(renderer), thumbnails_(renderer), player_(renderer) {}
    static void ApplyStyle(float displayScale);
    void PausePlayback() { player_.Pause(); }
    std::string TakeSelectedFolder();
    Action Draw(RemovableDrives& drives, const RecordingList& recordings, bool blocked);
    Action DrawSettingsDialog(RecorderSettings& settings, SettingsError error, const char* firmwareVersion);

private:
    const Localization& strings_;
    SDL_Renderer* renderer_;
    ThumbnailCache thumbnails_;
    VideoPlayer player_;
    std::future<bool> saving_;
    std::future<std::string> folderSelection_;
    int recordingTab_ = 0;
    int selectedRow_ = -1;
    bool revealSelection_ = false;
    bool autoplay_ = true;
    bool mapOpen_ = false;
};
} // namespace viametric
