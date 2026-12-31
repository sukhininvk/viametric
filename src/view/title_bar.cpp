#include "view/title_bar.h"
#include "view/theme.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

#ifdef SDL_PLATFORM_WINDOWS
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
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
    if (ImGui::BeginMainMenuBar())
        return true;
    ImGui::PopStyleVar();
    return false;
}

void TitleBar::EndMenuBar()
{
    menuRight = int(std::ceil(ImGui::GetCursorScreenPos().x));
    DrawButtons(ImGui::GetWindowDrawList(), false);
    ImGui::EndMainMenuBar();
    ImGui::PopStyleVar();
}

void TitleBar::DrawCaption(const char* title, bool lightBackground)
{
    if (!buttonWidth)
        return;

    height = minimumHeight;
    menuRight = 0;
    auto* draw = ImGui::GetForegroundDrawList();
    const float inset = ImGui::GetStyle().WindowPadding.x;
    const float y = std::floor((height - ImGui::GetFontSize()) / 2);
    draw->PushClipRect({0, 0}, {ImGui::GetMainViewport()->Size.x - ButtonsWidth() - inset, float(height)}, true);
    draw->AddText({inset, y}, lightBackground ? theme::lightCaptionText : theme::text, title);
    draw->PopClipRect();
    DrawButtons(draw, lightBackground);
}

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
        return bar.resizable ? HTMAXBUTTON : HTCLIENT;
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
        if (bar.resizable && !IsZoomed(hwnd) && point.y < GetSystemMetricsForDpi(SM_CYSIZEFRAME, GetDpiForWindow(hwnd)))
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

    resizable = (SDL_GetWindowFlags(window) & SDL_WINDOW_RESIZABLE) != 0;
    UpdateMetrics(*this, GetDpiForWindow(hwnd));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void TitleBar::DrawButtons(ImDrawList* draw, bool lightBackground)
{
    if (!buttonWidth)
        return;

    const float right = ImGui::GetMainViewport()->Size.x;
    const float h = float(height);

    const float scale = float(buttonWidth) / theme::captionButtonWidth;
    const float r = std::round(5 * scale);
    const float y = std::floor(h / 2);
    const float stroke = lightBackground ? 1.35f * scale : std::round(scale);
    const int buttons[] = {HTCLOSE, HTMAXBUTTON, HTMINBUTTON};
    for (int i = 0; i < 3; ++i)
    {
        const float left = right - (i + 1) * buttonWidth;
        const float x = std::floor(left + buttonWidth / 2.0f);
        const int button = buttons[i];
        ImU32 color = lightBackground ? theme::lightCaptionText : theme::text;
        if (button == HTMAXBUTTON && !resizable)
            color = theme::muted;
        if (hovered == button)
        {
            ImU32 fill = theme::captionHover;
            if (button == HTCLOSE)
            {
                fill = pressed == button ? theme::closePressed : theme::closeHover;
                color = theme::text;
            }
            else if (lightBackground)
                fill = pressed == button ? theme::lightCaptionPressed : theme::lightCaptionHover;
            const float inset = lightBackground ? std::round(3 * scale) : 0;
            draw->AddRectFilled({left + inset, inset}, {left + buttonWidth - inset, h - inset},
                                fill, lightBackground ? theme::rounding * scale : 0);
        }
        if (button == HTCLOSE)
        {
            draw->AddLine({x - r, y - r}, {x + r, y + r}, color, stroke);
            draw->AddLine({x - r, y + r}, {x + r, y - r}, color, stroke);
        }
        else if (button == HTMINBUTTON)
            draw->AddLine({x - r, y}, {x + r, y}, color, stroke);
        else if (maximized)
        {
            const float d = std::round(2 * scale);
            draw->PathLineTo({x - r + d, y - r + d});
            draw->PathLineTo({x - r + d, y - r});
            draw->PathLineTo({x + r, y - r});
            draw->PathLineTo({x + r, y + r - d});
            draw->PathLineTo({x + r - d, y + r - d});
            draw->PathStroke(color, stroke);
            draw->AddRect({x - r, y - r + d}, {x + r - d, y + r}, color, 0, stroke);
        }
        else
            draw->AddRect({x - r, y - r}, {x + r, y + r}, color, 0, stroke);
    }
}
#else
void TitleBar::Attach(SDL_Window*) {}
void TitleBar::DrawButtons(ImDrawList*, bool) {}
#endif
} // namespace viametric::ui
