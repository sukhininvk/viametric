#pragma once

#include "view/map_tiles.h"

#include <memory>
#include <optional>

struct ImVec2;

namespace viametric
{
class Localization;
struct Telemetry;

class MapView
{
public:
    explicit MapView(SDL_Renderer* renderer) : tiles_(renderer) {}
    void SetRenderer(SDL_Renderer* renderer) { tiles_.SetRenderer(renderer); }
    // Returns whether the map beneath the window controls needs refreshing.
    bool Draw(ImVec2 start, ImVec2 end, const Localization& strings,
              const std::shared_ptr<const Telemetry>& data, double seconds, float topInset);

private:
    struct Frame
    {
        double centerX, centerY, world;
        std::optional<double> fixTime;
        float width, height;
        int level;
        bool hasRoute;
        bool operator==(const Frame&) const = default;
    };
    std::optional<Frame> lastFrame_;
    MapTiles tiles_;
    std::weak_ptr<const Telemetry> clip_;
    double centerX_ = 0.5;
    double centerY_ = 0.40;
    int targetZoom_ = 1;
    double zoom_ = 1;
    double zoomVelocity_ = 0;
    double anchorX_ = 0;
    double anchorY_ = 0;
    bool follow_ = true;
};
} // namespace viametric
