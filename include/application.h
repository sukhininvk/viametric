#pragma once

#include "localization.h"

struct SDL_Window;
struct SDL_Renderer;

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
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool platformReady_ = false;
    bool rendererReady_ = false;
    bool initialized_ = false;
};
} // namespace viametric
