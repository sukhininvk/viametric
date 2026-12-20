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

    explicit MainWindow(const Localization& strings) : strings_(strings) {}
    static void ApplyStyle(float displayScale);
    Action Draw(RemovableDrives& drives);

private:
    const Localization& strings_;
};
} // namespace viametric
