#include "application.h"
#include "presenter/main_presenter.h"
#include "view/main_window.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cstdlib>
#include <string>

namespace viametric
{
namespace
{
// Each native window owns its renderer, font textures and ImGui input state.
struct FrameRenderer
{
    explicit FrameRenderer(MainPresenter& presenter) : presenter(presenter) {}
    FrameRenderer(const FrameRenderer&) = delete;
    FrameRenderer& operator=(const FrameRenderer&) = delete;

    MainPresenter& presenter;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    ImGuiContext* context = nullptr;
    bool platformReady = false;
    bool rendererReady = false;
    bool vsync = false;
    bool drawing = false;

    ~FrameRenderer()
    {
        if (context)
        {
            ImGui::SetCurrentContext(context);
            if (rendererReady)
                ImGui_ImplSDLRenderer3_Shutdown();
            if (platformReady)
                ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext(context);
        }
        if (renderer)
            SDL_DestroyRenderer(renderer);
        if (window)
            SDL_DestroyWindow(window);
    }

    bool Create(const Localization& strings)
    {
        const SDL_Rect bounds{0, 0, 1080, 640};
        const auto flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE;
        const char* title = strings.Get("app.title");
        if (!SDL_CreateWindowAndRenderer(title, bounds.w, bounds.h, flags, &window, &renderer))
            return false;
        SDL_SetWindowMinimumSize(window, bounds.w, bounds.h);

        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.Fonts->AddFontDefaultVector();
        ImFontConfig fallback;
        fallback.MergeMode = true;
        fallback.Flags |= ImFontFlags_NoLoadError;
        const auto font = std::string(SDL_GetBasePath()) + "resources/DroidSans.ttf";
        if (!io.Fonts->AddFontFromFileTTF(font.c_str(), 0.0f, &fallback))
            return SDL_SetError("%s", strings.Get("error.font"));

        platformReady = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        rendererReady = platformReady && ImGui_ImplSDLRenderer3_Init(renderer);
        if (!rendererReady)
            return SDL_SetError("%s", strings.Get("error.imgui"));

        MainWindow::ApplyStyle(std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window))));
        return SDL_ShowWindow(window);
    }

    void ProcessEvent(const SDL_Event& event)
    {
        ImGui::SetCurrentContext(context);
        ImGui_ImplSDL3_ProcessEvent(&event);
    }

    void Draw(bool syncToDisplay)
    {
        if (drawing)
            return;
        drawing = true;
        ImGuiContext* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context);

        // Avoid blocking the native resize loop on the next display refresh.
        if (vsync != syncToDisplay && SDL_SetRenderVSync(renderer, syncToDisplay ? 1 : 0))
            vsync = syncToDisplay;

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        presenter.Present();
        ImGui::Render();

        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        SDL_SetRenderScale(renderer, scale.x, scale.y);
        SDL_SetRenderDrawColor(renderer, 17, 23, 31, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
        ImGui::SetCurrentContext(previous);
        drawing = false;
    }

    static bool SDLCALL OnLiveResize(void* userdata, SDL_Event* event)
    {
        const bool resized = event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
                             event->window.data1 > 0 && event->window.data2 > 0;
        const bool liveExpose = event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1;
        if ((!resized && !liveExpose) || !SDL_IsMainThread())
            return true;

        auto& frame = *static_cast<FrameRenderer*>(userdata);
        if (event->window.windowID == SDL_GetWindowID(frame.window))
            frame.Draw(false);
        return true;
    }
};
} // namespace

Application::Application()
{
    initialized_ = Initialize();
    if (!initialized_)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("app.title"), SDL_GetError(), nullptr);
}

Application::~Application()
{
    SDL_Quit();
}

bool Application::Initialize()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;

    const char* basePath = SDL_GetBasePath();
    if (!basePath)
        return false;
    strings_.Load(std::string(basePath) + "resources/locales");
    IMGUI_CHECKVERSION();
    return true;
}

int Application::Run()
{
    if (!initialized_)
        return EXIT_FAILURE;

    MainWindow view(strings_);
    MainPresenter presenter(view);
    FrameRenderer frame(presenter);
    if (!frame.Create(strings_))
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("app.title"), SDL_GetError(), nullptr);
        return EXIT_FAILURE;
    }
    if (!SDL_AddEventWatch(FrameRenderer::OnLiveResize, &frame))
        return EXIT_FAILURE;

    while (!presenter.ExitRequested())
    {
        const Uint64 start = SDL_GetTicks();
        bool quit = false;
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            SDL_Window* target = SDL_GetWindowFromEvent(&event);
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && target == frame.window))
            {
                quit = true;
                break;
            }
            frame.ProcessEvent(event);
        }
        if (quit)
            break;

        if (SDL_GetWindowFlags(frame.window) & SDL_WINDOW_MINIMIZED)
        {
            SDL_WaitEventTimeout(nullptr, 100);
            continue;
        }

        frame.Draw(true);

        const Uint64 elapsed = SDL_GetTicks() - start;
        if (!frame.vsync && elapsed < 16)
            SDL_Delay(static_cast<Uint32>(16 - elapsed));
    }
    SDL_RemoveEventWatch(FrameRenderer::OnLiveResize, &frame);
    return EXIT_SUCCESS;
}
} // namespace viametric
