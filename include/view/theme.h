#pragma once

#include <imgui.h>

namespace viametric::theme
{
// Shared palette (red, green, blue, alpha).
inline constexpr ImU32 background = IM_COL32(29, 29, 29, 255);
inline constexpr ImU32 panel = IM_COL32(42, 46, 51, 255);
inline constexpr ImU32 panelBorder = IM_COL32(67, 72, 78, 255);
inline constexpr ImU32 toolbar = IM_COL32(52, 57, 63, 255);
inline constexpr ImU32 popup = IM_COL32(23, 31, 41, 255);
inline constexpr ImU32 menuPopup = IM_COL32(44, 44, 44, 255);
inline constexpr ImU32 menuHover = IM_COL32(255, 255, 255, 15);
inline constexpr ImU32 menuPressed = IM_COL32(255, 255, 255, 11);
inline constexpr ImU32 menuField = IM_COL32(255, 255, 255, 12);
inline constexpr ImU32 menuBorder = IM_COL32(255, 255, 255, 20);
inline constexpr ImU32 menuShortcut = IM_COL32(255, 255, 255, 185);
inline constexpr ImU32 menuShadow = IM_COL32(0, 0, 0, 16);
inline constexpr ImU32 field = IM_COL32(41, 56, 74, 255);
inline constexpr ImU32 text = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 muted = IM_COL32(163, 172, 182, 255);
inline constexpr ImU32 disabled = IM_COL32(97, 106, 115, 255);
inline constexpr ImU32 accent = IM_COL32(73, 170, 244, 255);
inline constexpr ImU32 primaryButton = IM_COL32(29, 101, 166, 255);
inline constexpr ImU32 hover = IM_COL32(64, 81, 99, 255);
inline constexpr ImU32 pressed = IM_COL32(44, 79, 109, 255);
inline constexpr ImU32 selection = IM_COL32(40, 72, 99, 255);
inline constexpr ImU32 track = IM_COL32(90, 97, 105, 255);
inline constexpr ImU32 warning = IM_COL32(255, 190, 115, 255);
inline constexpr ImU32 error = IM_COL32(255, 170, 134, 255);

// Video and telemetry.
inline constexpr ImU32 videoBackground = IM_COL32(6, 8, 10, 255);
inline constexpr ImU32 videoPlaceholder = IM_COL32(92, 103, 115, 255);
inline constexpr ImU32 chartGrid = IM_COL32(78, 85, 93, 255);
inline constexpr ImU32 axis[] = {
    IM_COL32(89, 221, 229, 255), // X
    IM_COL32(140, 162, 255, 255), // Y
    IM_COL32(255, 145, 120, 255)  // Z
};

// Map and route.
inline constexpr ImU32 mapOverlay = IM_COL32(24, 32, 42, 235);
inline constexpr ImU32 mapButton = IM_COL32(24, 32, 42, 180);
inline constexpr ImU32 mapButtonHover = IM_COL32(24, 32, 42, 215);
inline constexpr ImU32 mapCredit = IM_COL32(21, 35, 49, 255);
inline constexpr ImU32 mapCreditOutline = IM_COL32(255, 255, 255, 215);
inline constexpr ImU32 route = IM_COL32(10, 110, 220, 255);
inline constexpr ImU32 routeOutline = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 vehicleShadow = IM_COL32(10, 33, 61, 130);
inline constexpr ImU32 vehicleShade = IM_COL32(0, 40, 128, 90);

// Dimensions in pixels at 100% display scale.
inline constexpr float fontSize = 15;
inline constexpr int titleBarHeight = 32;
inline constexpr ImVec2 framePadding{7, 5};
inline constexpr ImVec2 itemSpacing{8, 4};
inline constexpr float panelGap = 4;
inline constexpr float panelRounding = 6;
inline constexpr ImVec2 dialogPadding{16, 12};
inline constexpr float rounding = 4;
inline constexpr float menuFontSize = 13;
inline constexpr float tabRounding = 0;
inline constexpr float tabIndicator = 2;
inline constexpr float scrollbarSize = 14;
inline constexpr float trackThickness = 3;
inline constexpr float separatorThickness = 1;
inline constexpr float windowBorder = 0;

inline constexpr float speedScale = 2.5f;
inline constexpr float sliderOpacity = 0.8f;
} // namespace viametric::theme

namespace viametric::ui
{
// Round each dimension once so a button and its popup share the same pixel grid.
struct MenuLayout
{
    MenuLayout();
    float rowHeight;
    float inset;
    float barItemPadding;
    float rounding;
    float textPadding;
    float labelOffset;
    float width;
};

void ApplyTheme(float displayScale);
void PushMenuStyle();
void PopMenuStyle();
void BeginMenuRows(float clipTop = 0);
void EndMenuRows();
void SetItemTooltip(const char* text);
void PushFittedFont(float columns, float rows);
bool BeginWindow(const char* id, ImVec2 pos, ImVec2 size, ImVec2 padding = {}, ImGuiWindowFlags flags = 0);
} // namespace viametric::ui
