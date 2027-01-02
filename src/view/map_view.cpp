#include "view/map_view.h"
#include "view/theme.h"
#include "localization.h"
#include "model/telemetry.h"

#include <SDL3/SDL_misc.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace viametric
{
namespace
{
constexpr int streetZoom = 16;

struct Point
{
    double x;
    double y;
};

// Web Mercator, in fractions of the world at any zoom level.
Point Project(GpsPosition position)
{
    constexpr double pi = std::numbers::pi;
    const double lat = std::clamp(position.latitude, -85.05112878, 85.05112878) * pi / 180;
    return {position.longitude / 360 + 0.5, std::clamp(0.5 - std::asinh(std::tan(lat)) / (2 * pi), 0.0, 1.0)};
}

// Ask for the destination tiles only, even when several wheel steps arrive
// before the animation has settled. Intermediate levels come from memory.
bool RequestTiles(MapTiles& tiles, int zoom, Point center, ImVec2 size, double world)
{
    const int count = 1 << zoom;
    const double halfWidth = size.x * count / (2 * world);
    const double halfHeight = size.y * count / (2 * world);
    const int left = int(std::floor(center.x * count - halfWidth));
    const int top = std::max(0, int(std::floor(center.y * count - halfHeight)));
    bool ready = true;
    for (int y = top; y < count && y < center.y * count + halfHeight; ++y)
        for (int x = left; x < center.x * count + halfWidth; ++x)
            ready &= tiles.Request({zoom, (x % count + count) % count, y});
    return ready;
}

bool DrawTiles(const MapTiles& tiles, ImVec2 start, ImVec2 end, ImVec2 mid, Point center,
               double world, double zoom, bool needsFallback)
{
    struct Image
    {
        SDL_Texture* texture;
        int level;
        ImVec2 from, to;
    };
    std::vector<Image> visible;
    tiles.VisitCached([&](MapTiles::Id id, SDL_Texture* texture) {
        if (!needsFallback && id.zoom != zoom)
            return;
        // Keep subpixel motion while projecting shared edges identically.
        const int count = 1 << id.zoom;
        auto screenX = [&](int x) { return float(mid.x + (double(x) / count - center.x) * world); };
        auto screenY = [&](int y) { return float(mid.y + (double(y) / count - center.y) * world); };
        const float top = screenY(id.y);
        const float bottom = screenY(id.y + 1);
        if (top >= end.y || bottom <= start.y)
            return;
        const int wrap = int(std::floor(center.x + (start.x - mid.x) / world));
        for (int x = id.x + wrap * count; screenX(x) < end.x; x += count)
        {
            const float right = screenX(x + 1);
            if (right > start.x)
                visible.push_back({texture, id.zoom, {screenX(x), top}, {right, bottom}});
        }
    });

    // Draw the best available resolution last. Both enlarged parent tiles
    // and reduced child tiles stay underneath any gaps in the new level.
    std::sort(visible.begin(), visible.end(), [zoom](const Image& a, const Image& b) {
        const double da = std::abs(zoom - a.level);
        const double db = std::abs(zoom - b.level);
        return da == db ? a.level < b.level : da > db;
    });
    auto* draw = ImGui::GetWindowDrawList();
    for (const auto& image : visible)
    {
        // Clip here as a world overview tile can span millions of pixels.
        const ImVec2 a{std::max(start.x, image.from.x), std::max(start.y, image.from.y)};
        const ImVec2 b{std::min(end.x, image.to.x), std::min(end.y, image.to.y)};
        if (a.x >= b.x || a.y >= b.y)
            continue;
        auto uv = [&](ImVec2 p) {
            return ImVec2((p.x - image.from.x) / (image.to.x - image.from.x),
                          (p.y - image.from.y) / (image.to.y - image.from.y));
        };
        draw->AddImage(reinterpret_cast<ImTextureID>(image.texture), a, b, uv(a), uv(b));
    }
    return !visible.empty();
}

void DrawVehicle(ImVec2 center, std::optional<double> course)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    if (!course)
    {
        // A position alone cannot tell us which way the vehicle is facing.
        draw->AddCircleFilled(center, em * 0.56f, theme::routeOutline);
        draw->AddCircleFilled(center, em * 0.40f, theme::route);
        return;
    }

    const double radians = *course * std::numbers::pi / 180;
    const float size = em * 0.85f;
    const float s = float(std::sin(radians)) * size;
    const float c = float(std::cos(radians)) * size;
    auto point = [&](float right, float forward) {
        return ImVec2(center.x + right * c + forward * s, center.y + right * s - forward * c);
    };
    const ImVec2 arrow[] = {point(0, 1.10f), point(0.78f, -0.82f),
                            point(0, -0.47f), point(-0.78f, -0.82f)};
    draw->AddPolyline(arrow, 4, theme::vehicleShadow, size * 0.31f, ImDrawFlags_Closed);
    draw->AddConcavePolyFilled(arrow, 4, theme::route);
    draw->AddTriangleFilled(arrow[0], arrow[1], arrow[2], theme::vehicleShade);
    draw->AddPolyline(arrow, 4, theme::routeOutline, size * 0.16f, ImDrawFlags_Closed);
}

void DrawRoute(const Telemetry& data, const std::optional<MapFix>& current,
               Point center, ImVec2 mid, double world)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    auto screen = [&](GpsPosition position) {
        const Point p = Project(position);
        return ImVec2(mid.x + float(std::remainder(p.x - center.x, 1.0) * world),
                      mid.y + float((p.y - center.y) * world));
    };
    std::vector<ImVec2> line;
    constexpr size_t maxPoints = 1200; // Keep ImGui strokes within the 16-bit index range.
    line.reserve(std::min(data.blocks.size(), maxPoints));
    auto stroke = [&] {
        if (line.size() > 1)
        {
            draw->AddPolyline(line.data(), int(line.size()), theme::routeOutline, em * 0.36f);
            draw->AddPolyline(line.data(), int(line.size()), theme::route, em * 0.22f);
        }
        line.clear();
    };
    for (const auto& block : data.blocks)
    {
        if (!block.position)
        {
            stroke();
            continue;
        }
        const auto p = screen(*block.position);
        // Avoid drawing across the world seam or over stationary fixes.
        if (!line.empty() && std::abs(line.back().x - p.x) >= world / 2)
            stroke();
        if (line.empty() || line.back().x != p.x || line.back().y != p.y)
            line.push_back(p);
        if (line.size() == maxPoints)
        {
            stroke();
            line.push_back(p);
        }
    }
    stroke();
    if (current)
        DrawVehicle(screen(current->position), current->courseDegrees);
}

void Label(ImVec2 pos, const char* text)
{
    const float pad = ImGui::GetFontSize() * 0.25f;
    const auto size = ImGui::CalcTextSize(text);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, {pos.x + size.x + pad * 2, pos.y + size.y + pad * 2},
                        theme::mapOverlay, ImGui::GetStyle().FrameRounding);
    draw->AddText({pos.x + pad, pos.y + pad}, theme::text, text);
}

void DrawAttribution(ImVec2 end, float pad)
{
    constexpr const char* credit = "\xc2\xa9 OpenStreetMap contributors";
    const auto text = ImGui::CalcTextSize(credit);
    const ImVec2 size{text.x + 2 * pad, text.y + 2 * pad};
    const ImVec2 pos{end.x - size.x, end.y - size.y};
    ImGui::SetCursorScreenPos(pos);
    if (ImGui::InvisibleButton("##osm", size))
        SDL_OpenURL("https://www.openstreetmap.org/copyright");
    if (ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin{std::round(pos.x + pad), std::round(pos.y + pad)};
    const float stroke = std::max(1.0f, std::round(ImGui::GetFontSize() / theme::fontSize));
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            if (x || y)
                draw->AddText({origin.x + x * stroke, origin.y + y * stroke}, theme::mapCreditOutline, credit);

    // A second pass strengthens antialiased strokes without widening the label.
    draw->AddText(origin, theme::mapCredit, credit);
    draw->AddText(origin, theme::mapCredit, credit);
}
} // namespace

bool MapView::Draw(ImVec2 start, ImVec2 end, const Localization& strings,
                   const std::shared_ptr<const Telemetry>& data, double seconds, float topInset)
{
    const ImVec2 size{end.x - start.x, end.y - start.y};
    if (size.x <= 0 || size.y <= topInset)
        return false;
    const ImVec2 mid{start.x + size.x / 2, start.y + size.y / 2};
    const float em = ImGui::GetFontSize();
    const double tile = std::round(256 * ImGui::GetStyle().FontScaleDpi);
    const auto current = data ? data->InterpolatedFixAt(seconds) : std::nullopt;
    const bool newClip = data != clip_.lock();
    clip_ = data;
    if (data && newClip)
    {
        const auto first = std::find_if(data->blocks.begin(), data->blocks.end(),
                                        [](const auto& block) { return block.position.has_value(); });
        if (first != data->blocks.end())
        {
            const auto point = Project(*first->position);
            centerX_ = point.x;
            centerY_ = point.y;
            if (targetZoom_ < 10)
            {
                zoom_ = targetZoom_ = streetZoom;
                zoomVelocity_ = 0;
            }
            anchorX_ = anchorY_ = 0;
            follow_ = true;
        }
    }

    auto* draw = ImGui::GetWindowDrawList();
    ImGui::PushClipRect(start, end, true);
    // Submit controls first so clicks on them never drag the map underneath.
    draw->ChannelsSplit(2);
    draw->ChannelsSetCurrent(1);
    const float side = 1.9f * em;
    const float pad = 0.45f * em;
    const float left = end.x - side - pad;
    const float controlsY = start.y + topInset + pad;
    ImGui::PushStyleColor(ImGuiCol_Button, theme::mapButton);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::mapButtonHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::mapOverlay);
    auto zoomButton = [&](float y, bool zoomIn) {
        ImGui::SetCursorScreenPos({left, y});
        const bool clicked = ImGui::Button(zoomIn ? "##zoomIn" : "##zoomOut", {side, side});
        const ImVec2 p{std::floor(left + side / 2), std::floor(y + side / 2)};
        const float r = std::round(em * 0.35f);
        const float stroke = std::max(1.5f, em * 0.1f);
        draw->AddLine({p.x - r, p.y}, {p.x + r, p.y}, theme::text, stroke);
        if (zoomIn)
            draw->AddLine({p.x, p.y - r}, {p.x, p.y + r}, theme::text, stroke);
        return clicked;
    };
    int delta = zoomButton(controlsY, true) ? 1 : 0;
    if (zoomButton(controlsY + side + 2, false))
        delta = -1;
    if (current)
    {
        const float top = controlsY + pad + 2 * side + 2;
        ImGui::SetCursorScreenPos({left, top});
        if (ImGui::Button("##follow", {side, side}))
        {
            follow_ = true;
            targetZoom_ = streetZoom;
            anchorX_ = anchorY_ = 0;
        }
        ui::SetItemTooltip(strings.Get("map.follow"));
        const ImVec2 p{left + side / 2, top + side / 2};
        const ImU32 color = follow_ ? theme::accentText : theme::text;
        draw->AddCircle(p, 0.44f * em, color, 0, 1.5f);
        draw->AddCircleFilled(p, 0.18f * em, color);
    }
    ImGui::PopStyleColor(3);
    DrawAttribution(end, pad);

    ImGui::SetCursorScreenPos({start.x, start.y + topInset});
    ImGui::InvisibleButton("##map", {size.x, size.y - topInset});
    const auto& io = ImGui::GetIO();
    const bool wheel = ImGui::IsItemHovered() && io.MouseWheel != 0;
    if (wheel)
        delta = io.MouseWheel > 0 ? 1 : -1;
    // Longitude wraps, but the entire viewport must fit between the north and south edges.
    const double minWorld = size.y;
    const auto worldAt = [&](double zoom) { return std::max(minWorld, tile * std::exp2(zoom)); };
    const auto clampY = [&](double y, double world) {
        const double halfHeight = size.y / (2 * world);
        return std::clamp(y, halfHeight, 1.0 - halfHeight);
    };
    const int minZoom = std::clamp(int(std::floor(std::log2(minWorld / tile))), 1, 19);
    const int nextZoom = std::clamp(targetZoom_ + delta, minZoom, 19);
    if (nextZoom != targetZoom_)
    {
        targetZoom_ = nextZoom;
        anchorX_ = wheel ? io.MousePos.x - mid.x : 0;
        anchorY_ = wheel ? io.MousePos.y - mid.y : 0;
    }
    const double previousWorld = worldAt(zoom_);
    // Critically damped motion in zoom levels keeps the scale continuous
    // across wheel events, independent of frame rate.
    constexpr double rate = 30;
    const double decay = std::exp(-rate * io.DeltaTime);
    const double offset = zoom_ - targetZoom_;
    const double step = (zoomVelocity_ + rate * offset) * io.DeltaTime;
    zoom_ = targetZoom_ + (offset + step) * decay;
    zoomVelocity_ = (zoomVelocity_ - rate * step) * decay;
    if (std::abs(targetZoom_ - zoom_) < 0.001 && std::abs(zoomVelocity_) < 0.03)
    {
        zoom_ = targetZoom_;
        zoomVelocity_ = 0;
    }
    const double world = worldAt(zoom_);
    const auto drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0);
    if ((ImGui::IsItemActive() || ImGui::IsItemDeactivated()) && (drag.x != 0 || drag.y != 0))
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        follow_ = false;
        centerX_ -= drag.x / world;
        centerY_ -= drag.y / world;
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
    }
    if (follow_ && current)
    {
        const auto point = Project(current->position);
        centerX_ = point.x;
        centerY_ = point.y;
        anchorX_ = anchorY_ = 0;
    }
    else
    {
        const double shift = 1 / previousWorld - 1 / world;
        centerX_ += anchorX_ * shift;
        centerY_ += anchorY_ * shift;
    }
    centerX_ -= std::floor(centerX_);
    centerY_ = clampY(centerY_, world);

    draw->ChannelsSetCurrent(0);
    draw->AddRectFilled(start, end, theme::background);
    tiles_.BeginFrame((size_t(std::ceil(size.x / tile)) + 1) * (size_t(std::ceil(size.y / tile)) + 1));
    // The cursor's map coordinate stays fixed for the whole transition.
    const double targetWorld = worldAt(targetZoom_);
    const double remaining = 1 / world - 1 / targetWorld;
    const Point destination{centerX_ + anchorX_ * remaining,
                            clampY(centerY_ + anchorY_ * remaining, targetWorld)};
    const bool ready = RequestTiles(tiles_, targetZoom_, destination, size, targetWorld);
    const bool loaded = DrawTiles(tiles_, start, end, mid, {centerX_, centerY_}, world, zoom_,
                                  !ready || zoom_ != targetZoom_);
    if (data)
        DrawRoute(*data, current, {centerX_, centerY_}, mid, world);

    const char* status = tiles_.Failed() ? "map.unavailable" : !loaded ? "map.loading" : nullptr;
    if (status)
        Label({start.x + pad, controlsY}, strings.Get(status));
    draw->ChannelsMerge();
    ImGui::PopClipRect();

    // Pending tiles can change even with a stationary camera. Reuse the
    // caption pixels only once the target level is completely loaded.
    if (!ready || zoom_ != targetZoom_)
    {
        lastFrame_.reset();
        return true;
    }
    const Frame frame{centerX_, centerY_, world, current ? std::optional{seconds} : std::nullopt,
                      size.x, size.y, targetZoom_, bool(data)};
    const bool changed = newClip || lastFrame_ != frame;
    lastFrame_ = frame;
    return changed;
}
} // namespace viametric
