#include "application.h"
#include "presenter/main_presenter.h"
#include "view/main_window.h"
#include "view/theme.h"
#include "view/title_bar.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>

namespace viametric
{
namespace
{
enum class WindowKind { Player, Settings, Map };

bool LoadInterfaceFont(ImFontAtlas& fonts)
{
    ImFontConfig config;
    config.Flags |= ImFontFlags_NoLoadError;
#ifdef SDL_PLATFORM_WINDOWS
    if (const char* root = SDL_getenv("SYSTEMROOT"))
    {
        const std::string directory = std::string(root) + "/Fonts/";
        // ImGui sizes by ascent + descent. Fit a 14 px Segoe em in the 15 px UI line.
        config.ExtraSizeScale = 1.24f;
        for (const char* file : {"SegUIVar.ttf", "segoeui.ttf"})
            if (fonts.AddFontFromFileTTF((directory + file).c_str(), theme::fontSize, &config))
                return true;
        config.ExtraSizeScale = 1.0f;
    }
#endif
    fonts.AddFontDefaultVector();
    config.MergeMode = true;
    const auto fallback = std::string(SDL_GetBasePath()) + "resources/DroidSans.ttf";
    return fonts.AddFontFromFileTTF(fallback.c_str(), 0.0f, &config) != nullptr;
}

SDL_Rect WindowBounds(SDL_Window* parent, float scale, WindowKind kind)
{
    SDL_Rect bounds{};
    SDL_GetWindowPosition(parent, &bounds.x, &bounds.y);
    SDL_GetWindowSize(parent, &bounds.w, &bounds.h);
    SDL_Rect work{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(parent), &work) || work.w <= 0 || work.h <= 0)
        work = bounds;

    // Leave space for the native title bar, including on high-DPI laptop displays.
    const int margin = std::min({static_cast<int>(40 * scale), work.w / 4, work.h / 4});
    const int width = std::min(static_cast<int>((kind == WindowKind::Map ? 800 : 672) * scale), work.w - margin);
    const int height = std::min(static_cast<int>((kind == WindowKind::Map ? 600 : 500) * scale), work.h - 2 * margin);
    const int x = std::clamp(bounds.x + (bounds.w - width) / 2, work.x, work.x + work.w - width);
    const int y = std::clamp(bounds.y + (bounds.h - height) / 2, work.y + margin, work.y + work.h - height);
    return {x, y, width, height};
}

// Each native window owns its renderer, font textures and ImGui input state.
struct FrameRenderer
{
    FrameRenderer() = default;
    FrameRenderer(const FrameRenderer&) = delete;
    FrameRenderer& operator=(const FrameRenderer&) = delete;

    std::function<void()> present;
    ui::TitleBar titleBar;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    ImGuiContext* context = nullptr;
    bool platformReady = false;
    bool rendererReady = false;
    bool watchingResize = false;
    bool vsync = false;
    bool drawing = false;

    ~FrameRenderer()
    {
        if (watchingResize)
            SDL_RemoveEventWatch(OnLiveResize, this);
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

    bool Create(const Localization& strings, WindowKind kind = WindowKind::Player, SDL_Window* parent = nullptr)
    {
        const bool modal = kind == WindowKind::Settings;
        const auto display = parent ? SDL_GetDisplayForWindow(parent) : SDL_GetPrimaryDisplay();
        const float scale = std::max(1.0f, SDL_GetDisplayContentScale(display));
        const SDL_Rect bounds = parent ? WindowBounds(parent, scale, kind) : SDL_Rect{0, 0, 1080, 640};
        SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN | (modal ? 0 : SDL_WINDOW_RESIZABLE);
#ifdef SDL_PLATFORM_WINDOWS
        // The opaque Direct3D swap chain would cover the extended DWM frame.
        flags |= SDL_WINDOW_TRANSPARENT;
#endif
        const char* title = kind == WindowKind::Map ? "" : strings.Get(modal ? "settings.title" : "app.title");
        if (!SDL_CreateWindowAndRenderer(title, bounds.w, bounds.h, flags, &window, &renderer))
            return false;
        if (modal && (!SDL_SetWindowParent(window, parent) || !SDL_SetWindowModal(window, true)))
            return false;
        if (parent)
            SDL_SetWindowPosition(window, bounds.x, bounds.y);
        if (kind == WindowKind::Map)
            SDL_SetWindowMinimumSize(window, 320, 240);
        if (kind == WindowKind::Player)
            SDL_SetWindowMinimumSize(window, bounds.w, bounds.h);
        titleBar.Attach(window, kind == WindowKind::Map);

        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiIO& io = ImGui::GetIO();
        io.UserData = &titleBar;
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        if (!LoadInterfaceFont(*io.Fonts))
            return SDL_SetError("%s", strings.Get("error.font"));

        platformReady = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        rendererReady = platformReady && ImGui_ImplSDLRenderer3_Init(renderer);
        if (!rendererReady)
            return SDL_SetError("%s", strings.Get("error.imgui"));

        ui::ApplyTheme(scale);
        return SDL_ShowWindow(window);
    }

    bool WatchResize()
    {
        watchingResize = SDL_AddEventWatch(OnLiveResize, this);
        return watchingResize;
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
        present();
        ImGui::Render();

        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        SDL_SetRenderScale(renderer, scale.x, scale.y);
        const auto& bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        SDL_SetRenderDrawColorFloat(renderer, bg.x, bg.y, bg.z, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        titleBar.RevealButtons(renderer);
        SDL_RenderPresent(renderer);
        ImGui::SetCurrentContext(previous);
        drawing = false;
    }

    static bool SDLCALL OnLiveResize(void* userdata, SDL_Event* event)
    {
        const bool resized = event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
                             event->window.data1 > 0 && event->window.data2 > 0;
#if defined(SDL_PLATFORM_WINDOWS)
        // SDL's Win32 timer also fires during title-bar drags. Pixel size events cover actual resizes.
        constexpr bool liveExpose = false;
#else
        const bool liveExpose = event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1;
#endif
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
    // A machine without an audio device can still play the video.
    SDL_InitSubSystem(SDL_INIT_AUDIO);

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

    FrameRenderer frame;
    if (!frame.Create(strings_))
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("app.title"), SDL_GetError(), nullptr);
        return EXIT_FAILURE;
    }
    // Both renderers must outlive the view, including when exiting with
    // the map detached and its textures still owned by the map window.
    std::optional<FrameRenderer> mapWindow;
    MainWindow view(strings_, frame.renderer);
    MainPresenter presenter(view);
    frame.present = [&] { presenter.Present(); };
    std::optional<FrameRenderer> dialog;
    if (!frame.WatchResize())
        return EXIT_FAILURE;

    auto dockMap = [&] {
        view.SetMapWindow(nullptr);
        mapWindow.reset();
    };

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
            if (event.type == SDL_EVENT_DROP_FILE && target == frame.window && !presenter.SettingsOpen())
            {
                SDL_PathInfo info{};
                if (SDL_GetPathInfo(event.drop.data, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
                    presenter.OpenFolder(event.drop.data);
            }
            else if (dialog && target == dialog->window)
            {
                if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    presenter.CancelSettings();
                else
                    dialog->ProcessEvent(event);
            }
            else if (mapWindow && target == mapWindow->window)
            {
                if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    dockMap();
                else
                    mapWindow->ProcessEvent(event);
            }
            else
                frame.ProcessEvent(event);
        }
        if (quit)
            break;

        const bool minimized = SDL_GetWindowFlags(frame.window) & SDL_WINDOW_MINIMIZED;
        if (minimized)
        {
            view.PausePlayback();
            if (!dialog && (!mapWindow || (SDL_GetWindowFlags(mapWindow->window) & SDL_WINDOW_MINIMIZED)))
            {
                SDL_WaitEventTimeout(nullptr, 100);
                continue;
            }
        }
        else
            frame.Draw(!dialog);

        if (view.MapDetached() && !mapWindow)
        {
            mapWindow.emplace().present = [&] { view.DrawMapWindow(); };
            if (mapWindow->Create(strings_, WindowKind::Map, frame.window))
            {
                view.SetMapWindow(mapWindow->renderer);
                mapWindow->WatchResize();
            }
            else
            {
                const std::string error = SDL_GetError();
                dockMap();
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("viewer.map"), error.c_str(), frame.window);
            }
        }
        if (mapWindow && !view.MapDetached())
            dockMap();
        const bool mapVisible = mapWindow && !(SDL_GetWindowFlags(mapWindow->window) & SDL_WINDOW_MINIMIZED);
        // The player and detached map have separate swap chains. Syncing only
        // the player still allows tearing when the map presents a new frame.
        if (mapVisible)
            mapWindow->Draw(true);
        if (presenter.SettingsOpen() && !dialog)
        {
            dialog.emplace().present = [&] { presenter.PresentSettings(); };
            if (!dialog->Create(strings_, WindowKind::Settings, frame.window))
            {
                const std::string error = SDL_GetError();
                presenter.CancelSettings();
                dialog.reset();
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get("settings.title"), error.c_str(), frame.window);
            }
        }
        if (dialog && presenter.SettingsOpen())
            dialog->Draw(true);
        if (dialog && !presenter.SettingsOpen())
        {
            dialog.reset();
            SDL_RaiseWindow(frame.window);
        }

        const Uint64 elapsed = SDL_GetTicks() - start;
        const bool vsync = (mapVisible && mapWindow->vsync) || (dialog ? dialog->vsync : !minimized && frame.vsync);
        if (!vsync && elapsed < 16)
            SDL_Delay(static_cast<Uint32>(16 - elapsed));
    }
    return EXIT_SUCCESS;
}
} // namespace viametric
