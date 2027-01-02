#include "view/title_bar.h"
#include "view/theme.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <memory>

#ifdef SDL_PLATFORM_WINDOWS
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#endif

namespace viametric::ui
{
TitleBar& TitleBar::Current()
{
    return *static_cast<TitleBar*>(ImGui::GetIO().UserData);
}

bool TitleBar::BeginContent(const char* id, ImVec2 padding, ImGuiWindowFlags flags) const
{
    // The viewport work area still reflects the previous frame's menu height.
    const auto* viewport = ImGui::GetMainViewport();
    const ImVec2 start{viewport->Pos.x, viewport->Pos.y + height};
    const ImVec2 size{viewport->Size.x, viewport->Size.y - height};
    const float scale = ImGui::GetStyle().FontScaleDpi;
    return BeginWindow(id, start, size, {std::round(padding.x * scale), std::round(padding.y * scale)}, flags);
}

bool TitleBar::BeginMenuBar()
{
    PushMenuStyle();
    const MenuLayout menu;
    ImVec2 padding = ImGui::GetStyle().FramePadding;
    const float barHeight = std::max(float(minimumHeight), menu.rowHeight + 2 * menu.inset + topBorder);
    padding.y = (barHeight + hiddenTop - ImGui::GetFontSize()) / 2;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
    height = int(std::ceil(ImGui::GetFrameHeight()));
    if (!ImGui::BeginMainMenuBar())
    {
        ImGui::PopStyleVar();
        PopMenuStyle();
        return false;
    }

    // Leave a gap above the popup, which ImGui anchors to the bar's bottom.
    const float top = height - menu.inset - menu.rowHeight;
    const float left = std::round(theme::panelGap * ImGui::GetStyle().FontScaleDpi);
    const float spacing = menu.rowHeight - ImGui::GetFontSize();
    ImGui::SetCursorPos({left + menu.barItemPadding - menu.inset, top + std::floor(spacing / 2) - padding.y});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {menu.barItemPadding, spacing});
    return true;
}

void TitleBar::EndMenuBar()
{
    menuRight = int(std::ceil(ImGui::GetCursorScreenPos().x));
    ImGui::PopStyleVar();
    ImGui::EndMainMenuBar();
    ImGui::PopStyleVar();
    PopMenuStyle();
}

bool TitleBar::DrawCaption(const char* title)
{
    if (!minimumHeight)
        return false;

    height = minimumHeight;
    menuRight = 0;
    auto* draw = ImGui::GetForegroundDrawList();
    const float inset = ImGui::GetStyle().WindowPadding.x;
    const float y = std::floor((height - ImGui::GetFontSize()) / 2);
    const float right = ImGui::GetMainViewport()->Size.x - ButtonsWidth();
    draw->AddRectFilled({0, 0}, {right, float(height)}, ImGui::GetColorU32(ImGuiCol_WindowBg));
    draw->PushClipRect({0, 0}, {right - inset, float(height)}, true);
    draw->AddText({inset, y}, theme::text, title);
    draw->PopClipRect();

#ifdef SDL_PLATFORM_WINDOWS
    return false; // The native close button sends SDL_EVENT_WINDOW_CLOSE_REQUESTED.
#else
    const ImVec2 size{float(buttonsWidth), float(height)};
    bool close = false;
    if (BeginWindow("##dialogClose", {right, 0}, size, {}, ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing))
    {
        ImGui::PushStyleColor(ImGuiCol_Button, theme::background);
        ImGui::PushFont(nullptr, 1.4f * theme::fontSize);
        close = ImGui::Button("\xc3\x97", size);
        ImGui::PopFont();
        ImGui::PopStyleColor();
    }
    ImGui::End();
    return close;
#endif
}

#ifdef SDL_PLATFORM_WINDOWS
namespace
{
bool UpdateCaptionTexture(SDL_Renderer* renderer, SDL_Texture*& texture, const SDL_FRect& area)
{
    const SDL_Rect rect{int(area.x), int(area.y), int(area.w), int(area.h)};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(renderer, &rect), SDL_DestroySurface);
    if (!surface || surface->w != rect.w || surface->h != rect.h)
        return false;
    if (surface->format != SDL_PIXELFORMAT_BGRA32 && surface->format != SDL_PIXELFORMAT_RGBA32)
        surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_BGRA32));
    if (!surface)
        return false;
    if (!texture || texture->w != rect.w || texture->h != rect.h || texture->format != surface->format)
    {
        SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, surface->format, SDL_TEXTUREACCESS_STREAMING, rect.w, rect.h);
        if (!texture || !SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE))
            return false;
    }

    // DWM composites behind the premultiplied client surface. Let its white
    // caption supply the common RGB component everywhere except the black glyphs.
    for (int y = 0; y < rect.h; ++y)
    {
        auto* p = static_cast<Uint8*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < rect.w; ++x, p += 4)
        {
            const Uint8 white = std::min({p[0], p[1], p[2]});
            p[0] -= white;
            p[1] -= white;
            p[2] -= white;
            p[3] = 255 - white;
        }
    }
    return SDL_UpdateTexture(texture, nullptr, surface->pixels, surface->pitch);
}

void UpdateButtons(HWND hwnd, TitleBar& bar)
{
    UINT border = 0;
    if (!IsZoomed(hwnd))
        DwmGetWindowAttribute(hwnd, DWMWA_VISIBLE_FRAME_BORDER_THICKNESS, &border, sizeof(border));
    bar.topBorder = int(border);
    RECT buttons{};
    if (IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
        SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CAPTION_BUTTON_BOUNDS, &buttons, sizeof(buttons))) &&
        buttons.right > buttons.left)
        bar.buttonsWidth = buttons.right - buttons.left;
}

// Fall back to the system button rectangles if DWM declines a hit test.
int CaptionHit(HWND hwnd, POINT screen)
{
    TITLEBARINFOEX info{sizeof(info)};
    SendMessage(hwnd, WM_GETTITLEBARINFOEX, 0, reinterpret_cast<LPARAM>(&info));
    if (PtInRect(&info.rgrect[2], screen))
        return HTMINBUTTON;
    if (PtInRect(&info.rgrect[3], screen))
        return HTMAXBUTTON;
    if (PtInRect(&info.rgrect[5], screen))
        return HTCLOSE;
    return HTCAPTION;
}

// Windows drops WS_MAXIMIZE before moving the frame on restore. Leave
// only the restored caption's one-pixel top border above the work area
// so the buttons stay at the same screen position during that switch.
constexpr LONG maximizedTopInset = 1;

bool ExtendFrame(HWND hwnd, TitleBar& bar, UINT dpi)
{
    bar.minimumHeight = MulDiv(theme::titleBarHeight, dpi, 96);
    bar.hiddenTop = IsZoomed(hwnd) ? maximizedTopInset : 0;
    bar.hoveredClose = {};
    const MARGINS margins{0, 0, bar.hiddenTop + bar.minimumHeight, 0};
    return SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd, &margins));
}

void AlignMaximizedCaption(HWND hwnd)
{
    const LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    if (!(style & WS_MAXIMIZEBOX) || !(style & WS_MAXIMIZE) || (style & WS_MINIMIZE))
        return;

    MONITORINFO monitor{sizeof(monitor)};
    RECT outer{};
    POINT origin{};
    if (!GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor) ||
        !GetWindowRect(hwnd, &outer) || !ClientToScreen(hwnd, &origin))
        return;
    const LONG border = origin.x - outer.left;
    // Extend just the outer right edge so DWM highlights the last pixel.
    const LONG right = outer.right - border == monitor.rcWork.right ? outer.right + 1 : outer.right;
    const LONG top = std::max(outer.top, monitor.rcWork.top - maximizedTopInset);
    if (right == outer.right && top == outer.top)
        return;

    // With WS_MAXIMIZEBOX set, Windows snaps the frame back during
    // SetWindowPos. Keep WS_MAXIMIZE and restore the box synchronously.
    if (SetWindowLongPtr(hwnd, GWL_STYLE, style & ~WS_MAXIMIZEBOX))
    {
        SetWindowPos(hwnd, nullptr, outer.left, top, right - outer.left, outer.bottom - top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        SetWindowLongPtr(hwnd, GWL_STYLE, style);
    }
}

LRESULT CALLBACK TitleBarProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                              UINT_PTR id, DWORD_PTR data)
{
    auto& bar = *reinterpret_cast<TitleBar*>(data);
    // Let the system's close-button highlight replace the map while hot.
    if (bar.transparentCaption && message == WM_NCMOUSEMOVE && wParam == HTCLOSE)
    {
        if (!bar.hoveredClose.w)
        {
            TITLEBARINFOEX info{sizeof(info)};
            SendMessage(hwnd, WM_GETTITLEBARINFOEX, 0, reinterpret_cast<LPARAM>(&info));
            const auto& close = info.rgrect[5];
            // The hit target includes the outer frame and the one-pixel
            // separator on the left. Only clear the area DWM paints red.
            RECT client{};
            GetClientRect(hwnd, &client);
            MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
            LONG width = std::min(close.right, client.right) - close.left - 1;
            LONG height = close.bottom - close.top;
            if (IsZoomed(hwnd))
            {
                // The maximized hit target reaches the screen edge. The
                // highlight matches Restore and leaves a separator below.
                const auto& restore = info.rgrect[3];
                width = std::min(width, restore.right - restore.left - 1);
                --height;
            }
            if (width > 0 && height > 0)
                bar.hoveredClose = {float(close.left + 1 - client.left), float(bar.hiddenTop),
                                    float(width), float(height)};
        }
    }
    else if (message == WM_NCMOUSELEAVE || message == WM_NCMOUSEMOVE || message == WM_MOUSEMOVE)
        bar.hoveredClose = {};

    LRESULT result = 0;
    if (DwmDefWindowProc(hwnd, message, wParam, lParam, &result))
        return result;

    switch (message)
    {
    case WM_NCCALCSIZE:
        if (wParam)
        {
            // DWM only tracks hover when the client starts at the outer top
            // edge. Keep the client inside the work area on the right.
            auto& client = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
            const LONG top = client.top;
            DefSubclassProc(hwnd, message, wParam, lParam);
            client.top = top;
            if (IsZoomed(hwnd))
            {
                MONITORINFO monitor{sizeof(monitor)};
                if (GetMonitorInfo(MonitorFromRect(&client, MONITOR_DEFAULTTONEAREST), &monitor))
                    client.right = std::min(client.right, monitor.rcWork.right);
            }
            return 0;
        }
        break;
    case WM_NCHITTEST:
    {
        const POINT screen{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        POINT point = screen;
        RECT client{};
        if (!ScreenToClient(hwnd, &point) || !GetClientRect(hwnd, &client) || !PtInRect(&client, point))
            break;
        if ((GetWindowLongPtr(hwnd, GWL_STYLE) & WS_THICKFRAME) && !IsZoomed(hwnd) &&
            point.y < GetSystemMetricsForDpi(SM_CYSIZEFRAME, GetDpiForWindow(hwnd)))
            return HTTOP;
        if (point.y >= bar.height || point.x < bar.menuRight)
            return HTCLIENT;
        if (point.x >= client.right - bar.buttonsWidth)
            return CaptionHit(hwnd, screen);
        return HTCAPTION;
    }
    case WM_ACTIVATE:
    case WM_DWMCOMPOSITIONCHANGED:
        ExtendFrame(hwnd, bar, GetDpiForWindow(hwnd));
        UpdateButtons(hwnd, bar);
        break;
    case WM_DPICHANGED:
        ExtendFrame(hwnd, bar, HIWORD(wParam));
        break;
    case WM_WINDOWPOSCHANGED:
        if (!IsIconic(hwnd) && bool(IsZoomed(hwnd)) != (bar.hiddenTop > 0))
            ExtendFrame(hwnd, bar, GetDpiForWindow(hwnd));
        if (const auto flags = reinterpret_cast<WINDOWPOS*>(lParam)->flags;
            !(flags & SWP_NOSIZE) || (flags & SWP_SHOWWINDOW))
        {
            // SDL can draw immediately in DefSubclassProc's resize handler.
            AlignMaximizedCaption(hwnd);
            UpdateButtons(hwnd, bar);
        }
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, TitleBarProc, id);
        break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}
} // namespace

void TitleBar::Attach(SDL_Window* window, bool mapWindow)
{
    const auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd)
        return;

    // SDL gives even fixed-size windows a minimize box, which also shows a disabled maximize button.
    const bool modal = SDL_GetWindowFlags(window) & SDL_WINDOW_MODAL;
    if (modal)
    {
        const LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
        SetWindowLongPtr(hwnd, GWL_STYLE, style & ~(WS_MINIMIZEBOX | WS_MAXIMIZEBOX));
    }
    if (!SetWindowSubclass(hwnd, TitleBarProc, 1, reinterpret_cast<DWORD_PTR>(this)))
        return;

    const UINT dpi = GetDpiForWindow(hwnd);
    if (!ExtendFrame(hwnd, *this, dpi))
    {
        RemoveWindowSubclass(hwnd, TitleBarProc, 1);
        minimumHeight = 0;
        return;
    }
    const BOOL dark = !mapWindow;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const COLORREF color = mapWindow ? RGB(255, 255, 255) : theme::background & 0x00ffffff;
    const HRESULT result = DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &color, sizeof(color));
    transparentCaption = mapWindow && SUCCEEDED(result);
    // DWM may not expose caption bounds until the hidden SDL window becomes visible.
    buttonsWidth = (modal ? 1 : 3) * GetSystemMetricsForDpi(SM_CXSIZE, dpi);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void TitleBar::RevealButtons(SDL_Renderer* renderer)
{
    if (!buttonsWidth)
        return;

    const float right = ImGui::GetMainViewport()->Size.x;
    const SDL_FRect area{right - buttonsWidth, float(hiddenTop), float(buttonsWidth), float(minimumHeight)};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    if (transparentCaption && (mapChanged || !captionTexture ||
                               captionTexture->w != buttonsWidth || captionTexture->h != minimumHeight))
    {
        if (!UpdateCaptionTexture(renderer, captionTexture, area))
        {
            SDL_DestroyTexture(captionTexture);
            captionTexture = nullptr;
        }
    }
    if (!captionTexture || !SDL_RenderTexture(renderer, captionTexture, nullptr, &area))
        SDL_RenderFillRect(renderer, &area);

    if (hoveredClose.w > 0)
        SDL_RenderFillRect(renderer, &hoveredClose);
}
#else
static SDL_HitTestResult SDLCALL DialogHitTest(SDL_Window* window, const SDL_Point* point, void* data)
{
    const auto& bar = *static_cast<const TitleBar*>(data);
    int width = 0;
    SDL_GetWindowSize(window, &width, nullptr);
    return point->y < bar.height && point->x < width - bar.buttonsWidth ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

void TitleBar::Attach(SDL_Window* window, bool)
{
    // SDL cannot hide individual caption buttons. Keep native decorations if dragging is unavailable.
    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_MODAL) || !SDL_SetWindowHitTest(window, DialogHitTest, this))
        return;
    if (!SDL_SetWindowBordered(window, false))
    {
        SDL_SetWindowHitTest(window, nullptr, nullptr);
        return;
    }
    const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window)));
    buttonsWidth = height = minimumHeight = int(std::round(theme::titleBarHeight * scale));
}

void TitleBar::RevealButtons(SDL_Renderer*) {}
#endif
} // namespace viametric::ui
