#pragma once

#include "view/map_view.h"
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
enum class MapMode { Collapsed, Panel, Detached };

class MainWindow
{
public:
    enum class Action
    {
        None,
        OpenSettings,
        OpenAbout,
        SaveSettings,
        CloseDialog,
        Exit
    };

    MainWindow(const Localization& strings, SDL_Renderer* renderer)
        : strings_(strings), renderer_(renderer), thumbnails_(renderer),
          player_(renderer), map_(renderer) {}
    void PausePlayback() { player_.Pause(); }
    bool MapDetached() const { return mapMode_ == MapMode::Detached; }
    void SetMapWindow(SDL_Renderer* renderer);
    void DrawMapWindow();
    std::string TakeSelectedFolder();
    Action Draw(RemovableDrives& drives, const RecordingList& recordings, bool blocked);
    Action DrawSettingsDialog(RecorderSettings& settings, SettingsError error, const char* firmwareVersion);
    Action DrawAboutDialog();

private:
    bool DrawMap(ImVec2 start, ImVec2 end, float topInset = 0);
    const Localization& strings_;
    SDL_Renderer* renderer_;
    ThumbnailCache thumbnails_;
    VideoPlayer player_;
    MapView map_;
    std::future<bool> saving_;
    std::future<std::string> folderSelection_;
    int recordingTab_ = 0;
    int selectedRow_ = -1;
    bool revealSelection_ = false;
    bool autoplay_ = true;
    MapMode mapMode_ = MapMode::Collapsed;
};
} // namespace viametric
