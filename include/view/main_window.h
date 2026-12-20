#pragma once

namespace viametric
{
class Localization;
struct FrameTiming;

class MainWindow
{
public:
    enum class Action
    {
        None,
        Exit,
        ToggleFrameTiming
    };

    MainWindow(float displayScale, const Localization& strings);
    Action Draw(const FrameTiming& timing, bool showTiming);

private:
    const Localization& strings_;
};
} // namespace viametric
