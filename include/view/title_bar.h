#pragma once

#include <SDL3/SDL_rect.h>
#include <imgui.h>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace viametric::ui
{
// Shared by the native window callback and the ImGui frame on the same thread.
struct TitleBar
{
    static TitleBar& Current();
    void Attach(SDL_Window* window, bool mapWindow);
    bool BeginMenuBar();
    void EndMenuBar();
    void DrawCaption(const char* title);
    void RevealButtons(SDL_Renderer* renderer);
    bool BeginContent(const char* id, ImVec2 padding = {}, ImGuiWindowFlags flags = 0) const;
    int ButtonsWidth() const { return buttonsWidth; }

    int minimumHeight = 0;
    int hiddenTop = 0; // Maximized resize border above the visible work area.
    int topBorder = 0;
    int height = 0;
    int menuRight = 0;
    int buttonsWidth = 0;
    bool transparentCaption = false;
    bool mapChanged = true;
    SDL_Texture* captionTexture = nullptr; // Owned by the window's SDL renderer.
    SDL_FRect hoveredClose{};
};
} // namespace viametric::ui
