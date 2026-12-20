#pragma once

#include "model/frame_timing.h"

namespace viametric
{
class MainWindow;

class MainPresenter
{
public:
    explicit MainPresenter(MainWindow& view) : view_(view) {}

    void Present(float deltaSeconds, float fps);
    bool ExitRequested() const { return exitRequested_; }

private:
    MainWindow& view_;
    FrameTiming timing_;
    bool showTiming_ = false;
    bool exitRequested_ = false;
};
} // namespace viametric
