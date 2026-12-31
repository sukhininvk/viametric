#pragma once

struct SDL_Window;

namespace viametric::ui
{
// Shared by the native window callback and the menu drawn on the same thread.
struct TitleBar
{
    void Attach(SDL_Window* window);
    void Draw();
    int ButtonsWidth() const { return 3 * buttonWidth; }

    int minimumHeight = 0;
    int height = 0;
    int menuRight = 0;
    int buttonWidth = 0;
    int hovered = 0;
    int pressed = 0;
    bool maximized = false;
};
} // namespace viametric::ui
