#pragma once

namespace viametric
{
class Localization;
class RemovableDrives;

class MainWindow
{
public:
    enum class Action
    {
        None,
        Exit
    };

    MainWindow(float displayScale, const Localization& strings);
    Action Draw(RemovableDrives& drives);

private:
    const Localization& strings_;
};
} // namespace viametric
