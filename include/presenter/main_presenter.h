#pragma once

#include "model/recorder_settings.h"
#include "model/recordings.h"
#include "model/removable_drives.h"

#include <chrono>
#include <future>

namespace viametric
{
class MainWindow;

class MainPresenter
{
public:
    enum class Dialog { None, Settings, About };

    explicit MainPresenter(MainWindow& view) : view_(view) {}

    void Present();
    void OpenFolder(const std::string& path);
    void PresentDialog();
    Dialog ActiveDialog() const { return dialog_; }
    bool DialogOpen() const { return dialog_ != Dialog::None; }
    void CloseDialog() { dialog_ = Dialog::None; }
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
    Dialog dialog_ = Dialog::None;
    RecorderSettings draft_{};
    SettingsError settingsError_ = SettingsError::None;
    bool exitRequested_ = false;
};
} // namespace viametric
