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

void MainPresenter::Present()
{
    RefreshDrives();
    if (view_.Draw(drives_) == MainWindow::Action::Exit)
        exitRequested_ = true;
}
} // namespace viametric
