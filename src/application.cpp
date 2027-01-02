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
enum class WindowKind { Player, Dialog, Map };

struct WindowSpec
{
    WindowKind kind;
    const char* titleKey;
    int width;
    int height;
};

constexpr WindowSpec playerSpec{WindowKind::Player, "app.title", 1080, 640};
constexpr WindowSpec mapSpec{WindowKind::Map, nullptr, 800, 600};
constexpr WindowSpec settingsSpec{WindowKind::Dialog, "settings.title", 672, 500};
constexpr WindowSpec aboutSpec{WindowKind::Dialog, "about.title", 448, 236};

SDL_Rect WindowBounds(SDL_Window* parent, float scale, const WindowSpec& spec)
{
    if (!parent)
        return {0, 0, spec.width, spec.height};

    SDL_Rect bounds{};
    SDL_GetWindowPosition(parent, &bounds.x, &bounds.y);
    SDL_GetWindowSize(parent, &bounds.w, &bounds.h);
    SDL_Rect work{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(parent), &work) || work.w <= 0 || work.h <= 0)
        work = bounds;

    // Leave space for the native title bar, including on high-DPI laptop displays.
    const int margin = std::min({static_cast<int>(40 * scale), work.w / 4, work.h / 4});
    const int width = std::min(static_cast<int>(spec.width * scale), work.w - margin);
    const int height = std::min(static_cast<int>(spec.height * scale), work.h - 2 * margin);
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
    bool popupOpen = false;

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

    bool Create(const Localization& strings, const WindowSpec& spec = playerSpec, SDL_Window* parent = nullptr)
    {
        const bool modal = spec.kind == WindowKind::Dialog;
        const auto display = parent ? SDL_GetDisplayForWindow(parent) : SDL_GetPrimaryDisplay();
        const float scale = std::max(1.0f, SDL_GetDisplayContentScale(display));
        const SDL_Rect bounds = WindowBounds(parent, scale, spec);
        SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN | (modal ? 0 : SDL_WINDOW_RESIZABLE);
#ifdef SDL_PLATFORM_WINDOWS
        // The opaque Direct3D swap chain would cover the extended DWM frame.
        flags |= SDL_WINDOW_TRANSPARENT;
#endif
        const char* title = spec.titleKey ? strings.Get(spec.titleKey) : "";
        if (!SDL_CreateWindowAndRenderer(title, bounds.w, bounds.h, flags, &window, &renderer))
            return false;
        if (modal && (!SDL_SetWindowParent(window, parent) || !SDL_SetWindowModal(window, true)))
            return false;
        if (parent)
            SDL_SetWindowPosition(window, bounds.x, bounds.y);
        if (spec.kind == WindowKind::Map)
            SDL_SetWindowMinimumSize(window, 320, 240);
        if (spec.kind == WindowKind::Player)
            SDL_SetWindowMinimumSize(window, bounds.w, bounds.h);
        titleBar.Attach(window, spec.kind == WindowKind::Map);

        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiIO& io = ImGui::GetIO();
        io.UserData = &titleBar;
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        if (!ui::LoadInterfaceFont(*io.Fonts))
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

    void Draw(bool syncToDisplay, bool dismissPopup = false)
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
        // A native title-bar drag bypasses ImGui's usual click outside the popup.
        if (dismissPopup)
            ImGui::SetWindowFocus(nullptr);
        present();
        ImGui::Render();
        popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);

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
        const bool moved = event->type == SDL_EVENT_WINDOW_MOVED;
        const bool resized = event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
                             event->window.data1 > 0 && event->window.data2 > 0;
        const bool liveExpose = event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1;
        if ((!moved && !resized && !liveExpose) || !SDL_IsMainThread())
            return true;

        auto& frame = *static_cast<FrameRenderer*>(userdata);
        if (event->window.windowID != SDL_GetWindowID(frame.window))
            return true;

        // The native move loop can block polling. Redraw once to remove the menu,
        // then ignore further Win32 drag timer ticks until the window is resized.
        const bool dismissPopup = frame.popupOpen && (moved || liveExpose);
#ifdef SDL_PLATFORM_WINDOWS
        if (resized || dismissPopup)
#else
        if (resized || liveExpose || dismissPopup)
#endif
            frame.Draw(false, dismissPopup);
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
            if (event.type == SDL_EVENT_DROP_FILE && target == frame.window && !presenter.DialogOpen())
            {
                SDL_PathInfo info{};
                if (SDL_GetPathInfo(event.drop.data, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
                    presenter.OpenFolder(event.drop.data);
            }
            else if (dialog && target == dialog->window)
            {
                if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    presenter.CloseDialog();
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
            if (mapWindow->Create(strings_, mapSpec, frame.window))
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
        if (presenter.DialogOpen() && !dialog)
        {
            const auto& spec = presenter.ActiveDialog() == MainPresenter::Dialog::About ? aboutSpec : settingsSpec;
            dialog.emplace().present = [&] { presenter.PresentDialog(); };
            if (!dialog->Create(strings_, spec, frame.window))
            {
                const std::string error = SDL_GetError();
                presenter.CloseDialog();
                dialog.reset();
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, strings_.Get(spec.titleKey), error.c_str(), frame.window);
            }
        }
        if (dialog && presenter.DialogOpen())
            dialog->Draw(true);
        if (dialog && !presenter.DialogOpen())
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
