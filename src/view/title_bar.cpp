#include "view/title_bar.h"
#include "view/theme.h"

#include <SDL3/SDL.h>
#include <cmath>

#ifdef SDL_PLATFORM_WINDOWS
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#endif

namespace viametric::ui
{
#ifdef SDL_PLATFORM_WINDOWS
namespace
{
void UpdateMetrics(TitleBar& bar, UINT dpi)
{
    bar.minimumHeight = MulDiv(theme::titleBarHeight, dpi, 96);
    bar.buttonWidth = MulDiv(theme::captionButtonWidth, dpi, 96);
}

int ButtonAt(const TitleBar& bar, int fromRight, int y)
{
    if (y < 0 || y >= bar.height || fromRight <= 0)
        return 0;
    if (fromRight <= bar.buttonWidth)
        return HTCLOSE;
    if (fromRight <= 2 * bar.buttonWidth)
        return HTMAXBUTTON;
    if (fromRight <= bar.ButtonsWidth())
        return HTMINBUTTON;
    return 0;
}

LRESULT CALLBACK TitleBarProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                              UINT_PTR id, DWORD_PTR data)
{
    auto& bar = *reinterpret_cast<TitleBar*>(data);
    switch (message)
    {
    case WM_NCCALCSIZE:
        if (wParam)
        {
            // Preserve Windows' side and bottom borders, and the off-screen
            // frame inset above a maximized window.
            auto& client = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
            const RECT outer = client;
            DefSubclassProc(hwnd, message, wParam, lParam);
            client.top = outer.top + (IsZoomed(hwnd) ? client.left - outer.left : 0);
            return 0;
        }
        break;
    case WM_NCHITTEST:
    {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        RECT client;
        if (!ScreenToClient(hwnd, &point) || !GetClientRect(hwnd, &client) || !PtInRect(&client, point))
            break;
        if (!IsZoomed(hwnd) && point.y < GetSystemMetricsForDpi(SM_CYSIZEFRAME, GetDpiForWindow(hwnd)))
            return HTTOP;
        if (point.y >= bar.height)
            return HTCLIENT;
        if (const int button = ButtonAt(bar, client.right - point.x, point.y))
            return button;
        if (point.x >= bar.menuRight)
            return HTCAPTION;
        return HTCLIENT;
    }
    // Keep native non-client hit codes for Snap Layouts. The default window
    // procedure tracks clicks against the old caption, outside our client area.
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wParam == HTMINBUTTON || wParam == HTMAXBUTTON || wParam == HTCLOSE)
        {
            SetCapture(hwnd);
            bar.pressed = static_cast<int>(wParam);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
        if (bar.pressed)
        {
            RECT client{};
            GetClientRect(hwnd, &client);
            const int button = ButtonAt(bar, client.right - GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            bar.hovered = button == bar.pressed ? button : 0;
            if (message == WM_LBUTTONUP)
            {
                const bool activate = button == bar.pressed;
                ReleaseCapture();
                if (activate)
                {
                    const auto command = button == HTCLOSE ? SC_CLOSE : button == HTMINBUTTON ? SC_MINIMIZE :
                                         IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE;
                    PostMessage(hwnd, WM_SYSCOMMAND, command, 0);
                }
            }
            return 0;
        }
        bar.hovered = 0;
        break;
    case WM_CAPTURECHANGED:
        bar.pressed = 0;
        break;
    case WM_NCMOUSEMOVE:
    {
        bar.hovered = static_cast<int>(wParam);
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd, 0};
        TrackMouseEvent(&track);
        break;
    }
    case WM_NCMOUSELEAVE:
    case WM_KILLFOCUS:
        bar.hovered = 0;
        break;
    case WM_SIZE:
        bar.hovered = 0;
        bar.maximized = wParam == SIZE_MAXIMIZED;
        break;
    case WM_DPICHANGED:
        UpdateMetrics(bar, HIWORD(wParam));
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, TitleBarProc, id);
        break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}
} // namespace

void TitleBar::Attach(SDL_Window* window)
{
    const auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd || !SetWindowSubclass(hwnd, TitleBarProc, 1, reinterpret_cast<DWORD_PTR>(this)))
        return;

    UpdateMetrics(*this, GetDpiForWindow(hwnd));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void TitleBar::Draw()
{
    if (!buttonWidth)
        return;

    auto* draw = ImGui::GetWindowDrawList();
    menuRight = int(std::ceil(ImGui::GetCursorScreenPos().x));
    const float right = ImGui::GetWindowWidth();
    const float h = ImGui::GetFrameHeight();
    height = int(std::ceil(h));

    const float scale = float(buttonWidth) / theme::captionButtonWidth;
    const float r = std::round(5 * scale);
    const float y = std::floor(h / 2);
    const float stroke = std::round(scale);
    const int buttons[] = {HTCLOSE, HTMAXBUTTON, HTMINBUTTON};
    for (int i = 0; i < 3; ++i)
    {
        const float left = right - (i + 1) * buttonWidth;
        const float x = std::floor(left + buttonWidth / 2.0f);
        if (hovered == buttons[i])
            draw->AddRectFilled({left, 0}, {left + buttonWidth, h},
                                hovered == HTCLOSE ? theme::closeHover : theme::captionHover);
        if (buttons[i] == HTCLOSE)
        {
            draw->AddLine({x - r, y - r}, {x + r, y + r}, theme::text, stroke);
            draw->AddLine({x - r, y + r}, {x + r, y - r}, theme::text, stroke);
        }
        else if (buttons[i] == HTMINBUTTON)
            draw->AddLine({x - r, y}, {x + r, y}, theme::text, stroke);
        else if (maximized)
        {
            const float d = std::round(2 * scale);
            draw->AddRect({x - r + d, y - r}, {x + r, y + r - d}, theme::text, 0, stroke);
            draw->AddRectFilled({x - r, y - r + d}, {x + r - d, y + r}, theme::menuBar);
            draw->AddRect({x - r, y - r + d}, {x + r - d, y + r}, theme::text, 0, stroke);
        }
        else
            draw->AddRect({x - r, y - r}, {x + r, y + r}, theme::text, 0, stroke);
    }
}
#else
void TitleBar::Attach(SDL_Window*) {}
void TitleBar::Draw() {}
#endif
} // namespace viametric::ui
