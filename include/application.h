#pragma once

#include "localization.h"

namespace viametric
{
class Application
{
public:
    Application();
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    int Run();

private:
    bool Initialize();

    Localization strings_;
    bool initialized_ = false;
};
} // namespace viametric
