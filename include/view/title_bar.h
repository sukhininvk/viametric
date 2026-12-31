#pragma once

#include <imgui.h>

struct SDL_Window;

namespace viametric::ui
{
// Shared by the native window callback and the ImGui frame on the same thread.
struct TitleBar
{
    static TitleBar& Current();
    void Attach(SDL_Window* window);
    bool BeginMenuBar();
    void EndMenuBar();
    void DrawCaption(const char* title, bool lightBackground = false);
    bool BeginContent(const char* id, ImVec2 padding = {}, ImGuiWindowFlags flags = 0) const;
    int ButtonsWidth() const { return 3 * buttonWidth; }

    int minimumHeight = 0;
    int height = 0;
    int menuRight = 0;
    int buttonWidth = 0;
    int hovered = 0;
    int pressed = 0;
    bool resizable = false;
    bool maximized = false;

private:
    void DrawButtons(ImDrawList* draw, bool lightBackground);
};
} // namespace viametric::ui
