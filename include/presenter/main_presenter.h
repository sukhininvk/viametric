#pragma once

#include "model/recorder_settings.h"
#include "model/recordings.h"
#include "model/removable_drives.h"

#include <chrono>
#include <future>
#include <optional>

namespace viametric
{
class MainWindow;

class MainPresenter
{
public:
    explicit MainPresenter(MainWindow& view) : view_(view) {}

    void Present();
    void OpenFolder(const std::string& path);
    void PresentSettings();
    bool SettingsOpen() const { return draft_.has_value(); }
    void CancelSettings() { draft_.reset(); }
    bool ExitRequested() const { return exitRequested_; }

private:
    void RefreshDrives();

    MainWindow& view_;
    RemovableDrives drives_;
    std::string folder_;
    RecordingList recordings_;
    std::future<std::vector<RemovableDrive>> driveScan_;
    std::chrono::steady_clock::time_point nextScan_{};
    RecorderSettingsFile settingsFile_;
    std::optional<RecorderSettings> draft_;
    SettingsError settingsError_ = SettingsError::None;
    bool exitRequested_ = false;
};
} // namespace viametric
