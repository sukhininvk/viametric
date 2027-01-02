#include "presenter/main_presenter.h"
#include "view/main_window.h"

namespace viametric
{
void MainPresenter::RefreshDrives()
{
    if (driveScan_.valid())
    {
        if (driveScan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            drives_.Update(driveScan_.get());
            nextScan_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }
        return;
    }

    if (std::chrono::steady_clock::now() >= nextScan_)
        driveScan_ = std::async(std::launch::async, FindRemovableDrives);
}

void MainPresenter::OpenFolder(const std::string& path)
{
    drives_.ClearSelection();
    folder_ = path;
    recordings_.Refresh();
}

void MainPresenter::Present()
{
    RefreshDrives();
    if (auto path = view_.TakeSelectedFolder(); !path.empty())
        OpenFolder(path);
    const auto* selected = drives_.Selected();
    if (selected)
        folder_.clear();
    recordings_.Update(selected ? selected->root : folder_);
    using Action = MainWindow::Action;
    const auto action = view_.Draw(drives_, recordings_, DialogOpen());
    if (action == Action::Exit)
        exitRequested_ = true;
    else if (action == Action::OpenAbout)
        dialog_ = Dialog::About;
    else if (action == Action::OpenSettings)
    {
        if (const auto* drive = drives_.Selected())
        {
            settingsError_ = settingsFile_.Load(drive->root, draft_);
            dialog_ = Dialog::Settings;
        }
    }
}

void MainPresenter::PresentDialog()
{
    using Action = MainWindow::Action;
    Action action = Action::None;
    if (dialog_ == Dialog::About)
        action = view_.DrawAboutDialog();
    else if (dialog_ == Dialog::Settings)
    {
        if (!drives_.Selected())
            settingsError_ = SettingsError::CardRemoved;
        action = view_.DrawSettingsDialog(draft_, settingsError_, settingsFile_.FirmwareVersion().c_str());
    }

    if (action == Action::CloseDialog)
        CloseDialog();
    else if (action == Action::SaveSettings)
    {
        // Check the volume identity again even if the periodic scan isn't due yet.
        drives_.Update(FindRemovableDrives());
        settingsError_ = drives_.Selected() ? settingsFile_.Save(draft_) : SettingsError::CardRemoved;
        if (settingsError_ == SettingsError::None)
            CloseDialog();
    }
}
} // namespace viametric
