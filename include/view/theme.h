#pragma once

#include <imgui.h>
#include <string>

namespace viametric::theme
{
// Shared palette (red, green, blue, alpha).
inline constexpr ImU32 background = IM_COL32(24, 24, 24, 255);
inline constexpr ImU32 panel = IM_COL32(40, 40, 40, 255);
inline constexpr ImU32 panelBorder = IM_COL32(65, 65, 65, 255);
inline constexpr ImU32 toolbar = IM_COL32(48, 48, 48, 255);
inline constexpr ImU32 field = IM_COL32(29, 29, 29, 255);
inline constexpr ImU32 text = IM_COL32(245, 245, 245, 255);
inline constexpr ImU32 muted = IM_COL32(189, 189, 189, 255);
inline constexpr ImU32 disabled = IM_COL32(112, 112, 112, 255);
inline constexpr ImU32 accent = IM_COL32(99, 135, 210, 255);
inline constexpr ImU32 accentText = IM_COL32(154, 188, 244, 255);
inline constexpr ImU32 primaryButton = IM_COL32(71, 114, 179, 255);
inline constexpr ImU32 primaryText = IM_COL32_WHITE;
inline constexpr ImU32 hover = IM_COL32(74, 74, 74, 255);
inline constexpr ImU32 pressed = IM_COL32(52, 52, 52, 255);
inline constexpr ImU32 selection = IM_COL32(61, 61, 61, 255);
inline constexpr ImU32 selectedRecording = IM_COL32(253, 175, 44, 255);
inline constexpr ImU32 track = IM_COL32(84, 84, 84, 255);
inline constexpr ImU32 warning = IM_COL32(255, 185, 98, 255);
inline constexpr ImU32 error = IM_COL32(255, 128, 128, 255);

// Menus and tooltips.
inline constexpr ImU32 menuPopup = toolbar;
inline constexpr ImU32 menuHover = IM_COL32(255, 255, 255, 26);
inline constexpr ImU32 menuPressed = IM_COL32(255, 255, 255, 16);
inline constexpr ImU32 menuField = panel;
inline constexpr ImU32 menuShortcut = muted;
inline constexpr ImU32 menuShadow = IM_COL32(0, 0, 0, 16);

// Video and telemetry.
inline constexpr ImU32 videoBackground = IM_COL32_BLACK;
inline constexpr ImU32 chartGrid = IM_COL32(74, 74, 74, 255);
// Lighter tints of Blender's axis colors keep the small chart labels legible.
inline constexpr ImU32 axis[] = {
    IM_COL32(248, 104, 125, 255), // X
    IM_COL32(148, 187, 85, 255),  // Y
    IM_COL32(99, 163, 234, 255)   // Z
};

// Map and route.
inline constexpr ImU32 mapOverlay = IM_COL32(24, 24, 24, 235);
inline constexpr ImU32 mapButton = IM_COL32(24, 24, 24, 180);
inline constexpr ImU32 mapButtonHover = IM_COL32(24, 24, 24, 215);
inline constexpr ImU32 mapCredit = background;
inline constexpr ImU32 mapCreditOutline = IM_COL32(255, 255, 255, 215);
inline constexpr ImU32 route = IM_COL32(10, 110, 220, 255);
inline constexpr ImU32 routeOutline = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 vehicleShadow = IM_COL32(10, 33, 61, 130);
inline constexpr ImU32 vehicleShade = IM_COL32(0, 40, 128, 90);

// Dimensions in pixels at 100% display scale.
namespace font
{
inline constexpr float h1 = 28;
inline constexpr float h2 = 19;
inline constexpr float h3 = h2;
inline constexpr float body = 15;
inline constexpr float secondary = 13;
inline constexpr float caption = 12;
} // namespace font

inline constexpr float fontSize = font::secondary;
inline constexpr int titleBarHeight = 32;
inline constexpr ImVec2 framePadding{7, 5};
inline constexpr ImVec2 itemSpacing{8, 4};
inline constexpr float panelGap = 4;
inline constexpr float panelRounding = 6;
inline constexpr ImVec2 dialogPadding{16, 12};
inline constexpr float rounding = 4;
inline constexpr float tabRounding = 0;
inline constexpr float scrollbarSize = 14;
inline constexpr float trackThickness = 3;
inline constexpr float separatorThickness = 1;
inline constexpr float windowBorder = 0;

inline constexpr float sliderOpacity = 0.8f;
} // namespace viametric::theme

namespace viametric::ui
{
// Round each dimension once so a button and its popup share the same pixel grid.
struct MenuLayout
{
    MenuLayout();
    float ItemWidth(const char* label, const char* shortcut = nullptr) const;
    float DriveFieldWidth(const char* preview, float fileMenuWidth, float available) const;
    float rowHeight;
    float inset;
    float barItemPadding;
    float rounding;
    float textPadding;
    float labelOffset;
    float maxDriveFieldWidth;
};

bool LoadInterfaceFont(ImFontAtlas& fonts);
void ApplyTheme(float displayScale);
void PushMenuStyle();
void PopMenuStyle();
void BeginMenuRows(float clipTop = 0);
void EndMenuRows();
// Returns an empty string when the original label fits.
std::string ShortenLabel(const char* label, float width);
void SetItemTooltip(const char* text);
enum class SplitAxis { X, Y };
// Returns the starting coordinate of the right or bottom panel.
float PanelSplitter(const char* id, SplitAxis axis, ImVec2 start, ImVec2 end, float gap,
                    float defaultAfter, float minBefore, float minAfter);
bool BeginWindow(const char* id, ImVec2 pos, ImVec2 size, ImVec2 padding = {}, ImGuiWindowFlags flags = 0);
} // namespace viametric::ui
