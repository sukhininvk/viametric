#pragma once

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
    MainWindow& view_;
    bool exitRequested_ = false;
};
} // namespace viametric
