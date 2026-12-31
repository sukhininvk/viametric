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
    ImVec2 padding = ImGui::GetStyle().FramePadding;
    padding.y = std::max(padding.y, (minimumHeight - ImGui::GetFontSize()) / 2);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
    height = int(std::ceil(ImGui::GetFrameHeight()));
    if (!ImGui::BeginMainMenuBar())
    {
        ImGui::PopStyleVar();
        return false;
    }

    // The content below already has a panel gap. End the highlights at the
    // bottom of the bar and leave the same visible gap above and to the left.
    const auto& style = ImGui::GetStyle();
    const float gap = std::round(theme::panelGap * style.FontScaleDpi);
    const float top = gap + topBorder;
    const float spacing = std::max(0.0f, height - top - ImGui::GetFontSize());
    // ImGui expands horizontal menu items by half the spacing around the text.
    ImGui::SetCursorPos({gap + std::ceil(style.ItemSpacing.x / 2),
                         top + std::floor(spacing / 2) - padding.y});
    ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, spacing);
    ImGui::PushStyleVar(ImGuiStyleVar_MenuItemRounding, style.FrameRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, style.FrameRounding);
    ImGui::PushStyleColor(ImGuiCol_Header, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::menuHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::menuPressed);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::menuPopup);
    ImGui::PushStyleColor(ImGuiCol_Border, theme::menuBorder);
    return true;
}

void TitleBar::EndMenuBar()
{
    menuRight = int(std::ceil(ImGui::GetCursorScreenPos().x));
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    ImGui::EndMainMenuBar();
    ImGui::PopStyleVar();
}

void TitleBar::DrawCaption(const char* title)
{
    if (!minimumHeight)
        return;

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
}

#ifdef SDL_PLATFORM_WINDOWS
namespace
{
bool UpdateCaptionTexture(SDL_Renderer* renderer, SDL_Texture*& texture, const SDL_FRect& area)
{
    const SDL_Rect rect{int(area.x), 0, int(area.w), int(area.h)};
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

// With the maximized frame inset, DwmDefWindowProc can leave WM_NCHITTEST
// unhandled. Ask Windows for the actual screen rectangles in that case.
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

bool ExtendFrame(HWND hwnd, TitleBar& bar, UINT dpi)
{
    bar.minimumHeight = MulDiv(theme::titleBarHeight, dpi, 96);
    const MARGINS margins{0, 0, bar.minimumHeight, 0};
    return SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd, &margins));
}

LRESULT CALLBACK TitleBarProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                              UINT_PTR id, DWORD_PTR data)
{
    auto& bar = *reinterpret_cast<TitleBar*>(data);
    // Let the system's red close-button highlight replace the map while hot.
    if (bar.transparentCaption && message == WM_NCMOUSEMOVE && wParam == HTCLOSE)
    {
        if (!bar.hoveredCloseSize.x)
        {
            TITLEBARINFOEX info{sizeof(info)};
            SendMessage(hwnd, WM_GETTITLEBARINFOEX, 0, reinterpret_cast<LPARAM>(&info));
            const auto& close = info.rgrect[5];
            // The hit target includes the outer frame and the one-pixel
            // separator on the left. Only clear the area DWM paints red.
            RECT client{};
            GetClientRect(hwnd, &client);
            MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
            const LONG width = std::min(close.right, client.right) - close.left - 1;
            if (width > 0)
                bar.hoveredCloseSize = {float(width), float(close.bottom - close.top)};
        }
    }
    else if (message == WM_NCMOUSELEAVE || message == WM_NCMOUSEMOVE || message == WM_MOUSEMOVE ||
             message == WM_DPICHANGED || message == WM_ACTIVATE)
        bar.hoveredCloseSize = {};

    LRESULT result = 0;
    if (DwmDefWindowProc(hwnd, message, wParam, lParam, &result))
        return result;

    switch (message)
    {
    case WM_NCCALCSIZE:
        if (wParam)
        {
            // Keep the native resize borders, including the off-screen inset when maximized.
            auto& client = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
            const RECT outer = client;
            DefSubclassProc(hwnd, message, wParam, lParam);
            client.top = outer.top + (IsZoomed(hwnd) ? client.left - outer.left : 0);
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
        result = DefSubclassProc(hwnd, message, wParam, lParam);
        if (const auto flags = reinterpret_cast<WINDOWPOS*>(lParam)->flags;
            !(flags & SWP_NOSIZE) || (flags & SWP_SHOWWINDOW))
            UpdateButtons(hwnd, bar);
        return result;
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
    if (!hwnd || !SetWindowSubclass(hwnd, TitleBarProc, 1, reinterpret_cast<DWORD_PTR>(this)))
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
    buttonsWidth = 3 * GetSystemMetricsForDpi(SM_CXSIZE, dpi);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void TitleBar::RevealButtons(SDL_Renderer* renderer)
{
    if (!buttonsWidth)
        return;

    const float right = ImGui::GetMainViewport()->Size.x;
    const SDL_FRect area{right - buttonsWidth, 0, float(buttonsWidth), float(minimumHeight)};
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

    if (hoveredCloseSize.x > 0)
    {
        const SDL_FRect close{right - hoveredCloseSize.x, 0, hoveredCloseSize.x, hoveredCloseSize.y};
        SDL_RenderFillRect(renderer, &close);
    }
}
#else
void TitleBar::Attach(SDL_Window*, bool) {}
void TitleBar::RevealButtons(SDL_Renderer*) {}
#endif
} // namespace viametric::ui
