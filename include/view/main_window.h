#pragma once

namespace viametric
{
class Localization;

class MainWindow
{
public:
    enum class Action
    {
        None,
        Exit
    };

    MainWindow(float displayScale, const Localization& strings);
    Action Draw();

private:
    const Localization& strings_;
};
} // namespace viametric
