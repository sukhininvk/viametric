#include "application.h"
#include "presenter/main_presenter.h"
#include "view/main_window.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <implot.h>

#include <cstdlib>
#include <string>

namespace viametric
{
Application::Application()
{
    initialized_ = Initialize();
    if (!initialized_)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("app.title"), SDL_GetError(), window_);
}

Application::~Application()
{
    if (rendererReady_)
        ImGui_ImplSDLRenderer3_Shutdown();
    if (platformReady_)
        ImGui_ImplSDL3_Shutdown();
    if (ImPlot::GetCurrentContext())
        ImPlot::DestroyContext();
    if (ImGui::GetCurrentContext())
        ImGui::DestroyContext();
    if (renderer_)
        SDL_DestroyRenderer(renderer_);
    if (window_)
        SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool Application::Initialize()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;

    const char* basePath = SDL_GetBasePath();
    if (!basePath)
        return false;
    const std::string resources = std::string(basePath) + "resources/";
    strings_.Load(resources + "locales");

    constexpr auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    if (!SDL_CreateWindowAndRenderer(strings_.Get("app.title"), 1280, 720, flags, &window_, &renderer_))
        return false;
    SDL_SetWindowMinimumSize(window_, 640, 360);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    io.Fonts->AddFontDefaultVector();
    ImFontConfig fallback;
    fallback.MergeMode = true;
    fallback.Flags |= ImFontFlags_NoLoadError;
    if (!io.Fonts->AddFontFromFileTTF((resources + "DroidSans.ttf").c_str(), 0.0f, &fallback))
        return SDL_SetError("%s", strings_.Get("error.font"));

    platformReady_ = ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
    rendererReady_ = platformReady_ && ImGui_ImplSDLRenderer3_Init(renderer_);
    if (!rendererReady_)
        return SDL_SetError("%s", strings_.Get("error.imgui"));

    return SDL_ShowWindow(window_);
}

int Application::Run()
{
    if (!initialized_)
        return EXIT_FAILURE;

    MainWindow view(SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window_)), strings_);
    MainPresenter presenter(view);
    const bool vsync = SDL_SetRenderVSync(renderer_, 1);
    while (!presenter.ExitRequested())
    {
        const Uint64 start = SDL_GetTicks();
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window_)))
                return EXIT_SUCCESS;
        }

        if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED)
        {
            SDL_WaitEventTimeout(nullptr, 100);
            continue;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const ImGuiIO& io = ImGui::GetIO();
        presenter.Present(io.DeltaTime, io.Framerate);
        ImGui::Render();

        const ImVec2 scale = io.DisplayFramebufferScale;
        SDL_SetRenderScale(renderer_, scale.x, scale.y);
        SDL_SetRenderDrawColor(renderer_, 17, 23, 31, 255);
        SDL_RenderClear(renderer_);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
        SDL_RenderPresent(renderer_);

        const Uint64 elapsed = SDL_GetTicks() - start;
        if (!vsync && elapsed < 16)
            SDL_Delay(static_cast<Uint32>(16 - elapsed));
    }
    return EXIT_SUCCESS;
}
} // namespace viametric
