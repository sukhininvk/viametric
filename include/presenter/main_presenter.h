#pragma once

#include "model/removable_drives.h"

#include <chrono>
#include <future>

namespace viametric
{
class MainWindow;

class MainPresenter
{
public:
    explicit MainPresenter(MainWindow& view) : view_(view) {}

    void Present();
    bool ExitRequested() const { return exitRequested_; }

private:
    void RefreshDrives();

    MainWindow& view_;
    RemovableDrives drives_;
    std::future<std::vector<RemovableDrive>> driveScan_;
    std::chrono::steady_clock::time_point nextScan_{};
    bool exitRequested_ = false;
};
} // namespace viametric
